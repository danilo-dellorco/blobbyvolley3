/*=============================================================================
Blobby Volley 3 - on-screen arrows of the touch arrow keys (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "Global.h"

class IMGUI;

/*! \brief The arrow keys touch scheme (blobby_touch_type 1, TouchInput):
	left / right in the own half, jump in the other one. The device tells
	which zones are pressed (a short haptic tick on a new press: Haptics
	ARROW, "touch_arrows_haptic"); the match draws the arrows in their
	zones ("touch_arrows_visible" off: the zones work but are not shown).
	Zones in normalised window x for the left player; the right player has
	them on the other side (left arrow 0.5..0.75, right 0.75..1, jump < 0.3). */
namespace TouchArrows
{
	constexpr const char* CONFIG_VISIBLE = "touch_arrows_visible";   ///< on by default

	constexpr float LEFT_TO = 0.25f;   ///< left arrow: [0, LEFT_TO)
	constexpr float OWN_TO = 0.5f;     ///< right arrow: [LEFT_TO, OWN_TO)
	constexpr float JUMP_FROM = 0.7f;  ///< jump: (JUMP_FROM, 1]

	enum : unsigned { LEFT = 1, RIGHT = 2, JUMP = 4 };

	/// read the switch from config.xml (when the touch devices are made)
	void reloadSettings();
	/// TouchInput, every frame: the zones \p side presses now (LEFT | RIGHT | JUMP)
	void pressed(PlayerSide side, unsigned zones);
	/// the arrows of the sides played with the arrow keys (screen, not mirrored)
	void draw(IMGUI& g);
}
