/*=============================================================================
Blobby Volley 3 - when the bots use their powers (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <random>
#include <string>

#include "Global.h"
#include "Vector.h"

class DuelMatch;

/*! \brief The bots' choice of the moment for a power, one rule per power.

	Shared by the game (LocalGameState) and the headless bench, so both play
	the same. Asked every step for every ready slot of a bot; \p reason says
	why (it goes to the match log).

	Shield: armed it waits (12 s) for a ball on the own floor. A bot uses it
	- in an emergency: the ball is coming down in its half where the bot
	  cannot get in time (the landing is simulated, walls included), or
	- preventively, now and then: when the opponent is about to attack (the
	  ball at the opponent, its second / third touch or a ball high near the
	  net), more often when the bot is behind or the opponent is at match
	  point. One draw per attack, not one per step.
*/
class BotAbilities
{
public:
	explicit BotAbilities(unsigned seed = 0) : mRandom(seed ? seed : 0x5eed1234u) {}

	/// should the bot on \p side use the power in \p slot now?
	bool wants(const DuelMatch& m, PlayerSide side, int slot, std::string& reason);

	/// where and when a ball now in the air comes down (walls bounce, the net
	/// is ignored); false if not within \p maxSteps
	static bool predictLanding(const DuelMatch& m, float& x, int& steps, int maxSteps = 200);
	/// can the blob of \p side get to the ball anywhere on its way down in the
	/// own half (on foot or with a jump), before it lands?
	static bool reachable(const DuelMatch& m, PlayerSide side);

private:
	bool shield(const DuelMatch& m, PlayerSide side, std::string& reason);
	std::mt19937 mRandom;
	/// preventive draws: one per attack of the opponent, the first of a rally
	/// with the full chance, the later ones with less
	int mAttackSeen[MAX_PLAYERS] = {-1, -1};
	int mAttackId[MAX_PLAYERS] = {0, 0};
	bool mWasAttack[MAX_PLAYERS] = {false, false};
	int mRallyDrawn[MAX_PLAYERS] = {-1, -1};   ///< serve id of the rally of the first draw
};
