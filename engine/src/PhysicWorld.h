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

#include "FieldConfig.h"

#include "Global.h"
#include "Vector.h"
#include "PlayerInput.h"
#include "BlobbyDebug.h"
#include "PhysicState.h"
#include "MatchEvents.h"
#include <functional>	// for std::function used for the callback

/*! \brief blobby world
	\details This class encapsulates the physical world where blobby happens. It manages the two blobs,
			the ball and collisions between them and the environment, it calculates object movements etc.
*/
class PhysicWorld : public ObjectCounter<PhysicWorld>
{
	// callback function type
	typedef std::function<void(MatchEvent)> event_callback_fn;

	public:
		PhysicWorld();
		~PhysicWorld();

		// set the callback
		void setEventCallback( event_callback_fn );

		/// field layout from the rules (net / goals / ground bounce)
		void setField(const FieldConfig& field);

		/// special abilities: per player multipliers (speed, jump, blob size)
		/// and the ball time scale (1 = normal; > 1 at a rising tempo).
		/// Set by DuelMatch every step.
		void setAbilityModifiers(PlayerSide player, float speed, float jump, float size, float gravity = 1.f);
		void setBallTimeScale(float scale) { mBallTimeScale = scale; }
		float getBallTimeScale() const { return mBallTimeScale; }
		/// gravity multiplier of the ball (topspin of a power shot), 1 = normal
		void setBallGravity(float factor) { mBallGravity = factor; }
		float getBallGravity() const { return mBallGravity; }
		/// mid-air wall of a player (special ability), set every step
		void setWall(PlayerSide player, bool active) { mWall[player] = active; }
		/// geometry of a player's wall: x of its centre line, top and bottom y
		void getWallRect(PlayerSide player, float& x, float& top, float& bottom) const;
		/// the ball passes through this blob for `steps` steps (after a power shot)
		void ignoreBlobCollision(PlayerSide player, int steps) { mIgnoreBlob[player] = steps; }
		/// one step of upward thrust (jetpack ability): climbs at most at \p maxUp,
		/// never above \p ceiling; a faster jump is not slowed down
		void jetpackThrust(PlayerSide player, float thrust, float maxUp, float ceiling);
		/// speed of the ball after a hit of this blob, 1 = normal (heavy ball)
		void setHitFactor(PlayerSide player, float factor) { mHitFactor[player] = factor; }
		/// true if the ball bounced off the player's wall during the last step
		bool wallHit(PlayerSide player) const { return mWallHit[player]; }

		/// ninja ability: a shadow blob of the player that plays by itself as a
		/// setter (cloneInput) and hits the ball for the player. Appears at the
		/// mirror image of the blob in its half; set every step.
		void setClone(PlayerSide player, bool active);
		/// the player plays this ball alone: the shadow only waits (set every step)
		void setCloneHold(PlayerSide player, bool hold) { mCloneHold[player] = hold; }
		/// the shadow received and the player will set: the shadow waits for its attack
		void setCloneAttacks(PlayerSide player, bool attacks) { mCloneAttacks[player] = attacks; }
		bool cloneActive(PlayerSide player) const { return mClone[player].active; }
		Vector2 getClonePosition(PlayerSide player) const { return mClone[player].position; }
		float getCloneState(PlayerSide player) const { return mClone[player].state; }
		/// the last touch of \p player's team was the shadow's
		bool lastTouchByClone(PlayerSide player) const { return mCloneTouch[player]; }
		/// touches of the player's team so far (the shadow sets on the first two,
		/// smashes on the third); set every step
		void setTeamTouches(PlayerSide player, int touches) { mTeamTouches[player] = touches; }

		/// guardian orbs (ability): they circle the blob in its half; a ball of
		/// the opponent (no touch of the team yet) that hits one bursts it and
		/// is sent back (DuelMatch aims it). Set every step; switching on
		/// brings all Abilities::ORB_COUNT orbs.
		void setOrbs(PlayerSide player, bool active);
		int orbCount(PlayerSide player) const;
		/// centre of orb \p i, false if it burst (or the orbs are off)
		bool orbPosition(PlayerSide player, int i, Vector2& pos) const;
		/// an orb burst in the last step, and where
		bool orbHit(PlayerSide player) const { return mOrbHit[player]; }
		Vector2 orbHitPosition(PlayerSide player) const { return mOrbHitPos[player]; }

		// ball information queries
		Vector2 getBallPosition() const;
		void setBallPosition( Vector2 newPosition );
		Vector2 getBallVelocity() const;
		void setBallVelocity( Vector2 newVelocity );
		float getBallRotation() const;
		void setBallAngularVelocity( float angular_velocity );

