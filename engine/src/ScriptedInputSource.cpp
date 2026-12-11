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
#include "ScriptedInputSource.h"
#include "GameLogic.h"

/* includes */
#include <boost/exception/all.hpp>

#include <SDL.h>

#include "lua.hpp"

#include "DuelMatch.h"
#include "DuelMatchState.h"
#include "PhysicWorld.h"
#include "GameConstants.h"
#include "Abilities.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

/* implementation */

namespace
{
	/// the farthest from the net a jump smash on the shadow's set still lands in fast
	constexpr float SUPER_SMASH_REACH = 125.f;
}

/* ---------------------------------------------------------------------------
   The powers for the bot scripts (bot_api.lua wraps them: power_count(),
   power(slot), power_ready(slot), use_power(slot, reason), ...). The script
   always sees itself as the left player: "opp" is the other side, and the
   positions are mirrored like those of get_blob_pos.
   ------------------------------------------------------------------------- */
namespace
{
	ScriptedInputSource* scriptedSource(lua_State* state)
	{
		lua_pushliteral(state, "__C++_ScriptComponent__");
		lua_gettable(state, LUA_REGISTRYINDEX);
		void* p = lua_touserdata(state, -1);
		lua_pop(state, 1);
		return dynamic_cast<ScriptedInputSource*>((IScriptableComponent*)p);
	}

	PlayerSide whoSide(const ScriptedInputSource& s, int who)
	{
		return who == 0 ? s.side() : (s.side() == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER);
	}

	int lua_power_slots(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		lua_pushinteger(state, s ? s->match()->abilities().slots(s->side()) : 0);
		return 1;
	}

	int lua_power_id(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		const int slot = (int)lua_tointeger(state, 1);
		const Ability a = s ? s->match()->abilities().ability(s->side(), slot) : Ability::NONE;
		if (a == Ability::NONE)
			lua_pushnil(state);
		else
			lua_pushstring(state, Abilities::info(a).id);
		return 1;
	}

	int lua_power_ready(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		const int slot = (int)lua_tointeger(state, 1);
		const DuelMatch* m = s ? s->match() : nullptr;
		lua_pushboolean(state, m && m->abilities().ready(s->side(), slot) && !m->powersLocked() && !m->getBallDown());
		return 1;
	}

	int lua_power_cooldown(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		const int slot = (int)lua_tointeger(state, 1);
		lua_pushnumber(state, s ? s->match()->abilities().cooldownLeft(s->side(), slot) : 1.0);
		return 1;
	}

	/// steps left of the power \p id of "self" (0) or "opp" (1); 0 = off
	int lua_power_left(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		const int who = (int)lua_tointeger(state, 1);
		const char* id = lua_tostring(state, 2);
		const Ability a = id ? Abilities::fromId(id) : Ability::NONE;
		int left = 0;
		if (s && a != Ability::NONE)
			left = s->match()->abilities().activeLeft(whoSide(*s, who), a);
		lua_pushinteger(state, left);
		return 1;
	}

	int lua_use_power(lua_State* state)
	{
		ScriptedInputSource* s = scriptedSource(state);
		const int slot = (int)lua_tointeger(state, 1);
		const char* reason = lua_tostring(state, 2);
		if (s)
			s->requestPower(slot, reason ? reason : "script");
		return 0;
	}

	int lua_extra_touches(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		lua_pushinteger(state, s ? s->match()->abilities().extraTouches(s->side()) : 0);
		return 1;
	}

	/// the shadow of the ninja: x, y (like get_blob_pos), or nothing
	int lua_clone_pos(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		Vector2 pos;
		float st = 0.f;
		if (!s || !s->match()->clone(s->side(), pos, st))
			return 0;
		lua_pushnumber(state, s->side() == RIGHT_PLAYER ? RIGHT_PLANE - pos.x : pos.x);
		lua_pushnumber(state, 600.f - pos.y);
		return 2;
	}

	int lua_blob_size(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		const int who = (int)lua_tointeger(state, 1);
		lua_pushnumber(state, s ? s->match()->blobSize(whoSide(*s, who)) : 1.0);
		return 1;
	}

	/// who the heavy ball is against: 0 self, 1 opp, -1 nobody
	int lua_heavy_against(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		const PlayerSide h = s ? s->match()->heavyAgainst() : NO_PLAYER;
		lua_pushinteger(state, h == NO_PLAYER ? -1 : (h == s->side() ? 0 : 1));
		return 1;
	}

	int lua_tempo(lua_State* state)
	{
		const ScriptedInputSource* s = scriptedSource(state);
		lua_pushinteger(state, s ? s->match()->tempo() : 0);
		return 1;
	}
}

void ScriptedInputSource::setPowerFunctions()
{
	lua_register(mState, "__power_slots", lua_power_slots);
	lua_register(mState, "__power_id", lua_power_id);
	lua_register(mState, "__power_ready", lua_power_ready);
	lua_register(mState, "__power_cooldown", lua_power_cooldown);
	lua_register(mState, "__power_left", lua_power_left);
	lua_register(mState, "__use_power", lua_use_power);
	lua_register(mState, "__extra_touches", lua_extra_touches);
	lua_register(mState, "__clone_pos", lua_clone_pos);
	lua_register(mState, "__blob_size", lua_blob_size);
	lua_register(mState, "__heavy_against", lua_heavy_against);
	lua_register(mState, "__tempo", lua_tempo);
}

void ScriptedInputSource::requestPower(int slot, const std::string& reason)
{
	if (mPowerRequests.size() < 8)
		mPowerRequests.emplace_back(slot, reason);
}

bool ScriptedInputSource::takePowerRequest(int& slot, std::string& reason)
{
	if (mPowerRequests.empty())
		return false;
	slot = mPowerRequests.front().first;
	reason = mPowerRequests.front().second;
	mPowerRequests.pop_front();
	return true;
}

ScriptedInputSource::ScriptedInputSource(const std::string& filename, PlayerSide playerside, unsigned int difficulty,
										 const DuelMatch* match)
: mScript(filename)
, mSide(playerside)
, mDifficulty(difficulty)
, mMatch(match)
{
	mStartTime = SDL_GetTicks();
	// every bot its own random sequence (the same default seed made every
	// match against a bot choose alike); still the same from run to run
	static unsigned instances = 0;
	mRandom.seed(1234567u + 7919u * (++instances));

	// set game constants
	setGameConstants();
	setGameFunctions();
	setPowerFunctions();

	// push infos into script
	lua_pushnumber(mState, mDifficulty / 25.0);
	lua_setglobal(mState, "__DIFFICULTY");
	lua_pushinteger(mState, mSide);
	lua_setglobal(mState, "__SIDE");

	openScript("api");
	openScript("bot_api");
	openScript(filename);

	// check whether all required lua functions are available
	bool step = getLuaFunction("__OnStep");
	if (!step)
	{
		std::string error_message = "Missing bot functions, check bot_api.lua! ";
		std::cerr << "Lua Error: " << error_message << std::endl;

		ScriptException except;
		except.luaerror = error_message;
		BOOST_THROW_EXCEPTION(except);
	}

	// clean up stack
	lua_pop(mState, lua_gettop(mState));

	// a script that plays its own powers (darkself.lua)
	lua_getglobal(mState, "SCRIPT_POWERS");
	mScriptPowers = lua_toboolean(mState, -1) != 0;
	lua_pop(mState, 1);

	// a script with its own ball gravity (hyp014: g)
	lua_getglobal(mState, "g");
	if (lua_type(mState, -1) == LUA_TNUMBER)
		mScriptG = (float)lua_tonumber(mState, -1);
	lua_pop(mState, 1);
	lua_getglobal(mState, "CONST_BLOBBY_GROUND_HEIGHT");
	if (lua_type(mState, -1) == LUA_TNUMBER)
		mBlobGround = (float)lua_tonumber(mState, -1);
	lua_pop(mState, 1);
}

ScriptedInputSource::~ScriptedInputSource() = default;

void ScriptedInputSource::setSkill(int skill)
{
	mSkill = std::max(0, std::min(100, skill));
}

void ScriptedInputSource::setWaitTime(int wait_in_ms) {
	mWaitTime = wait_in_ms;
}

