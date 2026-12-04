/*=============================================================================
Blobby Volley 2 - rally flow state: tempo, duels, ability side-effects
(Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "Global.h"
#include "GenericIOFwd.h"

/*! \brief Everything about the rising tempo, net duels, and the lingering
	side effects of abilities (heavy ball, giant, super smash, the ninja's
	first-touch tracking) - all of it private, per-step mutable DuelMatch
	state that is NOT covered by PhysicState/GameLogicState/RallyState.

	A getState()/setState() round-trip that skipped this would leave these
	subsystems out of sync with a restored physics/score state: a LAN
	rollback (replaying steps from a checkpoint) needs it exactly like it
	needs RallyState, or the rising tempo / a heavy ball / a giant blob
	silently drifts apart between the two phones.
*/
struct FlowState
{
	// ability side effects that outlast the step they were triggered in
	PlayerSide heavyAgainst = NO_PLAYER;   ///< whose hits a heavy ball weakens
	bool forcedGiant[MAX_PLAYERS] = {false, false};
	bool heavyCrossed = false;             ///< the heavy ball reached the opponent's half
	PlayerSide ballHalf = NO_PLAYER;       ///< half the ball was in (touches back on crossing)
	bool superSmash[MAX_PLAYERS] = {false, false};   ///< ninja set: the next hit is a super smash
	bool firstTouchByPlayer[MAX_PLAYERS] = {false, false};   ///< ninja sequence: 1st touch was the player
	int wallHp[MAX_PLAYERS] = {3, 3};                        ///< breakable wall durability (3 hits max)

	// rising tempo (experimental) and the net duels that raise it
	bool tempoOn = false;
	int tempo = 0;
	int tempoProgress = 0;
	bool tempoSkip = true;
	bool tempoChain = false;
	bool tempoSmash[MAX_PLAYERS] = {false, false};
	bool tempoBlock[MAX_PLAYERS] = {false, false};
	int stepCount = 0;
	int tempoRaiseStep = -1000;

	struct Duel
	{
		int touches = 0;
		int sides = 0;
		PlayerSide last = NO_PLAYER;
		int lastStep = -1000;
		int raised = 0;
	};
	Duel duel;

	void swapSides();
};
