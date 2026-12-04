/*=============================================================================
Blobby Volley 2
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

#pragma once

#include "Global.h"
#include "Vector.h"
#include "GenericIOFwd.h"

namespace RakNet
{
	class BitStream;
}

struct PhysicState
{
	Vector2 blobPosition[MAX_PLAYERS];
	Vector2 blobVelocity[MAX_PLAYERS];
	float   blobState[MAX_PLAYERS];

	Vector2 ballPosition;
	Vector2 ballVelocity;
	float   ballRotation;
	float   ballAngularVelocity;

	// the ninja clone's own physics (PhysicWorld::mClone): a second,
	// independently simulated blob while the NINJA ability is active. Its
	// "active" flag is re-derived every step from AbilityState, but its
	// position/velocity/animation are PhysicWorld's own evolving simulation
	// and so must round-trip like the real blob's does
	bool    cloneActive[MAX_PLAYERS] = {false, false};
	Vector2 clonePosition[MAX_PLAYERS];
	Vector2 cloneVelocity[MAX_PLAYERS];
	float   cloneState[MAX_PLAYERS] = {0.f, 0.f};
	float   cloneAnimationSpeed[MAX_PLAYERS] = {0.f, 0.f};
	bool    cloneTouched[MAX_PLAYERS] = {false, false};   ///< mCloneTouch: the ninja combo's reception touch
	int     blockState[MAX_PLAYERS] = {0, 0};             ///< mBlockState: 0 none / 1 hit / 2 over
	int     playerHitStep[MAX_PLAYERS] = {0, 0};          ///< mPlayerHitStep: step of the last hit
	int     stepCount = 0;                                ///< PhysicWorld's own step counter

	// guardian orbs (ORBS ability)
	unsigned orbs[MAX_PLAYERS] = {0, 0};        ///< mOrbs: bit i set - orb i is alive
	float    orbPhase[MAX_PLAYERS] = {0.f, 0.f};   ///< mOrbPhase: orbit angle
	int      orbCooldown[MAX_PLAYERS] = {0, 0};    ///< mOrbCooldown: steps until next orb hit allowed

	int ignoreBlob[MAX_PLAYERS] = {0, 0};   ///< mIgnoreBlob: steps left a collision is ignored

	void swapSides();
};
