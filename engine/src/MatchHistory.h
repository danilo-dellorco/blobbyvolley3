/*=============================================================================
Blobby Volley 3 - the saved matches: logs and replays (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

/*! \brief Files of the match history, one set per match with a common base
	name ("match_20261108_184205"):
	- <base>.jsonl  the technical log (MatchLog::technical)
	- <base>.txt    the account for people (MatchLog::human)
	- <base>.bvf    the replay (FrameTape), kept only for the last matches

	On Android the folder is the app's external files folder
	(/sdcard/Android/data/it.sixpain.blobby3/files/history), so it can be read
	with `adb pull` (tools/pull_logs.ps1); elsewhere next to the settings.
	Plain files (stdio), not PhysFS: they are meant to leave the game.
*/
namespace MatchHistory
{
	constexpr int KEEP_LOGS = 40;      ///< matches kept in the history
	constexpr int KEEP_REPLAYS = 12;   ///< ... of them with their replay

	std::string dir();                 ///< the folder, created if needed (ends with '/')
	bool write(const std::string& name, const std::string& data);
	bool write(const std::string& name, const std::vector<uint8_t>& data);
	bool read(const std::string& name, std::string& data);
	bool exists(const std::string& name);
	void remove(const std::string& base);   ///< every file of a match

	struct Entry
	{
		std::string base;
		std::string title;     ///< "you 15 : 9 the director"
		std::string mode;      ///< match, story, training, ...
		long long date = 0;
		bool completed = false;
		bool replay = false;   ///< it has a .bvf
		/// multi-set: the score of each set (left, right); empty in old logs
		std::vector<std::pair<int, int>> sets;
	};
	/// the saved matches, the newest first
	std::vector<Entry> list();
	/// old matches out: at most KEEP_LOGS, and replays only for KEEP_REPLAYS
	void prune();

	/// hands \p text to another app (Android: the share sheet; elsewhere the
	/// clipboard). False if neither worked
	bool share(const std::string& subject, const std::string& text);
	/// a value of a flat JSON line: "key":value or "key":"text"
	std::string jsonValue(const std::string& line, const std::string& key);
}
