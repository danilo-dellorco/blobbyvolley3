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
#include "PhysicWorld.h"

#include <algorithm>
#include <vector>
#include <cmath>

/* includes */
#include <utility>

#include "Abilities.h"
#include "GameConstants.h"
#include "MatchEvents.h"
#include "DetMath.h"

/* implementation */
// Gamefeeling relevant constants:
const float BLOBBY_ANIMATION_SPEED = 0.5;

// helper function for setting FPU precision
inline short set_fpu_single_precision();
void reset_fpu_flags(short flags);

PhysicWorld::PhysicWorld()
: mBallPosition(Vector2(200, STANDARD_BALL_HEIGHT))
, mBallRotation(0)
, mBallAngularVelocity(STANDARD_BALL_ANGULAR_VELOCITY)
, mCallback( [](const MatchEvent& me) {} )
{
	mCurrentBlobbyAnimationSpeed[LEFT_PLAYER] = 0.0;
	mCurrentBlobbyAnimationSpeed[RIGHT_PLAYER] = 0.0;

	mBlobState[LEFT_PLAYER] = 0.0;
	mBlobState[RIGHT_PLAYER] = 0.0;

	mBlobPosition[LEFT_PLAYER] = Vector2( 200, GROUND_PLANE_HEIGHT);
	mBlobPosition[RIGHT_PLAYER] = Vector2(600, GROUND_PLANE_HEIGHT);
}

PhysicWorld::~PhysicWorld() = default;

bool PhysicWorld::blobHitGround(PlayerSide player) const
{
	if (player == LEFT_PLAYER || player == RIGHT_PLAYER)
	{
		return (getBlobPosition(player).y >= GROUND_PLANE_HEIGHT);
	}
	else
		return false;
}

// The blob shape grows around its feet (giant ability), so the feet stay on
// the ground: feet = position + LOWER_SPHERE + LOWER_RADIUS. With size 1 the
// centres are the original ones (position - UPPER_SPHERE / + LOWER_SPHERE).
Vector2 PhysicWorld::upperSphere(int player) const
{
	const float k = mBlobSize[player];
	const float feet = mBlobPosition[player].y + BLOBBY_LOWER_SPHERE + BLOBBY_LOWER_RADIUS;
	return Vector2(mBlobPosition[player].x,
	               feet - k * (BLOBBY_LOWER_RADIUS + BLOBBY_LOWER_SPHERE + BLOBBY_UPPER_SPHERE));
}

Vector2 PhysicWorld::lowerSphere(int player) const
{
	const float k = mBlobSize[player];
	const float feet = mBlobPosition[player].y + BLOBBY_LOWER_SPHERE + BLOBBY_LOWER_RADIUS;
	return Vector2(mBlobPosition[player].x, feet - k * BLOBBY_LOWER_RADIUS);
}

bool PhysicWorld::playerTopBallCollision(int player) const
{
	if (mBlobSize[player] == 1.f)
	{
		// original code path, bit exact
		Vector2 blobby_position{mBlobPosition[player].x, mBlobPosition[player].y - BLOBBY_UPPER_SPHERE};
		return circleCircleCollision( mBallPosition, BALL_RADIUS,
									  blobby_position, BLOBBY_UPPER_RADIUS );
	}
	return circleCircleCollision( mBallPosition, BALL_RADIUS,
								  upperSphere(player), BLOBBY_UPPER_RADIUS * mBlobSize[player] );
}

inline bool PhysicWorld::playerBottomBallCollision(int player) const
{
	if (mBlobSize[player] == 1.f)
	{
		Vector2 blobby_position{mBlobPosition[player].x, mBlobPosition[player].y + BLOBBY_LOWER_SPHERE};
		return circleCircleCollision( mBallPosition, BALL_RADIUS,
									  blobby_position, BLOBBY_LOWER_RADIUS );
	}
	return circleCircleCollision( mBallPosition, BALL_RADIUS,
								  lowerSphere(player), BLOBBY_LOWER_RADIUS * mBlobSize[player] );
}

inline bool PhysicWorld::circleCircleCollision(const Vector2& pos1, float rad1, const Vector2& pos2, float rad2)
{
	Vector2 distance = pos1 - pos2;
	float sum_radii = rad1 + rad2;
	return distance.lengthSQ() < sum_radii * sum_radii;
}

float PhysicWorld::getBallRotation() const
{
	return mBallRotation;
}

Vector2 PhysicWorld::getBlobPosition(PlayerSide player) const
{
	return mBlobPosition[player];
}

Vector2 PhysicWorld::getBlobVelocity(PlayerSide player) const
{
	return mBlobVelocity[player];
}

float PhysicWorld::getBlobState(PlayerSide player) const
{
	return mBlobState[player];
}

// Blobby animation methods
void PhysicWorld::blobbyAnimationStep(PlayerSide player)
{
	if (mBlobState[player] < 0.0)
	{
		mCurrentBlobbyAnimationSpeed[player] = 0;
		mBlobState[player] = 0;
	}

	if (mBlobState[player] >= 4.5)
	{
		mCurrentBlobbyAnimationSpeed[player] = -BLOBBY_ANIMATION_SPEED;
	}

	mBlobState[player] += mCurrentBlobbyAnimationSpeed[player];

	if (mBlobState[player] >= 5)
	{
		mBlobState[player] = 4.99;
	}
}

void PhysicWorld::blobbyStartAnimation(PlayerSide player)
{
	if (mCurrentBlobbyAnimationSpeed[player] == 0)
		mCurrentBlobbyAnimationSpeed[player] = BLOBBY_ANIMATION_SPEED;
}

