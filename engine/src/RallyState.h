/*=============================================================================
Blobby Volley 2 - rally/serve state (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "Global.h"
#include "Serve.h"
#include "GenericIOFwd.h"

/*! \brief Everything about the current serve/rally beyond physics and score.

	DuelMatch keeps this as several private fields (the advanced serve's
	ServeState, the classic-serve lock, the training drill, the perfect
	float's flight, the skyball). None of it is captured by PhysicState or
	GameLogicState, so a getState()/setState() round-trip that skipped it
	would leave these subsystems out of sync with a restored physics/score
	state - exactly what a LAN rollback (replaying steps from a checkpoint)
	needs to avoid.
*/
struct RallyState
{
	// advanced serve (Serve::Phase state machine, see Serve.h)
	Serve::Phase phase = Serve::NONE;
	PlayerSide server = NO_PLAYER;
	int step = 0;
	int chargeStep = 0;
	int id = 0;
	float power = 0.5f;
	bool hit = false;
	bool sky = false;
	bool upBefore = true;
	bool jumpBlocked = false;
	bool leapt = false;
	// the underhand serve: chosen (HOLD), its swing (LOCK) - the LAN guest
	// draws them from the host's snapshots
	bool under = false;
	bool striking = false;
	int strikeStep = 0;
	int strikeTotal = 0;
	float strikePower = 0.5f;
	float strikeAim = 0.f;

	// serve config / classic-serve lock bookkeeping
	bool serveBeta = false;
	bool powerLock = false;
	PlayerSide lockServer = NO_PLAYER;
	PlayerSide fixedServer = NO_PLAYER;

	// serve / receive training drill
	int drillSteps = 0;
	int drillT = -1;
	bool drillRunning = false;

	// the perfect float's flight: sway, then the break past the net
	bool floatActive = false;
	bool floatBroken = false;
	float floatDir = 1.f;
	float floatPace = 0.f;
	float floatBreakAt = 90.f;
	int floatT = 0;
	int floatBreakT = 0;

	// skyball
	PlayerSide skyLong = NO_PLAYER;
	bool skyFall = false;
	PlayerSide serveFlight = NO_PLAYER;

	void swapSides();
};
