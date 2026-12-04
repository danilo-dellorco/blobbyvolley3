/*=============================================================================
Blobby Volley 2 - graphic styles (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "GraphicStyle.h"

#include <algorithm>
#include <iostream>

#include <physfs.h>

#include "FileSystem.h"

namespace GraphicStyle
{

const char* const DEFAULT_STYLE = "flat";
const char* const CONFIG_KEY = "graphic_style";

namespace
{
	const std::string THEME_DIR = "themes";
	const std::string THEME_EXT = ".zip";

	std::string sCurrent = DEFAULT_STYLE;
	std::string sMountedArchive;   // PhysFS name of the mounted archive, empty if none

	std::string archiveOf(const std::string& name)
	{
		return THEME_DIR + "/" + name + THEME_EXT;
	}
}

std::vector<std::string> available()
{
	std::vector<std::string> styles{DEFAULT_STYLE};
	// enumerateFiles strips the extension when keepExtension is false
	auto names = FileSystem::getSingleton().enumerateFiles(THEME_DIR, THEME_EXT, false);
	std::sort(names.begin(), names.end());
	for (const auto& name : names)
	{
		if (!name.empty() && name != DEFAULT_STYLE)
			styles.push_back(name);
	}
	return styles;
}

std::string apply(const std::string& name)
{
	// the app left with "exit" and opened again: the process lived on (Android)
	// but PhysFS was shut down and started again, so the style is no longer
	// mounted although this still remembers it: start from the base data
	if (!sMountedArchive.empty() && !PHYSFS_getMountPoint(sMountedArchive.c_str()))
	{
		sMountedArchive.clear();
		sCurrent = DEFAULT_STYLE;
	}
	if (name == sCurrent)
		return sCurrent;

	if (!sMountedArchive.empty())
	{
		// PhysFS closes the file handle passed to PHYSFS_mountHandle on unmount
		if (!PHYSFS_unmount(sMountedArchive.c_str()))
			std::cerr << "GraphicStyle: could not unmount " << sMountedArchive << "\n";
		sMountedArchive.clear();
	}
	sCurrent = DEFAULT_STYLE;

	if (name.empty() || name == DEFAULT_STYLE)
		return sCurrent;

	const std::string archive = archiveOf(name);
	PHYSFS_File* handle = PHYSFS_openRead(archive.c_str());
	if (!handle)
	{
		std::cerr << "GraphicStyle: style '" << name << "' not found, using default\n";
		return sCurrent;
	}

	// appendToPath = 0: in front of the base data (and of the user dir)
	if (!PHYSFS_mountHandle(handle, archive.c_str(), "/", 0))
	{
		std::cerr << "GraphicStyle: could not mount " << archive << ": "
		          << PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()) << "\n";
		PHYSFS_close(handle);
		return sCurrent;
	}

	sMountedArchive = archive;
	sCurrent = name;
	return sCurrent;
}

const std::string& current()
{
	return sCurrent;
}

}
