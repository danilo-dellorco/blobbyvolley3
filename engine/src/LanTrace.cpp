/*=============================================================================
Blobby Volley 3 - the detailed trace of a LAN match (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "LanTrace.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <SDL.h>
#include <physfs.h>

#include "PlatformFiles.h"

#if defined(BLOBBY_CHEATS) || !defined(NDEBUG)
#define BV_LAN_TRACE 1
#endif

namespace LanTrace
{
#ifdef BV_LAN_TRACE
	namespace
	{
		std::FILE* gFile = nullptr;
		Uint64 gStart = 0;
		Uint64 gLastFrame = 0;
		Uint64 gLastFlush = 0;
		std::string gFrameExtra;

		std::string folder()
		{
			std::string base;
#if defined(__ANDROID__)
			if (const char* ext = SDL_AndroidGetExternalStoragePath())
				base = ext;
			else if (const char* in = SDL_AndroidGetInternalStoragePath())
				base = in;
#else
			if (const char* w = PHYSFS_getWriteDir())
				base = w;
#endif
			if (!base.empty() && base.back() != '/' && base.back() != '\\')
				base += '/';
			return base + "lan_trace/";
		}
	}

	bool enabled() { return true; }
	bool active() { return gFile != nullptr; }

	double now()
	{
		if (!gStart)
			return 0.0;
		return (double)(SDL_GetPerformanceCounter() - gStart) * 1000.0 / (double)SDL_GetPerformanceFrequency();
	}

	void begin(const std::string& role)
	{
		if (gFile)
			return;
		const std::string dir = folder();
		PlatformFiles::makeDir(dir);
		char stamp[32];
		const std::time_t t = std::time(nullptr);
		std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", std::localtime(&t));
		const std::string path = dir + role + "_" + stamp + ".csv";
		gFile = std::fopen(path.c_str(), "w");
		if (!gFile)
		{
			SDL_Log("LanTrace: cannot open %s", path.c_str());
			return;
		}
		std::setvbuf(gFile, nullptr, _IOFBF, 1 << 16);
		gStart = SDL_GetPerformanceCounter();
		gLastFrame = 0;
		gLastFlush = gStart;
		gFrameExtra.clear();
		std::fprintf(gFile, "ms,kind,data\n");
		rowf('H', "role,%s", role.c_str());
		rowf('H', "file,%s", path.c_str());
		rowf('H', "platform,%s,cpus,%d,ram,%d", SDL_GetPlatform(), SDL_GetCPUCount(), SDL_GetSystemRAM());
		SDL_Log("LanTrace: %s", path.c_str());
	}

	void end()
	{
		if (!gFile)
			return;
		rowf('H', "end");
		std::fclose(gFile);
		gFile = nullptr;
		gStart = 0;
	}

	void row(char kind, const std::string& text)
	{
		if (!gFile)
			return;
		std::fprintf(gFile, "%.2f,%c,%s\n", now(), kind, text.c_str());
		const Uint64 c = SDL_GetPerformanceCounter();
		if (c - gLastFlush > SDL_GetPerformanceFrequency())
		{
			std::fflush(gFile);   // a crash loses a second at most
			gLastFlush = c;
		}
	}

	void rowf(char kind, const char* format, ...)
	{
		if (!gFile)
			return;
		char buf[1024];
		va_list args;
		va_start(args, format);
		std::vsnprintf(buf, sizeof(buf), format, args);
		va_end(args);
		row(kind, buf);
	}

	void frameField(const std::string& text)
	{
		if (!gFile)
			return;
		gFrameExtra += ',';
		gFrameExtra += text;
	}

	void frameTimes(long long stepUs, long long renderUs, bool dropped)
	{
		if (!gFile)
			return;
		const Uint64 c = SDL_GetPerformanceCounter();
		const double frameMs = gLastFrame ? (double)(c - gLastFrame) * 1000.0 / (double)SDL_GetPerformanceFrequency() : 0.0;
		gLastFrame = c;
		// F,frame_ms,step_us,render_us,dropped[,lan fields]
		rowf('F', "%.2f,%lld,%lld,%d%s", frameMs, stepUs, renderUs, dropped ? 1 : 0, gFrameExtra.c_str());
		if (frameMs > 50.0)
			rowf('E', "long_frame,%.1f,step_us,%lld,render_us,%lld", frameMs, stepUs, renderUs);
		gFrameExtra.clear();
	}
#else
	bool enabled() { return false; }
	bool active() { return false; }
	double now() { return 0.0; }
	void begin(const std::string&) {}
	void end() {}
	void row(char, const std::string&) {}
	void rowf(char, const char*, ...) {}
	void frameField(const std::string&) {}
	void frameTimes(long long, long long, bool) {}
#endif
}
