/*=============================================================================
Blobby Volley 2 - wide screen view (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "View.h"

#include <algorithm>
#include <cmath>

namespace View
{

namespace
{
	int sWideWidth = FRAME_W;   // canvas width matching the window aspect
	Mode sMode = Mode::Stretch;
}

Mode modeFromString(const std::string& s)
{
	return s == "bands" ? Mode::Bands : Mode::Stretch;
}

const char* toString(Mode m)
{
	return m == Mode::Bands ? "bands" : "stretch";
}

void setMode(Mode m)
{
	sMode = m;
}

Mode mode()
{
	return sMode;
}

void setWindowSize(int windowW, int windowH)
{
	int w = FRAME_W;
	if (windowW > 0 && windowH > 0)
		w = (int)std::lround(double(FRAME_H) * windowW / windowH);
	w = std::max(FRAME_W, std::min(MAX_W, w));
	sWideWidth = w & ~1; // even, so the frame is centred on whole pixels
}

int width()
{
	return sMode == Mode::Bands ? sWideWidth : FRAME_W;
}

int offsetX()
{
	return (width() - FRAME_W) / 2;
}

}
