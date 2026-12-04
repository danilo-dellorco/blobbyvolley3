/*=============================================================================
Blobby Volley 3 - a compressed tape of fixed-size frames (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/*! \brief Frames of a fixed size, each with a variable "extra" part,
	compressed while they are added (zlib), for the replays of a whole match.

	A frame is stored as the XOR with the previous one, so the parts that do
	not change cost almost nothing after the compression. File layout
	(save / load): "BV3F", version, frame size, the length of the header
	text and the header text (key=value lines), then the zlib stream of
	records [uint16 extra length][frame xor previous][extra].
*/
class FrameTape
{
public:
	static constexpr uint32_t VERSION = 1;

	explicit FrameTape(std::size_t frameSize = 0);
	~FrameTape();
	FrameTape(const FrameTape&) = delete;
	FrameTape& operator=(const FrameTape&) = delete;

	std::size_t frameSize() const { return mFrameSize; }
	int frames() const { return mFrames; }

	/// recording: one frame (frameSize() bytes) and its extra bytes
	void add(const void* frame, const std::string& extra = "");
	/// the compressed stream so far, with a header (the tape stays open)
	std::vector<uint8_t> save(const std::string& header) const;

	/// playback: every frame of a file made by save(); false if it is not
	/// one or the frame size is not \p frameSize (another version of the game)
	struct Decoded
	{
		std::string header;
		std::size_t frameSize = 0;
		std::vector<uint8_t> frames;        ///< frameSize bytes each
		std::vector<std::string> extras;
		int count() const { return frameSize ? int(frames.size() / frameSize) : 0; }
		const uint8_t* frame(int i) const { return frames.data() + std::size_t(i) * frameSize; }
	};
	static bool load(const std::vector<uint8_t>& file, std::size_t frameSize, Decoded& out, std::string& error);
	/// a value of the header ("key=value" lines), \p fallback if it has none
	static std::string headerValue(const std::string& header, const std::string& key, const std::string& fallback = "");

private:
	void deflateMore(const uint8_t* data, std::size_t size, bool finish);
	std::size_t mFrameSize;
	int mFrames = 0;
	std::vector<uint8_t> mPrev;
	std::vector<uint8_t> mOut;          ///< compressed so far
	struct Stream;
	std::unique_ptr<Stream> mStream;
};
