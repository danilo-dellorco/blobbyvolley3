/*=============================================================================
Blobby Volley 3 - the detailed trace of a LAN match (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>

/*! \brief A CSV of everything that happens to a LAN match on this device,
	for finding where its lag comes from (test builds only: BLOBBY_CHEATS or a
	debug build; elsewhere every call does nothing).

	One file per session, lan_trace/<role>_<date>.csv in the write folder
	(on Android the app's external files folder, which adb pulls without
	root: /sdcard/Android/data/<package>/files/lan_trace/). Every row starts
	with the time in ms since the session began and a kind:
	  H  header lines (device, players, settings)
	  F  a frame: how long the whole frame took, the game step and the
	     render inside it, and what the LAN code did in it (guest: snapshots
	     queued and taken, starving, pace; host: steps played, snapshot size)
	  S  guest: a snapshot arrived (its step, size, the gap since the last one)
	  I  host: an input of the guest arrived (its sequence, the gap)
	  N  every second: RakNet's statistics of the connection
	  E  something worth seeing (a fast forward, a long stall, a big frame)
	tools/local/lan_trace.ps1 pulls both files and tools/local/lan_trace.py
	reads them.
*/
namespace LanTrace
{
	/// the trace is compiled in (a test build)
	bool enabled();
	/// opens the file of a new session (\p role "host" / "guest"); again with
	/// an open one: nothing
	void begin(const std::string& role);
	bool active();
	void end();
	/// a row: "<ms>,<kind>,<text>" (the text already comma separated)
	void row(char kind, const std::string& text);
	/// printf-style row
	void rowf(char kind, const char* format, ...)
#if defined(__GNUC__)
		__attribute__((format(printf, 2, 3)))
#endif
		;
	/// ms since the session began (0.01 precision)
	double now();

	/// the main loop: the time of the game step and of the render of the frame
	/// that just ended (microseconds); the LAN code adds its own fields to the
	/// frame row with frameField before
	void frameTimes(long long stepUs, long long renderUs, bool dropped);
	void frameField(const std::string& text);
}