void PhysicWorld::handleBlob(PlayerSide player, PlayerInput input)
{
	const float gravity = mGravityFactor[player];
	float currentBlobbyGravity = GRAVITATION * gravity;

	if (input.up)
	{
		if (blobHitGround(player))
		{
			mBlobVelocity[player].y = BLOBBY_JUMP_ACCELERATION * mJumpFactor[player];
			blobbyStartAnimation( player );
		}

		currentBlobbyGravity -= BLOBBY_JUMP_BUFFER * gravity;
	}

	if ((input.left || input.right) && blobHitGround(player))
	{
		blobbyStartAnimation(player);
	}

	mBlobVelocity[player].x = ((input.right ? BLOBBY_SPEED : 0) -
								(input.left ? BLOBBY_SPEED : 0)) * mSpeedFactor[player];

	// compute blobby fall movement (dt = 1)
	// ds = a/2 * dt^2 + v * dt
	mBlobPosition[player] += Vector2(0, 0.5f * currentBlobbyGravity ) + mBlobVelocity[player];
	// dv = a * dt
	mBlobVelocity[player].y += currentBlobbyGravity;

	// Hitting the ground
	if (mBlobPosition[player].y > GROUND_PLANE_HEIGHT)
	{
		if(mBlobVelocity[player].y > 3.5)
		{
			blobbyStartAnimation(player);
		}

		mBlobPosition[player].y = GROUND_PLANE_HEIGHT;
		mBlobVelocity[player].y = 0.0;
	}

	blobbyAnimationStep(player);
}

bool PhysicWorld::handleBlobbyBallCollision(PlayerSide player)
{
	// a power shot just left this blob: let it go
	if (mIgnoreBlob[player] > 0)
		return false;

	const bool scaled = mBlobSize[player] != 1.f;
	Vector2 collision_center = mBlobPosition[player];
	// check for impact
	if(playerBottomBallCollision(player))
	{
		if (scaled)
			collision_center = lowerSphere(player);
		else
			collision_center.y += BLOBBY_LOWER_SPHERE;
	}
	else if(playerTopBallCollision(player))
	{
		if (scaled)
			collision_center = upperSphere(player);
		else
			collision_center.y -= BLOBBY_UPPER_SPHERE;
	} else
	{	// no impact!
		return false;
	}

	// ok, if we get here, there actually was a collision

	// calculate hit intensity
	// (faster at a high tempo: the ball's clock runs faster)
	float intensity = std::min(1.4f, Vector2(mBallVelocity, mBlobVelocity[player]).length() * mBallTimeScale / 25.f);

	// set ball velocity
	mBallVelocity = -Vector2( mBallPosition, collision_center);
	mBallVelocity = mBallVelocity.normalise();
	mBallVelocity = mBallVelocity.scale(BALL_COLLISION_VELOCITY * mHitFactor[player]);
	mBallPosition += mBallVelocity;

	mCallback( MatchEvent{MatchEvent::BALL_HIT_BLOB, player, intensity} );

	return true;
}

void PhysicWorld::step(const PlayerInput& leftInput, const PlayerInput& rightInput,
					bool isBallValid, bool isGameRunning)
{
	// Deterministic IEEE 754 floating point computations
	short fpf = set_fpu_single_precision();

	// Compute independent actions
	handleBlob(LEFT_PLAYER, leftInput);
	handleBlob(RIGHT_PLAYER, rightInput);
	// ninja shadows play by themselves: they set the ball up for the player
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (!mClone[p].active)
			continue;
		const PlayerInput input = cloneInput(p, isGameRunning);
		swapClone(p);
		handleBlob(p, input);
		clampBlob(p);
		swapClone(p);
	}

	// Move ball when game is running
	if (isGameRunning)
	{
		// dt = 1 !! (or the slow motion time scale)
		// move ball ds = a/2 * dt^2 + v * dt
		const float dt = mBallTimeScale;
		const float gravity = BALL_GRAVITATION * mBallGravity;   // > 1 while a power shot dives
		mBallPosition += Vector2(0, 0.5f * gravity * dt * dt) + mBallVelocity.scale(dt);
		// dv = a*dt
		mBallVelocity.y += gravity * dt;
	}

	// Collision detection
	++mStepCount;
	if(isBallValid)
	{
		for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
			if (handleBlobbyBallCollision(p))
			{
				// the player's smash on the shadow's set (its touch was the last
				// one of this attack): if it goes over, the shadow will block.
				// Any other hit of the player: no block
				mBlockState[p] = mCloneTouch[p] && mTeamTouches[p] > 0 ? 1 : 0;
				mPlayerHitStep[p] = mStepCount;
				mCloneTouch[p] = false;
			}
		for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			// no touches left: the shadow lets the ball pass (its touch would be
			// the fourth, a point for the opponent)
			if (!mClone[p].active || mTeamTouches[p] >= 3)
				continue;
			swapClone(p);
			if (handleBlobbyBallCollision(p))   // a touch of the player
			{
				mCloneTouch[p] = true;
				mBlockState[p] = 0;   // the shadow's own touch is no attack of the player
			}
			swapClone(p);
		}
	}
	// the ninja's block: the player's hit crossed the net (2) until the ball
	// comes back into the own half or the rally ends
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const bool over = mField.net && (mBallPosition.x - NET_POSITION_X) * (p == LEFT_PLAYER ? 1.f : -1.f) > 0.f;
		if (!isBallValid)
			mBlockState[p] = 0;
		else if (mBlockState[p] == 1 && over)
			mBlockState[p] = 2;
		else if (mBlockState[p] == 2 && !over)
			mBlockState[p] = 0;
	}
	for (int p = 0; p < MAX_PLAYERS; ++p)
		if (mIgnoreBlob[p] > 0)
		{
			--mIgnoreBlob[p];
			// sent back (a block at the net): the attacker can play it again
			// at once, else a quick block went through it, a sure point
			if (mBallVelocity.x * (p == LEFT_PLAYER ? 1.f : -1.f) < 0.f)
				mIgnoreBlob[p] = 0;
		}

	handleBallWorldCollisions();
	handleAbilityWalls();
	handleOrbs(isBallValid && isGameRunning);

	clampBlob(LEFT_PLAYER);
	clampBlob(RIGHT_PLAYER);

	// Velocity Integration
	if( !isGameRunning )
		mBallRotation -= mBallAngularVelocity;
	else if (mBallVelocity.x > 0.0)
		mBallRotation += mBallAngularVelocity * (mBallVelocity.length() / 6);
	else
		mBallRotation -= mBallAngularVelocity * (mBallVelocity.length()/ 6);

	// Overflow-Protection
	if (mBallRotation <= 0)
		mBallRotation = 6.25f + mBallRotation;
	else if (mBallRotation >= 6.25f)
		mBallRotation = mBallRotation - 6.25f;


	reset_fpu_flags(fpf);
}