PlayerInputAbs ScriptedInputSource::getNextInput()
{
	if (mScriptPowers)
		watchSmash();
	// advanced serve: the bot's own serve is played here, not by the script
	if (mMatch->server() == mSide)
	{
		mScriptSkipped = true;
		return serveInput();
	}
	// a script that plays its own powers (darkself.lua) is a player: its attack
	// blocked straight back at the net catches it coming down from its jump,
	// turned the wrong way. A moment without a move (most of the time), then it
	// reads the ball like any other (before, it was under it at once)
	if (mScriptPowers)
	{
		++mStepCount;
		const PlayerSide other = mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		const int own = mMatch->getTouches(mSide), opp = mMatch->getTouches(other);
		if (own > mOwnTouchesSeen)
			mOwnTouchStep = mStepCount;
		if (opp > mOppTouchesSeen && opp == 1 && mMatch->getBallActive() && !mMatch->getBallDown()
		    && std::fabs(mMatch->getBallPosition().x - NET_POSITION_X) < 90.f && mStepCount - mOwnTouchStep < 50
		    && !std::getenv("BV_NOSTUN"))
		{
			std::uniform_real_distribution<float> unit(0.f, 1.f);
			if (unit(mRandom) < 0.75f)
				mBlockStun = 7 + (int)(11.f * unit(mRandom));
		}
		mOwnTouchesSeen = own;
		mOppTouchesSeen = opp;
		if (!mMatch->getBallActive() || mMatch->getBallDown())
			mBlockStun = 0;
		if (mBlockStun > 0)
		{
			--mBlockStun;
			mScriptSkipped = true;
			return {false, false, false};
		}
	}
	// smash / power shot attack (ninja super smash or power shot)
	{
		PlayerInputAbs smash;
		if (smashInput(smash))
		{
			mScriptSkipped = true;
			return smash;
		}
	}
	// a mate on the court (the ninja's shadow): its touch is left to it
	{
		PlayerInputAbs team;
		if (teamInput(team))
		{
			mScriptSkipped = true;
			return team;
		}
	}
	// the third touch of darkself.lua, played with the exact physics
	{
		PlayerInputAbs last;
		if (lastTouchInput(last))
		{
			mScriptSkipped = true;
			return last;
		}
	}
	// the script was not asked for a while: plans that count steps are stale
	setLuaGlobal("__RESUMED", mScriptSkipped ? 1 : 0);
	mScriptSkipped = false;

	DuelMatchState state = mMatch->getState();
	if(mSide == RIGHT_PLAYER) {
		state.swapSides();
	}

	// special abilities the bot plans with: touches given back by the extra
	// touches ability are not counted, so the script plays more of them. They
	// last until the point is over or they are used up (no timer: before, a
	// check for "about to run out" read the slot's constant 1 as such, and the
	// scripts never saw a single extra touch)
	const int extra = mMatch->abilities().extraTouches(mSide);
	if (extra > 0)
	{
		unsigned& touches = state.logicState.hitCount[LEFT_PLAYER];   // the bot is "left" after the swap
		touches = touches > (unsigned)extra ? touches - extra : 0;
	}
	const int ownTouches = state.getHitcount(LEFT_PLAYER);

	// heavy ball against the bot: its hits are weak (the reception the most,
	// then less and less). Scripts that simulate their hits get the real speed
	// of the next one. On the reception, the weakest touch, they are told it is
	// their last one, so they push the ball towards the net instead of a soft
	// head touch that would drop back; the next touches they plan as usual
	const bool heavy = mMatch->heavyAgainst() == mSide;
	setLuaGlobal("CONST_BALL_HITSPEED", BALL_COLLISION_VELOCITY * mMatch->hitFactor(mSide) * mMatch->ballTimeScale());
	setLuaGlobal("__HEAVY_BALL", heavy ? 1 : 0);
	if (heavy && state.getBallPosition().x < NET_POSITION_X && mMatch->getTouches(mSide) == 0)
	{
		unsigned& touches = state.logicState.hitCount[LEFT_PLAYER];
		if (touches < 2)
			touches = 2;
	}

	// if the ball is on the bots side, decrease the error timers more quickly.
	// if we did not do this, then the difficulty would have almost no effect on
	// any plays made by the player from the back of their half, as the counters
	// would have reached zero by the time the ball arrives at the bot's half. This
	// way, we can give the counters larger initial values, and still don't get completely
	// stupid play.
	if(state.getBallPosition().x < 400) {
		--mBallPosErrorTimer;
		--mReactionTime;
	}

	// decrement counters regularly
	--mReactionTime;
	--mBallPosErrorTimer;

	// bot has not reacted yet
	if( mReactionTime > 0 && mDifficulty > 0 ) {
		return {false, false, false};
	}

	// mis-estimated ball velocity handling
	if(mBallPosErrorTimer > 0)
	{
		mBallPosError += mBallVelError;
	}
	else
	{
		mBallPosError.clear();
		mBallVelError.clear();
	}

	state.worldState.ballPosition += mBallPosError;
	state.worldState.ballVelocity += mBallVelError;
	state.worldState.blobPosition[LEFT_PLAYER].x += mBlobPosError;

	// skill layer: a new touch (of anybody) brings a new ball to judge; a
	// touch of the opponent also a short pause
	if (mSkill < 100 && mMatch->getBallActive())
	{
		const PlayerSide opponent = mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		const int own = mMatch->getHitcount(mSide), opp = mMatch->getHitcount(opponent);
		const int touches = own * 16 + opp;
		if (touches != mSkillTouches)
		{
			const float weakness = 1.f - mSkill / 100.f;
			std::uniform_real_distribution<float> unit(0.f, 1.f);
			if (opp > 0 && mSkillTouches >= 0)
				mSkillFreeze = (int)std::lround(weakness * 30);
			mSkillMisjudge = 0.f;
			if (unit(mRandom) < 0.55f * weakness)
				mSkillMisjudge = (unit(mRandom) < 0.5f ? -1.f : 1.f) * (40.f + 60.f * unit(mRandom));
			mSkillTouches = touches;
		}
		// a ball far away is misread the most; the closer it gets the better the
		// bot sees it: it runs the wrong way first, then corrects, maybe too late
		const float dist = std::fabs(state.worldState.ballPosition.x - state.worldState.blobPosition[LEFT_PLAYER].x);
		state.worldState.ballPosition.x += mSkillMisjudge * std::max(0.25f, std::min(1.f, dist / 220.f));
	}
	else if (!mMatch->getBallActive())
	{
		mSkillTouches = -1;
		mSkillMisjudge = 0.f;
		mSkillFreeze = 0;
	}

	// fast balls. The scripts compute every flight exactly, so a power shot
	// was no harder for them than a normal hit. Now a fast ball coming at the
	// bot surprises it: a short freeze (longer for a faster ball and a weaker
	// bot) and, often, a landing read short or long that it corrects as the
	// ball comes closer
	if (mMatch->getBallActive() && !mMatch->getBallDown())
	{
		const Vector2 v = mMatch->getBallVelocity();
		if (v.x != mFastVx)
		{
			// a new trajectory (the x velocity only changes at a contact)
			mFastVx = v.x;
			const float towards = mSide == LEFT_PLAYER ? -v.x : v.x;
			// the speed the bot sees: at a high tempo the ball's clock runs faster
			const float ratio = v.length() * mMatch->ballTimeScale() / BALL_COLLISION_VELOCITY;
			mFastMisjudge = 0.f;
			// the underhand serve is a lob, fast only on paper (most of its speed
			// goes up, it takes over a second to come down): read as a fast ball,
			// it was misread by 110-150 px and the bot ran to its back wall while
			// the ball dropped in front of it
			if (towards > 0.f && ratio > 1.1f && !mMatch->underhandFlight())
			{
				const float weakness = 1.f - mSkill / 100.f;
				const float fast = std::min(1.f, (ratio - 1.1f) / 0.35f);
				std::uniform_real_distribution<float> unit(0.f, 1.f);
				// a short moment to react; and sometimes (a fifth of the fast
				// balls for the best bot, more for weaker ones and faster balls)
				// the ball is misread badly, and the bot keeps that error until
				// the ball is down: the same chance for every script, whether it
				// waits in place or runs late
				mFastFreeze = (int)std::lround(2.f + 2.f * fast + 8.f * weakness);
				// (the dark self, darkself.lua, reads the opponent's hardest balls
				// better: it is the same player. A perfect spike served from the
				// back, flat into its back corner, was a point too often)
				const float misread = (0.15f + 0.08f * fast + 0.4f * weakness) * (mScriptPowers ? 0.5f : 1.f);
				if (unit(mRandom) < misread)
					mFastMisjudge = (unit(mRandom) < 0.5f ? -1.f : 1.f) * (110.f + 40.f * unit(mRandom));
			}
		}
		if (mFastMisjudge != 0.f)
		{
			// the others keep their wrong read until the ball is down; the dark
			// self sees the ball better as it comes closer and corrects (late)
			float k = 1.f;
			if (mScriptPowers)
			{
				const float dist = std::fabs(state.worldState.ballPosition.x - state.worldState.blobPosition[LEFT_PLAYER].x);
				k = std::max(0.15f, std::min(1.f, dist / 260.f));
			}
			state.worldState.ballPosition.x += mFastMisjudge * k;
		}
	}
	else
	{
		mFastFreeze = 0;
		mFastMisjudge = 0.f;
		mFastVx = 0.f;
	}

	// advanced serve of the opponent: a moment to read it (longer for a weaker bot)
	if (mMatch->server() != NO_PLAYER && mMatch->server() != mSide && mMatch->serveHit()
	    && mRecvServeId != mMatch->serveId())
	{
		mRecvServeId = mMatch->serveId();
		const float skill = serveSkill();
		std::uniform_int_distribution<int> extra{0, 3};
		// 150-250 ms for a beginner, 40-60 ms for a master (75 steps a second)
		const int react = (int)std::lround(3.f + 12.f * (1.f - skill)) + extra(mRandom) * (skill < 0.75f ? 2 : 0);
		mFastFreeze = std::max(mFastFreeze, react);
	}
	// the jump and dimensions the bot really has now (a giant, the receiver of a serve): the
	// scripts plan their jumps and ball contacts with these constants
	{
		const float size = mMatch->blobSize(mSide);
		const float jump = -BLOBBY_JUMP_ACCELERATION * mMatch->jumpFactor(mSide);
		const float headOffset = size * 65.f - 46.f;
		const float headRadius = BLOBBY_UPPER_RADIUS * size;
		const float bodyRadius = BLOBBY_LOWER_RADIUS * size;
		const float blobHeight = size * 90.f - 1.f;
		const float contactH = headOffset + headRadius + BALL_RADIUS;
		setLuaGlobal("CONST_BLOBBY_JUMP", jump);
		const float gravity = mMatch->gravityFactor(mSide);   // the super blob: quicker, a little higher
		setLuaGlobal("CONST_BLOBBY_MAX_JUMP", mBlobGround + jump * jump / (GRAVITATION * gravity));
		setLuaGlobal("CONST_BLOBBY_GRAVITY", -GRAVITATION * gravity);
		setLuaGlobal("CONST_BLOBBY_GRAVITY_FACTOR", gravity);
		setLuaGlobal("CONST_BLOBBY_HEIGHT", blobHeight);
		setLuaGlobal("CONST_BLOBBY_HEAD_OFFSET", headOffset);
		setLuaGlobal("CONST_BLOBBY_HEAD_RADIUS", headRadius);
		setLuaGlobal("CONST_BLOBBY_BODY_RADIUS", bodyRadius);
		setLuaGlobal("CONST_BALL_BLOBBY_HEAD", (600.f - GROUND_PLANE_HEIGHT_MAX) + size * 90.f + BALL_RADIUS);
		setLuaGlobal("CONST_BLOBBY_SIZE", size);
		setLuaGlobal("CONST_BLOBBY_V0", 14.5f * mMatch->jumpFactor(mSide));
		setLuaGlobal("h", contactH);
		setLuaGlobal("v0", 14.5f * mMatch->jumpFactor(mSide));
		// the steps it really takes (the super blob runs faster): moveto() stops
		// within half a step, and the hyp014 family plans on a grid of steps (v_p)
		setLuaGlobal("CONST_BLOBBY_SPEED", BLOBBY_SPEED * mMatch->speedFactor(mSide));
	}
	setLuaGlobal("__SERVE_PHASE", (int)mMatch->servePhase());
	setLuaGlobal("__TEMPO", mMatch->tempo());   // rising tempo: a set brings it down
	setLuaGlobal("__REAL_TOUCHES", mMatch->getTouches(mSide));   // (touches() leaves out the extra ones)
	setLuaGlobal("CONST_SCORE_TO_WIN", mMatch->getScoreToWin());
	setLuaGlobal("__SERVE_POWER", mMatch->servePower());

	state.worldState.ballVelocity = state.worldState.ballVelocity.scale(mMatch->ballTimeScale());
	const float k = mMatch->ballTimeScale();
	float gravity = mMatch->getBallGravity() * k * k;
	// a perfect float coming: the scripts see a plain flight (velocity and
	// gravity) that comes down where the float really dies, at the same time.
	// Before its dead they read it only in part, like a player who knows a
	// float dies short but not where (the better the bot, the more); from
	// the dead on, all of it. (The state is swapped: the bot is "left")
	bool floatComing = false;
	{
		Vector2 land;
		int steps = 0;
		Vector2& bv = state.worldState.ballVelocity;
		const Vector2 bp = state.worldState.ballPosition;
		if (mMatch->floatLanding(land, steps) && bv.x < 0.f)
		{
			floatComing = true;
			const float T = steps + 1.f;
			const float lx = mSide == RIGHT_PLAYER ? RIGHT_PLANE - land.x : land.x;
			const float ground = GROUND_PLANE_HEIGHT_MAX - BALL_RADIUS;
			const float vx = (lx - bp.x) / T;
			const float g = std::max(0.3f * BALL_GRAVITATION, 2.f * (ground - bp.y - bv.y * T) / (T * T));
			const float w = mMatch->floatBroken() ? 1.f : 0.4f + 0.4f * std::max(0.f, std::min(1.f, mSkill / 100.f));
			bv.x += (vx - bv.x) * w;
			gravity += (g / BALL_GRAVITATION - gravity) * w;
		}
	}
	setLuaGlobal("__FLOAT", floatComing ? 1 : 0);
	setMatchState( state );
	// predictions must know the field of these rules (e.g. no net in soccer)
	if (mMatch->getLogic())
		setSimulationField(mMatch->getLogic()->getField());
	// ... and the topspin of a power shot (the ball falls faster): without it
	// every prediction of such a ball was wrong. hyp014 keeps its own gravity
	// in the global g. At a rising tempo the ball's clock runs faster: per step
	// it moves v*k and falls g*k*k, so the scripts get those (exact for them)
	setSimulationBallGravity(gravity);
	if (mScriptG > 0.f)
		setLuaGlobal("g", mScriptG * gravity);


	bool serving = false;
	// reset input
	lua_pushboolean(mState, false);
	lua_setglobal(mState, "__WANT_LEFT");
	lua_pushboolean(mState, false);
	lua_setglobal(mState, "__WANT_RIGHT");
	lua_pushboolean(mState, false);
	lua_setglobal(mState, "__WANT_JUMP");

	lua_getglobal(mState, "__OnStep");
	callLuaFunction();

	if (!mMatch->getBallActive() && mSide ==
			// if no player is serving player, assume the left one is
			(mMatch->getServingPlayer() == NO_PLAYER ? LEFT_PLAYER : mMatch->getServingPlayer() ))
	{
		serving = true;
	}

	// read input info from lua script
	lua_getglobal(mState, "__WANT_LEFT");
	lua_getglobal(mState, "__WANT_RIGHT");
	lua_getglobal(mState, "__WANT_JUMP");
	bool wantleft = lua_toboolean(mState, -3);
	bool wantright = lua_toboolean(mState, -2);
	bool wantjump = lua_toboolean(mState, -1);
	lua_pop(mState, 3);

	// the reception of an advanced serve, with the lower jump (Serve::RECEIVE_JUMP).
	// Some scripts (hyp014) plan with their own full jump: they jumped at a hard
	// serve passing high over them, it flew on to the back wall and came back
	// down in front of them (the last boss lost many points in a row so). Here
	// the bot goes to where the ball first comes low enough for its jump (off
	// the walls too) and waits there without jumping; the script plays the
	// ball once it is close
	{
		float targetX = 0.f;
		if (receiveAssist(targetX))
		{
			const float misread = mFastMisjudge + 0.5f * mSkillMisjudge;
			targetX += mSide == LEFT_PLAYER ? misread : -misread;   // the state the script saw was mirrored
			const float x = mMatch->getBlobPosition(mSide).x;
			wantjump = false;
			wantleft = x > targetX + 3.f;
			wantright = x < targetX - 3.f;
			if (mSide == RIGHT_PLAYER)
				std::swap(wantleft, wantright);   // swapped back below
		}
	}

	// jetpack: the scripts know nothing about it; keep the thrust on while the
	// ball is above the bot, close and on its side
	if (mMatch->abilities().active(mSide, Ability::JETPACK))
	{
		const Vector2 ball = mMatch->getBallPosition(), blob = mMatch->getBlobPosition(mSide);
		const bool ownHalf = mSide == LEFT_PLAYER ? ball.x < NET_POSITION_X : ball.x > NET_POSITION_X;
		if (ownHalf && std::fabs(ball.x - blob.x) < 70.f && ball.y < blob.y - 70.f)
			wantjump = true;
	}

	int stacksize = lua_gettop(mState);
	if (stacksize > 0)
	{
		std::cerr << "Warning: Stack messed up!" << std::endl;
		std::cerr << "Element on stack is a ";
		std::cerr << lua_typename(mState, -1) << std::endl;
		lua_pop(mState, stacksize);
	}

	if (mStartTime + mWaitTime > SDL_GetTicks() && serving)
		return {};

	if(!mMatch->getBallActive())
	{
		if(!serving || mDifficulty < 15) {
			mRoundStepCounter = 0;
			setInputDelay(0);
		}
	}
	else
	{
		mRoundStepCounter += 1;
	}

	// whenever the opponent touches the ball, the bot pauses for a short, random amount of time
	// to orient itself. This time depends on the current difficulty level, and increases as the game
	// progresses.
	int opp_touches = state.getHitcount(RIGHT_PLAYER);
	if( opp_touches != mOldOppTouches)
	{
		mOldOppTouches = opp_touches;
		// the number of opponent touches get reset to zero if the bot touches the ball -- ignore these cases
		if(opp_touches != 0)
		{
			int base_difficulty = std::max( 0, 2 * mDifficulty - 30 );
			int max_difficulty = std::min(75, base_difficulty + 2 * getCurrentDifficulty());
			std::uniform_int_distribution<int> dist{base_difficulty, max_difficulty};
			setInputDelay( dist(mRandom) );
		}
	}

	int own_touches = ownTouches;
	// for very easy difficulties, we modify the "perceived" x-coordinate of the bot's blob.
	// This needs to happen whenever the bot's blob touches the ball - if we had it also based
	// on `opp_touches`, then the errors while the ball is on the bot's side would be identical
	// for all its attempts to play the ball, which can look a bit stupid. This way, it is less
	// likely to lead directly to a point for the player, but still takes the "speed" out of the
	// bot's game.
	if(own_touches != mOldOwnTouches) {
		mOldOwnTouches = own_touches;
		// Note that this shift is one-sided, making the bot think it is closer to the wall than
		// it really is. This will result in it standing further to the net in reality, and being
		// less likely to play aggressive.
		std::uniform_int_distribution<int> dice{0, 100};
		if( dice(mRandom) < (mDifficulty - 15) * 8 ) {   // the state is swapped: the bot is always "left"
			std::uniform_real_distribution<float> error_dist{0.f, BALL_RADIUS};
			mBlobPosError = -error_dist( mRandom );
		} else {
			mBlobPosError = 0;
		}
	}

	// check if the x-velocity of the ball has changed. This only happens when the ball collides with something.
	// as this results in a change of trajectory of the ball, this is a relatively natural place for the bot to
	// change its estimated position and start moving the blob.
	// important: get the actual speed, not the simulated one. Otherwise, applying the error would trigger this condition
	// immediately again.
	float bv_x = mMatch->getBallVelocity().x;
	if(bv_x != mOldBallVx) {
		mOldBallVx = bv_x;
		// don't apply an error after every collision -- results in very jittery bot.
		// instead, only do this in a fraction of the cases, up to 25% for very easy.
		std::uniform_int_distribution<int> dist{0, 100};
		if( dist( mRandom ) < mDifficulty ) {
			// generate a random amount, and random duration, for the error effect.
			float amount = std::min(25, getCurrentDifficulty()) / 50.f + std::max(0, mDifficulty - 5) / 25.f;
			int err_time = 25 + mDifficulty + std::min(75, getCurrentDifficulty());
			setBallError(err_time, amount);
		}
	}

	// skill layer: frozen after a touch of the opponent, slower moves
	if (mSkill < 100)
	{
		const float weakness = 1.f - mSkill / 100.f;
		std::uniform_real_distribution<float> unit(0.f, 1.f);
		if (mSkillFreeze > 0)
		{
			--mSkillFreeze;
			wantleft = wantright = wantjump = false;
		}
		else if (wantleft != wantright)
		{
			// slower, but evenly (no random stutter): up to 30 % fewer steps
			mSkillMoveAcc += 1.f - 0.3f * weakness;
			if (mSkillMoveAcc >= 1.f)
				mSkillMoveAcc -= 1.f;
			else
				wantleft = wantright = false;
		}
	}

	// surprised by a fast ball: no move yet
	if (mFastFreeze > 0)
	{
		--mFastFreeze;
		wantleft = wantright = wantjump = false;
	}

	PlayerInputAbs raw_input{wantleft, wantright, wantjump};
	if(mSide == RIGHT_PLAYER) {
		raw_input.swapSides();
	}
	return raw_input;
}

