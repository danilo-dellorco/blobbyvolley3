/*=============================================================================
Blobby Volley 3 - plain files and folders outside PhysFS (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cstdio>
#include <string>
#include <vector>

/*! \brief The few file system calls the game makes outside PhysFS (the match
	history, the backup zips): POSIX on Android and Linux, the wide Win32
	calls on Windows. Every path is UTF-8, as PhysFS gives it (the write dir
	can hold a non-ASCII user name on Windows).
*/
namespace PlatformFiles
{
	/// std::fopen with a UTF-8 path
	FILE* open(const std::string& path, const char* mode);
	/// creates one folder; true if it exists afterwards
	bool makeDir(const std::string& path);
	bool exists(const std::string& path);
	bool isDir(const std::string& path);
	bool remove(const std::string& path);
	/// the names of the plain files in \p dir (no folders, no "." / "..")
	std::vector<std::string> list(const std::string& dir);
	/// the user's Documents folder, with a trailing separator ("" if none)
	std::string documentsDir();
}
