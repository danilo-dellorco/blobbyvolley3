/*=============================================================================
Blobby Volley 2 - graphic styles (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

/*! \brief Selectable graphic styles ("themes").

	The base data (gfx/, backgrounds/, ...) is the default style. Every other
	style is an archive themes/<name>.zip found on the search path; selecting
	it mounts that archive in front of the base data, so it replaces exactly
	the files it contains and everything else falls back to the default.

	After switching, call RenderManager::reloadGraphics() to pick up the files.
*/
namespace GraphicStyle
{
	/// name of the built-in style (the base data, no archive)
	extern const char* const DEFAULT_STYLE;

	/// config.xml key holding the selected style
	extern const char* const CONFIG_KEY;

	/// all available styles, the default first
	std::vector<std::string> available();

	/// mounts the archive of \p name (or nothing for the default style).
	/// Unknown names fall back to the default. Returns the style now active.
	std::string apply(const std::string& name);

	/// the style currently mounted
	const std::string& current();
}