		// blobby information queries
		Vector2 getBlobPosition(PlayerSide player) const;
		Vector2 getBlobVelocity(PlayerSide player) const;
		float getBlobState(PlayerSide player) const;
		// this function calculates whether the player is on the ground
		bool blobHitGround(PlayerSide player) const;

		// Important: This assumes a fixed framerate of 60 FPS!
		void step(const PlayerInput& leftInput, const PlayerInput& rightInput,
					bool isBallValid, bool isGameRunning);

		// gets the physic state
		PhysicState getState() const;

		// sets a new physic state
		void setState(const PhysicState& state);

		// helper functions
		/// this function calculates whether two circles overlap.
		static bool circleCircleCollision(const Vector2& pos1, float rad_1, const Vector2& pos2, float rad_2);

	private:
		// Blobby animation methods
		void blobbyStartAnimation(PlayerSide player);
		void blobbyAnimationStep(PlayerSide player);

		inline bool playerTopBallCollision(int player) const;
		inline bool playerBottomBallCollision(int player) const;

		// Do all blobby-related physic stuff which is independent of states
		void handleBlob(PlayerSide player, PlayerInput input);

		// Detect and handle ball to blobby collisions
		bool handleBlobbyBallCollision(PlayerSide player);
		// calculate ball impacts vs wall, ground and net
		void handleBallWorldCollisions();

		Vector2 mBlobPosition[MAX_PLAYERS];
		Vector2 mBallPosition;

		Vector2 mBlobVelocity[MAX_PLAYERS];
		Vector2 mBallVelocity;

		float mBallRotation;
		float mBallAngularVelocity;
		float mBlobState[MAX_PLAYERS];
		float mCurrentBlobbyAnimationSpeed[MAX_PLAYERS];

		event_callback_fn mCallback;

		FieldConfig mField;

		float mSpeedFactor[MAX_PLAYERS] = {1.f, 1.f};
		float mJumpFactor[MAX_PLAYERS] = {1.f, 1.f};
		float mGravityFactor[MAX_PLAYERS] = {1.f, 1.f};   ///< the blob's gravity (and jump buffer)
		float mBlobSize[MAX_PLAYERS] = {1.f, 1.f};
		float mHitFactor[MAX_PLAYERS] = {1.f, 1.f};
		float mBallTimeScale = 1.f;
		float mBallGravity = 1.f;
		bool mWall[MAX_PLAYERS] = {false, false};
		bool mWallHit[MAX_PLAYERS] = {false, false};
		int mIgnoreBlob[MAX_PLAYERS] = {0, 0};

		struct Clone
		{
			bool active = false;
			Vector2 position, velocity;
			float state = 0.f, animationSpeed = 0.f;
		};
		Clone mClone[MAX_PLAYERS];
		bool mCloneTouch[MAX_PLAYERS] = {false, false};
		bool mCloneHold[MAX_PLAYERS] = {false, false};   ///< the player said: mine
		bool mCloneAttacks[MAX_PLAYERS] = {false, false}; ///< the player said: I set, you attack
		/// ninja block: 0 none, 1 the player hit the ball, 2 that hit went over
		int mBlockState[MAX_PLAYERS] = {0, 0};
		int mPlayerHitStep[MAX_PLAYERS] = {0, 0};   ///< mStepCount of the player's last hit
		int mStepCount = 0;
		int mTeamTouches[MAX_PLAYERS] = {0, 0};
		/// exchange blob and clone: the blob code then moves the clone
		void swapClone(PlayerSide player);
		/// keep a blob in its half (net) or in the field (no net)
		void clampBlob(PlayerSide player);
		/// twice the centre of the player's half: the clone is at mirrorAxis - x
		float mirrorAxis(PlayerSide player) const;
		/// what the ninja shadow does this step (it plays by itself, see the .cpp)
		PlayerInput cloneInput(PlayerSide player, bool gameRunning) const;
		/// a number 0..1 drawn from the ball's flight (the same all along it, on
		/// every machine): the shadow's choice of where to set this ball
		float cloneDraw(PlayerSide player, int salt) const;
		void handleCrossbars();
		void handleAbilityWalls();
		void handleOrbs(bool isBallValid);
		unsigned mOrbs[MAX_PLAYERS] = {0, 0};      ///< bit i: orb i is there
		bool mOrbsOn[MAX_PLAYERS] = {false, false};
		float mOrbPhase[MAX_PLAYERS] = {0.f, 0.f};
		int mOrbCooldown[MAX_PLAYERS] = {0, 0};
		bool mOrbHit[MAX_PLAYERS] = {false, false};
		Vector2 mOrbHitPos[MAX_PLAYERS];
		// centres of the blob spheres, scaled by mBlobSize around the feet
		Vector2 upperSphere(int player) const;
		Vector2 lowerSphere(int player) const;
};



