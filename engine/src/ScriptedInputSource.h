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

/**
 * @file ScriptedInputSource.h
 * @brief Contains a class which allows using lua scripted bots
 */

#pragma once

#include <algorithm>
#include <string>
#include <random>
#include <vector>
#include <deque>

#include "Global.h"
#include "InputSource.h"
#include "Vector.h"
#include "IScriptableComponent.h"

/// \class ScriptedInputSource
/// \brief Bot controller
/// \details ScriptedInputSource provides an implementation of InputSource, which uses
/// Lua scripts to get its input. The given script is automatically initialised
/// and provided with an interface to the game.

/// The API documentation can now be found in doc/ScriptAPI.txt

// The time the bot waits after game start
const int WAITING_TIME = 1500;

struct lua_State;
class DuelMatch;

class ScriptedInputSource : public InputSource, public IScriptableComponent
{
	public:
		/// The constructor automatically loads and initializes the script
		/// with the given filename. The side parameter tells the script
		/// which side is it on.
		ScriptedInputSource(const std::string& filename, PlayerSide side, unsigned int difficulty,
							const DuelMatch* match);
		~ScriptedInputSource() override;

		void setWaitTime(int wait_in_ms);

		/*! Playing skill 0..100 (config "*_bot_skill"), on top of the scripts:
			100 plays like the script itself; lower values add, growing:
			- a pause after every touch of the opponent (up to 0.4 s),
			- misjudged balls: up to 55 % of the balls are read 40..100 px off
			  while far away, the error shrinks as the ball comes closer (it
			  runs the wrong way, then corrects, sometimes too late),
			- slower moves (up to 30 % fewer steps, evenly). */
		void setSkill(int skill);
		/// what it learned of the opponent's returns: serves tried and rallies
		/// won per serve type (Serve::Type). Kept across a suspended match
		void serveMemory(int tries[3], int wins[3]) const
		{
			for (int k = 0; k < 3; ++k) { tries[k] = mServeTries[k]; wins[k] = mServeWins[k]; }
		}
		void setServeMemory(const int tries[3], const int wins[3])
		{
			for (int k = 0; k < 3; ++k) { mServeTries[k] = std::max(0, tries[k]); mServeWins[k] = std::max(0, std::min(wins[k], mServeTries[k])); }
		}

		PlayerInputAbs getNextInput() override;

		/*! The script plays its own powers (it sets SCRIPT_POWERS = true, see
			the power functions of bot_api.lua): the game asks it instead of
			BotAbilities. The script's use_power() calls are queued here; the
			game takes them every step (they may fail: not ready, the serve). */
		bool scriptPowers() const { return mScriptPowers; }
		bool takePowerRequest(int& slot, std::string& reason);

		/// for the lua functions (ScriptedInputSource.cpp)
		const DuelMatch* match() const { return mMatch; }
		PlayerSide side() const { return mSide; }
		void requestPower(int slot, const std::string& reason);

	private:
		bool mScriptPowers = false;
		bool mScriptSkipped = false;   ///< the game played without the script (serve, team play): __RESUMED
		std::deque<std::pair<int, std::string>> mPowerRequests;
		void setPowerFunctions();

