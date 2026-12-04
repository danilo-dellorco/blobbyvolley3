/*=============================================================================
Blobby Volley 3 - the in-game HUD of the Blobby 3 options (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>

#include "Global.h"
#include "Vector.h"
#include "Color.h"
#include "Abilities.h"

class IMGUI;
class RenderManager;
class DuelMatch;

/*! \brief Drawing of the Blobby 3 HUD shared by the local match
	(LocalGameState, which adds the story's extras around it) and the match
	on a dedicated server (NetworkGameState): the power button, the
	underhand serve's button, the advanced serve's arrow and gauge, the
	rising tempo and the sets.
*/
namespace MatchHud
{
	/// the on-screen power button: half size of the icon and of the touch area
	constexpr float BUTTON_HALF = 36.f;
	constexpr float BUTTON_TOUCH = 56.f;

	std::string abilityIcon(Ability a);

	/// a power button (or a small status icon): the icon, the frame (white and
	/// pulsing when ready, gold while active) and the cooldown curtain
	void powerButton(IMGUI& imgui, const Vector2& c, float half, Ability a, bool ready, bool active, float cooldownLeft);

	/// the underhand serve's button, in place of the power button (green, a
	/// ball and its arc); \p on while the underhand serve is chosen
	void serveUnderButton(IMGUI& imgui, RenderManager& rm, const Vector2& c, PlayerSide side, bool on, bool hold);

	/// the advanced serve around the ball in the server's hands: the arrow of
	/// the toss and, while jump is held, the gauge. \p ball is where it is
	/// drawn on the screen, \p serverOnLeft whether the server's net is right
	/// of it, \p alpha its fade
	void serveGauge(IMGUI& imgui, const DuelMatch& match, const Vector2& ball, bool serverOnLeft, float alpha);

	/// rising tempo: five pips right of the time, lit up to the level
	void tempoPips(IMGUI& imgui, const DuelMatch& match);

	/// sets: a pip for every set to win under the scores (nothing for a single set)
	void setPips(IMGUI& imgui, int setsToWin, int leftSets, int rightSets);

	/// who took the set that just ended: a band over the field for 2.4 s from \p since
	void setBanner(IMGUI& imgui, unsigned since, int set, const std::string& winner);
}
