/*=============================================================================
Blobby Volley 3 - a compressed tape of fixed-size frames (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "FrameTape.h"

#include <algorithm>
#include <cstring>
#include <sstream>

#include <zlib.h>

struct FrameTape::Stream
{
	z_stream z{};
	bool open = false;
};

namespace
{
	void put32(std::vector<uint8_t>& v, uint32_t x)
	{
		for (int i = 0; i < 4; ++i)
			v.push_back(uint8_t(x >> (8 * i)));
	}

	uint32_t get32(const std::vector<uint8_t>& v, std::size_t at)
	{
		uint32_t x = 0;
		for (int i = 0; i < 4; ++i)
			x |= uint32_t(v[at + i]) << (8 * i);
		return x;
	}
}

FrameTape::FrameTape(std::size_t frameSize) : mFrameSize(frameSize), mPrev(frameSize, 0), mStream(new Stream)
{
}

FrameTape::~FrameTape()
{
	if (mStream->open)
		deflateEnd(&mStream->z);
}

void FrameTape::deflateMore(const uint8_t* data, std::size_t size, bool finish)
{
	z_stream& z = mStream->z;
	if (!mStream->open)
	{
		z = z_stream();
		deflateInit(&z, 6);
		mStream->open = true;
	}
	z.next_in = const_cast<Bytef*>(data);
	z.avail_in = (uInt)size;
	uint8_t buf[16384];
	do
	{
		z.next_out = buf;
		z.avail_out = sizeof(buf);
		deflate(&z, finish ? Z_FINISH : Z_NO_FLUSH);
		mOut.insert(mOut.end(), buf, buf + (sizeof(buf) - z.avail_out));
	} while (z.avail_out == 0 || (finish && z.avail_in > 0));
}

void FrameTape::add(const void* frame, const std::string& extra)
{
	std::vector<uint8_t> rec(2 + mFrameSize + extra.size());
	const uint16_t n = (uint16_t)std::min<std::size_t>(extra.size(), 0xffff);
	rec[0] = uint8_t(n);
	rec[1] = uint8_t(n >> 8);
	const uint8_t* f = static_cast<const uint8_t*>(frame);
	for (std::size_t i = 0; i < mFrameSize; ++i)
	{
		rec[2 + i] = f[i] ^ mPrev[i];
		mPrev[i] = f[i];
	}
	std::memcpy(rec.data() + 2 + mFrameSize, extra.data(), n);
	rec.resize(2 + mFrameSize + n);
	deflateMore(rec.data(), rec.size(), false);
	++mFrames;
}

std::vector<uint8_t> FrameTape::save(const std::string& header) const
{
	std::vector<uint8_t> file = {'B', 'V', '3', 'F'};
	put32(file, VERSION);
	put32(file, (uint32_t)mFrameSize);
	put32(file, (uint32_t)header.size());
	file.insert(file.end(), header.begin(), header.end());
	// the stream so far, closed in a copy (the recording goes on)
	z_stream copy;
	z_stream& z = mStream->z;
	std::vector<uint8_t> tail;
	if (mStream->open && deflateCopy(&copy, &z) == Z_OK)
	{
		uint8_t buf[16384];
		copy.next_in = nullptr;
		copy.avail_in = 0;
		int r;
		do
		{
			copy.next_out = buf;
			copy.avail_out = sizeof(buf);
			r = deflate(&copy, Z_FINISH);
			tail.insert(tail.end(), buf, buf + (sizeof(buf) - copy.avail_out));
		} while (r == Z_OK);
		deflateEnd(&copy);
	}
	else
	{
		// nothing recorded: an empty stream
		z_stream e{};
		deflateInit(&e, 6);
		uint8_t buf[64];
		e.next_out = buf;
		e.avail_out = sizeof(buf);
		deflate(&e, Z_FINISH);
		tail.assign(buf, buf + (sizeof(buf) - e.avail_out));
		deflateEnd(&e);
	}
	file.insert(file.end(), mOut.begin(), mOut.end());
	file.insert(file.end(), tail.begin(), tail.end());
	return file;
}

bool FrameTape::load(const std::vector<uint8_t>& file, std::size_t frameSize, Decoded& out, std::string& error)
{
	out = Decoded();
	if (file.size() < 16 || std::memcmp(file.data(), "BV3F", 4) != 0)
	{
		error = "not a replay of this game";
		return false;
	}
	const uint32_t version = get32(file, 4);
	const uint32_t size = get32(file, 8);
	const uint32_t hlen = get32(file, 12);
	if (version != VERSION || size != frameSize)
	{
		error = "replay of another version of the game";
		return false;
	}
	if (16 + std::size_t(hlen) > file.size())
	{
		error = "broken replay file";
		return false;
	}
	out.header.assign(file.begin() + 16, file.begin() + 16 + hlen);
	out.frameSize = frameSize;

	// inflate everything
	std::vector<uint8_t> raw;
	z_stream z{};
	inflateInit(&z);
	z.next_in = const_cast<Bytef*>(file.data() + 16 + hlen);
	z.avail_in = (uInt)(file.size() - 16 - hlen);
	uint8_t buf[65536];
	int r = Z_OK;
	while (r == Z_OK)
	{
		z.next_out = buf;
		z.avail_out = sizeof(buf);
		r = inflate(&z, Z_NO_FLUSH);
		raw.insert(raw.end(), buf, buf + (sizeof(buf) - z.avail_out));
		if (r == Z_BUF_ERROR && z.avail_in == 0)
			break;   // a stream cut short (the app was killed): keep what is there
	}
	inflateEnd(&z);

	std::vector<uint8_t> prev(frameSize, 0);
	std::size_t at = 0;
	while (at + 2 + frameSize <= raw.size())
	{
		const std::size_t n = raw[at] | (std::size_t(raw[at + 1]) << 8);
		if (at + 2 + frameSize + n > raw.size())
			break;
		for (std::size_t i = 0; i < frameSize; ++i)
			prev[i] ^= raw[at + 2 + i];
		out.frames.insert(out.frames.end(), prev.begin(), prev.end());
		out.extras.emplace_back(raw.begin() + at + 2 + frameSize, raw.begin() + at + 2 + frameSize + n);
		at += 2 + frameSize + n;
	}
	if (out.count() == 0)
	{
		error = "empty replay";
		return false;
	}
	return true;
}

std::string FrameTape::headerValue(const std::string& header, const std::string& key, const std::string& fallback)
{
	std::istringstream in(header);
	std::string line;
	while (std::getline(in, line))
		if (line.compare(0, key.size() + 1, key + "=") == 0)
			return line.substr(key.size() + 1);
	return fallback;
}
