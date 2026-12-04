/*=============================================================================
Blobby Volley 2 - rally flow state: tempo, duels, ability side-effects
(Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

/* header include */
#include "FlowState.h"

/* includes */
#include <utility>

#include "GenericIO.h"

USER_SERIALIZER_IMPLEMENTATION_HELPER(FlowState)
{
	io.template generic<PlayerSide>(value.heavyAgainst);
	io.boolean(value.forcedGiant[LEFT_PLAYER]);
	io.boolean(value.forcedGiant[RIGHT_PLAYER]);
	io.boolean(value.heavyCrossed);
	io.template generic<PlayerSide>(value.ballHalf);
	io.boolean(value.superSmash[LEFT_PLAYER]);
	io.boolean(value.superSmash[RIGHT_PLAYER]);
	io.boolean(value.firstTouchByPlayer[LEFT_PLAYER]);
	io.boolean(value.firstTouchByPlayer[RIGHT_PLAYER]);
	io.template generic<int>(value.wallHp[LEFT_PLAYER]);
	io.template generic<int>(value.wallHp[RIGHT_PLAYER]);

	io.boolean(value.tempoOn);
	io.template generic<int>(value.tempo);
	io.template generic<int>(value.tempoProgress);
	io.boolean(value.tempoSkip);
	io.boolean(value.tempoChain);
	io.boolean(value.tempoSmash[LEFT_PLAYER]);
	io.boolean(value.tempoSmash[RIGHT_PLAYER]);
	io.boolean(value.tempoBlock[LEFT_PLAYER]);
	io.boolean(value.tempoBlock[RIGHT_PLAYER]);
	io.template generic<int>(value.stepCount);
	io.template generic<int>(value.tempoRaiseStep);

	io.template generic<int>(value.duel.touches);
	io.template generic<int>(value.duel.sides);
	io.template generic<PlayerSide>(value.duel.last);
	io.template generic<int>(value.duel.lastStep);
	io.template generic<int>(value.duel.raised);
}

void FlowState::swapSides()
{
	if (heavyAgainst == LEFT_PLAYER) heavyAgainst = RIGHT_PLAYER;
	else if (heavyAgainst == RIGHT_PLAYER) heavyAgainst = LEFT_PLAYER;

	if (ballHalf == LEFT_PLAYER) ballHalf = RIGHT_PLAYER;
	else if (ballHalf == RIGHT_PLAYER) ballHalf = LEFT_PLAYER;

	if (duel.last == LEFT_PLAYER) duel.last = RIGHT_PLAYER;
	else if (duel.last == RIGHT_PLAYER) duel.last = LEFT_PLAYER;
	// bit 1 (1): LEFT_PLAYER, bit 2 (2): RIGHT_PLAYER (DuelMatch::duelTouch)
	duel.sides = ((duel.sides & 1) << 1) | ((duel.sides & 2) >> 1);

	std::swap(forcedGiant[LEFT_PLAYER], forcedGiant[RIGHT_PLAYER]);
	std::swap(superSmash[LEFT_PLAYER], superSmash[RIGHT_PLAYER]);
	std::swap(firstTouchByPlayer[LEFT_PLAYER], firstTouchByPlayer[RIGHT_PLAYER]);
	std::swap(wallHp[LEFT_PLAYER], wallHp[RIGHT_PLAYER]);
	std::swap(tempoSmash[LEFT_PLAYER], tempoSmash[RIGHT_PLAYER]);
	std::swap(tempoBlock[LEFT_PLAYER], tempoBlock[RIGHT_PLAYER]);
}
