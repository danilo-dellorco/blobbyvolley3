/*=============================================================================
Blobby Volley 3 - the dark self, the secret boss after the ng+ (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <random>
#include <vector>

#include "Abilities.h"
#include "Global.h"

/*! \brief The powers of the dark self (Story::darkSelfMatch), shared by the
	game (LocalGameState) and the headless bench, so both play the same.

	Slot 0 is the ninja (the clone), always part of its kit but timed like
	any other power now: it activates, runs out and cools down, instead of
	staying permanently active (that made it unbeatable). Slots 1 to 3 are
	wild: each time one has recharged it becomes a new random power (never
	the ninja, never the power of another wild slot, never the one it just
	was), so the player cannot learn a fixed set. The bot script
	(scripts/darkself.lua) sees which one it holds and decides when to use
	it (ScriptedInputSource: the power functions of bot_api.lua).
*/
class DarkSelfPowers
{
public:
	static constexpr int WILD_FIRST = 1;   ///< the first wild slot
	static constexpr int WILD_COUNT = 3;

	explicit DarkSelfPowers(unsigned seed = 0x0da2c5e1u) : mRandom(seed ? seed : 1u) {}

	/// gives \p side the ninja (the clone) and the three wild slots
	void setup(AbilityState& ab, PlayerSide side);
	/// every step: a wild slot that has just recharged draws its next power.
	/// Returns the number of slots that drew one (a sound, the HUD)
	int step(AbilityState& ab, PlayerSide side);
	/// the wild slot has drawn the power it holds now (else the HUD shows "?")
	bool drawn(int slot) const;
	/// a random power for a wild slot, other than \p avoidA / \p avoidB / \p avoidC
	Ability draw(Ability avoidA, Ability avoidB, Ability avoidC = Ability::NONE);

private:
	std::mt19937 mRandom;
	bool mDrawn[WILD_COUNT] = {};
};