void PhysicWorld::clampBlob(PlayerSide p)
{
	if (mField.net)
	{
		// Collision between blobby and the net
		// Keep net collision at standard BLOBBY_LOWER_RADIUS (360 px from wall)
		// so bots calibrated to the 4.5 px/step grid (such as hyp014) align to exact step multiples
		const float radius = BLOBBY_LOWER_RADIUS;
		if (p == LEFT_PLAYER)
		{
			if (mBlobPosition[p].x + radius > NET_POSITION_X - NET_RADIUS)
				mBlobPosition[p].x = NET_POSITION_X - NET_RADIUS - radius;
			// Collision between blobby and the border
			if (mBlobPosition[p].x < LEFT_PLANE)
				mBlobPosition[p].x = LEFT_PLANE;
		}
		else
		{
			if (mBlobPosition[p].x - radius < NET_POSITION_X + NET_RADIUS)
				mBlobPosition[p].x = NET_POSITION_X + NET_RADIUS + radius;
			if (mBlobPosition[p].x > RIGHT_PLANE)
				mBlobPosition[p].x = RIGHT_PLANE;
		}
	}
	else
	{
		// no net: both blobs roam the whole field, kept inside the walls
		mBlobPosition[p].x = std::max(LEFT_PLANE + BLOBBY_LOWER_RADIUS,
		                     std::min(RIGHT_PLANE - BLOBBY_LOWER_RADIUS, mBlobPosition[p].x));
	}
}

/* The ninja shadow plays by itself, by the touches of its team (its own
   touches count among the three):
   - first touch: a set from the ground, never a jump. It goes where the ball
     comes down to head height in the own half (if the player is not under
     it), standing a little beyond the ball so that the bounce goes up towards
     the player.
   - second touch: a set to the player as well, never over the net; it jumps
     if it cannot reach the ball otherwise (the earliest point of the flight
     it can reach). This set arms the player's super smash (DuelMatch).
   - third touch, when the ball would not reach the other court anyway: a
     smash. It stands behind the ball (away from the net), jumps so that its
     head meets the ball high up and hits it forward over the net.
   Otherwise it waits in the part of the half the player leaves free. */
