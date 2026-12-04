/*=============================================================================
Blobby Volley 3 - a small zip reader and writer on zlib (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Zip.h"

#include <ctime>
#include <limits>

#include <zlib.h>

namespace Zip
{

namespace
{
	constexpr uint32_t SIG_LOCAL = 0x04034b50;
	constexpr uint32_t SIG_CENTRAL = 0x02014b50;
	constexpr uint32_t SIG_END = 0x06054b50;
	constexpr uint16_t FLAG_UTF8 = 0x0800;
	constexpr uint16_t VERSION = 20;

	void put16(std::vector<uint8_t>& out, uint32_t v)
	{
		out.push_back(uint8_t(v));
		out.push_back(uint8_t(v >> 8));
	}

	void put32(std::vector<uint8_t>& out, uint32_t v)
	{
		put16(out, v & 0xffff);
		put16(out, v >> 16);
	}

	uint32_t get16(const std::vector<uint8_t>& in, std::size_t at)
	{
		return uint32_t(in[at]) | uint32_t(in[at + 1]) << 8;
	}

	uint32_t get32(const std::vector<uint8_t>& in, std::size_t at)
	{
		return get16(in, at) | get16(in, at + 2) << 16;
	}

	/// raw deflate (no zlib header), as zip wants it; empty on failure
	bool deflateRaw(const std::vector<uint8_t>& in, std::vector<uint8_t>& out)
	{
		z_stream s{};
		if (deflateInit2(&s, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK)
			return false;
		out.resize(deflateBound(&s, (uLong)in.size()));
		s.next_in = const_cast<Bytef*>(in.data());
		s.avail_in = (uInt)in.size();
		s.next_out = out.data();
		s.avail_out = (uInt)out.size();
		const int r = deflate(&s, Z_FINISH);
		out.resize(s.total_out);
		deflateEnd(&s);
		return r == Z_STREAM_END;
	}

	bool inflateRaw(const uint8_t* in, std::size_t inSize, std::vector<uint8_t>& out, std::size_t outSize)
	{
		z_stream s{};
		if (inflateInit2(&s, -15) != Z_OK)
			return false;
		out.resize(outSize);
		s.next_in = const_cast<Bytef*>(in);
		s.avail_in = (uInt)inSize;
		s.next_out = out.data();
		s.avail_out = (uInt)out.size();
		const int r = inflate(&s, Z_FINISH);
		const bool ok = r == Z_STREAM_END && s.total_out == outSize;
		inflateEnd(&s);
		return ok;
	}

	void dosTime(uint16_t& time, uint16_t& date)
	{
		const std::time_t now = std::time(nullptr);
		std::tm tm{};
#if defined(_WIN32)
		localtime_s(&tm, &now);
#else
		localtime_r(&now, &tm);
#endif
		time = uint16_t(tm.tm_hour << 11 | tm.tm_min << 5 | tm.tm_sec / 2);
		date = uint16_t((tm.tm_year - 80) << 9 | (tm.tm_mon + 1) << 5 | tm.tm_mday);
	}
}

std::vector<uint8_t> write(const std::vector<Entry>& entries)
{
	uint16_t time, date;
	dosTime(time, date);

	std::vector<uint8_t> out, central;
	for (const Entry& e : entries)
	{
		const uint32_t crc = crc32(crc32(0, nullptr, 0), e.data.data(), (uInt)e.data.size());
		std::vector<uint8_t> packed;
		const bool deflated = deflateRaw(e.data, packed) && packed.size() < e.data.size();
		const std::vector<uint8_t>& body = deflated ? packed : e.data;
		const uint16_t method = deflated ? 8 : 0;
		const uint32_t offset = (uint32_t)out.size();

		put32(out, SIG_LOCAL);
		put16(out, VERSION);
		put16(out, FLAG_UTF8);
		put16(out, method);
		put16(out, time);
		put16(out, date);
		put32(out, crc);
		put32(out, (uint32_t)body.size());
		put32(out, (uint32_t)e.data.size());
		put16(out, (uint32_t)e.name.size());
		put16(out, 0);
		out.insert(out.end(), e.name.begin(), e.name.end());
		out.insert(out.end(), body.begin(), body.end());

		put32(central, SIG_CENTRAL);
		put16(central, VERSION);
		put16(central, VERSION);
		put16(central, FLAG_UTF8);
		put16(central, method);
		put16(central, time);
		put16(central, date);
		put32(central, crc);
		put32(central, (uint32_t)body.size());
		put32(central, (uint32_t)e.data.size());
		put16(central, (uint32_t)e.name.size());
		put16(central, 0);   // extra
		put16(central, 0);   // comment
		put16(central, 0);   // disk
		put16(central, 0);   // internal attributes
		put32(central, 0);   // external attributes
		put32(central, offset);
		central.insert(central.end(), e.name.begin(), e.name.end());
	}
	const uint32_t centralOffset = (uint32_t)out.size();
	out.insert(out.end(), central.begin(), central.end());
	put32(out, SIG_END);
	put16(out, 0);
	put16(out, 0);
	put16(out, (uint32_t)entries.size());
	put16(out, (uint32_t)entries.size());
	put32(out, (uint32_t)central.size());
	put32(out, centralOffset);
	put16(out, 0);
	return out;
}

bool read(const std::vector<uint8_t>& zip, std::vector<Entry>& out, std::size_t maxTotal, std::string& error)
{
	out.clear();
	if (zip.size() < 22)
	{
		error = "not a zip";
		return false;
	}
	// the end record: the last 22 bytes, or earlier when there is a comment
	std::size_t end = std::numeric_limits<std::size_t>::max();
	const std::size_t lowest = zip.size() > 22 + 0xffff ? zip.size() - 22 - 0xffff : 0;
	for (std::size_t at = zip.size() - 22 + 1; at-- > lowest;)
		if (get32(zip, at) == SIG_END)
		{
			end = at;
			break;
		}
	if (end == std::numeric_limits<std::size_t>::max())
	{
		error = "not a zip";
		return false;
	}
	const std::size_t count = get16(zip, end + 10);
	const std::size_t centralSize = get32(zip, end + 12);
	std::size_t at = get32(zip, end + 16);
	if (at > end || centralSize > end - at)
	{
		error = "broken zip";
		return false;
	}

	std::size_t total = 0;
	for (std::size_t i = 0; i < count; ++i)
	{
		if (at + 46 > end || get32(zip, at) != SIG_CENTRAL)
		{
			error = "broken zip";
			return false;
		}
		const uint32_t flags = get16(zip, at + 8);
		const uint32_t method = get16(zip, at + 10);
		const uint32_t crc = get32(zip, at + 16);
		const std::size_t packedSize = get32(zip, at + 20);
		const std::size_t size = get32(zip, at + 24);
		const std::size_t nameLen = get16(zip, at + 28);
		const std::size_t extraLen = get16(zip, at + 30);
		const std::size_t commentLen = get16(zip, at + 32);
		const std::size_t local = get32(zip, at + 42);
		if (at + 46 + nameLen + extraLen + commentLen > end)
		{
			error = "broken zip";
			return false;
		}
		Entry e;
		e.name.assign(zip.begin() + at + 46, zip.begin() + at + 46 + nameLen);
		at += 46 + nameLen + extraLen + commentLen;

		if (!e.name.empty() && e.name.back() == '/')
			continue;   // a folder
		if (flags & 1)
		{
			error = "encrypted zip";
			return false;
		}
		if (method != 0 && method != 8)
		{
			error = "unsupported compression";
			return false;
		}
		if (size > maxTotal - total)
		{
			error = "too big";
			return false;
		}
		total += size;

		if (local + 30 > zip.size() || get32(zip, local) != SIG_LOCAL)
		{
			error = "broken zip";
			return false;
		}
		const std::size_t data = local + 30 + get16(zip, local + 26) + get16(zip, local + 28);
		if (data > zip.size() || packedSize > zip.size() - data)
		{
			error = "broken zip";
			return false;
		}
		if (method == 0)
		{
			if (packedSize != size)
			{
				error = "broken zip";
				return false;
			}
			e.data.assign(zip.begin() + data, zip.begin() + data + size);
		}
		else if (size > 0 && !inflateRaw(zip.data() + data, packedSize, e.data, size))
		{
			error = "broken zip";
			return false;
		}
		if (crc32(crc32(0, nullptr, 0), e.data.data(), (uInt)e.data.size()) != crc)
		{
			error = "broken zip";
			return false;
		}
		out.push_back(std::move(e));
	}
	return true;
}

}
