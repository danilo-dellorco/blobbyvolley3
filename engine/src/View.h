/*=============================================================================
Blobby Volley 2 - wide screen view (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>

/*! \brief Virtual screen geometry.

	The game logic, physics and UI keep working in an 800x600 frame. On wider
	screens the virtual canvas is `width()` x 600 (same aspect as the window)
	and the 800x600 frame is centred in it at `offsetX()`. Only backgrounds and
	full screen overlays use the whole width.
*/
namespace View
{
	constexpr int FRAME_W = 800;
	constexpr int FRAME_H = 600;
	constexpr int MAX_W = 1400;   ///< widest supported canvas (21:9); backgrounds are this wide

	/// how the 4:3 game frame is shown on a wider screen
	enum class Mode
	{
		Stretch,   ///< the 800x600 frame is stretched to the window (classic)
		Bands      ///< correct aspect, the frame centred between side bands (walls visible)
	};
	constexpr const char* CONFIG_KEY = "screen_mode";
	Mode modeFromString(const std::string& s);
	const char* toString(Mode m);
	void setMode(Mode m);
	Mode mode();

	/// remembers the window size (the canvas follows it in Bands mode)
	void setWindowSize(int windowW, int windowH);

	int width();     ///< canvas width: 800 in Stretch mode, up to MAX_W in Bands mode
	int offsetX();   ///< x of the 800x600 frame inside the canvas
}