PlayerInput PhysicWorld::cloneInput(PlayerSide p, bool gameRunning) const
{
	const float half0 = mField.net ? (p == LEFT_PLAYER ? LEFT_PLANE : NET_POSITION_X) : LEFT_PLANE;
	const float half1 = mField.net ? (p == LEFT_PLAYER ? NET_POSITION_X : RIGHT_PLANE) : RIGHT_PLANE;
	const float centre = (half0 + half1) / 2;
	const float dir = p == LEFT_PLAYER ? 1.f : -1.f;   // towards the net
	const float playerX = mBlobPosition[p].x;
	const Clone& c = mClone[p];
	auto inHalf = [&](float x) { return x > half0 && x < half1; };

	// waiting place: the other side of the half from the player
	float target = mirrorAxis(p) - playerX;
	if (std::fabs(target - playerX) < 110.f)
		target = playerX + (playerX < centre ? 120.f : -120.f);
	bool jump = false;

	if (gameRunning)
	{
		// ball centre where it meets the head: of a blob on the ground (set)
		// and of a blob high in its jump (smash)
		const float setY = GROUND_PLANE_HEIGHT - BLOBBY_UPPER_SPHERE - BLOBBY_UPPER_RADIUS - BALL_RADIUS;
		const float smashY = setY - 150.f;
		const float minX = LEFT_PLANE + BALL_RADIUS, maxX = RIGHT_PLANE - BALL_RADIUS;
		Vector2 pos = mBallPosition, vel = mBallVelocity;
		bool foundSet = false, foundSmash = false;
		float setX = 0.f, smashX = 0.f;
		int smashSteps = 0;
		for (int i = 1; i <= 300 && !foundSet; ++i)
		{
			pos += Vector2(0, 0.5f * BALL_GRAVITATION) + vel;
			vel.y += BALL_GRAVITATION;
			if (pos.x < minX) { pos.x = 2 * minX - pos.x; vel.x = -vel.x; }
			if (pos.x > maxX) { pos.x = 2 * maxX - pos.x; vel.x = -vel.x; }
			if (!foundSmash && vel.y > 0 && pos.y >= smashY)
			{
				foundSmash = true;
				smashX = pos.x;
				smashSteps = i;
			}
			if (vel.y > 0 && pos.y >= setY)
			{
				foundSet = true;
				setX = pos.x;
			}
		}

		const bool ballOver = mField.net && (mBallPosition.x - NET_POSITION_X) * dir > 0.f;
		if (mField.net && mBlockState[p] == 2 && mStepCount - mPlayerHitStep[p] >= Abilities::NINJA_BLOCK_DELAY)
		{
			// the player's attack went over (and a moment passed): a block.
			// Straight to the net, and up when the ball is near it on the
			// other side: the opponent's answer meets the shadow
			target = NET_POSITION_X - dir * (NET_RADIUS + BLOBBY_LOWER_RADIUS + 2.f);
			const bool ground = c.position.y >= GROUND_PLANE_HEIGHT - 1.f;
			const bool atNet = std::fabs(c.position.x - target) < 16.f;
			const bool near = std::fabs(mBallPosition.x - NET_POSITION_X) < 230.f && mBallPosition.y < 340.f;
			if (ballOver && ground && atNet && near)
				jump = true;
		}
		else if (mCloneHold[p])
		{
			// the player plays this ball alone: the shadow keeps to its waiting place
		}
		else if (mCloneAttacks[p] && mTeamTouches[p] == 1 && mCloneTouch[p])
		{
			// the shadow received, the player sets: the shadow waits for the set
		}
		else if (mTeamTouches[p] >= 2 && mCloneTouch[p])
		{
			// the shadow set the second touch: the third is the player's (the
			// super smash); the shadow keeps away from it (its waiting place)
		}
		else if (mTeamTouches[p] >= 2)
		{
			// third touch after the player's set: smash, unless the ball goes over by itself
			if (foundSet && inHalf(setX) && foundSmash && inHalf(smashX))
			{
				target = smashX - dir * 26.f;   // the ball in front of the head
				const bool ground = c.position.y >= GROUND_PLANE_HEIGHT - 1.f;
				// a held jump climbs those 150 px in about 11 steps
				if (ground && smashSteps <= 11 && std::fabs(c.position.x - target) < 30.f)
					jump = true;
			}
		}
		else
		{
			// a set: the bounce leaves the head along (ball - head centre), so
			// stand on the far side of the ball, tilted to reach the player
			// (the tilt is small: the ball never goes over the net)
			// where the set goes: where the player is going, not only where it
			// stands. Running at the net (a run-up): close to the net, from
			// wherever it starts. Otherwise mostly to the player, now and then
			// in front of it or right at the net (it has time to get there).
			// The choice is drawn from the ball's flight (its speed is the same
			// all along the flight): stable while the shadow waits, the same on
			// every machine, different from one ball to the next
			const float playerVx = mBlobVelocity[p].x;
			// (the set comes down a little shorter than aimed: aimed 60..100 px
			// off the net it lands about 90..150 px off it, never over)
			const float netSpot = NET_POSITION_X - dir * (60.f + 40.f * cloneDraw(p, 1));
			float aim = playerX;
			if (mField.net && playerVx * dir > 0.5f)
				aim = netSpot;                       // the run-up: a set at the net
			else if (mField.net)
			{
				const float r = cloneDraw(p, 0);
				if (r >= 0.8f)
					aim = netSpot;
				else if (r >= 0.5f)
					aim = playerX + (netSpot - playerX) * 0.5f;
				else if (playerVx * dir < -0.5f)
					aim = playerX + playerVx * 12.f;   // backing away: where it will be
			}
			auto setTarget = [&](float ballX)
			{
				const float flight = 2 * BALL_COLLISION_VELOCITY / BALL_GRAVITATION;
				float tilt = (aim - ballX) / flight / BALL_COLLISION_VELOCITY;
				tilt = std::max(-0.45f, std::min(0.45f, tilt));
				return ballX - tilt * (BLOBBY_UPPER_RADIUS + BALL_RADIUS);
			};
			if (mTeamTouches[p] == 0)
			{
				// first touch: from the ground only
				if (foundSet && inHalf(setX) && std::fabs(setX - playerX) > 70.f)
					target = setTarget(setX);
			}
			else
			{
				// second touch: the earliest point of the flight the shadow can
				// reach, jumping if needed. rise[k]: height gained k steps
				// after the take-off with the jump held
				const float speed = BLOBBY_SPEED * mSpeedFactor[p];
				const bool ground = c.position.y >= GROUND_PLANE_HEIGHT - 1.f;
				std::vector<float> rise;
				{
					float y = 0.f, v = BLOBBY_JUMP_ACCELERATION * mJumpFactor[p];
					const float g = (GRAVITATION - BLOBBY_JUMP_BUFFER) * mGravityFactor[p];
					while (v < 0.f && rise.size() < 60)
					{
						y -= 0.5f * g + v;   // the same integration as handleBlob
						v += g;
						rise.push_back(y);
					}
				}
				const float maxRise = rise.empty() ? 0.f : rise.back();
				bool haveJump = false, jumpNow = false;
				float jumpX = 0.f;
				Vector2 b = mBallPosition, bv = mBallVelocity;
				for (int i = 1; i <= 300; ++i)
				{
					b += Vector2(0, 0.5f * BALL_GRAVITATION) + bv;
					bv.y += BALL_GRAVITATION;
					if (b.x < minX) { b.x = 2 * minX - b.x; bv.x = -bv.x; }
					if (b.x > maxX) { b.x = 2 * maxX - b.x; bv.x = -bv.x; }
					if (bv.y <= 0 || !inHalf(b.x))
						continue;   // only a falling ball in the own half
					const float need = setY - b.y;   // height the head must gain
					if (need > maxRise)
						continue;
					const float tx = setTarget(b.x);
					const bool reach = std::fabs(tx - c.position.x) <= i * speed + 4.f;
					if (need <= 0.f)
					{
						// the ball at head height of a blob on the ground: the
						// set from the ground if it gets there, else the jump
						if (reach)
						{
							target = tx;
							haveJump = false;
						}
						break;
					}
					// a jump only with time to spare and not next to the net: a late
					// touch on the back of the ball would push it over
					const bool nearNet = mField.net && std::fabs(b.x - NET_POSITION_X) < 70.f;
					const bool early = std::fabs(tx - c.position.x) <= i * speed - 12.f;
					if (haveJump || !early || nearNet || !ground)
						continue;   // the first reachable jump only (none in the air)
					int k = 0;
					while (k < (int)rise.size() && rise[k] < need)
						++k;
					if (k + 1 > i)
						continue;   // cannot get up there in time
					haveJump = true;
					jumpX = tx;
					// take off so that the head arrives with the ball
					jumpNow = k + 1 >= i - 1 && std::fabs(tx - c.position.x) < 12.f;
				}
				if (haveJump)
				{
					target = jumpX;
					jump = jumpNow;
				}
			}
		}
	}
	// keep the jump button held while rising: a higher jump
	if (c.position.y < GROUND_PLANE_HEIGHT - 1.f && c.velocity.y < 0.f)
		jump = true;

	const float dx = target - c.position.x;
	return PlayerInput(dx < -3.f, dx > 3.f, jump);
}