void ScriptedInputSource::setInputDelay(int delay)
{
	if(delay <= 0)
	{
		delay = 0;
	} else {
		delay = std::max(delay, mReactionTime);
	}

	mReactionTime = delay;
}

int ScriptedInputSource::getCurrentDifficulty() const
{
	int exchange_seconds = mRoundStepCounter / 75;
	float difficulty_effect = std::sqrt( mDifficulty );
	// minimum game time until the bot starts making mistakes:
	// ~5 minutes at highest difficulty, 10 seconds for very easy.
	int min_duration = 300 - static_cast<int>(difficulty_effect * 58);
	int offset_seconds = std::max( 0, exchange_seconds - min_duration );
	int diff_mod = (offset_seconds * mDifficulty) / 25;
	return diff_mod;
}

void ScriptedInputSource::setBallError(int duration, float amount)
{
	mBallPosErrorTimer = duration;
	std::uniform_real_distribution<float> f_dist{};
	float angle = 2 * M_PI * f_dist(mRandom);
	mBallVelError.x = std::sin(angle) * amount;
	mBallVelError.y = std::cos(angle) * amount;
	mBallPosError = mBallVelError * 5;
}

/* ---------------------------------------------------------------------------
   Advanced serve (Serve.h): the scripts know nothing about it (they would
   jump at once and play the ball two or three times), so the bot's own serve
   is played here for every script:
   - HOLD: walk to a spot in the serve zone, choose a power by its level and
     press jump when the gauge gets there (a weaker bot is off by more steps)
   - TOSS: the flight of the toss is known exactly; every place to stand and
     moment to jump is tried with the real physics, and the one whose touch
     goes over the net best for the locked power is played. A weaker bot
     stands and jumps a little off: sometimes the serve is a fault.
   After the touch it stays where it is until the ball is over the net.
   ------------------------------------------------------------------------- */
float ScriptedInputSource::serveSkill() const
{
	float script = 1.f;
	if (mScript.find("reduced") != std::string::npos)
		script = 0.35f;
	else if (mScript.find("com_11") != std::string::npos || mScript.find("axji") != std::string::npos)
		script = 0.65f;
	float s = mSkill / 100.f * (0.75f + 0.25f * script);
	s *= 1.f - std::min(std::max(mDifficulty, 0), 25) / 50.f;   // the old reaction delay
	return std::max(0.f, std::min(1.f, s));
}

