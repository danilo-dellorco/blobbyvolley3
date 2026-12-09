/*=============================================================================
Blobby Volley 3 - when the bots use their powers (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "BotAbilities.h"

#include <cmath>

#include "Abilities.h"
#include "DuelMatch.h"
#include "GameConstants.h"

namespace
{
	const float NET_X = NET_POSITION_X;
	/// emergency: the ball lands this far from where the bot can be
	constexpr float REACH_MARGIN = 62.f;   // the ball touches the blob about 60 px from its centre
	/// emergency only in the last moments (a shield armed too early may run
	/// out, and the bot might still get there)
	constexpr int EMERGENCY_STEPS = 30;
	/// preventive shield: chance at the first attack of the opponent in a rally
	constexpr float PREVENT_CHANCE = 0.16f;
	constexpr float PREVENT_CHANCE_BEHIND = 0.28f;   ///< the bot is behind by 2 or more
	constexpr float PREVENT_CHANCE_DANGER = 0.6f;    ///< the opponent is at match point
	constexpr float PREVENT_LATER = 0.2f;            ///< x the chance at the later attacks of the rally
	/// the lowest ball centre a blob can still meet with a jump (top of the head at the top of the jump, about)
	constexpr float REACH_TOP = 230.f;
}

bool BotAbilities::predictLanding(const DuelMatch& m, float& x, int& steps, int maxSteps)
{
	Vector2 b = m.getBallPosition();
	Vector2 v = m.getBallVelocity();
	const float ts = m.ballTimeScale();
	const float g = BALL_GRAVITATION * m.getBallGravity() * ts * ts;
	v = v * ts;
	for (int t = 1; t <= maxSteps; ++t)
	{
		b += Vector2(0, 0.5f * g) + v;
		v.y += g;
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
		if (b.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
		{
			x = b.x;
			steps = t;
			return true;
		}
	}
	return false;
}

bool BotAbilities::reachable(const DuelMatch& m, PlayerSide side)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const Vector2 blob = m.getBlobPosition(side);
	Vector2 b = m.getBallPosition();
	Vector2 v = m.getBallVelocity();
	const float ts = m.ballTimeScale();
	const float g = BALL_GRAVITATION * m.getBallGravity() * ts * ts;
	v = v * ts;
	for (int t = 1; t <= 200; ++t)
	{
		b += Vector2(0, 0.5f * g) + v;
		v.y += g;
		if (b.x - BALL_RADIUS < LEFT_PLANE && v.x < 0.f)
			v.x = -v.x;
		if (b.x + BALL_RADIUS > RIGHT_PLANE && v.x > 0.f)
			v.x = -v.x;
		const bool own = (b.x - NET_X) * dir < 0.f;
		if (own && b.y >= REACH_TOP && std::fabs(b.x - blob.x) <= BLOBBY_SPEED * t + REACH_MARGIN)
			return true;
		if (b.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
			return false;
	}
	return true;
}

bool BotAbilities::shield(const DuelMatch& m, PlayerSide side, std::string& reason)
{
	const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	const Vector2 ball = m.getBallPosition();
	const Vector2 vel = m.getBallVelocity();
	const Vector2 opp = m.getBlobPosition(other);
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;   // towards the net
	const bool ownHalf = (ball.x - NET_X) * dir < 0.f;

	// emergency: the ball comes down in the own half out of the bot's reach
	float landX = 0.f;
	int steps = 0;
	if (predictLanding(m, landX, steps) && (landX - NET_X) * dir < -BALL_RADIUS * 0.5f && steps <= EMERGENCY_STEPS)
	{
		const bool comingDown = vel.y > 0.f || steps < 25;
		// the bot gets to it somewhere on its way (in the air too): no shield
		if (comingDown && !reachable(m, side))
		{
			reason = "emergency";
			return true;
		}
	}

	// preventive: one draw per attack of the opponent (the ball at it, on
	// its 2nd / 3rd touch or high near the net on its side)
	const bool atOpp = !ownHalf && std::fabs(ball.x - opp.x) < 120.f;
	const bool attack = !ownHalf && (m.getTouches(other) >= 1 ||
	                                 (atOpp && ball.y < 300.f && std::fabs(ball.x - NET_X) < 230.f));
	if (attack && !mWasAttack[side])
		++mAttackId[side];
	mWasAttack[side] = attack;
	if (!attack || mAttackSeen[side] == mAttackId[side])
		return false;
	mAttackSeen[side] = mAttackId[side];
	const bool first = mRallyDrawn[side] != m.serveId();
	mRallyDrawn[side] = m.serveId();
	const int own = m.getScore(side), theirs = m.getScore(other);
	const int toWin = m.getScoreToWin();
	float chance = PREVENT_CHANCE;
	if (theirs - own >= 2)
		chance = PREVENT_CHANCE_BEHIND;
	if (toWin > 0 && theirs >= toWin - 1)
		chance = PREVENT_CHANCE_DANGER;
	if (!first)
		chance *= PREVENT_LATER;
	if (std::uniform_real_distribution<float>(0.f, 1.f)(mRandom) < chance)
	{
		reason = "preventive";
		return true;
	}
	return false;
}

bool BotAbilities::wants(const DuelMatch& m, PlayerSide side, int slot, std::string& reason)
{
	const AbilityState& ab = m.abilities();
	const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	const Vector2 ball = m.getBallPosition();
	const Vector2 vel = m.getBallVelocity();
	const Vector2 blob = m.getBlobPosition(side);
	const Vector2 opponent = m.getBlobPosition(other);
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const bool ownHalf = (ball.x - NET_X) * dir < 0.f;
	const bool towards = vel.x * dir < 0.f;
	const float dx = std::fabs(ball.x - blob.x);
	const float height = GROUND_PLANE_HEIGHT - blob.y;
	reason.clear();
	switch (ab.ability(side, slot))
	{
		case Ability::POWER_SHOT:
			// armed for the attack: incoming ball from opponent, falling ball in own half,
			// attack setup on 1st/2nd touch, or jumping at an attack ball
			if (!ownHalf && towards && std::fabs(vel.x) > 2.0f)
				reason = "incoming attack";
			else if (ownHalf && m.getTouches(side) == 0 && vel.y > 0.f && ball.y < 320.f && dx < 260.f)
				reason = "falling ball";
			else if (ownHalf && m.getTouches(side) >= 1 && dx < 240.f && ball.y < 350.f)
				reason = "attack setup";
			else if (ownHalf && height > 20.f && dx < 150.f && ball.y < blob.y)
				reason = "jump high";
			else if (ownHalf && m.getTouches(side) >= 2 && dx < 200.f && ball.y < 350.f)
				reason = "third touch";
			return !reason.empty();
		case Ability::HEAVY_BALL:
			if (dx < 110 && std::fabs(ball.y - blob.y) < 130)
				reason = "ball near";
			return !reason.empty();
		// a second blob against an attack coming in or to assist with reception
		case Ability::NINJA:
			if (!ownHalf && towards && std::fabs(vel.x) > 3.f)
				reason = "attack coming";
			else if (ownHalf && m.getTouches(side) == 0 && vel.y > 0.f && ball.y < 300.f)
				reason = "reception assist";
			return !reason.empty();
		case Ability::JETPACK:
			if (ownHalf && dx < 150 && ball.y < 260)
				reason = "ball high in own half";
			return !reason.empty();
		case Ability::SHRINK:
			if (!ownHalf && std::fabs(ball.x - opponent.x) < 140.f)
				reason = "opponent at the ball";
			return !reason.empty();
		case Ability::EXTRA_TOUCHES:
			if (ownHalf && m.getHitcount(side) >= 2)
				reason = "third touch";
			return !reason.empty();
		// orbs up when the opponent is about to play the ball over
		case Ability::ORBS:
			if (!ownHalf && std::fabs(ball.x - opponent.x) < 110 && ball.y > 200)
				reason = "opponent attacks";
			return !reason.empty();
		case Ability::SHIELD:
			return shield(m, side, reason);
		case Ability::WALL:
			if (!ownHalf && std::fabs(ball.x - opponent.x) < 120.f && ball.y > 180.f)
				reason = "opponent attacks";
			return !reason.empty();
		case Ability::GIANT:
			if (!ownHalf && towards && std::fabs(vel.x) > 3)
				reason = "attack coming";
			return !reason.empty();
		// super blob: legs and air for a rally that counts - its own attack
		// being built (a set in the own half), or a hard ball flying in
		case Ability::SUPER_BLOB:
			// defensive: before a hard ball comes over, or when one falls far away
			if (!ownHalf && towards && std::fabs(vel.x) > 5.f)
				reason = "attack coming";
			else if (ownHalf && m.getTouches(side) == 0 && vel.y > 0.f && dx > 160.f)
				reason = "ball far";
			return !reason.empty();
		default:
			return false;
	}
}