float PhysicWorld::cloneDraw(PlayerSide p, int salt) const
{
	// the ball's speed along x, bit for bit (a flight keeps it: walls only
	// turn it round), the team's touches and the salt, mixed (murmur3 finalizer)
	const float vx = std::fabs(mBallVelocity.x);
	unsigned h = (unsigned)(vx * 4096.f) * 2654435761u + (unsigned)mTeamTouches[p] * 40503u + (unsigned)salt * 97u
	             + (unsigned)p * 7919u;
	h ^= h >> 16;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return (h & 0xffffu) / 65536.f;
}

float PhysicWorld::mirrorAxis(PlayerSide p) const
{
	// twice the centre of the player's half (the whole field without a net):
	// mirrored x = mirrorAxis - x
	if (!mField.net)
		return LEFT_PLANE + RIGHT_PLANE;
	return p == LEFT_PLAYER ? LEFT_PLANE + NET_POSITION_X : NET_POSITION_X + RIGHT_PLANE;
}

void PhysicWorld::swapClone(PlayerSide p)
{
	Clone& c = mClone[p];
	std::swap(c.position, mBlobPosition[p]);
	std::swap(c.velocity, mBlobVelocity[p]);
	std::swap(c.state, mBlobState[p]);
	std::swap(c.animationSpeed, mCurrentBlobbyAnimationSpeed[p]);
}

void PhysicWorld::setClone(PlayerSide p, bool active)
{
	Clone& c = mClone[p];
	if (active && !c.active)
	{
		// the mirror image of the blob around the centre of its half
		c.position = Vector2(mirrorAxis(p) - mBlobPosition[p].x, mBlobPosition[p].y);
		c.velocity = mBlobVelocity[p];
		c.state = mBlobState[p];
		c.animationSpeed = mCurrentBlobbyAnimationSpeed[p];
		c.active = true;
		swapClone(p);
		clampBlob(p);
		swapClone(p);
	}
	else if (!active)
		c.active = false;
}

