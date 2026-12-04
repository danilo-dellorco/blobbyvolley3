/*=============================================================================
Blobby Volley 2 - rally/serve state (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

/* header include */
#include "RallyState.h"

/* includes */
#include "GenericIO.h"

USER_SERIALIZER_IMPLEMENTATION_HELPER(RallyState)
{
	io.template generic<Serve::Phase>(value.phase);
	io.template generic<PlayerSide>(value.server);
	io.template generic<int>(value.step);
	io.template generic<int>(value.chargeStep);
	io.template generic<int>(value.id);
	io.number(value.power);
	io.boolean(value.hit);
	io.boolean(value.sky);
	io.boolean(value.upBefore);
	io.boolean(value.jumpBlocked);
	io.boolean(value.leapt);
	io.boolean(value.under);
	io.boolean(value.striking);
	io.template generic<int>(value.strikeStep);
	io.template generic<int>(value.strikeTotal);
	io.number(value.strikePower);
	io.number(value.strikeAim);

	io.boolean(value.serveBeta);
	io.boolean(value.powerLock);
	io.template generic<PlayerSide>(value.lockServer);
	io.template generic<PlayerSide>(value.fixedServer);

	io.template generic<int>(value.drillSteps);
	io.template generic<int>(value.drillT);
	io.boolean(value.drillRunning);

	io.boolean(value.floatActive);
	io.boolean(value.floatBroken);
	io.number(value.floatDir);
	io.number(value.floatPace);
	io.number(value.floatBreakAt);
	io.template generic<int>(value.floatT);
	io.template generic<int>(value.floatBreakT);

	io.template generic<PlayerSide>(value.skyLong);
	io.boolean(value.skyFall);
	io.template generic<PlayerSide>(value.serveFlight);
}

void RallyState::swapSides()
{
	if (server == LEFT_PLAYER) server = RIGHT_PLAYER;
	else if (server == RIGHT_PLAYER) server = LEFT_PLAYER;

	if (lockServer == LEFT_PLAYER) lockServer = RIGHT_PLAYER;
	else if (lockServer == RIGHT_PLAYER) lockServer = LEFT_PLAYER;

	if (fixedServer == LEFT_PLAYER) fixedServer = RIGHT_PLAYER;
	else if (fixedServer == RIGHT_PLAYER) fixedServer = LEFT_PLAYER;

	if (skyLong == LEFT_PLAYER) skyLong = RIGHT_PLAYER;
	else if (skyLong == RIGHT_PLAYER) skyLong = LEFT_PLAYER;

	if (serveFlight == LEFT_PLAYER) serveFlight = RIGHT_PLAYER;
	else if (serveFlight == RIGHT_PLAYER) serveFlight = LEFT_PLAYER;

	floatDir = -floatDir;
}
