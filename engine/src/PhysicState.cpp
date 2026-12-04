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

/* header include */
#include "PhysicState.h"

/* includes */
#include <utility>

#include "GameConstants.h"
#include "GenericIO.h"

USER_SERIALIZER_IMPLEMENTATION_HELPER(PhysicState)
{
	io.number( value.blobPosition[LEFT_PLAYER].x );
	io.number( value.blobPosition[LEFT_PLAYER].y );

	io.number( value.blobVelocity[LEFT_PLAYER].x );
	io.number( value.blobVelocity[LEFT_PLAYER].y );

	io.number( value.blobPosition[RIGHT_PLAYER].x );
	io.number( value.blobPosition[RIGHT_PLAYER].y );

	io.number( value.blobVelocity[RIGHT_PLAYER].x );
	io.number( value.blobVelocity[RIGHT_PLAYER].y );

	io.number( value.blobState[LEFT_PLAYER] );
	io.number( value.blobState[RIGHT_PLAYER] );

	io.number( value.ballPosition.x );
	io.number( value.ballPosition.y );

	io.number( value.ballVelocity.x );
	io.number( value.ballVelocity.y );

	io.number( value.ballRotation );
	io.number( value.ballAngularVelocity );

	io.boolean( value.cloneActive[LEFT_PLAYER] );
	io.boolean( value.cloneActive[RIGHT_PLAYER] );
	io.number( value.clonePosition[LEFT_PLAYER].x );
	io.number( value.clonePosition[LEFT_PLAYER].y );
	io.number( value.clonePosition[RIGHT_PLAYER].x );
	io.number( value.clonePosition[RIGHT_PLAYER].y );
	io.number( value.cloneVelocity[LEFT_PLAYER].x );
	io.number( value.cloneVelocity[LEFT_PLAYER].y );
	io.number( value.cloneVelocity[RIGHT_PLAYER].x );
	io.number( value.cloneVelocity[RIGHT_PLAYER].y );
	io.number( value.cloneState[LEFT_PLAYER] );
	io.number( value.cloneState[RIGHT_PLAYER] );
	io.number( value.cloneAnimationSpeed[LEFT_PLAYER] );
	io.number( value.cloneAnimationSpeed[RIGHT_PLAYER] );
	io.boolean( value.cloneTouched[LEFT_PLAYER] );
	io.boolean( value.cloneTouched[RIGHT_PLAYER] );
	io.template generic<int>( value.blockState[LEFT_PLAYER] );
	io.template generic<int>( value.blockState[RIGHT_PLAYER] );
	io.template generic<int>( value.playerHitStep[LEFT_PLAYER] );
	io.template generic<int>( value.playerHitStep[RIGHT_PLAYER] );
	io.template generic<int>( value.stepCount );

	io.uint32( value.orbs[LEFT_PLAYER] );
	io.uint32( value.orbs[RIGHT_PLAYER] );
	io.number( value.orbPhase[LEFT_PLAYER] );
	io.number( value.orbPhase[RIGHT_PLAYER] );
	io.template generic<int>( value.orbCooldown[LEFT_PLAYER] );
	io.template generic<int>( value.orbCooldown[RIGHT_PLAYER] );

	io.template generic<int>( value.ignoreBlob[LEFT_PLAYER] );
	io.template generic<int>( value.ignoreBlob[RIGHT_PLAYER] );
}

void PhysicState::swapSides()
{
	blobPosition[LEFT_PLAYER].x = RIGHT_PLANE - blobPosition[LEFT_PLAYER].x;
	blobPosition[RIGHT_PLAYER].x = RIGHT_PLANE - blobPosition[RIGHT_PLAYER].x;
	blobVelocity[LEFT_PLAYER].x = -blobVelocity[LEFT_PLAYER].x;
	blobVelocity[RIGHT_PLAYER].x = -blobVelocity[RIGHT_PLAYER].x;
	std::swap(blobPosition[LEFT_PLAYER], blobPosition[RIGHT_PLAYER]);
	std::swap(blobVelocity[LEFT_PLAYER], blobVelocity[RIGHT_PLAYER]);
	std::swap(blobState[LEFT_PLAYER], blobState[RIGHT_PLAYER]);

	ballPosition.x = RIGHT_PLANE - ballPosition.x;
	ballVelocity.x = -ballVelocity.x;
	ballAngularVelocity = -ballAngularVelocity;
	ballRotation = 2*M_PI - ballRotation;

	clonePosition[LEFT_PLAYER].x = RIGHT_PLANE - clonePosition[LEFT_PLAYER].x;
	clonePosition[RIGHT_PLAYER].x = RIGHT_PLANE - clonePosition[RIGHT_PLAYER].x;
	cloneVelocity[LEFT_PLAYER].x = -cloneVelocity[LEFT_PLAYER].x;
	cloneVelocity[RIGHT_PLAYER].x = -cloneVelocity[RIGHT_PLAYER].x;
	std::swap(cloneActive[LEFT_PLAYER], cloneActive[RIGHT_PLAYER]);
	std::swap(clonePosition[LEFT_PLAYER], clonePosition[RIGHT_PLAYER]);
	std::swap(cloneVelocity[LEFT_PLAYER], cloneVelocity[RIGHT_PLAYER]);
	std::swap(cloneState[LEFT_PLAYER], cloneState[RIGHT_PLAYER]);
	std::swap(cloneAnimationSpeed[LEFT_PLAYER], cloneAnimationSpeed[RIGHT_PLAYER]);
	std::swap(cloneTouched[LEFT_PLAYER], cloneTouched[RIGHT_PLAYER]);
	std::swap(blockState[LEFT_PLAYER], blockState[RIGHT_PLAYER]);
	std::swap(playerHitStep[LEFT_PLAYER], playerHitStep[RIGHT_PLAYER]);

	std::swap(orbs[LEFT_PLAYER], orbs[RIGHT_PLAYER]);
	std::swap(orbPhase[LEFT_PLAYER], orbPhase[RIGHT_PLAYER]);
	std::swap(orbCooldown[LEFT_PLAYER], orbCooldown[RIGHT_PLAYER]);

	std::swap(ignoreBlob[LEFT_PLAYER], ignoreBlob[RIGHT_PLAYER]);
}