void PhysicWorld::handleBallWorldCollisions()
{
	// Ball to ground Collision
	if (mBallPosition.y + BALL_RADIUS > GROUND_PLANE_HEIGHT_MAX)
	{
		mBallVelocity = mBallVelocity.reflectY();
		mBallVelocity = mBallVelocity.scale(mField.groundBounce);
		mBallPosition.y = GROUND_PLANE_HEIGHT_MAX - BALL_RADIUS;
		mCallback( MatchEvent{MatchEvent::BALL_HIT_GROUND, mBallPosition.x > NET_POSITION_X ? RIGHT_PLAYER : LEFT_PLAYER, 0} );
	}

	// Border Collision
	if (mBallPosition.x - BALL_RADIUS <= LEFT_PLANE && mBallVelocity.x < 0.0)
	{
		mBallVelocity = mBallVelocity.reflectX();
		// set the ball's position
		mBallPosition.x = LEFT_PLANE + BALL_RADIUS;
		mCallback( MatchEvent{MatchEvent::BALL_HIT_WALL, LEFT_PLAYER, 0} );
	}
	else if (mBallPosition.x + BALL_RADIUS >= RIGHT_PLANE && mBallVelocity.x > 0.0)
	{
		mBallVelocity = mBallVelocity.reflectX();
		// set the ball's position
		mBallPosition.x = RIGHT_PLANE - BALL_RADIUS;
		mCallback( MatchEvent{MatchEvent::BALL_HIT_WALL, RIGHT_PLAYER, 0} );
	}
	else if (!mField.net)
	{
		handleCrossbars();
	}
	else if (mBallPosition.y > NET_SPHERE_POSITION &&
			fabs(mBallPosition.x - NET_POSITION_X) < BALL_RADIUS + NET_RADIUS)
	{
		bool right = mBallPosition.x - NET_POSITION_X > 0;
		mBallVelocity = mBallVelocity.reflectX();
		// set the ball's position so that it touches the net
		mBallPosition.x = NET_POSITION_X + (right ? (BALL_RADIUS + NET_RADIUS) : (-BALL_RADIUS - NET_RADIUS));

		mCallback( MatchEvent{MatchEvent::BALL_HIT_NET, right ? RIGHT_PLAYER : LEFT_PLAYER, 0} );
	}
	else
	{
		// Net Collisions

		float ballNetDistance = Vector2(mBallPosition, Vector2(NET_POSITION_X, NET_SPHERE_POSITION)).length();

		if (ballNetDistance < NET_RADIUS + BALL_RADIUS)
		{
			// calculate
			Vector2 normal = Vector2(mBallPosition,	Vector2(NET_POSITION_X, NET_SPHERE_POSITION)).normalise();

			// normal component of kinetic energy
			float perp_ekin = normal.dotProduct(mBallVelocity);
			perp_ekin *= perp_ekin;
			// parallel component of kinetic energy
			float para_ekin = mBallVelocity.lengthSQ() - perp_ekin;

			// the normal component is damped stronger than the parallel component
			// the values are ~ 0.85 and ca. 0.95, because speed is sqrt(ekin)
			perp_ekin *= 0.7;
			para_ekin *= 0.9;

			float new_speed = sqrt( perp_ekin + para_ekin );

			mBallVelocity = Vector2(mBallVelocity.reflect(normal).normalise().scale(new_speed));

			// pushes the ball out of the net
			mBallPosition = (Vector2(NET_POSITION_X, NET_SPHERE_POSITION) - normal * (NET_RADIUS + BALL_RADIUS));

			mCallback( MatchEvent{MatchEvent::BALL_HIT_NET_TOP, NO_PLAYER, 0} );
		}
		// mBallVelocity = mBallVelocity.reflect( Vector2( mBallPosition, Vector2 (NET_POSITION_X, temp) ).normalise()).scale(0.75);
	}
}
void PhysicWorld::setAbilityModifiers(PlayerSide player, float speed, float jump, float size, float gravity)
{
	mSpeedFactor[player] = speed;
	mJumpFactor[player] = jump;
	mGravityFactor[player] = gravity;
	mBlobSize[player] = size;
}

void PhysicWorld::jetpackThrust(PlayerSide player, float thrust, float maxUp, float ceiling)
{
	float& vy = mBlobVelocity[player].y;
	if (mBlobPosition[player].y <= ceiling)
	{
		mBlobPosition[player].y = ceiling;
		vy = std::max(vy, 0.f);
		return;
	}
	if (vy > -maxUp)
		vy = std::max(vy - thrust, -maxUp);
	// never past the ceiling in this step (the jump buffer halves gravity)
	const float bufferedGravity = 0.5f * (GRAVITATION - BLOBBY_JUMP_BUFFER) * mGravityFactor[player];
	vy = std::max(vy, ceiling - mBlobPosition[player].y - bufferedGravity);
}

void PhysicWorld::getWallRect(PlayerSide player, float& x, float& top, float& bottom) const
{
	const bool left = player == LEFT_PLAYER;
	if (mField.hasGoals())
	{
		// in front of the own goal mouth
		x = left ? LEFT_PLANE + mField.goalDepth + 24.f : RIGHT_PLANE - mField.goalDepth - 24.f;
		top = mField.goalTop - 20.f;
		bottom = GROUND_PLANE_HEIGHT_MAX;
	}
	else
	{
		// in mid-air in the middle of the own half, above the jumping blob
		x = left ? NET_POSITION_X - 85.f : NET_POSITION_X + 85.f;
		top = 120.f;
		bottom = 320.f;
	}
}

// The ability wall only stops balls flying from the net side towards the own
// back line, so the own player's hits pass through it.
void PhysicWorld::handleAbilityWalls()
{
	const float HALF = 6.f;   // half thickness
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		mWallHit[side] = false;
		if (!mWall[side])
			continue;
		float x, top, bottom;
		getWallRect(side, x, top, bottom);
		// direction from the net towards the own back line
		const float dir = side == LEFT_PLAYER ? -1.f : 1.f;
		if (mBallVelocity.x * dir <= 0.f)
			continue;
		if (mBallPosition.y + BALL_RADIUS * 0.6f < top || mBallPosition.y - BALL_RADIUS * 0.6f > bottom)
			continue;
		// how far the ball centre is behind the wall face (towards the back line)
		const float face = x + dir * -HALF;                   // net side face of the wall
		const float depth = (mBallPosition.x - face) * dir + BALL_RADIUS;
		// touching the face, and the centre has not passed the wall yet
		if (depth < 0.f || (mBallPosition.x - x) * dir > 0.f)
			continue;
		// sent back like a block: towards the net and upwards, so it clears it
		mBallVelocity.x = -dir * std::max(std::fabs(mBallVelocity.x) * 0.9f, 6.f);
		mBallVelocity.y = std::min(mBallVelocity.y, 0.f) * 0.3f - 9.f;
		mBallPosition.x = face - dir * BALL_RADIUS;
		mWallHit[side] = true;
	}
}

void PhysicWorld::setOrbs(PlayerSide player, bool active)
{
	if (active && !mOrbsOn[player])
		mOrbs[player] = (1u << Abilities::ORB_COUNT) - 1;
	else if (!active)
	{
		mOrbs[player] = 0;
		mOrbCooldown[player] = 0;
	}
	mOrbsOn[player] = active;
}

int PhysicWorld::orbCount(PlayerSide player) const
{
	int n = 0;
	for (int i = 0; i < Abilities::ORB_COUNT; ++i)
		n += (mOrbs[player] >> i) & 1u;
	return n;
}