		/// advanced serve (Serve.h): the bot's own serve, for every script (they
		/// know nothing of it): gauge, toss and the one touch; a weaker bot
		/// misses the gauge and the timing more
		PlayerInputAbs serveInput();
		/// smash attack when a smash is armed: ninja shadow set (super smash)
		/// or power shot. Times the jump and aims for the illuminated front arc
		/// of the head to send a fast spike into the opponent's court.
		bool smashInput(PlayerInputAbs& out);
		/// team play with a mate on the court (today the ninja's shadow, later a
		/// 2v2 partner): the touches are shared by role. First touch: the bot
		/// receives (the script). Second touch: the mate's; the bot keeps off the
		/// ball, does not jump and waits at an attack spot near the net (the
		/// shadow sets to where the player stands). Third touch: the bot attacks
		/// (the script; the super smash fires by itself). If the mate cannot
		/// reach the ball the bot plays it anyway. True if it set \p out.
		bool teamInput(PlayerInputAbs& out);
		/// a plan for every ball that comes into the half: with the mate (most
		/// of the time) or alone (the script; the mate is told to leave it)
		enum TeamPlan { WITH_MATE, ALONE, MATE_FIRST };   ///< MATE_FIRST: the mate receives, the bot sets, the mate attacks
		int mTeamPlan = WITH_MATE;
		bool mBallWasHere = false;
		void planToss();
		/// the last touch (the third) of a script that plays its own powers
		/// (darkself.lua): its own flight model is approximate and its "over the
		/// net" touches often were not (a fourth touch, a point lost). Here the
		/// blob and the ball are stepped exactly, as PhysicWorld does, for every
		/// place and jump step it can still make; it plays the one whose ball
		/// crosses the net and comes down in the other half. False: no such touch
		/// (the script plays it)
		bool lastTouchInput(PlayerInputAbs& out);
		/// learns whether its super smashes get blocked at the net (mSmashBlocked)
		void watchSmash();
		/// LT_OVER: over the net, down in the other half; LT_SET: up and down in the own
		/// half for the next touch; LT_SMASH: a touch the armed super smash or power
		/// shot turns into its fast flight (DuelMatch::realAttack, solveBestSpike)
		/// LT_SOFT: over the net without a smash (the super smash spent on a
		/// soft ball over a blocker, or short in front of a deep opponent)
		enum { LT_OVER, LT_SET, LT_SMASH, LT_SOFT };
		void planLastTouch(int mode);
		int mLtKey = -1;            ///< the ball (touches, x speed) the plan below is for
		float mLtVx = 0.f;
		bool mLtFound = false;
		float mLtX = 0.f;           ///< where it stands
		int mLtJump = -1;           ///< steps after the plan it holds jump from (-1: never)
		int mLtStep = 0;            ///< steps since the plan
		bool mLtSoft = false;       ///< this shadow's set: the soft ball instead of the smash
		float mLtSoftRoll = 1.f;    ///< the draw for the soft ball, once per shadow's set
		bool mLtDeep = false;       ///< this shadow's set was called deep: played from back there, no smash
		float mSmashBlocked = 0.f;  ///< how often its smashes came back off a block at the net (learnt)
		bool mSmashWasArmed = false;
		int mSmashWatch = 0;        ///< steps it still watches its last smash for a block
		float mAttackSpot = 95.f;   ///< this ball: how far from the net it waits for the shadow's set
		/// receiving an advanced serve with the lower jump: where to wait for
		/// the ball (the first place it comes low enough, walls included);
		/// false when the script may play (the ball close, touched, no serve)
		bool receiveAssist(float& targetX) const;
		float serveSkill() const;   ///< 0 beginner .. 1 master
		std::string mScript;
		int mServeId = -1;          ///< serve the plan below is for
		std::vector<float> mServeSpots;   ///< HOLD: places it walks to, the last one it serves from
		int mSpotIdx = 0;
		int mSpotWait = 0;          ///< steps it still stands at the current place
		int mServeLockStep = -1;    ///< HOLD: gauge step it presses jump at (-1: not yet chosen)
		float mLockTarget = 0.5f;   ///< the power it wants
		float mLockSigma = 1.f;     ///< how far off its press may be (steps)
		float mAimTarget = 0.f;     ///< HOLD: the arrow it wants (-1 behind .. 1 ahead; the underhand stretch)
		int mReleaseStep = -1;      ///< CHARGE: the serve step it lets go of jump at
		bool mTossPlanned = false;
		float mTossX = 0.f;         ///< TOSS: where it stands for the touch
		int mTossJumpStep = -1;     ///< TOSS: serve step it jumps at (-1: stays down)
		int mRecvServeId = -1;      ///< the opponent's serve it reacted to
		// learning: rallies tried / won after its own serves, per Serve::Type
		int mServeTries[3] = {0, 0, 0};
		int mServeWins[3] = {0, 0, 0};
		int mServeType = -1;        ///< type of the serve whose rally is running
		bool mServeSmash = false;   ///< this serve (any power): a jump serve hit high and flat, not a lob
		bool mServeSky = false;     ///< a perfect spike lock played as a skyball (from the ground)
		bool mServeUnder = false;   ///< this serve from below (the power button, then jump: the underhand serve or the skyball)
		int mServeScoreOwn = 0, mServeScoreOpp = 0;
		// the serves from below (scripts that play their own powers): tried / won
		int mUnderTries = 0, mUnderWins = 0;
		bool mServeWasUnder = false;
		/// how a script that plays its own powers (darkself.lua) hits a normal
		/// serve: the classic one above (mostly a lob), a jump serve hit flat or
		/// down, a low toss driven tight over the net, or one from deep in its
		/// zone (a lob or a drive). Learnt like the serve types
		enum ServeStyle { SV_CLASSIC = 0, SV_JUMP, SV_DRIVE, SV_DEEP, SV_COUNT };
		int mServeStyle = SV_CLASSIC;
		bool mServeDeepDrive = false;   ///< SV_DEEP: driven (else a deep lob)
		float mServeWant = 0.f;         ///< where the styled serve should come down (x)
		int mStyleTries[SV_COUNT] = {0, 0, 0, 0};
		int mStyleWins[SV_COUNT] = {0, 0, 0, 0};
		int mServeStyleUsed = -1;       ///< the style of the serve whose rally is running
		/// surprised: its attack came straight back off a block at the net (no move)
		int mBlockStun = 0;
		int mOwnTouchStep = -1000;      ///< step counter at its last touch
		int mOppTouchesSeen = 0;
		int mOwnTouchesSeen = 0;
		int mStepCount = 0;

		void setInputDelay(int delay);
		void setBallError(int duration, float amount);
		int getCurrentDifficulty() const;

		unsigned int mStartTime;
		unsigned int mWaitTime = WAITING_TIME;


		PlayerSide mSide;

		// Difficulty setting of the AI. Small values mean stronger AI
		int mDifficulty;

		// artificial reaction delay data
		int mReactionTime = 0;
		int mRoundStepCounter = 0;
		int mOldOppTouches = 0;
		int mOldOwnTouches = 0;
		float mOldBallVx = 0;

		// artificial ball position error
		Vector2 mBallPosError{0, 0};
		Vector2 mBallVelError{0, 0};
		int mBallPosErrorTimer = 0;

		int mBlobPosError = 0;

		// skill layer (setSkill)
		int mSkill = 100;
		int mSkillFreeze = 0;           ///< steps still frozen after a touch of the opponent
		float mSkillMisjudge = 0.f;     ///< x error of the current ball
		int mSkillTouches = -1;         ///< touches of both sides, to see a new touch
		float mSkillMoveAcc = 0.f;      ///< evenly spaced slower moves
		// fast balls (power shot, super smash, orbs): a moment to react and a
		// misread landing, at every skill (the scripts would read them perfectly)
		float mScriptG = 0.f;           ///< the script's own ball gravity (global g), 0 = none
		float mBlobGround = 0.f;        ///< CONST_BLOBBY_GROUND_HEIGHT of the scripts (api.lua)
		int mFastFreeze = 0;            ///< steps still surprised
		float mFastMisjudge = 0.f;      ///< x error of the fast ball
		float mFastVx = 0.f;            ///< x velocity of the last trajectory seen

		std::default_random_engine mRandom;
		const DuelMatch* mMatch;
};
