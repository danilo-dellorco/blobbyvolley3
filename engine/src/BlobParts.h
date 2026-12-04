/*=============================================================================
Blobby Volley 2 - blob customisation (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

class IUserConfigReader;
class UserConfig;

/*! \brief Face and accessories drawn on top of the (tinted) blob.

	Parts are overlay sprites gfx/blob/<category>_<name>_<frame>.bmp, one per
	animation frame (1..5), PAD_X/PAD_Y bigger than the blob frame (room for
	hats) and drawn without tinting. The available names are discovered from
	the files, so a graphic style can add or restyle parts. The selection is
	stored per side in config.xml as "<left|right>_blobby_<category>".
*/
namespace BlobParts
{
	constexpr int PAD_X = 12;   ///< sprite padding left and right of the 75x89 blob frame
	constexpr int PAD_Y = 30;   ///< sprite padding above the blob frame
	constexpr const char* NONE = "none";

	/// categories in drawing order
	const std::vector<std::string>& categories();

	/// default selection of a category ("round" eyes, nothing else)
	std::string defaultFor(const std::string& category);

	/// "none" followed by the names found for \p category
	std::vector<std::string> available(const std::string& category);

	/// config key of a category for a side (0 = left, 1 = right)
	std::string configKey(int side, const std::string& category);

	/// path prefixes ("gfx/blob/eyes_round_") of the parts selected in \p config
	std::vector<std::string> fromConfig(const IUserConfigReader& config, int side);
}