bool PhysicWorld::orbPosition(PlayerSide player, int i, Vector2& pos) const
{
	if (i < 0 || i >= Abilities::ORB_COUNT || !(mOrbs[player] & (1u << i)))
		return false;
	// an ellipse around the blob, turning towards the net at the top
	const float turn = player == LEFT_PLAYER ? 1.f : -1.f;
	const float a = turn * mOrbPhase[player] + i * 2.f * 3.14159265f / Abilities::ORB_COUNT;
	const float k = mBlobSize[player];
	const Vector2 c = mBlobPosition[player] + Vector2(0.f, Abilities::ORB_ORBIT_DY * k);
	pos = c + Vector2(det::cos(a) * Abilities::ORB_ORBIT_X * k, det::sin(a) * Abilities::ORB_ORBIT_Y * k);
	// always in the own half and above the floor: squeezed against the net
	const float r = Abilities::ORB_RADIUS;
	if (mField.net)
	{
		if (player == LEFT_PLAYER)
			pos.x = std::max(LEFT_PLANE + r, std::min(NET_POSITION_X - NET_RADIUS - r, pos.x));
		else
			pos.x = std::max(NET_POSITION_X + NET_RADIUS + r, std::min(RIGHT_PLANE - r, pos.x));
	}
	else
		pos.x = std::max(LEFT_PLANE + r, std::min(RIGHT_PLANE - r, pos.x));
	pos.y = std::min(pos.y, GROUND_PLANE_HEIGHT_MAX - r);
	return true;
}

/* A ball of the opponent hitting an orb: the orb bursts and the ball is
   pushed back towards the net here (DuelMatch then aims it like a power
   shot). The team's own touches pass through the orbs, so they never spoil
   a set. */
void PhysicWorld::handleOrbs(bool live)
{
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		mOrbHit[p] = false;
		if (mOrbCooldown[p] > 0)
			--mOrbCooldown[p];
		if (!mOrbs[p])
			continue;
		mOrbPhase[p] += Abilities::ORB_TURN;
		if (mOrbPhase[p] > 2.f * 3.14159265f)
			mOrbPhase[p] -= 2.f * 3.14159265f;
		if (!live || mTeamTouches[p] > 0 || mOrbCooldown[p] > 0)
			continue;

		const float dir = p == LEFT_PLAYER ? 1.f : -1.f;   // towards opponent court
		// Do not trigger if ball is already moving forward towards opponent at speed
		if (mBallVelocity.x * dir > 1.5f)
			continue;

		for (int i = 0; i < Abilities::ORB_COUNT; ++i)
		{
			Vector2 orb;
			if (!orbPosition(p, i, orb))
				continue;
			if (!circleCircleCollision(mBallPosition, BALL_RADIUS, orb, Abilities::ORB_RADIUS))
				continue;
			mOrbs[p] &= ~(1u << i);
			mOrbHit[p] = true;
			mOrbHitPos[p] = orb;
			mOrbCooldown[p] = 45; // ~0.6s cooldown: ball clears orbit before another orb can trigger
			mBallVelocity = Vector2(dir * 4.0f, -11.5f); // safe gentle lob fallback
			break;
		}
	}
}

void PhysicWorld::setField(const FieldConfig& field)
{
	mField = field;
}

void PhysicWorld::handleCrossbars()
{
	if (!mField.hasGoals())
		return;

	const float halfBar = 4.f;   // crossbar thickness / 2
	const float depth = mField.goalDepth;
	const float bar = mField.goalTop;

	// the bar ends facing the field are round (like the net top)
	const Vector2 tips[2] = {Vector2(LEFT_PLANE + depth, bar), Vector2(RIGHT_PLANE - depth, bar)};

	for (int side = 0; side < 2; ++side)
	{
		const bool overBar = side == 0 ? mBallPosition.x < LEFT_PLANE + depth
		                               : mBallPosition.x > RIGHT_PLANE - depth;
		if (overBar)
		{
			// flat part of the bar: bounce vertically
			if (mBallPosition.y < bar && mBallPosition.y + BALL_RADIUS > bar - halfBar && mBallVelocity.y > 0)
			{
				mBallPosition.y = bar - halfBar - BALL_RADIUS;
				mBallVelocity = mBallVelocity.reflectY().scale(0.7f);
				// the top of the goal is not flat: roll back into the field
				mBallVelocity.x += side == 0 ? 0.8f : -0.8f;
			}
			else if (mBallPosition.y >= bar && mBallPosition.y - BALL_RADIUS < bar + halfBar && mBallVelocity.y < 0)
			{
				mBallPosition.y = bar + halfBar + BALL_RADIUS;
				mBallVelocity = mBallVelocity.reflectY().scale(0.7f);
			}
			continue;
		}

		// round end of the bar
		const Vector2 tip = tips[side];
		const float dist = Vector2(mBallPosition, tip).length();
		if (dist < halfBar + BALL_RADIUS)
		{
			const Vector2 normal = Vector2(mBallPosition, tip).normalise();
			const float speed = mBallVelocity.length() * 0.8f;
			mBallVelocity = mBallVelocity.reflect(normal).normalise().scale(speed);
			mBallPosition = tip - normal * (halfBar + BALL_RADIUS);
		}
	}
}

Vector2 PhysicWorld::getBallPosition() const
{
	return mBallPosition;
}

void PhysicWorld::setBallPosition( Vector2 newPosition )
{
	/// \todo should we check here if this new position is valid, i.e. not inside walls etc.
	mBallPosition = newPosition;
}


Vector2 PhysicWorld::getBallVelocity() const
{
	return mBallVelocity;
}

