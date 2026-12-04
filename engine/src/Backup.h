/*=============================================================================
Blobby Volley 3 - export and import of the user data (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/*! \brief All the player's data in one zip, to move it to another install,
	device or platform:
	- manifest.json     format, game version, platform, date
	- config.xml        settings, story progress, stats, endless, blob look
	- inputconfig.xml   key bindings
	- replays/<file>    saved replays (PhysFS write dir)
	- history/<file>    the match history (MatchHistory::dir())

	Android keeps the zips in Download/Blobby (MediaStore, Android 10+) and
	in the app's external files folder backup/ (also for adb push); desktop
	in the Documents folder.
*/
namespace Backup
{
	constexpr int FORMAT = 1;
	constexpr std::size_t MAX_SIZE = 64u * 1024u * 1024u;

	std::vector<uint8_t> create();
	/// "blobby3-backup-20261204-183005.zip"
	std::string fileName();

	enum class Result { OK, NOT_A_BACKUP, NEWER_FORMAT, BROKEN, WRITE_FAILED };
	/// checks the whole zip before writing anything; the current config.xml
	/// and inputconfig.xml are copied to backup_before_import/ first. Match
	/// history and replays are merged, the settings replaced.
	/// \p files: how many files were written
	Result restore(const std::vector<uint8_t>& zip, int& files);

	struct Stored
	{
		std::string name;   ///< file name, newest first in list()
		std::string ref;    ///< "media:<id>" or "file:<path>"
	};
	/// \p where: the folder or path shown to the player
	bool save(const std::string& name, const std::vector<uint8_t>& zip, std::string& where);
	std::vector<Stored> list();
	bool load(const Stored& stored, std::vector<uint8_t>& zip);

	/// the system file picker (the Kotlin activity's pickBackup()): any zip the
	/// player can reach, also one written by another app. False where there
	/// is none (desktop)
	bool canPick();
	bool pick();
	enum class Pick { NONE, WAITING, DONE, CANCELLED };
	/// DONE hands over the chosen file once; CANCELLED also when unreadable
	Pick picked(std::vector<uint8_t>& zip, std::string& name);

	/// after an import the process has to end with the game: Android keeps
	/// it (and the old settings cached in memory) alive otherwise
	void requestExit();
	bool exitRequested();
}
