/*=============================================================================
Blobby Volley 2 - blob customisation (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "BlobParts.h"

#include <algorithm>

#include "FileSystem.h"
#include "IUserConfigReader.h"

namespace BlobParts
{

const std::vector<std::string>& categories()
{
	static const std::vector<std::string> cats{"eyes", "nose", "mouth", "extra", "hat"};
	return cats;
}

std::string defaultFor(const std::string& category)
{
	return category == "eyes" ? "round" : NONE;
}

std::vector<std::string> available(const std::string& category)
{
	std::vector<std::string> names;
	const std::string prefix = category + "_";
	const std::string suffix = "_1";
	// enumerateFiles strips ".bmp"; frame 1 identifies each part
	for (const auto& file : FileSystem::getSingleton().enumerateFiles("gfx/blob", ".bmp", false))
	{
		if (file.size() > prefix.size() + suffix.size() &&
		    file.compare(0, prefix.size(), prefix) == 0 &&
		    file.compare(file.size() - suffix.size(), suffix.size(), suffix) == 0)
		{
			names.push_back(file.substr(prefix.size(), file.size() - prefix.size() - suffix.size()));
		}
	}
	std::sort(names.begin(), names.end());
	names.erase(std::unique(names.begin(), names.end()), names.end());
	names.insert(names.begin(), NONE);
	return names;
}

std::string configKey(int side, const std::string& category)
{
	return std::string(side == 0 ? "left" : "right") + "_blobby_" + category;
}

std::vector<std::string> fromConfig(const IUserConfigReader& config, int side)
{
	std::vector<std::string> parts;
	for (const auto& cat : categories())
	{
		const std::string name = config.getString(configKey(side, cat), defaultFor(cat));
		if (!name.empty() && name != NONE)
			parts.push_back("gfx/blob/" + cat + "_" + name + "_");
	}
	return parts;
}

}