void PhysicWorld::setBallVelocity( Vector2 newVelocity )
{
	mBallVelocity = newVelocity;
}

void PhysicWorld::setBallAngularVelocity( float angular_velocity )
{
	mBallAngularVelocity = angular_velocity;
}

PhysicState PhysicWorld::getState() const
{
	PhysicState st;
	st.blobPosition[LEFT_PLAYER] = mBlobPosition[LEFT_PLAYER];
	st.blobPosition[RIGHT_PLAYER] = mBlobPosition[RIGHT_PLAYER];
	st.blobVelocity[LEFT_PLAYER] = mBlobVelocity[LEFT_PLAYER];
	st.blobVelocity[RIGHT_PLAYER] = mBlobVelocity[RIGHT_PLAYER];
	st.blobState[LEFT_PLAYER] = mBlobState[LEFT_PLAYER];
	st.blobState[RIGHT_PLAYER] = mBlobState[RIGHT_PLAYER];

	st.ballPosition = mBallPosition;
	st.ballVelocity = mBallVelocity;
	st.ballRotation = mBallRotation;
	st.ballAngularVelocity = mBallAngularVelocity;

	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		st.cloneActive[p] = mClone[p].active;
		st.clonePosition[p] = mClone[p].position;
		st.cloneVelocity[p] = mClone[p].velocity;
		st.cloneState[p] = mClone[p].state;
		st.cloneAnimationSpeed[p] = mClone[p].animationSpeed;
		st.cloneTouched[p] = mCloneTouch[p];
		st.blockState[p] = mBlockState[p];
		st.playerHitStep[p] = mPlayerHitStep[p];
		st.orbs[p] = mOrbs[p];
		st.orbPhase[p] = mOrbPhase[p];
		st.orbCooldown[p] = mOrbCooldown[p];
		st.ignoreBlob[p] = mIgnoreBlob[p];
	}
	st.stepCount = mStepCount;

	return st;
}

void PhysicWorld::setState(const PhysicState& ps)
{
	mBlobPosition[LEFT_PLAYER] 	= ps.blobPosition[LEFT_PLAYER];
	mBlobPosition[RIGHT_PLAYER] = ps.blobPosition[RIGHT_PLAYER];
	mBlobVelocity[LEFT_PLAYER] 	= ps.blobVelocity[LEFT_PLAYER];
	mBlobVelocity[RIGHT_PLAYER] = ps.blobVelocity[RIGHT_PLAYER];
	mBlobState[LEFT_PLAYER] 	= ps.blobState[LEFT_PLAYER];
	mBlobState[RIGHT_PLAYER] 	= ps.blobState[RIGHT_PLAYER];

	mBallPosition = ps.ballPosition;
	mBallVelocity = ps.ballVelocity;
	mBallRotation = ps.ballRotation;
	mBallAngularVelocity = ps.ballAngularVelocity;

	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		mClone[p].active = ps.cloneActive[p];
		mClone[p].position = ps.clonePosition[p];
		mClone[p].velocity = ps.cloneVelocity[p];
		mClone[p].state = ps.cloneState[p];
		mClone[p].animationSpeed = ps.cloneAnimationSpeed[p];
		mCloneTouch[p] = ps.cloneTouched[p];
		mBlockState[p] = ps.blockState[p];
		mPlayerHitStep[p] = ps.playerHitStep[p];
		mOrbs[p] = ps.orbs[p];
		mOrbPhase[p] = ps.orbPhase[p];
		mOrbCooldown[p] = ps.orbCooldown[p];
		mIgnoreBlob[p] = ps.ignoreBlob[p];
	}
	mStepCount = ps.stepCount;
}

void PhysicWorld::setEventCallback( event_callback_fn cb )
{
	mCallback = std::move(cb);
}

inline short set_fpu_single_precision()
{
	short fl = 0;
	#if defined(i386) || defined(__x86_64) // We need to set a precision for diverse x86 hardware
	#if defined(__GNUC__)
		volatile short cw;
		asm volatile ("fstcw %0" : "=m"(cw));
		fl = cw;
		cw = cw & 0xfcff;
		asm volatile ("fldcw %0" :: "m"(cw));
	#elif defined(_MSC_VER)
		short cw;
		asm fstcw cw;
		fl = cw;
		cw = cw & 0xfcff;
		asm fldcw cw;
	#endif
	#elif defined(__arm__) || defined(__aarch64__) || defined(_M_X64) || defined(_M_ARM64)
		// ARM and AArch64 hardware FPUs natively conform to IEEE 754; MSVC on
		// x64 does float math with SSE2 (never the x87), which is IEEE single
	#elif (defined _MSC_VER)
	#pragma message ( "FPU precision may not conform to IEEE 754" )
	#else
	#warning FPU precision may not conform to IEEE 754
	#endif
	return fl;
}

void reset_fpu_flags(short flags)
{
	#if defined(i386) || defined(__x86_64) // We need to set a precision for diverse x86 hardware
	#if defined(__GNUC__)
		asm volatile ("fldcw %0" :: "m"(flags));
	#elif defined(_MSC_VER)
		asm fldcw flags;
	#endif
	#elif defined(__arm__) || defined(__aarch64__) || defined(_M_X64) || defined(_M_ARM64)
		// ARM and AArch64 hardware FPUs natively conform to IEEE 754; MSVC on
		// x64 does float math with SSE2 (never the x87), which is IEEE single
	#elif (defined _MSC_VER)
	#pragma message ( "FPU precision may not conform to IEEE 754" )
	#else
	#warning FPU precision may not conform to IEEE 754
	#endif
}