PlayerInputAbs ScriptedInputSource::serveInput()
{
	const float dir = mSide == LEFT_PLAYER ? 1.f : -1.f;
	const Vector2 blob = mMatch->getBlobPosition(mSide);
	const float skill = serveSkill();
	std::uniform_real_distribution<float> unit(0.f, 1.f);
	bool left = false, right = false, jump = false;
	auto walkTo = [&](float x)
	{
		if (blob.x < x - 2.5f * mMatch->speedFactor(mSide))
			right = true;
		else if (blob.x > x + 2.5f * mMatch->speedFactor(mSide))
			left = true;
	};

	// what came of the last serve: the rally won or lost (for the choice above)
	if (mServeType >= 0)
	{
		const int own = mMatch->getScore(mSide), opp = mMatch->getScore(mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER);
		if (own != mServeScoreOwn || opp != mServeScoreOpp)
		{
			++mServeTries[mServeType];
			if (own > mServeScoreOwn)
				++mServeWins[mServeType];
			if (mServeWasUnder)
			{
				++mUnderTries;
				if (own > mServeScoreOwn)
					++mUnderWins;
			}
			if (mServeStyleUsed >= 0)
			{
				++mStyleTries[mServeStyleUsed];
				if (own > mServeScoreOwn)
					++mStyleWins[mServeStyleUsed];
				mServeStyleUsed = -1;
			}
			mServeType = -1;
		}
	}

	if (mServeId != mMatch->serveId())
	{
		mServeId = mMatch->serveId();
		mTossPlanned = false;
		// it walks to one, two or three places of its serve zone (a pause at
		// each) before it serves from the last one: harder to read
		mServeSpots.clear();
		const int places = 1 + int(unit(mRandom) * 2.99f);
		for (int k = 0; k < places; ++k)
		{
			const float fromWall = 40.f + (Serve::ZONE_NET - 50.f) * unit(mRandom);   // behind the serve line
			mServeSpots.push_back(mSide == LEFT_PLAYER ? fromWall : RIGHT_PLANE - fromWall);
		}
		mSpotIdx = 0;
		mSpotWait = 0;
		mServeLockStep = -1;
		// which serve: a stronger bot tries the perfect ones more often (float or
		// spike) and hits them more precisely. It learns during the match which
		// serve the opponent returns badly (rallies won per serve type), and it
		// looks where the receiver waits: far back invites the float that dies
		// short, close to the net invites the deep spike
		const PlayerSide opponent = mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		const float fromNet = std::fabs(mMatch->getBlobPosition(opponent).x - NET_POSITION_X);
		float w[3];
		for (int k = 0; k < 3; ++k)
		{
			const float rate = (mServeWins[k] + 1.f) / (mServeTries[k] + 2.f);   // won rallies, smoothed
			w[k] = rate * rate;
		}
		w[Serve::FLOAT] *= fromNet > 230.f ? 1.8f : fromNet < 150.f ? 0.6f : 1.f;
		w[Serve::SPIKE] *= fromNet < 170.f ? 1.8f : 1.f;
		const float tryPerfect = 0.1f + 0.6f * skill;
		float target;
		if (unit(mRandom) < tryPerfect)
		{
			const bool flt = unit(mRandom) * (w[Serve::FLOAT] + w[Serve::SPIKE]) < w[Serve::FLOAT];
			target = flt ? 0.f : 1.f;   // the very ends of the gauge
		}
		else
		{
			// a normal serve: weaker bots soft and safe, stronger ones harder;
			// if the normal serves keep losing, harder still
			const float lose = 1.f - (mServeWins[Serve::NORMAL] + 1.f) / (mServeTries[Serve::NORMAL] + 2.f);
			target = std::min(0.95f, 0.50f + 0.35f * skill + 0.1f * lose + 0.05f * unit(mRandom));
		}
		// how far off the press is (steps): the perfect bands are about 2 steps wide
		const float sigma = 0.2f + 3.f * (1.f - skill);
		if (const char* forced = std::getenv("BV_LOCKTARGET"))   // tests: a fixed power
			target = std::strtof(forced, nullptr);
		mLockTarget = target;
		// how it hits this serve: often a jump serve hit high and flat (a
		// stronger bot more often), else a safe one
		mServeSmash = unit(mRandom) < 0.25f + 0.35f * skill;
		// the top of the gauge may also be played as a skyball: the underhand
		// serve charged to the top, sent far above the screen
		mServeSky = unit(mRandom) < 0.4f;
		if (const char* forced = std::getenv("BV_SKYBALL"))   // tests: 1 always, 0 never
			mServeSky = forced[0] == '1';
		// training (receive): the serve the player asked to practise against
		const DuelMatch::ForcedServe forcedServe = mMatch->forcedServe();
		if (forcedServe == DuelMatch::FORCE_FLOAT || forcedServe == DuelMatch::FORCE_SPIKE)
		{
			target = forcedServe == DuelMatch::FORCE_FLOAT ? 0.f : 1.f;
			mLockTarget = target;
			mServeSky = false;
		}
		else if (forcedServe == DuelMatch::FORCE_SKYBALL)
		{
			target = mLockTarget = 1.f;
			mServeSky = true;
		}
		else if (forcedServe == DuelMatch::FORCE_UNDER && target >= 1.f - Serve::PERFECT)
			target = mLockTarget = 0.7f;   // the lob, never the skyball by chance
		// a smash goes down only from close enough to the net: the spike is
		// served from the front of the serve zone
		if (target >= 1.f - Serve::PERFECT && !mServeSky && !mServeSpots.empty())
		{
			const float fromWall = Serve::ZONE_NET - 30.f + 28.f * unit(mRandom);   // at the serve line
			mServeSpots.back() = mSide == LEFT_PLAYER ? fromWall : RIGHT_PLANE - fromWall;
		}
		if (const char* forced = std::getenv("BV_SERVESPOT"))   // tests: serve from this far off the own back wall
			if (!mServeSpots.empty())
			{
				const float fromWall = std::strtof(forced, nullptr);
				mServeSpots.back() = mSide == LEFT_PLAYER ? fromWall : RIGHT_PLANE - fromWall;
			}
		mLockSigma = sigma;
		// the arrow: ahead for a jump serve or a spike, behind now and then
		// (more time under the ball), else straight; a weaker bot sometimes
		// plays it safe from below
		const float r = unit(mRandom);
		mServeUnder = r < 0.08f * (1.f - skill) + 0.02f;   // from below, the lob
		// a script that plays its own powers (darkself.lua) is a player, not a
		// machine: now and then the soft serve from below, to surprise. More
		// often against a receiver waiting far back (the lob dies short) and
		// while it works; less after it has lost its rallies
		if (mScriptPowers && !mServeUnder && forcedServe == DuelMatch::FORCE_NONE)
		{
			const float rate = (mUnderWins + 1.f) / (mUnderTries + 2.f);
			const float chance = (0.1f + (fromNet > 200.f ? 0.1f : 0.f)) * (0.5f + rate);
			if (unit(mRandom) < chance)
			{
				mServeUnder = true;
				if (target >= 1.f - Serve::PERFECT)
					target = mLockTarget = 0.7f;   // the lob (the skyball has its own draw above)
			}
		}
		if (target <= Serve::PERFECT)
			mAimTarget = -0.1f + 0.2f * unit(mRandom);   // the float: a low toss, straight (no time to chase it)
		else if (mServeSmash || target >= 1.f - Serve::PERFECT)
			// ahead, but inside the safe lean (Serve::TOSS_SAFE_AIM): beyond it the
			// toss runs to the net, out of reach of a server behind its line
			mAimTarget = 0.3f + 0.08f * unit(mRandom);
		else if (r < 0.3f)
			mAimTarget = -0.3f - 0.4f * unit(mRandom);
		else
			mAimTarget = -0.15f + 0.3f * unit(mRandom);
		if (target >= 1.f - Serve::PERFECT && mServeSky)
			mServeUnder = true;   // the skyball: from below, charged to the top
		if (forcedServe == DuelMatch::FORCE_UNDER || forcedServe == DuelMatch::FORCE_SKYBALL)
			mServeUnder = true;
		else if (forcedServe != DuelMatch::FORCE_NONE)
			mServeUnder = false;
		if (const char* forced = std::getenv("BV_UNDER"))   // tests: 1 always from below, 0 never
			mServeUnder = forced[0] == '1';
		// a script that plays its own powers (darkself.lua): a normal serve is not
		// always the same lob from the serve line. A jump serve hit flat or down
		// off a toss ahead, a low toss driven tight over the net, or a serve from
		// deep in its zone; which ones, it learns from the rallies they won
		mServeStyle = SV_CLASSIC;
		if (mScriptPowers && !mServeUnder && forcedServe == DuelMatch::FORCE_NONE && Serve::type(target) == Serve::NORMAL
		    && !std::getenv("BV_LOCKTARGET") && !std::getenv("BV_AIMTARGET"))
		{
			const float base[SV_COUNT] = {0.22f, 0.32f, 0.26f, 0.2f};
			float w[SV_COUNT], total = 0.f;
			for (int k = 0; k < SV_COUNT; ++k)
			{
				const float rate = (mStyleWins[k] + 1.f) / (mStyleTries[k] + 2.f);
				w[k] = base[k] * (0.4f + 1.2f * rate);
				total += w[k];
			}
			float r = unit(mRandom) * total;
			int style = 0;
			while (style < SV_COUNT - 1 && r >= w[style])
				r -= w[style++];
			if (const char* forced = std::getenv("BV_SERVESTYLE"))   // tests: 0 classic .. 3 deep
				style = std::max(0, std::min(SV_COUNT - 1, std::atoi(forced)));
			mServeStyle = style;
			auto spot = [&](float fromWall) { return mSide == LEFT_PLAYER ? fromWall : RIGHT_PLANE - fromWall; };
			switch (style)
			{
			case SV_JUMP:
				// a high toss ahead, met at the top of a jump with a run-up
				target = 0.55f + 0.3f * unit(mRandom);
				mAimTarget = 0.18f + 0.2f * unit(mRandom);
				mServeSpots.back() = spot(55.f + 45.f * unit(mRandom));
				break;
			case SV_DRIVE:
				// a low toss, quick: a tight ball just over the net
				target = 0.1f + 0.25f * unit(mRandom);
				mAimTarget = -0.05f + 0.2f * unit(mRandom);
				mServeSpots.back() = spot(45.f + 60.f * unit(mRandom));
				break;
			case SV_DEEP:
				// from the back of the zone, the toss straight up (no walk to the line)
				target = 0.35f + 0.45f * unit(mRandom);
				mAimTarget = -0.12f + 0.14f * unit(mRandom);
				mServeSpots.back() = spot(15.f + 25.f * unit(mRandom));
				mServeDeepDrive = unit(mRandom) < 0.6f;
				break;
			default:
				break;
			}
			mLockTarget = target;
			if (style != SV_CLASSIC)
				mServeSmash = false;
			// where it should come down: mostly deep, now and then short
			mServeWant = NET_POSITION_X + dir * (unit(mRandom) < 0.25f ? 110.f + 60.f * unit(mRandom) : 230.f + 120.f * unit(mRandom));
		}
		if (mServeUnder)
		{
			// from below the arrow is the direction the ball leaves the hands in
			// (from where it serves). The skyball: down 140 .. 250 px past the
			// net, the arrow leaning as far as that is (the air moves it a
			// little more). The lob: a middle power (not the skyball by chance),
			// the arrow whose flight goes over and lands nearest the spot it wants
			const float spot = mServeSpots.empty() ? blob.x : mServeSpots.back();
			const Vector2 from = DuelMatch::underPosition(mSide, spot, Serve::UNDER_HIT_FWD, Serve::UNDER_HIT_DOWN);
			if (target >= 1.f - Serve::PERFECT && mServeSky)
			{
				const float past = 140.f + 110.f * unit(mRandom);
				const float length = (NET_POSITION_X + dir * past - from.x) * dir;
				mAimTarget = std::max(-1.f, std::min(1.f, length / (Serve::SKY_PER_RAD * Serve::ARROW_ARC)));
			}
			else
			{
				// the soft underhand ball gets over only with the right lean and
				// strength: the pair (never the top of the gauge) whose flight goes
				// over with the most room around it, near the spot it wants
				const float want = NET_POSITION_X + dir * (150.f + 120.f * unit(mRandom));
				float bestCost = 1e9f;
				mAimTarget = 0.3f;
				mLockTarget = 0.6f;
				auto clean = [&](float power, float a) {
					return DuelMatch::serveLands(mSide, from, DuelMatch::underVelocity(mSide, power, a), 1.f, 0);
				};
				for (int k = 0; k <= 10; ++k)
				for (int n = 0; n <= 60; ++n)
				{
					const float power = 0.4f + 0.05f * k;   // 0.4 .. 0.9
					const float a = -1.f + n / 30.f;
					if (!clean(power, a))
						continue;   // the net, a wall, the own court
					// room: the neighbours (one arrow step, a little gauge) go over too
					const int room = clean(power, a - 1.f / 30.f) + clean(power, a + 1.f / 30.f) +
					                 clean(power - 0.05f, a) + clean(power + 0.05f, a);
					Vector2 b = from, v = DuelMatch::underVelocity(mSide, power, a);
					for (int t = 0; t < 400 && b.y + BALL_RADIUS < GROUND_PLANE_HEIGHT_MAX; ++t)
					{
						b += Vector2(0, 0.5f * BALL_GRAVITATION) + v;
						v.y += BALL_GRAVITATION;
					}
					const float cost = std::fabs(b.x - want) + 60.f * (4 - room);
					if (cost < bestCost)
					{
						bestCost = cost;
						mAimTarget = a;
						mLockTarget = power;
					}
				}
			}
		}
		if (const char* forced = std::getenv("BV_AIMTARGET"))   // tests: a fixed arrow
			mAimTarget = std::strtof(forced, nullptr);
		if (const char* forced = std::getenv("BV_UNDERPOWER"))   // tests: a fixed power from below
			if (mServeUnder)
				mLockTarget = std::strtof(forced, nullptr);
		mReleaseStep = -1;
	}

	// at its last place and after a breath: the step where the arrow is
	// nearest to the one it wants
	if (mMatch->servePhase() == Serve::HOLD && mServeLockStep < 0 && mSpotIdx >= (int)mServeSpots.size())
	{
		const int from = mMatch->serveStep() + 8 + (int)(18 * unit(mRandom));
		int best = from;
		float bestErr = 3.f;
		for (int n = from; n < from + Serve::AIM_PERIOD; ++n)
		{
			const float e = std::fabs(Serve::aim(n) - mAimTarget);
			if (e < bestErr)
			{
				bestErr = e;
				best = n;
			}
		}
		std::normal_distribution<float> err(0.f, 1.f + 3.f * (1.f - skill));
		mServeLockStep = std::max(from, best + (int)std::lround(err(mRandom)));
	}
	// holding: the release where the gauge is nearest to the power it wants
	if ((mMatch->servePhase() == Serve::CHARGE || mMatch->servePhase() == Serve::LOCK) && mReleaseStep < 0)
	{
		const int from = mMatch->serveChargeStep() + 2;
		int best = from;
		float bestErr = 2.f;
		for (int n = from; n < from + Serve::GAUGE_PERIOD; ++n)
		{
			const float e = std::fabs(Serve::charge(n) - mLockTarget);
			if (e < bestErr)
			{
				bestErr = e;
				best = n;
			}
		}
		std::normal_distribution<float> err(0.f, mLockSigma);
		mReleaseStep = std::max(from, best + (int)std::lround(err(mRandom)));
	}

	switch (mMatch->servePhase())
	{
	case Serve::HOLD:
		if (mSpotIdx < (int)mServeSpots.size())
		{
			const float spot = mServeSpots[mSpotIdx];
			if (std::fabs(blob.x - spot) > 2.5f * mMatch->speedFactor(mSide))
				walkTo(spot);
			else if (mSpotWait == 0)
				mSpotWait = 6 + int(16 * unit(mRandom));   // a pause there
			else if (--mSpotWait == 0)
				++mSpotIdx;
		}
		jump = mServeLockStep >= 0 && mMatch->serveStep() >= mServeLockStep;
		// from below: the power button first (it switches the underhand serve on)
		if (mServeUnder && !mMatch->serveUnderChosen() && mMatch->serveStep() > 2)
			return PlayerInputAbs(false, false, false, 1);
		break;
	case Serve::CHARGE:
	case Serve::LOCK:
		jump = mReleaseStep < 0 || mMatch->serveChargeStep() < mReleaseStep;   // held until the release
		break;
	case Serve::TOSS:
		if (mMatch->serveHit())
			break;   // one touch: nothing more until the ball is over
		if (!mTossPlanned)
		{
			planToss();
			// remember the serve to learn from its rally
			mServeType = Serve::type(mMatch->servePower());
			mServeWasUnder = mServeUnder;
			mServeStyleUsed = mScriptPowers && !mServeUnder && mServeType == Serve::NORMAL ? mServeStyle : -1;
			mServeScoreOwn = mMatch->getScore(mSide);
			mServeScoreOpp = mMatch->getScore(mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER);
		}
		walkTo(mTossX);
		jump = mTossJumpStep >= 0 && mMatch->serveStep() >= mTossJumpStep;
		break;
	default:
		break;
	}
	(void)dir;
	return PlayerInputAbs(left, right, jump);
}

