/*=============================================================================
Blobby Volley 2 - field layout set by the rules (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>

/*! \brief Field layout a rules script can request through Lua globals.

	NO_NET = true          no net: the ball passes the middle, blobs roam the whole field
	GOAL_DEPTH = 56        goals at both walls: crossbar from the wall to this x distance
	GOAL_HEIGHT = 280      crossbar height in rules coordinates (y up, ground at 100)
	BALL_BOUNCE = 0.75     speed kept when the ball bounces on the ground (default 0.95)
	BACKGROUND = "x.bmp"   background shown while this rule set is played
	BOT = "kicker"         bot script used for computer players (volleyball bots
	                       do not understand other fields)

	Everything defaults to classic volleyball. Both sides of a network game and
	replays load the same rules, so the physics stays deterministic.
*/
struct FieldConfig
{
	bool net = true;
	float goalDepth = 0.f;       ///< 0 = no goals / crossbars
	float goalTop = 0.f;         ///< crossbar y in screen coordinates (y down)
	float groundBounce = 0.95f;
	std::string background;
	std::string bot;

	bool hasGoals() const { return goalDepth > 0.f; }
};