bool ScriptedInputSource::receiveAssist(float& targetX) const
{
	const PlayerSide other = mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	if (!mMatch->receiveLimited(mSide) || !mMatch->getBallActive() || mMatch->getBallDown() || mMatch->getTouches(mSide) > 0)
		return false;
	if (mMatch->server() == other && !mMatch->serveHit())
		return false;   // not served yet
	const float own = mSide == RIGHT_PLAYER ? 1.f : -1.f;   // towards the own back wall
	// where the ball comes down to the head of the blob standing (a dig, no
	// jump needed): with the lower jump a ball higher up is out of reach, and
	// a hard serve off the back wall comes back too fast to chase
	const float size = mMatch->blobSize(mSide);
	const float headTop = GROUND_PLANE_HEIGHT_MAX - size * 90.f;
	const float reachY = headTop - BALL_RADIUS - 20.f;
	const float ts = mMatch->ballTimeScale();
	const float g = BALL_GRAVITATION * mMatch->getBallGravity() * ts * ts;
	Vector2 b = mMatch->getBallPosition();
	Vector2 v = mMatch->getBallVelocity() * ts;
	// a skyball falls no faster than the air lets it (DuelMatch::skyFallStep)
	const float fallMax = mMatch->skyFalling() ? Serve::SKY_FALL_MAX * ts : 1e9f;
	int t = 0;
	for (t = 1; t <= 300; ++t)
	{
		b += Vector2(0, 0.5f * g) + v;
		v.y = std::min(v.y + g, fallMax);
		if (b.x - BALL_RADIUS < LEFT_PLANE && v.x < 0.f)
		{
			b.x = LEFT_PLANE + BALL_RADIUS;
			v.x = -v.x;
		}
		if (b.x + BALL_RADIUS > RIGHT_PLANE && v.x > 0.f)
		{
			b.x = RIGHT_PLANE - BALL_RADIUS;
			v.x = -v.x;
		}
		const bool ownHalf = (b.x - NET_POSITION_X) * own > BALL_RADIUS;
		if ((ownHalf && b.y >= reachY) || b.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
			break;
	}
	// close by now: the script plays it
	if (t <= 8 || (b.x - NET_POSITION_X) * own <= 0.f)
		return false;
	// a little behind where it comes low: the front of the head sends it on
	const float lo = mSide == LEFT_PLAYER ? LEFT_PLANE + BLOBBY_LOWER_RADIUS : NET_POSITION_X + NET_RADIUS + BLOBBY_LOWER_RADIUS;
	const float hi = mSide == LEFT_PLAYER ? NET_POSITION_X - NET_RADIUS - BLOBBY_LOWER_RADIUS : RIGHT_PLANE - BLOBBY_LOWER_RADIUS;
	targetX = std::max(lo, std::min(hi, b.x + own * 12.f));
	return true;
}

void ScriptedInputSource::planToss()
{
	mTossPlanned = true;
	const float dir = mSide == LEFT_PLAYER ? 1.f : -1.f;
	const Vector2 ball0 = mMatch->getBallPosition(), vel0 = mMatch->getBallVelocity();
	const Vector2 blob0 = mMatch->getBlobPosition(mSide);
	const float blobVy0 = mMatch->getBlobVelocity(mSide).y;
	const int now = mMatch->serveStep();
	const float power = mMatch->servePower();
	// half of the field the blob can stand in
	const float lo = mSide == LEFT_PLAYER ? LEFT_PLANE : NET_POSITION_X + NET_RADIUS + BLOBBY_LOWER_RADIUS;
	const float hi = mSide == LEFT_PLAYER ? NET_POSITION_X - NET_RADIUS - BLOBBY_LOWER_RADIUS : RIGHT_PLANE;
	// where it should come down: near the net for a float, deep for a spike
	const float landTarget = NET_POSITION_X + dir * (90.f + 230.f * power);
	const float zone = mSide == LEFT_PLAYER ? Serve::ZONE_NET : RIGHT_PLANE - Serve::ZONE_NET;
	const Vector2 netTop(NET_POSITION_X, NET_SPHERE_POSITION);
	// tests (matchbench --deep): as deep as it goes, off the back wall too,
	// like a human hitting hard at the opponent's back corner
	const bool deep = std::getenv("BV_SERVEDEEP") != nullptr;
	// the driven styles of darkself.lua: at the classic hit's speed a flat
	// ball lands in only off the receiver's back wall (fair: it comes down in
	// that half). Allowed for them, as for a human driving it hard
	const bool styledDrive = Serve::type(power) == Serve::NORMAL
	    && (mServeStyle == SV_JUMP || mServeStyle == SV_DRIVE || (mServeStyle == SV_DEEP && mServeDeepDrive));
	const bool wallOk = deep || styledDrive;

	// the toss may lean: look around where it comes back down, not where it left
	const float tossFlight = vel0.y < 0.f ? 2.f * -vel0.y / BALL_GRAVITATION : 0.f;
	const float around = ball0.x + vel0.x * tossFlight * 0.85f;
	bool found = false;
	float bestCost = 1e9f, bestX = around - dir * 10.f;   // (nothing better: just under it)
	int bestJump = -1;
	for (float off = -70.f; off <= 70.f; off += 2.f)
	{
		const float T = std::max(lo, std::min(hi, around + off));
		for (int j = -1; j <= 100; ++j)
		{
			// the blob and the ball step by step, as PhysicWorld::step does
			Vector2 b = ball0, bv = vel0;
			float x = blob0.x, y = blob0.y, vy = blobVy0;
			bool contact = false;
			Serve::Hit hit;
			float contactVy = 0.f;   // the blob's vertical speed at the touch (< 0: still rising)
			bool contactAir = false;
			float contactY = GROUND_PLANE_HEIGHT;
			bool leapt = false;
			for (int i = 1; i <= 140 && !contact; ++i)
			{
				const bool up = j >= 0 && i - 1 >= j;
				// the serve line (DuelMatch::serveInput): on the ground the blob
				// stays behind it, in the air it may fly over it, down beyond it
				// before the touch is a fault
				const bool grounded = y >= GROUND_PLANE_HEIGHT - 0.5f;
				const float beyond = (x - zone) * dir;
				if (!grounded)
					leapt = true;
				else if (leapt && beyond > 0.5f)
					break;   // landed over the line: a fault, no plan
				else
					leapt = false;
				float g = GRAVITATION;
				if (up)
				{
					if (y >= GROUND_PLANE_HEIGHT)
						vy = BLOBBY_JUMP_ACCELERATION;
					g -= BLOBBY_JUMP_BUFFER;
				}
				const float xBefore = x;
				const float stride = BLOBBY_SPEED * mMatch->speedFactor(mSide);   // (the super blob: longer)
				const bool stopped = grounded && beyond > -stride;   // no step forward over the line
				if (grounded && beyond > 0.f)
					x -= dir * stride;
				else if (x < T - 2.5f * stride / BLOBBY_SPEED && !(stopped && dir > 0.f))
					x += stride;
				else if (x > T + 2.5f * stride / BLOBBY_SPEED && !(stopped && dir < 0.f))
					x -= stride;
				x = std::max(lo, std::min(hi, x));
				hit.runup = (x - xBefore) * dir;
				y += 0.5f * g + vy;
				vy += g;
				if (y > GROUND_PLANE_HEIGHT)
				{
					y = GROUND_PLANE_HEIGHT;
					vy = 0.f;
				}
				b += Vector2(0, 0.5f * BALL_GRAVITATION) + bv;
				bv.y += BALL_GRAVITATION;
				if (b.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
					break;
				// the toss leaves the head untouched (DuelMatch: TOSS_IGNORE steps,
				// and the ball still resting on it): no contact in the first steps
				if (now + i < Serve::TOSS_IGNORE + 4)
					continue;
				// ... nor while it rises past the head (DuelMatch::serveInput)
				if (now + i < 40 && Serve::tossPassing(b.y, bv.y, GROUND_PLANE_HEIGHT - BLOBBY_UPPER_SPHERE - BLOBBY_UPPER_RADIUS))
					continue;
				Vector2 centre;
				const Vector2 bottom(x, y + BLOBBY_LOWER_SPHERE), top(x, y - BLOBBY_UPPER_SPHERE);
				if ((b - bottom).length() < BALL_RADIUS + BLOBBY_LOWER_RADIUS)
					centre = bottom;
				else if ((b - top).length() < BALL_RADIUS + BLOBBY_UPPER_RADIUS)
					centre = top;
				else
					continue;
				contact = true;
				hit.fall = bv.y;
				hit.lift = GROUND_PLANE_HEIGHT - y;
				hit.dx = (b.x - x) * dir;
				contactVy = vy;
				contactAir = y < GROUND_PLANE_HEIGHT - 1.f;
				contactY = y;
				bv = (b - centre).normalise().scale(BALL_COLLISION_VELOCITY);
				b += bv;
			}
			if (!contact)
				continue;
			// a touch too close to the net is a fault (DuelMatch::serveTouched)
			if (std::max((b.x - bv.x - NET_POSITION_X) * dir, (b.x - NET_POSITION_X) * dir) > -(BALL_RADIUS + NET_RADIUS + 4.f + 12.f))
				continue;
			// the serve's flight: over the net with room, down in the other half
			// (a spike must be hit with the front of the head: the touch itself
			// already forward and not upwards, or it is only a lob)
			const float touchAim = std::atan2(bv.y, bv.x * dir);   // negative = up
			float shotGravity = 1.f;
			bv = DuelMatch::serveShot(mSide, power, b, bv, shotGravity, !contactAir, hit);
			const Vector2 bvOut = bv;
			const float g = BALL_GRAVITATION * shotGravity;
			float clearance = 1e9f;
			bool ok = false;
			float land = 0.f;
			int steps = 300;
			bool wall = false;
			for (int t = 0; t < 300; ++t)
			{
				b += Vector2(0, 0.5f * g) + bv;
				bv.y += g;
				if (b.x - BALL_RADIUS < LEFT_PLANE || b.x + BALL_RADIUS > RIGHT_PLANE)
				{
					if (!wallOk || wall)
						break;   // a wall: not a clean serve
					wall = true;
					bv.x = -bv.x;
					b.x = b.x < NET_POSITION_X ? LEFT_PLANE + BALL_RADIUS : RIGHT_PLANE - BALL_RADIUS;
				}
				if (std::fabs(b.x - NET_POSITION_X) < 80.f)
				{
					const float d = (b - netTop).length() - BALL_RADIUS - NET_RADIUS;
					const float side = std::fabs(b.x - NET_POSITION_X) - BALL_RADIUS - NET_RADIUS;
					clearance = std::min(clearance, b.y > NET_SPHERE_POSITION ? side : d);
				}
				if (b.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
				{
					land = b.x;
					steps = t + 1;
					ok = (b.x - NET_POSITION_X) * dir > BALL_RADIUS;
					break;
				}
			}
			// room over the net, and not near the back wall (a bounce back is out)
			const float fromWall = dir > 0.f ? RIGHT_PLANE - land : land - LEFT_PLANE;
			if (!ok || clearance < (Serve::type(power) == Serve::SPIKE ? 6.f : 16.f) || (!wallOk && fromWall < BALL_RADIUS + 45.f))
				continue;
			// a strong serve: from a jump, quick and deep; a float: high and
			// deep-looking (it breaks by itself); else near the power's spot
			float cost;
			const bool drive = styledDrive;
			if (deep)
				cost = (wall ? -100.f : fromWall) + 0.2f * std::max(0.f, 40.f - clearance);
			else if (drive)
			{
				// driven (the styles of darkself.lua): the flattest line that gets
				// over with room, quick, down near where it wants it. The jump
				// serve met high in the air (on the way up or at the top)
				const float outAim = std::atan2(bvOut.y, bvOut.x * dir);   // negative = up
				cost = 2.f * steps + 260.f * std::max(0.f, -outAim - 0.12f) + 0.12f * std::fabs(land - mServeWant)
				     + 1.5f * std::max(0.f, 24.f - clearance);
				if (mServeStyle == SV_JUMP)
					cost += (contactAir ? 0.f : 400.f) + (contactVy > 1.f ? 200.f : 0.f)
					      + 1.5f * std::max(0.f, 0.75f * BLOBBY_MAX_JUMP_HEIGHT - (GROUND_PLANE_HEIGHT - contactY));
			}
			else if (mServeStyle == SV_DEEP && Serve::type(power) == Serve::NORMAL)
				// the deep lob: high, down where it wants it
				cost = std::fabs(land - mServeWant) + (contactVy > 1.f ? 40.f : 0.f);
			else if (Serve::type(power) == Serve::FLOAT)
				cost = std::fabs(land - (NET_POSITION_X + dir * 260.f));
			else if (mServeSmash && Serve::type(power) == Serve::NORMAL)
				// a jump serve at any power: the ball met with the head near the top
				// of the jump (on the way up or at the top, not coming down); the
				// toss falls straight, so the touch goes forward and a little up
				cost = 0.15f * std::fabs(land - landTarget) + (contactAir ? 0.f : 500.f)
				     + (contactVy > 1.f ? 300.f : 0.f)
				     + 3.f * std::max(0.f, 0.8f * BLOBBY_MAX_JUMP_HEIGHT - (GROUND_PLANE_HEIGHT - contactY))
				     + 150.f * std::max(0.f, -touchAim - 1.1f);
			else if (power > 0.6f || Serve::type(power) == Serve::SPIKE)
				cost = 3.f * steps + 0.4f * std::fabs(land - (NET_POSITION_X + dir * 300.f)) + (j < 0 ? 120.f : 0.f)
				     + (contactVy > 1.f ? 250.f : 0.f)   // met on the way down: a lob
				     + (Serve::type(power) == Serve::SPIKE ? 400.f * std::max(0.f, -touchAim - 0.2f) : 0.f)
				     + (Serve::type(power) == Serve::SPIKE && bvOut.y < 0.f ? 2000.f : 0.f);   // a spike that does not go down: a dumb lob
			else
				// the safe one: low, from the ground or a small jump (the other
				// choice of the serve, against the jump serve above)
				cost = std::fabs(land - landTarget) + 0.6f * (GROUND_PLANE_HEIGHT - contactY);
			if (!drive)
				cost += 2.f * std::max(0.f, 40.f - clearance);
			if (cost < bestCost)
			{
				found = true;
				bestCost = cost;
				bestX = T;
				bestJump = j;
			}
		}
	}
	// a weaker bot stands and jumps a little off
	const float weakness = 1.f - serveSkill();
	std::normal_distribution<float> offErr(0.f, 2.f + 3.f * weakness);
	std::normal_distribution<float> jumpErr(0.f, 0.3f + 0.5f * weakness);
	mTossX = std::max(lo, std::min(hi, bestX + offErr(mRandom)));
	mTossJumpStep = bestJump >= 0 ? now + std::max(0, bestJump + (int)std::lround(jumpErr(mRandom))) : -1;
	(void)found;
}

/* What came of the super smashes (scripts that play their own powers): a
   smash taken back by the opponent at the net, at once, was blocked. The bot
   remembers it (and forgets slowly when its smashes get through): the more
   it was blocked, the more often it plays the shadow's set as a soft ball
   over the blocker instead (lastTouchInput). The script reads it too
   (__SMASH_BLOCKED): fewer three-touch plans with the shadow. */
void ScriptedInputSource::watchSmash()
{
	const bool armed = mMatch->superSmashArmed(mSide);
	const PlayerSide other = mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	const float dir = mSide == LEFT_PLAYER ? 1.f : -1.f;
	const Vector2 ball = mMatch->getBallPosition();
	if (mSmashWasArmed && !armed && mMatch->getBallActive() && !mMatch->getBallDown()
	    && mMatch->getBallVelocity().x * dir > 0.f && !mLtSoft)
		mSmashWatch = 45;   // the smash went off: watch what the other one does with it
	mSmashWasArmed = armed;
	if (mSmashWatch > 0)
	{
		--mSmashWatch;
		if (mMatch->getTouches(other) > 0)
		{
			if (std::fabs(ball.x - NET_POSITION_X) < 90.f)
				mSmashBlocked = std::min(4.f, mSmashBlocked + 1.f);
			else
				mSmashBlocked = std::max(0.f, mSmashBlocked - 0.25f);   // dug from the back
			mSmashWatch = 0;
		}
		else if (mMatch->getBallDown() || !mMatch->getBallActive() || mSmashWatch == 0)
		{
			mSmashBlocked = std::max(0.f, mSmashBlocked - 0.5f);   // it got through
			mSmashWatch = 0;
		}
	}
	setLuaGlobal("__SMASH_BLOCKED", mSmashBlocked);
}

bool ScriptedInputSource::lastTouchInput(PlayerInputAbs& out)
{
	const AbilityState& ab = mMatch->abilities();
	const float dir = mSide == LEFT_PLAYER ? 1.f : -1.f;   // towards the net
	const Vector2 ball = mMatch->getBallPosition();
	const int touches = mMatch->getTouches(mSide);
	const bool ownHalf = (ball.x - NET_POSITION_X) * dir < 0.f;
	// extra touches running: the script counts touches without them
	const int extra = ab.enabled() ? ab.extraTouches(mSide) : 0;
	// the other bots: only with a power shot armed, to set the ball up for it
	const bool powerSetup = !mScriptPowers && ab.enabled() && ab.active(mSide, Ability::POWER_SHOT);
	if ((!mScriptPowers && !powerSetup) || !ownHalf || !mMatch->getBallActive() || mMatch->getBallDown()
	    || mMatch->server() != NO_PLAYER
	    || std::getenv("BV_NOLASTTOUCH"))
	{
		mLtKey = -1;
		return false;
	}
	// the script asked for a set on this touch (darkself.lua: __PLAN_SET is the
	// touch it chose a set for): its own model often sent it over instead
	bool wantSet = false;
	const int scriptTouches = std::max(0, touches - extra);   // as the script counts them
	if (powerSetup)
		wantSet = scriptTouches < 2;   // a power shot armed: the set for it, then the attack
	else if (scriptTouches < 2)
	{
		lua_getglobal(mState, "__PLAN_SET");
		wantSet = lua_type(mState, -1) == LUA_TNUMBER && (int)lua_tointeger(mState, -1) == scriptTouches;
		lua_pop(mState, 1);
	}
	// a smash armed: the shadow's set (the third touch) or a power shot (any)
	const bool smash = (mMatch->superSmashArmed(mSide) && touches == 2)
	    || (ab.enabled() && ab.active(mSide, Ability::POWER_SHOT));
	// the last touch it has: the third, or the last of the extra touches
	// (the touches beyond the third are given back: the count stays at 3 and
	// the extra ones go down); none left: it must not touch the ball at all
	const int allowed = 3 + extra;
	const bool lastOne = touches == allowed - 1;
	if (touches >= allowed)
	{
		mLtKey = -1;
		return false;
	}
	if (!lastOne && !wantSet && !smash)
	{
		mLtKey = -1;
		return false;
	}
	// a new ball (the touch) or a new flight (a wall, the net): a new plan
	const float vx = mMatch->getBallVelocity().x;
	const int key = touches * 4 + (wantSet ? 1 : 0) + (smash ? 2 : 0);
	if (mLtKey != key || vx != mLtVx)
	{
		const bool shadowSmash = smash && mMatch->superSmashArmed(mSide) && touches == 2;
		if (mLtKey != key)
		{
			// the shadow's set: how to finish it this time. A smash most of the
			// time, but the other one learns: standing at the net to block it
			// (and having blocked it before) invites a soft ball over its head,
			// down behind it, with no smash at all; far from the net, now and
			// then a soft ball short, in front of it
			std::uniform_real_distribution<float> unit(0.f, 1.f);
			mLtSoftRoll = unit(mRandom);
		}
		mLtSoft = false;
		mLtDeep = false;
		if (shadowSmash)
		{
			const PlayerSide other = mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
			const bool blocker = std::fabs(mMatch->getBlobPosition(other).x - NET_POSITION_X) < 130.f;
			float chance = blocker ? std::min(0.7f, 0.22f + 0.16f * mSmashBlocked) : 0.08f;
			// it waited deep for the set (teamInput) and the set comes down
			// there: it plays it from back there (it does not run under the set
			// to the net). A smash from deep most of the time, now and then a
			// lob (or, when no smash lands in, a ball driven over). Read again
			// on every flight: the shadow's set changes the ball after its touch
			if (mScriptPowers && mTeamPlan == WITH_MATE && mAttackSpot > 140.f)
			{
				const float ts = mMatch->ballTimeScale();
				const float g = BALL_GRAVITATION * mMatch->getBallGravity() * ts * ts;
				const float smashY = GROUND_PLANE_HEIGHT - BLOBBY_UPPER_SPHERE - BLOBBY_UPPER_RADIUS - BALL_RADIUS - 150.f;
				Vector2 b = ball, v = mMatch->getBallVelocity() * ts;
				for (int i = 0; i < 250 && !(v.y > 0.f && b.y >= smashY); ++i)
				{
					b += Vector2(0, 0.5f * g) + v;
					v.y += g;
				}
				mLtDeep = std::fabs(b.x - NET_POSITION_X) > 140.f;
			}
			if (mLtDeep)
				chance = blocker ? 0.45f : 0.3f;
			mLtSoft = mLtSoftRoll < chance;
			if (const char* forced = std::getenv("BV_SOFT"))   // tests: 1 always the soft ball, 0 never
				mLtSoft = forced[0] == '1';
		}
		mLtKey = key;
		mLtVx = vx;
		mLtFound = false;
		if (smash && mLtSoft)
			planLastTouch(LT_SOFT);
		if (smash && !mLtFound)
			planLastTouch(LT_SMASH);
		if (!mLtFound && lastOne)
			planLastTouch(LT_OVER);
		if (!mLtFound && wantSet)
			planLastTouch(LT_SET);
	}
	if (!mLtFound)
		return false;
	const float x = mMatch->getBlobPosition(mSide).x;
	const bool left = x > mLtX + 2.5f * mMatch->speedFactor(mSide), right = x < mLtX - 2.5f * mMatch->speedFactor(mSide);
	const bool jump = mLtJump >= 0 && mLtStep >= mLtJump;
	++mLtStep;
	out = PlayerInputAbs(left, right, jump);
	return true;
}
void ScriptedInputSource::planLastTouch(int mode)
{
	mLtFound = false;
	mLtStep = 0;
	const float dir = mSide == LEFT_PLAYER ? 1.f : -1.f;
	const Vector2 ball0 = mMatch->getBallPosition(), vel0 = mMatch->getBallVelocity();
	const Vector2 blob0 = mMatch->getBlobPosition(mSide);
	const float blobVy0 = mMatch->getBlobVelocity(mSide).y;
	const float opp = mMatch->getBlobPosition(mSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER).x;
	const float ts = mMatch->ballTimeScale();
	const float g = BALL_GRAVITATION * mMatch->getBallGravity();
	const float size = mMatch->blobSize(mSide);
	const float jumpV = BLOBBY_JUMP_ACCELERATION * mMatch->jumpFactor(mSide);
	const float gravityK = mMatch->gravityFactor(mSide);   // the super blob: a quicker jump
	// the blob's step (the super blob: longer) and the dead zone around a target
	const float stepK = mMatch->speedFactor(mSide);
	const float stepX = BLOBBY_SPEED * stepK;
	const float hitSpeed = BALL_COLLISION_VELOCITY * mMatch->hitFactor(mSide);
	const Vector2 netTop(NET_POSITION_X, NET_SPHERE_POSITION);
	// where the blob may stand (PhysicWorld::clampBlob)
	const float lo = mSide == LEFT_PLAYER ? LEFT_PLANE : NET_POSITION_X + NET_RADIUS + BLOBBY_LOWER_RADIUS;
	const float hi = mSide == LEFT_PLAYER ? NET_POSITION_X - NET_RADIUS - BLOBBY_LOWER_RADIUS : RIGHT_PLANE;
	// a set comes down to the head of the blob standing
	const float setY = GROUND_PLANE_HEIGHT_MAX - size * 90.f - BALL_RADIUS - 20.f;

	// the ball against the walls, the ground and the net (handleBallWorldCollisions);
	// true when it is down
	auto world = [&](Vector2& b, Vector2& v)
	{
		if (b.y + BALL_RADIUS > GROUND_PLANE_HEIGHT_MAX)
			return true;
		if (b.x - BALL_RADIUS <= LEFT_PLANE && v.x < 0.f)
		{
			v.x = -v.x;
			b.x = LEFT_PLANE + BALL_RADIUS;
		}
		else if (b.x + BALL_RADIUS >= RIGHT_PLANE && v.x > 0.f)
		{
			v.x = -v.x;
			b.x = RIGHT_PLANE - BALL_RADIUS;
		}
		else if (b.y > NET_SPHERE_POSITION && std::fabs(b.x - NET_POSITION_X) < BALL_RADIUS + NET_RADIUS)
		{
			v.x = -v.x;
			b.x = NET_POSITION_X + (b.x > NET_POSITION_X ? BALL_RADIUS + NET_RADIUS : -BALL_RADIUS - NET_RADIUS);
		}
		else if ((b - netTop).length() < NET_RADIUS + BALL_RADIUS)
		{
			const Vector2 normal = (netTop - b).normalise();
			float perp = normal.dotProduct(v);
			perp *= perp;
			const float para = v.lengthSQ() - perp;
			const float speed = std::sqrt(0.7f * perp + 0.9f * para);
			v = v.reflect(normal).normalise().scale(speed);
			b = netTop - normal * (NET_RADIUS + BALL_RADIUS);
		}
		return false;
	};

	// one step of the blob walking to T, holding jump from step j (handleBlob, clampBlob)
	auto blobStep = [&](float T, int j, int i, float& x, float& y, float& vy)
	{
		int move = 0;
		float bg = GRAVITATION * gravityK;
		if (j >= 0 && i - 1 >= j)
		{
			if (y >= GROUND_PLANE_HEIGHT)
				vy = jumpV;
			bg -= BLOBBY_JUMP_BUFFER * gravityK;
		}
		if (x < T - 2.5f * stepK)
			x += stepX, move = 1;
		else if (x > T + 2.5f * stepK)
			x -= stepX, move = -1;
		y += 0.5f * bg + vy;
		vy += bg;
		if (y > GROUND_PLANE_HEIGHT)
		{
			y = GROUND_PLANE_HEIGHT;
			vy = 0.f;
		}
		x = std::max(lo, std::min(hi, x));
		return move;
	};
	// the ball against the blob (handleBlobbyBallCollision): the sphere it meets
	auto touches = [&](const Vector2& b, float x, float y, Vector2& centre)
	{
		const float feet = y + BLOBBY_LOWER_SPHERE + BLOBBY_LOWER_RADIUS;
		const Vector2 bottom = size == 1.f ? Vector2(x, y + BLOBBY_LOWER_SPHERE) : Vector2(x, feet - size * BLOBBY_LOWER_RADIUS);
		const Vector2 top = size == 1.f ? Vector2(x, y - BLOBBY_UPPER_SPHERE)
		    : Vector2(x, feet - size * (BLOBBY_LOWER_RADIUS + BLOBBY_LOWER_SPHERE + BLOBBY_UPPER_SPHERE));
		const float rb = BALL_RADIUS + BLOBBY_LOWER_RADIUS * size, rt = BALL_RADIUS + BLOBBY_UPPER_RADIUS * size;
		if ((b - bottom).lengthSQ() < rb * rb)
			centre = bottom;
		else if ((b - top).lengthSQ() < rt * rt)
			centre = top;
		else
			return false;
		return true;
	};
	auto ballStep = [&](Vector2& b, Vector2& v)
	{
		b += Vector2(0, 0.5f * g * ts * ts) + v.scale(ts);
		v.y += g * ts;
	};

	struct Plan { float x; int jump; float cost; };
	std::vector<Plan> plans;
	// a smash: the touches that pass DuelMatch::realAttack, tried with the
	// game's own solver afterwards (the highest first)
	const bool last = mMatch->getTouches(mSide) >= 2;   // (no touch after this one)
	struct Smash { float x; int jump; float lift, dx, runup; int inputDir; Vector2 pos, vel; };
	std::vector<Smash> smashes;
	float best = 1e9f;
	for (float T = lo; T <= hi + 0.01f; T += 3.f)
	{
		for (int j = -1; j <= 90; ++j)
		{
			Vector2 b = ball0, bv = vel0;
			float x = blob0.x, y = blob0.y, vy = blobVy0;
			bool contact = false, down = false;
			int i = 1, move = 0;
			for (; i <= 160 && !contact && !down; ++i)
			{
				move = blobStep(T, j, i, x, y, vy);
				ballStep(b, bv);
				Vector2 centre;
				if (touches(b, x, y, centre))
				{
					contact = true;
					bv = (b - centre).normalise().scale(hitSpeed);
					b += bv;
				}
				down = world(b, bv);
				// over by itself, before any touch: nothing to plan (a ball
				// still coming from the other half is fine)
				if (!contact && (b.x - NET_POSITION_X) * dir > 0.f && bv.x * dir > 0.f)
					down = true;
			}
			if (!contact || down)
			{
				// never met: a later jump will not meet it either once the
				// ball is down before the blob is up
				if (!contact && j > i)
					break;
				continue;
			}
			if (mode == LT_SMASH)
			{
				const float lift = GROUND_PLANE_HEIGHT - y;
				const float dx = (b.x - x) * dir;
				if (mLtDeep && std::fabs(x - NET_POSITION_X) < 125.f)
					continue;   // from deep: where the set comes down, not under it at the net
				if (y >= GROUND_PLANE_HEIGHT - 4.f || lift < Abilities::POWER_SHOT_MIN_HEIGHT * size
				    || dx < -Abilities::POWER_SHOT_BEHIND * size || b.y > y || bv.x * dir < -2.f)
					continue;
				// the last touch: should the shot stay a normal touch after all
				// (a step off), that one must still go over
				if (last)
				{
					Vector2 fb = b, fv = bv;
					bool over = false;
					for (int t = 0; t < 300; ++t)
					{
						ballStep(fb, fv);
						if (world(fb, fv))
						{
							over = (fb.x - NET_POSITION_X) * dir > BALL_RADIUS;
							break;
						}
					}
					if (!over)
						continue;
				}
				const int inputDir = move * (int)dir;
				smashes.push_back({T, j, lift, dx, std::max(0.f, move * dir * stepX), inputDir, b, bv});
				continue;
			}
			if (mode == LT_SET)
			{
				// the set: up, and down again in the own half where the next
				// touch attacks from (not at the net, an easy ball for the
				// opponent's block, nor at the own back wall)
				float apex = b.y, land = 0.f;
				bool landed = false, net = false;
				for (int t = 0; t < 300; ++t)
				{
					ballStep(b, bv);
					apex = std::min(apex, b.y);
					if ((b.x - NET_POSITION_X) * dir > -(BALL_RADIUS + NET_RADIUS + 4.f))
					{
						net = true;
						break;
					}
					if (world(b, bv))
						break;
					if (bv.y > 0.f && b.y >= setY)
					{
						land = b.x;
						landed = true;
						break;
					}
				}
				const float fromNet = (NET_POSITION_X - land) * dir;
				if (!landed || net || fromNet < 60.f || fromNet > 300.f || apex > 250.f)
					continue;
				const float cost = 0.3f * std::fabs(fromNet - 130.f) + 0.05f * std::fabs(T - blob0.x)
				                 + 0.1f * std::max(0.f, apex - 150.f);
				plans.push_back({T, j, cost});
				best = std::min(best, cost);
				continue;
			}
			// the soft ball: no smash (the touch must not pass realAttack: on
			// the ground or a low hop), the super smash is spent on it. The same
			// for the attack from deep (mLtDeep), played from back there
			if ((mode == LT_SOFT || mLtDeep) && GROUND_PLANE_HEIGHT - y >= Abilities::POWER_SHOT_MIN_HEIGHT * size - 6.f)
				continue;
			if (mLtDeep && std::fabs(x - NET_POSITION_X) < 125.f)
				continue;
			// the flight after the touch: over the net, down in the other half,
			// and never back on the blob (that would be a fourth touch)
			float clearance = 1e9f;
			float overOpp = 1e9f;   // the ball's height (y, down) where it passes the opponent
			int flight = 0;
			bool in = false, again = false, wall = false;
			for (; flight < 300 && !again; ++flight, ++i)
			{
				blobStep(T, j, i, x, y, vy);
				ballStep(b, bv);
				Vector2 centre;
				// (the first steps: still on the head, pushed off by the touch)
				if (flight >= 2 && touches(b, x, y, centre))
					again = true;
				if (std::fabs(b.x - opp) < 40.f)
					overOpp = std::min(overOpp, b.y);
				if (std::fabs(b.x - NET_POSITION_X) < 60.f)
				{
					const float d = (b - netTop).length() - BALL_RADIUS - NET_RADIUS;
					const float side = std::fabs(b.x - NET_POSITION_X) - BALL_RADIUS - NET_RADIUS;
					clearance = std::min(clearance, b.y > NET_SPHERE_POSITION ? side : d);
				}
				const float vxBefore = bv.x;
				if (world(b, bv))
				{
					in = (b.x - NET_POSITION_X) * dir > BALL_RADIUS;
					break;
				}
				// off the own back wall first: it may come back on the blob
				if (bv.x != vxBefore && (b.x - NET_POSITION_X) * dir < 0.f)
					wall = true;
			}
			if (!in || again || clearance < 4.f)
				continue;
			if (mode == LT_SOFT)
			{
				// over a blocker at the net: high above its jump; anywhere: down
				// far from it (behind it when it is at the net, short when it is back)
				const bool atNet = std::fabs(opp - NET_POSITION_X) < 130.f;
				const float blockTop = GROUND_PLANE_HEIGHT - BLOBBY_UPPER_SPHERE - BLOBBY_UPPER_RADIUS - 150.f - BALL_RADIUS;
				if (atNet && overOpp > blockTop - 10.f)
					continue;
				const float away = std::min(300.f, std::fabs(b.x - opp));
				if (away < 110.f)
					continue;
				const float cost = -0.25f * away + 0.05f * std::fabs(T - blob0.x) + 2.f * std::max(0.f, 12.f - clearance)
				                 + (wall ? 60.f : 0.f);
				plans.push_back({T, j, cost});
				best = std::min(best, cost);
				continue;
			}
			// an attack: a short flight, away from the opponent; a little room
			// over the net (the opponent's block, a misjudged step)
			const float cost = flight - 0.12f * std::min(250.f, std::fabs(b.x - opp))
			                 + 2.f * std::max(0.f, 12.f - clearance) + 0.05f * std::fabs(T - blob0.x)
			                 + (wall ? 60.f : 0.f);
			plans.push_back({T, j, cost});
			best = std::min(best, cost);
		}
	}
	if (mode == LT_SMASH && !smashes.empty())
	{
		// DuelMatch::fastShot: the fast flight it would give each touch
		const float baseMax = mMatch->superSmashArmed(mSide) ? Abilities::SUPER_SMASH_MAX : Abilities::POWER_SHOT_MAX;
		std::sort(smashes.begin(), smashes.end(), [](const Smash& a, const Smash& b) { return a.lift > b.lift; });
		const FieldConfig& field = mMatch->getLogic()->getField();
		int tried = 0;
		for (const Smash& s : smashes)
		{
			if (++tried > 90 || plans.size() >= 10)
				break;
			const float liftNorm = std::max(0.f, std::min(1.f, s.lift / 150.f));
			const float runNorm = std::max(0.f, std::min(1.f, s.runup / 4.5f));
			const float speed = s.vel.length() * baseMax * (0.88f + 0.07f * liftNorm + 0.05f * runNorm);
			const float targetX = Serve::spikeTargetX(s.dx, s.lift, s.runup, s.inputDir, false);
			const DuelMatch::BestSpikeFit fit = DuelMatch::solveBestSpike(mSide, s.pos, speed, 1.f, targetX,
			                                                              Serve::ATTACK_MIN_FLIGHT_STEPS, field);
			if (!fit.found)
				continue;
			// high is good, but not always the same touch: the one that comes
			// down far from the opponent, and a little chance (the spot of the
			// smash and so its landing change from one to the next)
			const float landX = NET_POSITION_X + dir * targetX;
			std::uniform_real_distribution<float> jitter(0.f, 10.f);
			const float cost = -0.2f * s.lift + 0.05f * std::fabs(s.x - blob0.x)
			                 - 0.06f * std::min(220.f, std::fabs(landX - opp)) + jitter(mRandom);
			plans.push_back({s.x, s.jump, cost});
			best = std::min(best, cost);
		}
	}
	if (plans.empty())
		return;
	// not always the very best one: among the nearly as good, at random
	std::vector<const Plan*> good;
	for (const Plan& p : plans)
		if (p.cost <= best + 6.f)
			good.push_back(&p);
	std::uniform_int_distribution<size_t> pick(0, good.size() - 1);
	const Plan& p = *good[pick(mRandom)];
	mLtFound = true;
	mLtX = p.x;
	mLtJump = p.jump;
	// a bot below the top skill sometimes takes it a little off: a step early
	// or late, a few pixels aside (the touch may still go over, or not)
	std::uniform_real_distribution<float> unit(0.f, 1.f);
	if (unit(mRandom) < 0.6f * (1.f - mSkill / 100.f))
	{
		mLtX = std::max(lo, std::min(hi, mLtX + (unit(mRandom) < 0.5f ? -1.f : 1.f) * (6.f + 8.f * unit(mRandom))));
		if (mLtJump >= 0)
			mLtJump = std::max(0, mLtJump + (unit(mRandom) < 0.5f ? -2 : 2));
	}
}

/* ---------------------------------------------------------------------------
   Team play (the ninja's shadow today, a 2v2 partner tomorrow). The roles go
   by the touches of the team: the first one the bot takes (the script plays
   it), the second one is the mate's (the shadow sets the ball up towards the
   player and so arms the super smash), the third one is the bot's attack. The
   scripts know nothing of a mate and would take the second touch themselves
   or bump into the set: here, on the mate's touch, the bot keeps clear and
   gets to a place to attack from.
   ------------------------------------------------------------------------- */
bool ScriptedInputSource::teamInput(PlayerInputAbs& out)
{
	const AbilityState& ab = mMatch->abilities();
	if (!ab.enabled() || !ab.active(mSide, Ability::NINJA) || !mMatch->getBallActive() || mMatch->getBallDown()
	    || mMatch->server() != NO_PLAYER || std::getenv("BV_NOTEAM"))
	{
		mMatch->callMine(mSide, false);
		mBallWasHere = false;
		if (mScriptPowers)
			setLuaGlobal("__TEAM_ACTIVE", 0);
		return false;
	}
	Vector2 mate;
	float mateState;
	if (!mMatch->clone(mSide, mate, mateState))
		return false;
	const float dir = mSide == LEFT_PLAYER ? 1.f : -1.f;   // towards the net
	const Vector2 ball = mMatch->getBallPosition(), vel = mMatch->getBallVelocity();
	const Vector2 blob = mMatch->getBlobPosition(mSide);
	const bool ownHalf = (ball.x - NET_POSITION_X) * dir < 0.f;
	const int touches = mMatch->getTouches(mSide);

	const float size = mMatch->blobSize(mSide);
	// where the ball comes down to head height, and in how many steps
	const float headY = GROUND_PLANE_HEIGHT_MAX - size * 90.f - BALL_RADIUS;
	Vector2 b = ball, bv = vel;
	float landX = ball.x;
	int landSteps = -1;
	for (int i = 1; i <= 250; ++i)
	{
		b += Vector2(0, 0.5f * BALL_GRAVITATION) + bv;
		bv.y += BALL_GRAVITATION;
		if (b.x < LEFT_PLANE + BALL_RADIUS || b.x > RIGHT_PLANE - BALL_RADIUS)
			bv.x = -bv.x;
		if (bv.y > 0.f && b.y >= headY)
		{
			landX = b.x;
			landSteps = i;
			break;
		}
	}
	const bool landsHere = landSteps > 0 && (landX - NET_POSITION_X) * dir < -BALL_RADIUS;

	// a new ball in the half: how to play it this time (not predictable).
	// With the mate (bot receives, mate sets, bot smashes); alone (the mate
	// leaves it, the script plays: a ball straight back or its own attack);
	// and when the ball comes down nearer the mate, often the other way round
	// (the mate receives, the bot sets, the mate attacks)
	if (ownHalf && !mBallWasHere)
	{
		std::uniform_real_distribution<float> unit(0.f, 1.f);
		const float r = unit(mRandom);
		const bool nearerMate = landsHere && std::fabs(landX - mate.x) + 40.f < std::fabs(landX - blob.x);
		if (std::getenv("BV_ALWAYSTEAM"))
			mTeamPlan = WITH_MATE;
		else if (std::getenv("BV_MATEFIRST") && nearerMate)
			mTeamPlan = MATE_FIRST;
		else
		{
			// a script that called the shadow in itself (darkself.lua) means to
			// use it, but not on every ball: it says how much (__TEAM_USE, by its
			// mood and plan: a fast ball straight back, its own attack)
			float use = mScriptPowers ? 0.88f : 0.65f;
			if (mScriptPowers)
			{
				lua_getglobal(mState, "__TEAM_USE");
				if (lua_type(mState, -1) == LUA_TNUMBER)
					use = std::max(0.f, std::min(1.f, (float)lua_tonumber(mState, -1)));
				lua_pop(mState, 1);
			}
			if (nearerMate)
			{
				const float k = std::min(1.f, use / 0.88f);
				mTeamPlan = r < 0.6f * k ? MATE_FIRST : r < 0.85f * k ? WITH_MATE : ALONE;
			}
			else
				mTeamPlan = r < use ? WITH_MATE : ALONE;
		}
		// where it waits for the shadow's set (WITH_MATE): not always the same
		// spot, so its smash does not always come from the same place. The dark
		// self now and then waits deep in its half: the shadow sets in front of
		// it (DuelMatch::shadowSet), and from there it smashes, drives the ball
		// over or lobs it (lastTouchInput)
		const float spots[] = {72.f, 95.f, 112.f};
		const float deepSpots[] = {165.f, 195.f, 225.f};
		mAttackSpot = mScriptPowers ? spots[std::min(2, (int)(unit(mRandom) * 3.f))] : 95.f;
		if (mScriptPowers && unit(mRandom) < 0.3f)
			mAttackSpot = deepSpots[std::min(2, (int)(unit(mRandom) * 3.f))];
		if (const char* forced = std::getenv("BV_ATTACKSPOT"))   // tests: px off the net
			mAttackSpot = std::strtof(forced, nullptr);
	}
	mBallWasHere = ownHalf;
	if (mScriptPowers)
		setLuaGlobal("__TEAM_ACTIVE", mTeamPlan == ALONE ? 0 : 1);
	// the bot played the second touch itself (the shadow could not get there):
	// the third is its own too, planned exactly (lastTouchInput). The shadow's
	// smash on it went for the same ball, often weakly: a fourth touch
	const bool ownThird = mScriptPowers && ownHalf && touches == 2 && mTeamPlan == WITH_MATE
	    && !mMatch->getWorld().lastTouchByClone(mSide);
	mMatch->callMine(mSide, mTeamPlan == ALONE || ownThird);
	mMatch->callMateAttacks(mSide, mTeamPlan == MATE_FIRST);
	if (mTeamPlan == ALONE)
		return false;

	auto walk = [&](float x, bool jump)
	{
		bool l = false, r = false;
		if (blob.x < x - 2.5f * mMatch->speedFactor(mSide))
			r = true;
		else if (blob.x > x + 2.5f * mMatch->speedFactor(mSide))
			l = true;
		out = PlayerInputAbs(l, r, jump);
		return true;
	};
	// the pass from the ground towards the mate (stand on the far side of the
	// ball, tilted to the mate: the shadow's own set rule); false if too far
	auto passToMate = [&]()
	{
		if (!landsHere)
			return false;
		const float flight = 2 * BALL_COLLISION_VELOCITY / BALL_GRAVITATION;
		float tilt = (mate.x - landX) / flight / BALL_COLLISION_VELOCITY;
		tilt = std::max(-0.45f, std::min(0.45f, tilt));
		const float target = landX - tilt * (BLOBBY_UPPER_RADIUS * size + BALL_RADIUS);
		if (std::fabs(target - blob.x) > landSteps * BLOBBY_SPEED * mMatch->speedFactor(mSide) + 4.f)
			return false;
		return walk(target, false);
	};

	if (mTeamPlan == MATE_FIRST && ownHalf)
	{
		const bool byMate = mMatch->getWorld().lastTouchByClone(mSide);
		if (touches == 0)
		{
			// the mate's reception: the bot keeps clear, where the mate's set
			// will come to (it sets towards the player): the middle of the half
			// (away from where the mate receives: in front of it or behind it)
			const float ballFromNet = std::fabs(landX - NET_POSITION_X);
			float fromNet = 200.f;
			if (std::fabs(ballFromNet - fromNet) < 80.f)
				fromNet = ballFromNet > 200.f ? 110.f : 300.f;
			return walk(NET_POSITION_X - dir * fromNet, false);
		}
		if (touches == 1 && byMate)
			return passToMate();   // the bot's set for the mate's attack
		if (touches == 2 && !byMate)
		{
			// the mate attacks: keep clear, stay down
			const float spot = NET_POSITION_X - dir * (std::fabs(landX - (NET_POSITION_X - dir * 220.f)) < 80.f ? 320.f : 220.f);
			return walk(spot, false);
		}
		return false;
	}

	if (touches == 0)
	{
		// the reception, for the mate: a pass from the ground that goes up
		// towards the shadow, not a ball straight back over the net (too far
		// to get there on foot: the script, it may dive or jump)
		return passToMate();
	}
	if (ownHalf && touches == 2 && mMatch->superSmashArmed(mSide))
	{
		return smashInput(out);
	}
	if (!ownHalf || touches != 1)
		return false;   // any other attack (third touch) is the script's
	// the mate cannot get there: the bot plays it after all (the script)
	if (vel.y > 0.f && ball.y > headY - 80.f && std::fabs(landX - mate.x) > 70.f && std::fabs(landX - blob.x) < 90.f)
		return false;

	// an attack spot close to the net, clear of the ball and of the mate
	// (the shadow sets towards the bot: from farther back than SUPER_SMASH_REACH
	// the super smash finds no fast flight that lands in)
	float spot = NET_POSITION_X - dir * mAttackSpot;
	if (mAttackSpot > 140.f && (std::fabs(spot - landX) < 75.f || std::fabs(spot - mate.x) < 60.f))
	{
		// deep: the other deep places first
		for (float fromNet : {225.f, 165.f, 195.f})
		{
			const float s = NET_POSITION_X - dir * fromNet;
			if (std::fabs(s - landX) >= 60.f && std::fabs(s - mate.x) >= 50.f)
			{
				spot = s;
				break;
			}
		}
	}
	if (std::fabs(spot - landX) < 75.f || std::fabs(spot - mate.x) < 60.f)
	{
		spot = NET_POSITION_X - dir * 175.f;
		if (mScriptPowers)
			for (float fromNet : {115.f, 70.f, 95.f})
			{
				const float s = NET_POSITION_X - dir * fromNet;
				if (std::fabs(s - landX) >= 45.f && std::fabs(s - mate.x) >= 45.f)
				{
					spot = s;
					break;
				}
				spot = s;   // (none clear: still near the net)
			}
	}
	bool left = false, right = false;
	if (blob.x < spot - 3.f)
		right = true;
	else if (blob.x > spot + 3.f)
		left = true;
	out = PlayerInputAbs(left, right, false);
	return true;
}

/* ---------------------------------------------------------------------------
   Smash attack: when a smash is armed (either the ninja shadow's set for
   super smash, or power shot is active).
   Positions the bot and times a high jump to meet the ball cleanly on the
   illuminated front arc of the upper sphere (15 to 30 degrees below horizontal),
   directing a powerful downward spike into the opponent's court.
   ------------------------------------------------------------------------- */
bool ScriptedInputSource::smashInput(PlayerInputAbs& out)
{
	const AbilityState& ab = mMatch->abilities();
	const bool ninjaArmed = mMatch->superSmashArmed(mSide);
	const bool powerArmed = ab.enabled() && ab.active(mSide, Ability::POWER_SHOT);
	if (!ninjaArmed && !powerArmed)
		return false;
	// darkself.lua: its smashes are planned exactly (lastTouchInput, LT_SMASH)
	if (mScriptPowers && !std::getenv("BV_NOLASTTOUCH"))
		return false;
	if (!mMatch->getBallActive() || mMatch->getBallDown() || mMatch->server() != NO_PLAYER)
		return false;

	const float dir = mSide == LEFT_PLAYER ? 1.f : -1.f;
	const Vector2 ball = mMatch->getBallPosition(), vel = mMatch->getBallVelocity();
	const Vector2 blob = mMatch->getBlobPosition(mSide);
	const bool ownHalf = (ball.x - NET_POSITION_X) * dir < 0.f;
	const int touches = mMatch->getTouches(mSide);

	if (ninjaArmed)
	{
		if (!ownHalf || touches != 2)
			return false;
	}
	else if (powerArmed)
	{
		// Power shot: attack any ball that will arrive at smash height in own half
		const bool towards = (vel.x * dir) < 0.f;
		if (!ownHalf && !towards)
			return false;
	}

	const float size = mMatch->blobSize(mSide);
	const float jumpFactor = mMatch->jumpFactor(mSide);

	// where the ball comes down to head height standing
	const float headOffset = size * 65.f - 46.f;
	const float headRadius = BLOBBY_UPPER_RADIUS * size;
	const float headY = GROUND_PLANE_HEIGHT - headOffset - headRadius - BALL_RADIUS;
	// at smash height (jump climbs ~148 * jumpFactor)
	const float smashY = headY - 148.f * jumpFactor;
	const float frontOffset = 26.f * size;

	const float ts = mMatch->ballTimeScale();
	const float g = BALL_GRAVITATION * mMatch->getBallGravity() * ts * ts;
	Vector2 sb = ball, sv = vel * ts;
	int smashSteps = -1;
	float smashX = 0.f;
	for (int i = 1; i <= 250; ++i)
	{
		sb += Vector2(0, 0.5f * g) + sv;
		sv.y += g;
		if (sb.x - BALL_RADIUS < LEFT_PLANE && sv.x < 0.f)
		{
			sb.x = LEFT_PLANE + BALL_RADIUS;
			sv.x = -sv.x;
		}
		if (sb.x + BALL_RADIUS > RIGHT_PLANE && sv.x > 0.f)
		{
			sb.x = RIGHT_PLANE - BALL_RADIUS;
			sv.x = -sv.x;
		}
		if (sv.y > 0.f && sb.y >= smashY)
		{
			smashX = sb.x;
			smashSteps = i;
			break;
		}
	}

	if (smashSteps < 0 || (smashX - NET_POSITION_X) * dir > -BALL_RADIUS)
		return false;   // Ball doesn't reach smash spot in own half
	// a set that comes down far from the net: no fast flight lands in from
	// there (DuelMatch::superSmash fails, the touch is a weak pass). A script
	// that plays its own powers (darkself.lua) plays it instead, a placed
	// attack; the others keep the jump (abilitytest: testBotNinja)
	if (ninjaArmed && mScriptPowers && std::fabs(smashX - NET_POSITION_X) > SUPER_SMASH_REACH)
		return false;
	// the same for a power shot: from deep in the half it stays a normal touch
	// ("no flight over the net") and the jump only spoilt the reception (a
	// header from below). Every bot plays such a ball (lastTouchInput: a set
	// towards the net) and keeps the power for the touch near the net
	if (!ninjaArmed && std::fabs(smashX - NET_POSITION_X) > SUPER_SMASH_REACH + 40.f)
		return false;

	float target = smashX - dir * frontOffset;
	const float minX = mSide == LEFT_PLAYER ? LEFT_PLANE + 20.f * size : NET_POSITION_X + 15.f + BLOBBY_LOWER_RADIUS * size;
	const float maxX = mSide == LEFT_PLAYER ? NET_POSITION_X - 15.f - BLOBBY_LOWER_RADIUS * size : RIGHT_PLANE - 20.f * size;
	target = std::max(minX, std::min(maxX, target));

	const float speed = BLOBBY_SPEED * mMatch->speedFactor(mSide);
	if (std::fabs(blob.x - target) > smashSteps * speed + 24.f * size)
		return false;   // Too far to reach smash spot in time

	bool left = false, right = false;
	if (blob.x < target - 2.5f * mMatch->speedFactor(mSide))
		right = true;
	else if (blob.x > target + 2.5f * mMatch->speedFactor(mSide))
		left = true;

	const bool ground = blob.y >= GROUND_PLANE_HEIGHT - 1.f;
	const bool jump = (ground && smashSteps <= 11 && std::fabs(blob.x - target) < 30.f * size) || !ground;

	out = PlayerInputAbs(left, right, jump);
	return true;
}
