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
#include "DuelMatch.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

/* includes */
#include "DuelMatchState.h"
#include "MatchEvents.h"
#include "PhysicWorld.h"
#include "GenericIO.h"
#include "GameConstants.h"
#include "InputSource.h"
#include "IUserConfigReader.h"
#include "Clock.h"
#include "DetMath.h"
#include "MatchLog.h"

/* implementation */

DuelMatch::DuelMatch(bool remote, const std::string& rules, int score_to_win) :
		mPaused(false),
		mRemote(remote)
{
	if(score_to_win == 0) {
		score_to_win = IUserConfigReader::createUserConfigReader("config.xml")->getInteger("scoretowin");
	}

	mLogic = createGameLogic(rules, score_to_win);
	mPhysicWorld.reset( new PhysicWorld() );
	mPhysicWorld->setField(mLogic->getField());

	setInputSources(std::make_shared<InputSource>(), std::make_shared<InputSource>());

	if(!mRemote)
		mPhysicWorld->setEventCallback( [this]( const MatchEvent& event ) { mEvents.push_back(event); } );
}

void DuelMatch::setPlayers(PlayerIdentity left_player, PlayerIdentity right_player)
{
	mPlayers[LEFT_PLAYER] = std::move(left_player);
	mPlayers[RIGHT_PLAYER] = std::move(right_player);
}

void DuelMatch::setInputSources(std::shared_ptr<InputSource> left_input, std::shared_ptr<InputSource> right_input )
{
	if(left_input)
		mInputSources[LEFT_PLAYER] = std::move(left_input);

	if(right_input)
		mInputSources[RIGHT_PLAYER] = std::move(right_input);
}

void DuelMatch::reset()
{
	lockPowers();
	mPhysicWorld.reset(new PhysicWorld());
	mLogic = mLogic->clone();
	mPhysicWorld->setField(mLogic->getField());
}

DuelMatch::~DuelMatch() = default;

void DuelMatch::setRules(const std::string& rulesFile, int score_to_win)
{
	if( score_to_win == 0)
		score_to_win = getScoreToWin();
	mLogic = createGameLogic(rulesFile, score_to_win);
	mPhysicWorld->setField(mLogic->getField());
}


const FieldConfig& DuelMatch::mField() const
{
	return mLogic->getField();
}

#ifdef BLOBBY_CHEATS
/// test builds: the frame a recording (BV_RECORD, RenderManagerSDL) is at, 0 when none
int g_bvRecordFrame = 0;
#endif

bool DuelMatch::useAbility(PlayerSide side, int slot, const std::string& reason)
{
	// never while the ball is dead (after a point, before the serve): the
	// timers only run while the ball is in play, so a power started then would
	// never end (a bot with the jetpack hovered for ever and the serve never came)
	if (mPaused || !mLogic->isGameRunning() || !mLogic->isBallValid())
		return false;
	// no power on the serve, for either side: from the first reception on
	if (mPowerLock)
		return false;
	if (!mAbilities.trigger(side, slot))
		return false;
	if (mAbilities.ability(side, slot) == Ability::WALL)
	{
		mWallHp[side] = Abilities::WALL_MAX_HITS;
		mAbilities.fx(side).wallCracks = 0;
		mAbilities.fx(side).wallBroken = 0;
	}
	if (mLog)
		mLog->powerUse(*this, side, mAbilities.ability(side, slot), reason);
	mEvents.emplace_back(MatchEvent::ABILITY_USED, side, (float)slot);
#ifdef BLOBBY_CHEATS
	// a recording: where the powers are (for the cuts of a video)
	if (g_bvRecordFrame > 0)
		std::printf("BV_RECORD power %s %s frame %d blob %.0f %.0f ball %.0f %.0f\n", side == LEFT_PLAYER ? "left" : "right",
		            Abilities::info(mAbilities.ability(side, slot)).id, g_bvRecordFrame,
		            mPhysicWorld->getBlobPosition(side).x, mPhysicWorld->getBlobPosition(side).y,
		            mPhysicWorld->getBallPosition().x, mPhysicWorld->getBallPosition().y);
#endif
	return true;
}

void DuelMatch::applyAbilities()
{
	mAbilities.step(mLogic->isGameRunning() && mLogic->isBallValid());
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		mPhysicWorld->setAbilityModifiers(p, speedFactor(p), jumpFactor(p), blobSize(p), gravityFactor(p));
		mPhysicWorld->setHitFactor(p, hitFactor(p));
		mPhysicWorld->setWall(p, mAbilities.active(p, Ability::WALL));
		mPhysicWorld->setClone(p, mAbilities.active(p, Ability::NINJA));
		mPhysicWorld->setCloneHold(p, mMine[p]);
		mPhysicWorld->setCloneAttacks(p, mMateAttacks[p]);
		mPhysicWorld->setOrbs(p, mAbilities.active(p, Ability::ORBS));
		mPhysicWorld->setTeamTouches(p, mLogic->getTouches(p));
	}
	// rising tempo: the same flights, faster (the ball's clock runs faster)
	mPhysicWorld->setBallTimeScale(ballTimeScale());
}

float DuelMatch::speedFactor(PlayerSide side) const
{
	return mAbilities.active(side, Ability::SUPER_BLOB) ? Abilities::SUPER_SPEED : 1.f;
}

float DuelMatch::gravityFactor(PlayerSide side) const
{
	return mAbilities.active(side, Ability::SUPER_BLOB) ? Abilities::SUPER_GRAVITY : 1.f;
}

float DuelMatch::jumpFactor(PlayerSide side) const
{
	float f = giant(side) ? Abilities::GIANT_JUMP : 1.f;
	if (mAbilities.active(side, Ability::SUPER_BLOB))
		f *= Abilities::SUPER_JUMP;
	// advanced serve: the receiver jumps lower until it has touched the serve,
	// but only once it has come forward past receiveJumpLimitX - deep in its
	// own court (e.g. digging a serve that comes back fast off the back wall)
	// a full jump doesn't let it smash or block the serve, so there's no
	// reason to limit it there
	if (receiveLimited(side))
	{
		const float x = mPhysicWorld->getBlobPosition(side).x;
		const float limit = receiveJumpLimitX(side);
		const bool nearNet = side == LEFT_PLAYER ? x > limit : x < limit;
		if (nearNet)
			f *= Serve::RECEIVE_JUMP;
	}
	return f;
}

float DuelMatch::receiveJumpLimitX(PlayerSide side) const
{
	const float ownWall = side == LEFT_PLAYER ? LEFT_PLANE : RIGHT_PLANE;
	return ownWall + (NET_POSITION_X - ownWall) * Serve::RECEIVE_JUMP_ZONE;
}

bool DuelMatch::receiveLimited(PlayerSide side) const
{
	return serveBeta() && mPowerLock && mLockServer != NO_PLAYER && side != mLockServer;
}

bool DuelMatch::giant(PlayerSide side) const
{
	return mForcedGiant[side] || mAbilities.active(side, Ability::GIANT);
}

float DuelMatch::blobSize(PlayerSide side) const
{
	const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	float shrinkFactor = 1.f;
	if (mAbilities.active(other, Ability::SHRINK))
	{
		const int left = mAbilities.activeLeft(other, Ability::SHRINK);
		const int total = Abilities::info(Ability::SHRINK).duration;
		// 3 warning glimpses at start: blob size is STILL normal (1.0) so the player can react
		if (left > total - Abilities::SHRINK_GLIMPSE_STEPS)
			shrinkFactor = 1.f;
		else
			shrinkFactor = Abilities::SHRINK_SCALE;
	}
	return (giant(side) ? Abilities::GIANT_SCALE : 1.f) * shrinkFactor;
}

bool DuelMatch::abilityWall(PlayerSide side, float& x, float& top, float& bottom) const
{
	if (!mAbilities.active(side, Ability::WALL))
		return false;
	mPhysicWorld->getWallRect(side, x, top, bottom);
	return true;
}

bool DuelMatch::clone(PlayerSide side, Vector2& position, float& state) const
{
	if (!mPhysicWorld->cloneActive(side))
		return false;
	position = mPhysicWorld->getClonePosition(side);
	state = mPhysicWorld->getCloneState(side);
	return true;
}

/* Power shot: a much faster hit (up to POWER_SHOT_MAX times the normal
   speed) that follows the player's aim as closely as possible: the
   direction is only turned down as far as needed for the ball to clear the
   net and come down in the opponent's half before the back wall, so it never
   bounces back off the wall into the own court. From low down a fast ball
   cannot both clear the net and stay in, so a little topspin
   is added when needed. A touch played backwards
   leaves the ability armed for the next one, as does a ball that cannot be
   brought over at all (low and close to the net). */
bool DuelMatch::realAttack(PlayerSide side, const char** why) const
{
	auto no = [why](const char* reason) { if (why) *why = reason; return false; };
	const Vector2 blob = mPhysicWorld->getBlobPosition(side);
	const Vector2 ball = mPhysicWorld->getBallPosition();
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	if (mPhysicWorld->blobHitGround(side) || blob.y >= GROUND_PLANE_HEIGHT - 4.f)
		return no("on the ground");
	if (GROUND_PLANE_HEIGHT - blob.y < Abilities::POWER_SHOT_MIN_HEIGHT * blobSize(side))
		return no("jump too low");
	if ((ball.x - blob.x) * dir < -Abilities::POWER_SHOT_BEHIND * blobSize(side))
		return no("ball behind");
	if (ball.y > blob.y)
		return no("ball too low");
	return true;
}

bool DuelMatch::powerShot(PlayerSide side, const char** why)
{
	// only a real attack: a high jump, the ball met in front of the blob and
	// above its centre. Anything else (a ground touch, a low hop, a ball taken
	// behind or under the body) stays a normal touch and leaves it armed: from
	// there the fast flight was a strange lob nobody could read
	if (!realAttack(side, why))
		return false;

	const Vector2 vel = mPhysicWorld->getBallVelocity();
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	if (vel.x * dir < -2.f)
	{
		if (why) *why = "played backwards";
		return false;
	}

	if (!fastShot(side, vel, Abilities::POWER_SHOT_MAX))
	{
		if (why) *why = "no flight over the net";
		return false;
	}
	return true;
}

/* The ninja shadow's set on the second touch (the one that arms the super
   smash): not the bare bounce off its head, which went wherever the player
   stood (often backwards), but a set like a setter's. High, and down where
   the player can smash it:
   - at the net (a spike at the net) when the player runs at it, the
     opponent waits far from it and the player gets there in time;
   - else a little in front of the player, wherever it is: standing at the
     back it smashes from the back.
   Always in the own half, well short of the net (it never goes over), never
   much above the top of the screen. Without a net (soccer): the bounce. */
void DuelMatch::shadowSet(PlayerSide side)
{
	if (!mField().net)
		return;
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;   // towards the net
	const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	const Vector2 ball = mPhysicWorld->getBallPosition();
	const float player = mPhysicWorld->getBlobPosition(side).x;
	const float opponent = mPhysicWorld->getBlobPosition(other).x;
	const float g = BALL_GRAVITATION;
	// up as a normal hit, its top never above y = 60
	const float vy = -std::min(BALL_COLLISION_VELOCITY, std::sqrt(2.f * g * std::max(1.f, ball.y - 60.f)));
	// where a jumping player meets it: the ball centre 150 px above the head of a blob on the ground
	const float smashY = GROUND_PLANE_HEIGHT - BLOBBY_UPPER_SPHERE - BLOBBY_UPPER_RADIUS - BALL_RADIUS - 150.f;
	// steps until it comes down to there (y + vy t + g t^2 / 2 = smashY, falling)
	const float c = ball.y - smashY;
	const float disc = vy * vy - 2.f * g * c;
	if (disc < 0.f)
		return;   // (cannot happen with a ball below smashY)
	const float t = (-vy + std::sqrt(disc)) / g;
	// the ball in front of the head: the player stands this far behind it
	constexpr float AHEAD = 26.f;
	// the set at the net: the ball comes down well short of it, where a fast
	// smash still clears the net and dives in (closer, every flight hit the
	// net or flew long: the super smash failed)
	const float netSpot = NET_POSITION_X - dir * (NET_RADIUS + BALL_RADIUS + 80.f);
	const float wallSpot = (side == LEFT_PLAYER ? LEFT_PLANE : RIGHT_PLANE) + dir * (BALL_RADIUS + 60.f);
	auto inside = [&](float x) { return side == LEFT_PLAYER ? std::max(wallSpot, std::min(netSpot, x)) : std::min(wallSpot, std::max(netSpot, x)); };
	// how far forward the player surely gets in time: a human needs a moment
	// to see the set, run, stop under it and time the jump, so only about
	// half of the blob's speed counts, and never more than MAX_RUN. A player
	// standing farther back gets the set in front of it, not at the net
	constexpr float MAX_RUN = 150.f;
	const float run = std::min(MAX_RUN, BLOBBY_SPEED * 0.45f * t);
	float target = inside(player + dir * (AHEAD + 14.f));
	// a player standing (or going back) gets the set where it is, at the back
	// too: it smashes from there. Only one running at the net gets it ahead
	const bool running = mPhysicWorld->getBlobVelocity(side).x * dir > 1.f;
	const bool opponentDeep = std::fabs(opponent - NET_POSITION_X) > 200.f;
	const float toNet = ((netSpot - dir * AHEAD) - player) * dir;   // forward distance to the place under it
	if (running && opponentDeep && toNet <= run)
		target = netSpot;
	else if (running && toNet > run)
		target = inside(player + dir * std::min(AHEAD + 14.f, run));   // never farther ahead than it can run
	const float vx = std::max(-6.f, std::min(6.f, (target - ball.x) / t));
	mPhysicWorld->setBallVelocity(Vector2(vx, vy));
}

/* Super smash: the player's hit after the ninja shadow's set on the second
   touch. The same aimed fast shot as the power shot, a little slower, and
   the same realAttack guard: a mishit (low ball, no jump, ball behind or
   under the body) gets no boost at all. Unlike the power shot this one isn't
   forgiving (see the call site in step()): the attempt is spent either way,
   so a badly met ball plays out as the normal, un-powered touch it was -
   usually straight into the net, same as a real smash attempted on a bad set. */
bool DuelMatch::superSmash(PlayerSide side, const char** why)
{
	if (!realAttack(side, why))
		return false;
	const Vector2 vel = mPhysicWorld->getBallVelocity();
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	if (vel.x * dir < -2.f)
	{
		if (why) *why = "played backwards";
		return false;
	}
	if (!fastShot(side, vel, Abilities::SUPER_SMASH_MAX))
	{
		if (why) *why = "no flight over the net";
		return false;
	}
	return true;
}

/* The fast flight of the power shot / super smash:
   Driven by physical variables (lift, run-up, impact dx, directional bias)
   and solved via the Best-Fit target solver ensuring defensibility (ATTACK_MIN_FLIGHT_STEPS). */
bool DuelMatch::fastShot(PlayerSide side, Vector2 vel, float baseMax, float startAngle, float steepest)
{
	(void)startAngle;
	(void)steepest;
	const Vector2 pos = mPhysicWorld->getBallPosition();
	const Vector2 blobPos = mPhysicWorld->getBlobPosition(side);
	const Vector2 blobVel = mPhysicWorld->getBlobVelocity(side);
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;

	auto clamp01 = [](float x) { return std::max(0.f, std::min(1.f, x)); };
	const float lift = std::max(0.f, GROUND_PLANE_HEIGHT - blobPos.y);
	const float runup = std::max(0.f, blobVel.x * dir);
	const float dx = (pos.x - blobPos.x) * dir;
	const float liftNorm = clamp01(lift / 150.f);
	const float runNorm = clamp01(runup / 4.5f);

	int inputDir = 0;
	if (side == LEFT_PLAYER)
	{
		if (mTransformedInput[side].right) inputDir += 1;
		if (mTransformedInput[side].left) inputDir -= 1;
	}
	else
	{
		if (mTransformedInput[side].left) inputDir += 1;
		if (mTransformedInput[side].right) inputDir -= 1;
	}

	// Modulate desired factor by jump height and run-up
	const float desiredMult = baseMax * (0.88f + 0.07f * liftNorm + 0.05f * runNorm);
	const float baseSpeed = vel.length() * desiredMult;

	const float targetX = Serve::spikeTargetX(dx, lift, runup, inputDir, false);

	BestSpikeFit fit = solveVariedSpike(side, pos, baseSpeed, 1.0f, targetX,
	                                    Serve::ATTACK_MIN_FLIGHT_STEPS, mField(), false, pos.x, pos.y, vel.x, vel.y);
	if (fit.found)
	{
		mPhysicWorld->setBallVelocity(fit.vel);
		mPhysicWorld->setBallGravity(fit.gravity);
		mPhysicWorld->ignoreBlobCollision(side, 15);
		return true;
	}
	return false;
}

/* Jetpack exhaust flame cushion: catches balls flying under the hovering blob
   and returns them over the net with the same soft lob as guardian orbs. */
bool DuelMatch::jetpackExhaustStep(PlayerSide p)
{
	if (!mField().net || !mLogic->isBallValid() || !mAbilities.active(p, Ability::JETPACK))
		return false;
	const Vector2 blob = mPhysicWorld->getBlobPosition(p);
	// only when in the air (climbing or hovering with jetpack)
	if (mPhysicWorld->blobHitGround(p) || blob.y >= GROUND_PLANE_HEIGHT - 35.f)
		return false;
	const Vector2 ball = mPhysicWorld->getBallPosition();
	const bool inOwnHalf = (p == LEFT_PLAYER) ? (ball.x < NET_POSITION_X) : (ball.x > NET_POSITION_X);
	if (!inOwnHalf)
		return false;
	const float k = blobSize(p);
	const float feetY = blob.y + 36.f * k;
	const float exhaustTop = feetY;
	const float exhaustBottom = std::min(GROUND_PLANE_HEIGHT_MAX, feetY + Abilities::JETPACK_EXHAUST_H * k);
	const float exhaustLeft = blob.x - Abilities::JETPACK_EXHAUST_W * k;
	const float exhaustRight = blob.x + Abilities::JETPACK_EXHAUST_W * k;
	if (ball.x + BALL_RADIUS > exhaustLeft && ball.x - BALL_RADIUS < exhaustRight &&
	    ball.y + BALL_RADIUS > exhaustTop && ball.y - BALL_RADIUS < exhaustBottom)
	{
		return true;
	}
	return false;
}

/* Guardian orb: the ball bursts it and goes back over the net as a soft lob
   to the middle of the other court (no smash: an orb at the net would be
   unbeatable). The lob is the slowest flight that clears the net there. */
bool DuelMatch::shieldStep()
{
	if (!mField().net || !mLogic->isBallValid())
		return false;
	const Vector2 ball = mPhysicWorld->getBallPosition();
	const Vector2 vel = mPhysicWorld->getBallVelocity();
	if (vel.y <= 0.f || ball.y + BALL_RADIUS < GROUND_PLANE_HEIGHT_MAX - Abilities::SHIELD_HEIGHT)
		return false;
	const PlayerSide side = ball.x < NET_POSITION_X ? LEFT_PLAYER : RIGHT_PLAYER;
	if (!mAbilities.active(side, Ability::SHIELD) || std::fabs(ball.x - NET_POSITION_X) < BALL_RADIUS + NET_RADIUS)
		return false;
	// the blob (or its shadow) is at the ball: it plays it itself
	Vector2 clonePos;
	float cloneState;
	if (std::fabs(mPhysicWorld->getBlobPosition(side).x - ball.x) < Abilities::SHIELD_BLOB_NEAR * blobSize(side) ||
	    (clone(side, clonePos, cloneState) && std::fabs(clonePos.x - ball.x) < Abilities::SHIELD_BLOB_NEAR))
		return false;
	shieldSave(side);
	return true;
}

/* The shield saves: the ball goes high up, towards the middle of the own
   half, and the touches start again: a real second chance. Before it bounced
   on with the incoming pace (often into the net or the wall) and the touches
   already used still counted: the point was lost anyway. */
void DuelMatch::shieldSave(PlayerSide side)
{
	mAbilities.consume(side, Ability::SHIELD);
	mAbilities.fx(side).save = 75;
	if (mLog)
		mLog->powerFx(*this, side, Ability::SHIELD, "saved");
	const float mid = side == LEFT_PLAYER ? NET_POSITION_X / 2.f : NET_POSITION_X * 1.5f;
	const float vy = -15.f;
	// the same curve at any tempo (the clock scales time, not distance)
	const float flight = 2.f * -vy / BALL_GRAVITATION;
	const float vx = std::max(-4.f, std::min(4.f, (mid - mPhysicWorld->getBallPosition().x) / flight));
	mPhysicWorld->setBallVelocity(Vector2(vx, vy));
	mPhysicWorld->setBallGravity(1.f);
	// the ball rises through the own blob (and its shadow) up to the top of
	// its curve: a blob in the air over the save no longer meets it from
	// below, which sent it straight back down for a point against
	const float rise = -vy / (BALL_GRAVITATION * std::max(0.5f, ballTimeScale()));
	mPhysicWorld->ignoreBlobCollision(side, (int)std::ceil(rise));
	if (mLogic->getTouches(side) > 0)
		mLogic->onBlocked(side);
}

void DuelMatch::orbReturn(PlayerSide side)
{
	const Vector2 pos = mPhysicWorld->getBallPosition();
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	// not a gift in the middle of the other court: short behind the net when
	// the opponent waits deep, deep when it waits at the net (the free part of
	// its half), still a lob it can reach
	const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	const float oppPast = (mPhysicWorld->getBlobPosition(other).x - NET_POSITION_X) * dir;
	const float shortSpot = 90.f, deepSpot = 290.f;
	const float spot = std::fabs(oppPast - shortSpot) > std::fabs(oppPast - deepSpot) ? shortSpot : deepSpot;
	const float target = NET_POSITION_X + dir * spot;
	bool found = false;
	float bestCost = 1e9f;
	Vector2 bestV;
	for (float vy = -9.5f; vy >= -12.5f; vy -= 0.5f)
	{
		for (float vx = 1.5f; vx <= 7.5f; vx += 0.25f)
		{
			Vector2 b = pos, v(dir * vx, vy);
			bool ok = false;
			float landX = 0.f;
			for (int t = 0; t < 300; ++t)
			{
				b += Vector2(0, 0.5f * BALL_GRAVITATION) + v;
				v.y += BALL_GRAVITATION;
				// Strictly reject any flight that comes within 60px of either back wall
				if (b.y < -40.f || b.x - BALL_RADIUS <= LEFT_PLANE + 60.f || b.x + BALL_RADIUS >= RIGHT_PLANE - 60.f)
					break;
				if (mField().net && ((std::fabs(b.x - NET_POSITION_X) < BALL_RADIUS + NET_RADIUS && b.y > NET_SPHERE_POSITION) ||
				    Vector2(b, Vector2(NET_POSITION_X, NET_SPHERE_POSITION)).length() < BALL_RADIUS + NET_RADIUS))
					break;
				if (b.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
				{
					landX = b.x;
					// Landing must be comfortably inside opponent court and at least 80px from opponent back wall
					if (side == LEFT_PLAYER)
						ok = (landX >= NET_POSITION_X + 60.f && landX <= RIGHT_PLANE - 80.f);
					else
						ok = (landX <= NET_POSITION_X - 60.f && landX >= LEFT_PLANE + 80.f);
					break;
				}
			}
			if (!ok)
				continue;
			// Safe lob: prioritize landing in the middle of opponent half, penalize excessive velocity
			const float cost = std::fabs(landX - target) * 2.0f + 3.f * Vector2(vx, vy).length();
			if (cost < bestCost)
			{
				found = true;
				bestCost = cost;
				bestV = Vector2(dir * vx, vy);
			}
		}
	}
	if (found)
	{
		mPhysicWorld->setBallVelocity(bestV);
	}
	else
	{
		// Analytical safe gentle lob directly aimed at the center of the opponent's court
		const float vy = -11.5f;
		const float g = BALL_GRAVITATION;
		const float dy = std::max(0.f, GROUND_PLANE_HEIGHT_MAX - BALL_RADIUS - pos.y);
		const float flightTime = (-vy + std::sqrt(vy * vy + 2.f * g * dy)) / g;
		const float safeVx = std::max(2.0f, std::min(5.0f, std::fabs(target - pos.x) / std::max(1.f, flightTime)));
		mPhysicWorld->setBallVelocity(Vector2(dir * safeVx, vy));
	}
	mPhysicWorld->setBallGravity(1.f);
	mPhysicWorld->ignoreBlobCollision(side, 15);
}
/* Heavy ball: the reception of the victim is the weakest touch, every
   following one of the same attack a little stronger (the touches of the
   team so far pick the step); it ends when the ball is back in the shooter's
   half. */
float DuelMatch::hitFactor(PlayerSide side) const
{
	const int touches = mLogic->getTouches(side);
	float factor = 1.f;
	if (mHeavyAgainst == side)
		factor = Abilities::HEAVY_BALL_FACTORS[std::max(0, std::min(touches, Abilities::HEAVY_BALL_STEPS - 1))];
	// super blob: a little harder (on a heavy ball too)
	if (mAbilities.active(side, Ability::SUPER_BLOB))
		factor *= Abilities::SUPER_HIT;
	return factor;
}

/* Rising tempo: the ball went over the net from \p sender.
   - a direct return (one touch): a smash or a block at the net adds tempo
     progress; another direct return adds progress if the ball came in direct
     too (chaining two in a row), else it starts the chain. A touch backwards
     off the back wall straight over is a direct return too;
   - an attack of several touches breaks the chain; closed by a jump smash
     (or power shot, ninja super smash) it adds tempo progress;
   - a ball that went back without a touch (wall, shield, orb): nothing.
   A rise comes at most every TEMPO_RAISE_GAP steps: blocks bouncing between
   both blobs at the net (several touches in a moment) raise it only once.
   A super blob's hit raises it twice as much (TEMPO_SUPER_RAISE). */
void DuelMatch::tempoCrossed(PlayerSide sender)
{
	if (mTempoSkip)
	{
		mTempoSkip = false;   // the serve
		return;
	}
	const int touches = mLogic->getTouches(sender);
	if (touches == 0)
		return;   // no touch (wall, shield, orb): as it is
	const int amount = mAbilities.active(sender, Ability::SUPER_BLOB) ? Abilities::TEMPO_SUPER_RAISE : 1;
	if (touches >= 2)
	{
		if (mTempoSmash[sender])
			raiseTempo(amount);
		mTempoChain = false;
	}
	else
	{
		if (mTempoSmash[sender] || mTempoBlock[sender] || mTempoChain)
			raiseTempo(amount);
		mTempoChain = true;
	}
}

void DuelMatch::raiseTempo(int amount)
{
	const bool duel = mDuel.touches > 0 && mStepCount - mDuel.lastStep <= Abilities::TEMPO_DUEL_GAP;
	if (duel && mDuel.sides == 3)
		return;   // a duel at the net raises once it is over (duelOver)
	if (mStepCount - mTempoRaiseStep < Abilities::TEMPO_RAISE_GAP)
		return;   // just raised: a flurry of touches at the net counts once
	mTempoRaiseStep = mStepCount;
	addTempoProgress(amount);
	if (duel)
		++mDuel.raised;   // the block that opened a duel: part of its rise
}

/* Moves mTempoProgress by \p amount through the exponential ramp
   (Abilities::tempoGap / Abilities::tempoFallGap). Positive amounts advance
   towards the next level; negative amounts consume the current level's progress
   first, then the level's fall cushion (tempoFallGap) before dropping to the
   lower level. Decreasing is easier than increasing, but reaching tempo 2 does
   not drop within 2 soft volleys. */
void DuelMatch::addTempoProgress(int amount)
{
	if (amount > 0)
	{
		while (amount > 0 && mTempo < Abilities::TEMPO_MAX)
		{
			const int gap = Abilities::tempoGap(mTempo);
			mTempoProgress += amount;
			if (mTempoProgress < gap)
				return;
			amount = mTempoProgress - gap;
			mTempoProgress = 0;
			++mTempo;
		}
		if (mTempo >= Abilities::TEMPO_MAX)
			mTempoProgress = 0;
	}
	else if (amount < 0)
	{
		while (amount < 0 && mTempo > 0)
		{
			if (mTempoProgress > 0)
			{
				const int take = std::min(-amount, mTempoProgress);
				mTempoProgress -= take;
				amount += take;
			}
			else
			{
				const int fallGap = Abilities::tempoFallGap(mTempo);
				const int needed = fallGap + mTempoProgress;
				if (-amount < needed)
				{
					mTempoProgress += amount;
					return;
				}
				amount += needed;
				--mTempo;
				mTempoProgress = 0;
			}
		}
		if (mTempo == 0 && mTempoProgress < 0)
			mTempoProgress = 0;
	}
}

/* A duel at the net: touches with the ball near the net and the blob in the
   air, coming from both sides within TEMPO_DUEL_GAP steps of each other.
   Only from the answer of the second side on is it a duel. */
bool DuelMatch::duelTouch(PlayerSide side, const Vector2& ball)
{
	const bool air = mPhysicWorld->getBlobPosition(side).y < GROUND_PLANE_HEIGHT - Abilities::TEMPO_DUEL_AIR;
	const bool atNet = std::fabs(ball.x - NET_POSITION_X) < Abilities::TEMPO_DUEL_ZONE;
	if (!air || !atNet)
	{
		duelOver();
		return false;
	}
	if (mDuel.touches > 0 && mStepCount - mDuel.lastStep > Abilities::TEMPO_DUEL_GAP)
		duelOver();
	++mDuel.touches;
	mDuel.sides |= side == LEFT_PLAYER ? 1 : 2;
	mDuel.last = side;
	mDuel.lastStep = mStepCount;
	return mDuel.sides == 3;
}

/* The end of a duel: both sides played, at least two touches: the tempo
   progress goes up by TEMPO_DUEL_SHORT_RAISE units, from TEMPO_DUEL_LONG
   touches on by TEMPO_DUEL_LONG_RAISE (the block that opened it counts in).
   A duel used to jump straight to tempo 1: a single exchange at the net in
   the first rally was enough */
void DuelMatch::duelOver()
{
	if (mDuel.sides == 3 && mDuel.touches >= 2)
	{
		addTempoProgress(mDuel.touches >= Abilities::TEMPO_DUEL_LONG ? Abilities::TEMPO_DUEL_LONG_RAISE
		                                                             : Abilities::TEMPO_DUEL_SHORT_RAISE);
		mTempoRaiseStep = mStepCount;
	}
	mDuel = NetDuel();
}

/* Serve / receive training: DRILL steps after the serve touch the rally
   stops, whatever happens, and the next serve starts (the fixed server's),
   without a point: as after a point, but the ball does not have to land. A
   rally that ends earlier goes on as usual (the next serve after the point). */
void DuelMatch::drillStep()
{
	if (mDrillSteps <= 0)
		return;
	const bool running = mLogic->isGameRunning();
	// the classic serve: the clock starts with the first touch
	if (!serveBeta() && running && !mDrillRunning && mLogic->isBallValid() && mDrillT < 0)
		mDrillT = 0;
	mDrillRunning = running;
	if (mDrillT < 0 || !mLogic->isBallValid())
		return;
	if (++mDrillT < mDrillSteps)
		return;
	mAbilities.endAll();
	mTempo = 0;
	mTempoProgress = 0;
	mTempoSkip = true;
	mTempoChain = false;
	mTempoSmash[LEFT_PLAYER] = mTempoSmash[RIGHT_PLAYER] = false;
	mTempoBlock[LEFT_PLAYER] = mTempoBlock[RIGHT_PLAYER] = false;
	mPhysicWorld->setBallTimeScale(1.f);
	mHeavyAgainst = NO_PLAYER;
	mDuel = NetDuel();
	mFloat = FloatFlight();
	mSkyLong = NO_PLAYER;
	mSkyFall = false;
	mSuperSmash[LEFT_PLAYER] = mSuperSmash[RIGHT_PLAYER] = false;
	mFirstTouchByPlayer[LEFT_PLAYER] = mFirstTouchByPlayer[RIGHT_PLAYER] = false;
	mLogic->onBlocked(LEFT_PLAYER);    // both sides: no touches counted
	mLogic->onBlocked(RIGHT_PLAYER);
	mBallHalf = NO_PLAYER;             // the ball jumps back: no crossing of the net
	endServe();
	const PlayerSide server = mFixedServer != NO_PLAYER ? mFixedServer : mLogic->getServingPlayer();
	setServingPlayer(server);   // the ball back, a new serve (its clock off)
	mEvents.emplace_back(MatchEvent::RESET_BALL, NO_PLAYER, 0);
}

/* The tutorial's ball launcher (setFeed): the ball waits at the launcher in
   play but not running (as the classic serve's ball), then flies off; the
   rules play the rally as usual, and once the ball is dead the next one
   comes. Nobody serves. */
void DuelMatch::setFeed(PlayerSide side, const Feed& feed)
{
	mFeedOn = true;
	mFeedSide = side;
	mFeed = feed;
	startFeed();
}

void DuelMatch::startFeed()
{
	mAbilities.endAll();
	endServe();
	resetBall(NO_PLAYER);
	mPhysicWorld->setBallPosition(mFeed.pos);
	mPhysicWorld->setBallTimeScale(1.f);
	mLogic->onServe();                 // in play, not running: it waits
	mLogic->onBlocked(LEFT_PLAYER);    // no touches yet
	mLogic->onBlocked(RIGHT_PLAYER);
	mBallHalf = NO_PLAYER;
	mTempo = 0;
	mTempoProgress = 0;
	mTempoSkip = true;
	mTempoChain = false;
	mFeedT = 0;
	mFeedIdle = 0;
	mFeedDead = -1;
	mEvents.emplace_back(MatchEvent::RESET_BALL, NO_PLAYER, 0);
}

void DuelMatch::feedInput()
{
	// the opponent is a ghost: the ball goes through it
	mPhysicWorld->ignoreBlobCollision(mFeedSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER, 2);
	const bool up = mTransformedInput[mFeedSide].up;
	const bool press = up && !mFeedUp;
	mFeedUp = up;
	if (mFeedT < 0 || !mLogic->isBallValid() || mLogic->isGameRunning())
		return;
	++mFeedT;
	// on the jump: launched in the step of the press, before the physics, so
	// the ball and the jump start together (the shot is timed by the launch)
	const bool go = mFeed.onJump ? press && mFeedT > 10 && mPhysicWorld->blobHitGround(mFeedSide)
	                             : mFeedT >= FEED_HANG;
	if (!go)
		return;
	mPhysicWorld->setBallVelocity(mFeed.vel);
	mLogic->onToss();
	mFeedT = -1;
}

void DuelMatch::feedAfter()
{
	if (mFeedT >= 0)
	{
		// a touch at the launcher started it (it cannot be reached: safety)
		if (mLogic->isGameRunning())
			mFeedT = -1;
		return;
	}
	if (!mLogic->isBallValid())
	{
		if (++mFeedDead >= FEED_AFTER)
			startFeed();
	}
	else if (++mFeedIdle >= FEED_MAX)
		startFeed();
}

void DuelMatch::duelStep()
{
	if (mDuel.touches == 0)
		return;
	if (!mLogic->isBallValid())
		mDuel = NetDuel();   // the point is over: the tempo is back to calm anyway
	else if (mStepCount - mDuel.lastStep > Abilities::TEMPO_DUEL_GAP)
		duelOver();
}
/* A counted touch of \p side, the \p touches-th of its team:
   touches from the 2nd on cool down tempo progress by 1 point each,
   breaking the direct return chain. */
void DuelMatch::tempoTouched(int touches)
{
	if (touches >= 2)
	{
		addTempoProgress(-1);
		mTempoChain = false;
	}
}

float DuelMatch::ballTimeScale() const
{
	return 1.f + Abilities::TEMPO_STEP * tempo();
}

float DuelMatch::getBallGravity() const
{
	return mPhysicWorld->getBallGravity();
}

bool DuelMatch::orb(PlayerSide side, int i, Vector2& position) const
{
	return mPhysicWorld->orbPosition(side, i, position);
}

void DuelMatch::step()
{
	// in pause mode, step does nothing
	if(mPaused)
		return;
	++mStepCount;

	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		PlayerInputAbs raw = mInputSources[side]->updateInput();
		// a client of a dedicated server only sends the tap: the server uses it
		// and its state comes back (a guess here flashed the button)
		if (raw.getPower() > 0 && !mRemote)
		{
			// the advanced serve: the server's power button is the underhand serve's
			if (mServe.phase == Serve::HOLD && side == mServe.server)
				toggleServeUnder(side);
			else
				useAbility(side, raw.getPower() - 1);
		}
		mTransformedInput[side] = raw.toPlayerInput(this);
	}

	if(!mRemote)
	{
		mTransformedInput[LEFT_PLAYER] = mLogic->transformInput( mTransformedInput[LEFT_PLAYER], LEFT_PLAYER );
		mTransformedInput[RIGHT_PLAYER] = mLogic->transformInput( mTransformedInput[RIGHT_PLAYER], RIGHT_PLAYER );
	}
	// advanced serve: the gauge, the lock and the toss read the server's input
	if (mServe.phase != Serve::NONE)
		serveInput();
	if (mFeedOn)
		feedInput();

	// do steps in physic and logic
	// a dead ball ends every power (safety net: nothing may keep running
	// until the serve, the server must be able to land)
	if (!mLogic->isBallValid())
		mAbilities.endAll();
	applyAbilities();
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		// jetpack: while jump is held in the air the blob climbs; released it
		// falls normally (touch, keys and bots alike)
		if (mLogic->isBallValid() && mAbilities.active(p, Ability::JETPACK) && mTransformedInput[p].up && !mPhysicWorld->blobHitGround(p))
			mPhysicWorld->jetpackThrust(p, Abilities::JETPACK_THRUST, Abilities::JETPACK_MAX_UP, Abilities::JETPACK_CEILING);
	}
	mPhysicWorld->step( mTransformedInput[LEFT_PLAYER], mTransformedInput[RIGHT_PLAYER],
						mLogic->isBallValid(), mLogic->isGameRunning() );
	serveHold();
	bool orbFired[MAX_PLAYERS] = {false, false};
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (mPhysicWorld->wallHit(p))
		{
			const PlayerSide opp = (p == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER);
			const bool superShot = (mAbilities.fx(opp).ballTrail > 0) || mSuperSmash[opp];
			if (superShot)
			{
				mWallHp[p] = 0;
				mAbilities.fx(p).wallCracks = 3;
				mAbilities.fx(p).wallBroken = 25;
				mAbilities.consume(p, Ability::WALL);
				if (mLog)
					mLog->powerFx(*this, p, Ability::WALL, "shattered by super shot");
			}
			else
			{
				mWallHp[p] = std::max(0, mWallHp[p] - 1);
				mAbilities.fx(p).wallCracks = Abilities::WALL_MAX_HITS - mWallHp[p];
				if (mWallHp[p] <= 0)
				{
					mAbilities.fx(p).wallBroken = 25;
					mAbilities.consume(p, Ability::WALL);
					if (mLog)
						mLog->powerFx(*this, p, Ability::WALL, "broken");
				}
				else if (mLog && mAbilities.fx(p).wallHit == 0)
				{
					mLog->powerFx(*this, p, Ability::WALL, "blocked", std::to_string(mWallHp[p]) + " left");
				}
			}
			mAbilities.fx(p).wallHit = 20;
			mLogic->onBlocked(opp);
		}
		// jetpack: fiery exhaust cushion under the blob while flying
		if (jetpackExhaustStep(p))
		{
			orbFired[p] = true;
			if (mLog)
				mLog->powerFx(*this, p, Ability::JETPACK, "jet exhaust return");
			mAbilities.fx(p).jetExhaustHit = 25;
			mLogic->onBlocked(p == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER);
			// the flame's save spends what is left of the jetpack: one save a
			// jetpack (hovering low over the own court was a wall for 7 s)
			mAbilities.consume(p, Ability::JETPACK);
		}
		// guardian orb: burst, the ball flies back at once (no touch; the
		// attacker's touches start again, as after a block)
		if (mPhysicWorld->orbHit(p))
		{
			// aimed after the events below (a contact there resets the topspin)
			orbFired[p] = true;
			if (mLog)
				mLog->powerFx(*this, p, Ability::ORBS, "burst", std::to_string(mPhysicWorld->orbCount(p)) + " left");
			mAbilities.fx(p).orbHit = 24;
			mAbilities.fx(p).orbHitPos = mPhysicWorld->orbHitPosition(p);
			mLogic->onBlocked(p == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER);
			if (mPhysicWorld->orbCount(p) == 0)
				mAbilities.consume(p, Ability::ORBS);
		}
	}
	// a ball that crosses the net into a half gives that side its touches back.
	// Normally the opponent's touch does it; but a ball can come back without
	// one (the shield bounces it, the wall blocks it): the side that sent it
	// over with three touches would lose at once on its next touch
	if (mField().net && mLogic->isBallValid())
	{
		const PlayerSide half = mPhysicWorld->getBallPosition().x < NET_POSITION_X ? LEFT_PLAYER : RIGHT_PLAYER;
		if (mBallHalf != NO_PLAYER && half != mBallHalf && mLogic->getTouches(half) > 0)
			mLogic->onBlocked(half);
		if (mBallHalf != NO_PLAYER && half != mBallHalf)
		{
			mSuperSmash[LEFT_PLAYER] = mSuperSmash[RIGHT_PLAYER] = false;   // over the net: gone
			mFirstTouchByPlayer[LEFT_PLAYER] = mFirstTouchByPlayer[RIGHT_PLAYER] = false;
			tempoCrossed(mBallHalf);
		}
		mBallHalf = half;
	}
	else
		mBallHalf = NO_PLAYER;
	if (!mLogic->isBallValid())
	{
		mSuperSmash[LEFT_PLAYER] = mSuperSmash[RIGHT_PLAYER] = false;
		mFirstTouchByPlayer[LEFT_PLAYER] = mFirstTouchByPlayer[RIGHT_PLAYER] = false;
		mTempo = 0;          // a new rally starts calm
		mTempoProgress = 0;
		mTempoSkip = true;
		mTempoChain = false;
		mTempoSmash[LEFT_PLAYER] = mTempoSmash[RIGHT_PLAYER] = false;
		mTempoBlock[LEFT_PLAYER] = mTempoBlock[RIGHT_PLAYER] = false;
	}

	// a heavy ball stays heavy until it comes back over the net into the
	// shooter's half (or the shooter touches it again: below)
	if (mHeavyAgainst != NO_PLAYER)
	{
		const float x = mPhysicWorld->getBallPosition().x;
		const bool inVictimHalf = mHeavyAgainst == LEFT_PLAYER ? x < NET_POSITION_X : x > NET_POSITION_X;
		if (inVictimHalf)
			mHeavyCrossed = true;
		else if (mHeavyCrossed)
			mHeavyAgainst = NO_PLAYER;
	}
	mLogic->step( getState() );

	// check for all hit events

	// process events
	// process all physics events and relay them to logic
	// the topspin of a power shot ends with the first contact (blob, ground, net, wall)
	bool contact = !mEvents.empty();
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		contact = contact || mPhysicWorld->wallHit(p);
	if (contact)
		mPhysicWorld->setBallGravity(1.f);

	// the shield catches a ball low over the own floor (before the floor)
	const bool shielded = shieldStep();
	const bool jetSaved = mAbilities.fx(LEFT_PLAYER).jetExhaustHit == 25 || mAbilities.fx(RIGHT_PLAYER).jetExhaustHit == 25;
	if (shielded || jetSaved)
	{
		// saved in the step it reached the floor: that contact is gone
		mEvents.erase(std::remove_if(mEvents.begin(), mEvents.end(),
		              [](const MatchEvent& e) { return e.event == MatchEvent::BALL_HIT_GROUND; }), mEvents.end());
		mPhysicWorld->setBallGravity(1.f);
	}

	// (by index, on a copy: the handlers below add events of their own - the
	// serve's - and a growing vector would leave a reference dangling)
	const std::size_t eventCount = mEvents.size();
	for (std::size_t eventIndex = 0; eventIndex < eventCount; ++eventIndex)
	{
		const MatchEvent event = mEvents[eventIndex];
		switch( event.event )
		{
			case MatchEvent::BALL_HIT_BLOB:
				if (event.side != mServeFlight)
					mServeFlight = NO_PLAYER;   // the receiver touched the serve
				// heavy ball: from this touch on the opponent's hits are weak
				if (mLogic->isBallValid() && mAbilities.active(event.side, Ability::HEAVY_BALL))
				{
					mAbilities.consume(event.side, Ability::HEAVY_BALL);
					if (mLog)
						mLog->powerFx(*this, event.side, Ability::HEAVY_BALL, "heavy");
					mHeavyAgainst = event.side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
					mHeavyCrossed = false;
				}
				{
				// power shot (never on a touch of the ninja's shadow)
				const char* keptWhy = nullptr;
				if (mLogic->isBallValid() && mAbilities.active(event.side, Ability::POWER_SHOT)
				    && !mPhysicWorld->lastTouchByClone(event.side) && !powerShot(event.side, &keptWhy))
				{
					// one line per touch (a contact lasts a few steps)
					if (mLog && mStepCount - mPowerKeptStep[event.side] > 10)
						mLog->powerFx(*this, event.side, Ability::POWER_SHOT, "kept", keptWhy ? keptWhy : "");
					mPowerKeptStep[event.side] = mStepCount;
				}
				else if (mLogic->isBallValid() && mAbilities.active(event.side, Ability::POWER_SHOT)
				         && !mPhysicWorld->lastTouchByClone(event.side))
				{
					mAbilities.consume(event.side, Ability::POWER_SHOT);
					if (mLog)
						mLog->powerFx(*this, event.side, Ability::POWER_SHOT, "fired");
#ifdef BLOBBY_CHEATS
					if (g_bvRecordFrame > 0)
						std::printf("BV_RECORD smash %s power frame %d blob %.0f %.0f ball %.0f %.0f\n", event.side == LEFT_PLAYER ? "left" : "right", g_bvRecordFrame,
						            mPhysicWorld->getBlobPosition(event.side).x, mPhysicWorld->getBlobPosition(event.side).y,
						            mPhysicWorld->getBallPosition().x, mPhysicWorld->getBallPosition().y);
#endif
					mAbilities.fx(event.side).ballTrail = 50;
					mSuperSmash[event.side] = false;   // already a fast shot
					mFirstTouchByPlayer[event.side] = false;
				}
				}
				// ninja: the shadow's set on the second touch arms the player's
				// super smash, the player's next hit fires it (a hit played
				// backwards keeps it; the ball crossing the net ends it).
				// The ball only becomes eligible for the super smash if the sequence was exactly Player -> Clone.
				if (mLogic->isBallValid())
				{
					const bool cloneTouch = mPhysicWorld->lastTouchByClone(event.side);
					const int touchesBefore = mLogic->getTouches(event.side);
					if (cloneTouch)
					{
						if (touchesBefore == 0)
						{
							mFirstTouchByPlayer[event.side] = false;
							mSuperSmash[event.side] = false;
						}
						else if (touchesBefore == 1 && mFirstTouchByPlayer[event.side])
						{
							mSuperSmash[event.side] = true;
							shadowSet(event.side);
							if (mLog)
								mLog->powerFx(*this, event.side, Ability::NINJA, "ninja set");
							mAbilities.fx(event.side).ninjaSet = 25;
						}
						else
						{
							mSuperSmash[event.side] = false;
						}
					}
					else if (mSuperSmash[event.side])
					{
						// a one-shot finisher: attempted either way, so a
						// mishit (see superSmash / realAttack) doesn't stay
						// armed for another try - it plays out as the weak,
						// un-powered touch it was
						const char* why = "";
						const bool smashed = superSmash(event.side, &why);
						mSuperSmash[event.side] = false;
						mFirstTouchByPlayer[event.side] = false;
						if (smashed)
						{
							if (mLog)
								mLog->powerFx(*this, event.side, Ability::NINJA, "super smash");
#ifdef BLOBBY_CHEATS
							if (g_bvRecordFrame > 0)
								std::printf("BV_RECORD smash %s ninja frame %d blob %.0f %.0f ball %.0f %.0f\n", event.side == LEFT_PLAYER ? "left" : "right", g_bvRecordFrame,
						            mPhysicWorld->getBlobPosition(event.side).x, mPhysicWorld->getBlobPosition(event.side).y,
						            mPhysicWorld->getBallPosition().x, mPhysicWorld->getBallPosition().y);
#endif
							mAbilities.fx(event.side).ballTrail = 50;
							mAbilities.fx(event.side).ninjaSmash = 30;
						}
						else if (mLog)
							mLog->powerFx(*this, event.side, Ability::NINJA, std::string("super smash missed (") + why + ")");
					}
					else if (touchesBefore == 0)
					{
						mFirstTouchByPlayer[event.side] = true;
						if (mAbilities.active(event.side, Ability::NINJA))
							mAbilities.fx(event.side).ninjaReceive = 20;
					}
					else
					{
						// Player hit on touch 1 or 2 without clone setting
						mFirstTouchByPlayer[event.side] = false;
					}
				}
				{
					// extra touches: only a touch beyond the normal three uses one up
					const bool wasExtraTouch = mAbilities.extraTouches(event.side) > 0 && mLogic->isBallValid() &&
					                           mLogic->getTouches(event.side) >= Abilities::NORMAL_TOUCHES;
					if (wasExtraTouch && mLogic->giveTouchBack(event.side))
						mAbilities.useExtraTouch(event.side);

					// rising tempo: what kind of touch was it?
					const Vector2 v = mPhysicWorld->getBallVelocity();
					const float forward = event.side == LEFT_PLAYER ? v.x : -v.x;
					const bool powered = mAbilities.enabled() && mAbilities.fx(event.side).ballTrail == 50;   // power shot, super smash
					const bool clone = mPhysicWorld->lastTouchByClone(event.side);
					const int before = mLogic->getTouches(event.side);
					mLogic->onBallHitsPlayer( event.side );
					const int after = mLogic->getTouches(event.side);
					serveTouched(event.side, before, after);

					// a heavy ball ends when its shooter touches it again after it
					// went over: a block at the net (the ball still on the other
					// side) left it heavy, block after block
					if (mHeavyAgainst != NO_PLAYER && event.side != mHeavyAgainst && mHeavyCrossed && after > before)
					{
						mHeavyAgainst = NO_PLAYER;
						if (mLog)
							mLog->powerFx(*this, event.side, Ability::HEAVY_BALL, "light again (touched)");
					}

					// the first touch of the receiving side frees the powers
					if (mPowerLock && after > before)
					{
						if (mLockServer == NO_PLAYER)
							mLockServer = event.side;
						else if (event.side != mLockServer)
							mPowerLock = false;
					}
					if (mTempoOn && mLogic->isBallValid() && after > before)
					{
						// a block: a first touch at the net
						const bool inAir = mPhysicWorld->getBlobPosition(event.side).y < GROUND_PLANE_HEIGHT - 12.f;
						const bool atNet = std::fabs(mPhysicWorld->getBallPosition().x - NET_POSITION_X) < 80.f;
						// a duel at the net (both blobs in the air): counted when it is over
						const bool duel = !clone && duelTouch(event.side, mPhysicWorld->getBallPosition());
						const bool block = duel || (!powered && inAir && after == 1 && atNet);
						// a smash: jump smash (blob in the air, hit downwards or fast forward) or a power shot
						const bool smash = !block && (powered || (inAir && v.y > -3.f && forward > 4.f));
						mTempoSmash[event.side] = smash;
						mTempoBlock[event.side] = block;
						// only a real set slows the rally (not the ninja's touches, not
						// a smash, not a block, not a duel at the net)
						if (!smash && !block && !clone)
							tempoTouched(after);
					}
				}
				break;
			case MatchEvent::BALL_HIT_GROUND:
				// shield: a ball landing on our floor bounces back up, no point
				if (mField().net && mLogic->isBallValid() && mAbilities.active(event.side, Ability::SHIELD))
				{
					shieldSave(event.side);
					break;
				}
				{
					const bool valid = mLogic->isBallValid();
					mLogic->onBallHitsGround( event.side );
					// advanced serve: the ball down in the server's half is a service fault
					if (valid && !mLogic->isBallValid() && mServe.phase == Serve::TOSS && event.side == mServe.server)
						mEvents.emplace_back(MatchEvent::SERVICE_FAULT, event.side, mServe.power);
				}
				// if not valid, reduce velocity
				if(!mLogic->isBallValid())
					mPhysicWorld->setBallVelocity( mPhysicWorld->getBallVelocity().scale(0.6) );
				break;
			case MatchEvent::BALL_HIT_NET:
			case MatchEvent::BALL_HIT_NET_TOP:
				if (mServe.phase == Serve::TOSS && !mServe.hit)
				{
					const PlayerSide server = mServe.server;
					if (mLogic->isBallValid())
						mLogic->onServiceFault(server);
					mEvents.emplace_back(MatchEvent::SERVICE_FAULT, server, mServe.power);
					endServe();
					break;
				}
				mLogic->onBallHitsNet( event.event == MatchEvent::BALL_HIT_NET ? event.side : NO_PLAYER );
				break;
			case MatchEvent::BALL_HIT_WALL:
				// shield in front of our goal (fields with goals): the shot is saved
				if (mField().hasGoals() && mLogic->isBallValid() && mAbilities.active(event.side, Ability::SHIELD)
				    && mPhysicWorld->getBallPosition().y > mField().goalTop)
				{
					mAbilities.consume(event.side, Ability::SHIELD);
					mAbilities.fx(event.side).save = 75;
					Vector2 v = mPhysicWorld->getBallVelocity();
					mPhysicWorld->setBallVelocity(Vector2(event.side == LEFT_PLAYER ? 9.f : -9.f, std::min(v.y, -8.f)));
					break;
				}
				{
					const bool valid = mLogic->isBallValid();
					mLogic->onBallHitsWall( event.side );
					// advanced serve: hitting the server's own back wall is an immediate fault
					if (valid && mServe.phase == Serve::TOSS && event.side == mServe.server)
					{
						if (mLogic->isBallValid())
							mLogic->onServiceFault(event.side);
						mEvents.emplace_back(MatchEvent::SERVICE_FAULT, event.side, mServe.power);
						endServe();
					}
				}
				break;
			default:
				break;
		}
	}

	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		if (orbFired[p] && mLogic->isBallValid())
			orbReturn(p);
	serveFlightCheck();
	serveAfter();
	if (mTempoOn)
		duelStep();
	drillStep();

	auto errorside = mLogic->getLastErrorSide();
	if(errorside != NO_PLAYER)
	{
		mEvents.emplace_back( MatchEvent::PLAYER_ERROR, errorside, 0 );
		mAbilities.endAll();   // a point ends every running ability
		// the rally is over: the tempo is back to calm at once
		mTempo = 0;
		mTempoProgress = 0;
		mTempoSkip = true;
		mTempoChain = false;
		mPhysicWorld->setBallTimeScale(1.f);
		mHeavyAgainst = NO_PLAYER;
		mFloat = FloatFlight();
		mSkyLong = NO_PLAYER;
		mSkyFall = false;
		mPhysicWorld->setBallGravity(1.f);
		mPhysicWorld->setBallVelocity( mPhysicWorld->getBallVelocity().scale(0.6) );
	}

	// if the round is finished, we
	// reset BallDown, reset the World
	// to let the player serve
	// and trigger the EVENT_RESET
	// training: always the same server
	// (the tutorial's launcher: its next ball instead of a serve)
	if (mFeedOn)
		feedAfter();
	else if (!mLogic->isBallValid() && mFixedServer != NO_PLAYER)
		mLogic->setServingPlayer(mFixedServer);
	if (!mFeedOn && !mLogic->isBallValid() && canStartRound(mLogic->getServingPlayer()))
	{
		resetBall( mLogic->getServingPlayer() );
		mLogic->onServe();
		beginServe( mLogic->getServingPlayer() );
		mEvents.emplace_back( MatchEvent::RESET_BALL, NO_PLAYER, 0 );
	}

	// reset events
	mLastEvents = mEvents;
	mEvents.clear();
	if (mLog)
		mLog->stepEnd(*this, mLastEvents, errorside);
	floatStep();
	skyLongStep();
	skyFallStep();
}

void DuelMatch::setScore(int left, int right)
{
	mLogic->setScore(LEFT_PLAYER, left);
	mLogic->setScore(RIGHT_PLAYER, right);
}

void DuelMatch::addScore(PlayerSide side, int amount)
{
	mLogic->score(side, amount);
}

void DuelMatch::pause()
{
	mLogic->onPause();
	mPaused = true;
}

void DuelMatch::unpause()
{
	mLogic->onUnPause();
	mPaused = false;
}

PlayerSide DuelMatch::winningPlayer() const
{
	return mLogic->getWinningPlayer();
}

int DuelMatch::getHitcount(PlayerSide player) const
{
	if (player == LEFT_PLAYER)
		return mLogic->getTouches(LEFT_PLAYER);
	else if (player == RIGHT_PLAYER)
		return mLogic->getTouches(RIGHT_PLAYER);
	else
		return 0;
}

int DuelMatch::getScore(PlayerSide player) const
{
	return mLogic->getScore(player);
}

int DuelMatch::getTouches(PlayerSide player) const
{
	return mLogic->getTouches(player);
}


int DuelMatch::getScoreToWin() const
{
	return mLogic->getScoreToWin();
}

void DuelMatch::setScoreToWin(int stw)
{
	mLogic->setScoreToWin(stw);
}

bool DuelMatch::getBallDown() const
{
	return !mLogic->isBallValid();
}

bool DuelMatch::getBallActive() const
{
	return mLogic->isGameRunning();
}

bool DuelMatch::getBlobJump(PlayerSide player) const
{
	return !mPhysicWorld->blobHitGround(player);
}

Vector2 DuelMatch::getBlobPosition(PlayerSide player) const
{
	if (player == LEFT_PLAYER || player == RIGHT_PLAYER)
		return mPhysicWorld->getBlobPosition(player);
	else
		return {0.f, 0.f};
}

float DuelMatch::getBlobState(PlayerSide player) const
{
	if (player == LEFT_PLAYER || player == RIGHT_PLAYER)
		return mPhysicWorld->getBlobState(player);
	else
		return 0.f;
}

Vector2 DuelMatch::getBlobVelocity(PlayerSide player) const
{
	if (player == LEFT_PLAYER || player == RIGHT_PLAYER)
		return mPhysicWorld->getBlobVelocity(player);
	else
		return {0.f, 0.f};
}

Vector2 DuelMatch::getBallPosition() const
{
	return mPhysicWorld->getBallPosition();
}

Vector2 DuelMatch::getBallVelocity() const
{
	return mPhysicWorld->getBallVelocity();
}

float DuelMatch::getBallRotation() const
{
	return mPhysicWorld->getBallRotation();
}

PlayerSide DuelMatch::getServingPlayer() const
{	// NO_PLAYER hack was moved into ScriptedInputSource.cpp
	return mLogic->getServingPlayer();
}

void DuelMatch::setState(const DuelMatchState& state)
{
	mPhysicWorld->setState(state.worldState);
	mLogic->setState(state.logicState);

	mTransformedInput[LEFT_PLAYER] = state.playerInput[LEFT_PLAYER];
	mTransformedInput[RIGHT_PLAYER] = state.playerInput[RIGHT_PLAYER];

	mInputSources[LEFT_PLAYER]->setInput( mTransformedInput[LEFT_PLAYER] );
	mInputSources[RIGHT_PLAYER]->setInput( mTransformedInput[RIGHT_PLAYER] );

	const RallyState& rally = state.rally;
	mServe.phase = rally.phase;
	mServe.server = rally.server;
	mServe.step = rally.step;
	mServe.chargeStep = rally.chargeStep;
	mServe.id = rally.id;
	mServe.power = rally.power;
	mServe.hit = rally.hit;
	mServe.sky = rally.sky;
	mServe.upBefore = rally.upBefore;
	mServe.jumpBlocked = rally.jumpBlocked;
	mServe.leapt = rally.leapt;
	mServe.under = rally.under;
	mServe.striking = rally.striking;
	mServe.strikeStep = rally.strikeStep;
	mServe.strikeTotal = rally.strikeTotal;
	mServe.strikePower = rally.strikePower;
	mServe.strikeAim = rally.strikeAim;

	mServeBeta = rally.serveBeta;
	mPowerLock = rally.powerLock;
	mLockServer = rally.lockServer;
	mFixedServer = rally.fixedServer;

	mDrillSteps = rally.drillSteps;
	mDrillT = rally.drillT;
	mDrillRunning = rally.drillRunning;

	mFloat.active = rally.floatActive;
	mFloat.broken = rally.floatBroken;
	mFloat.dir = rally.floatDir;
	mFloat.pace = rally.floatPace;
	mFloat.breakAt = rally.floatBreakAt;
	mFloat.t = rally.floatT;
	mFloat.breakT = rally.floatBreakT;

	mSkyLong = rally.skyLong;
	mSkyFall = rally.skyFall;
	mServeFlight = rally.serveFlight;

	const FlowState& flow = state.flow;
	mHeavyAgainst = flow.heavyAgainst;
	mForcedGiant[LEFT_PLAYER] = flow.forcedGiant[LEFT_PLAYER];
	mForcedGiant[RIGHT_PLAYER] = flow.forcedGiant[RIGHT_PLAYER];
	mHeavyCrossed = flow.heavyCrossed;
	mBallHalf = flow.ballHalf;
	mSuperSmash[LEFT_PLAYER] = flow.superSmash[LEFT_PLAYER];
	mSuperSmash[RIGHT_PLAYER] = flow.superSmash[RIGHT_PLAYER];
	mFirstTouchByPlayer[LEFT_PLAYER] = flow.firstTouchByPlayer[LEFT_PLAYER];
	mFirstTouchByPlayer[RIGHT_PLAYER] = flow.firstTouchByPlayer[RIGHT_PLAYER];
	mWallHp[LEFT_PLAYER] = flow.wallHp[LEFT_PLAYER];
	mWallHp[RIGHT_PLAYER] = flow.wallHp[RIGHT_PLAYER];

	mTempoOn = flow.tempoOn;
	mTempo = flow.tempo;
	mTempoProgress = flow.tempoProgress;
	mTempoSkip = flow.tempoSkip;
	mTempoChain = flow.tempoChain;
	mTempoSmash[LEFT_PLAYER] = flow.tempoSmash[LEFT_PLAYER];
	mTempoSmash[RIGHT_PLAYER] = flow.tempoSmash[RIGHT_PLAYER];
	mTempoBlock[LEFT_PLAYER] = flow.tempoBlock[LEFT_PLAYER];
	mTempoBlock[RIGHT_PLAYER] = flow.tempoBlock[RIGHT_PLAYER];
	mStepCount = flow.stepCount;
	mTempoRaiseStep = flow.tempoRaiseStep;

	mDuel.touches = flow.duel.touches;
	mDuel.sides = flow.duel.sides;
	mDuel.last = flow.duel.last;
	mDuel.lastStep = flow.duel.lastStep;
	mDuel.raised = flow.duel.raised;

	mAbilities = state.abilities;
}

void DuelMatch::trigger( const MatchEvent& event )
{
	mEvents.push_back( event );
}

DuelMatchState DuelMatch::getState() const
{
	DuelMatchState state;
	state.worldState = mPhysicWorld->getState();
	state.logicState = mLogic->getState();
	state.playerInput[LEFT_PLAYER] = mTransformedInput[LEFT_PLAYER];
	state.playerInput[RIGHT_PLAYER] = mTransformedInput[RIGHT_PLAYER];

	RallyState& rally = state.rally;
	rally.phase = mServe.phase;
	rally.server = mServe.server;
	rally.step = mServe.step;
	rally.chargeStep = mServe.chargeStep;
	rally.id = mServe.id;
	rally.power = mServe.power;
	rally.hit = mServe.hit;
	rally.sky = mServe.sky;
	rally.upBefore = mServe.upBefore;
	rally.jumpBlocked = mServe.jumpBlocked;
	rally.leapt = mServe.leapt;
	rally.under = mServe.under;
	rally.striking = mServe.striking;
	rally.strikeStep = mServe.strikeStep;
	rally.strikeTotal = mServe.strikeTotal;
	rally.strikePower = mServe.strikePower;
	rally.strikeAim = mServe.strikeAim;

	rally.serveBeta = mServeBeta;
	rally.powerLock = mPowerLock;
	rally.lockServer = mLockServer;
	rally.fixedServer = mFixedServer;

	rally.drillSteps = mDrillSteps;
	rally.drillT = mDrillT;
	rally.drillRunning = mDrillRunning;

	rally.floatActive = mFloat.active;
	rally.floatBroken = mFloat.broken;
	rally.floatDir = mFloat.dir;
	rally.floatPace = mFloat.pace;
	rally.floatBreakAt = mFloat.breakAt;
	rally.floatT = mFloat.t;
	rally.floatBreakT = mFloat.breakT;

	rally.skyLong = mSkyLong;
	rally.skyFall = mSkyFall;
	rally.serveFlight = mServeFlight;

	FlowState& flow = state.flow;
	flow.heavyAgainst = mHeavyAgainst;
	flow.forcedGiant[LEFT_PLAYER] = mForcedGiant[LEFT_PLAYER];
	flow.forcedGiant[RIGHT_PLAYER] = mForcedGiant[RIGHT_PLAYER];
	flow.heavyCrossed = mHeavyCrossed;
	flow.ballHalf = mBallHalf;
	flow.superSmash[LEFT_PLAYER] = mSuperSmash[LEFT_PLAYER];
	flow.superSmash[RIGHT_PLAYER] = mSuperSmash[RIGHT_PLAYER];
	flow.firstTouchByPlayer[LEFT_PLAYER] = mFirstTouchByPlayer[LEFT_PLAYER];
	flow.firstTouchByPlayer[RIGHT_PLAYER] = mFirstTouchByPlayer[RIGHT_PLAYER];
	flow.wallHp[LEFT_PLAYER] = mWallHp[LEFT_PLAYER];
	flow.wallHp[RIGHT_PLAYER] = mWallHp[RIGHT_PLAYER];

	flow.tempoOn = mTempoOn;
	flow.tempo = mTempo;
	flow.tempoProgress = mTempoProgress;
	flow.tempoSkip = mTempoSkip;
	flow.tempoChain = mTempoChain;
	flow.tempoSmash[LEFT_PLAYER] = mTempoSmash[LEFT_PLAYER];
	flow.tempoSmash[RIGHT_PLAYER] = mTempoSmash[RIGHT_PLAYER];
	flow.tempoBlock[LEFT_PLAYER] = mTempoBlock[LEFT_PLAYER];
	flow.tempoBlock[RIGHT_PLAYER] = mTempoBlock[RIGHT_PLAYER];
	flow.stepCount = mStepCount;
	flow.tempoRaiseStep = mTempoRaiseStep;

	flow.duel.touches = mDuel.touches;
	flow.duel.sides = mDuel.sides;
	flow.duel.last = mDuel.last;
	flow.duel.lastStep = mDuel.lastStep;
	flow.duel.raised = mDuel.raised;

	state.abilities = mAbilities;

	return state;
}

void DuelMatch::setServingPlayer(PlayerSide side)
{
	mLogic->setServingPlayer( side );
	resetBall( side );
	mLogic->onServe( );
	beginServe( side );
}

const std::string& DuelMatch::getTimeString() const
{
	return mLogic->getClock().getTimeString();
}

int DuelMatch::getMatchTimeMs() const
{
	return (int)mLogic->getClock().getTime().count() * 1000;
}

void DuelMatch::setMatchTimeMs(int milliseconds)
{
	mLogic->getClock().setTime( Clock::milliseconds(milliseconds) );
}

std::shared_ptr<InputSource> DuelMatch::getInputSource(PlayerSide player) const
{
	return mInputSources[player];
}

void DuelMatch::resetBall( PlayerSide side )
{
	if (side == LEFT_PLAYER)
		mPhysicWorld->setBallPosition( Vector2(200, STANDARD_BALL_HEIGHT) );
	else if (side == RIGHT_PLAYER)
		mPhysicWorld->setBallPosition( Vector2(600, STANDARD_BALL_HEIGHT) );
	else
		mPhysicWorld->setBallPosition( Vector2(400, 450) );

	mPhysicWorld->setBallVelocity( Vector2(0, 0) );
	mPhysicWorld->setBallGravity(1.f);
	mPhysicWorld->setBallAngularVelocity( (side == RIGHT_PLAYER ? -1 : 1) * STANDARD_BALL_ANGULAR_VELOCITY );
	mFloat = FloatFlight();
	mSkyLong = NO_PLAYER;
	mSkyFall = false;
}

bool DuelMatch::canStartRound(PlayerSide servingPlayer) const
{
	Vector2 ballVelocity = mPhysicWorld->getBallVelocity();
	return (mPhysicWorld->blobHitGround(servingPlayer) && ballVelocity.y < 1.5 &&
			ballVelocity.y > -1.5 && mPhysicWorld->getBallPosition().y > 430);
}

PlayerIdentity DuelMatch::getPlayer(PlayerSide player) const
{
	return mPlayers[player];
}

PlayerIdentity& DuelMatch::getPlayer(PlayerSide player)
{
	return mPlayers[player];
}

void DuelMatch::updateEvents()
{
	/// \todo more economical with a swap?
	mLastEvents = mEvents;
	mEvents.clear();
}

/* ---------------------------------------------------------------------------
   Advanced serve (experimental, Serve.h, BATTUTA_SYSTEM_DESIGN.md)

   HOLD  the ball rests on the server's head, a little towards the net; the
         server walks in its serve zone (the ball keeps clear of the net), the
         gauge swings; a new press of jump locks it (after 5 s it locks at 0.5)
   LOCK  a short freeze, the ball still in the hands
   TOSS  the ball goes straight up; the server plays it as it likes (at once,
         later, standing, jumping) but with ONE touch: a second touch before
         the ball is over the net is a fault, the ball on its ground too
   The serve ends when the ball is over the net or dead.
   ------------------------------------------------------------------------- */
Vector2 DuelMatch::holdPosition(PlayerSide side, float blobX)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	// never into the net nor into the wall
	const float netLimit = NET_POSITION_X - NET_RADIUS - BALL_RADIUS - 2.f;
	float x = blobX + dir * Serve::HOLD_FORWARD;
	x = side == LEFT_PLAYER ? std::min(x, netLimit) : std::max(x, RIGHT_PLANE - netLimit);
	x = std::max(LEFT_PLANE + BALL_RADIUS + 1.f, std::min(RIGHT_PLANE - BALL_RADIUS - 1.f, x));
	return Vector2(x, GROUND_PLANE_HEIGHT - Serve::HOLD_LIFT);
}

void DuelMatch::beginServe(PlayerSide side)
{
	const int id = mServe.id + 1;
	mServe = ServeState();
	mServe.id = id;
	mServeFlight = NO_PLAYER;
	mDrillT = -1;
	mDrillRunning = false;
	mPowerLock = true;
	mLockServer = side;
	mFloat = FloatFlight();
	mSkyLong = NO_PLAYER;
	mSkyFall = false;
	mPhysicWorld->setBallGravity(1.f);
	if (!serveBeta() || (side != LEFT_PLAYER && side != RIGHT_PLAYER))
		return;
	mServe.phase = Serve::HOLD;
	mServe.server = side;
	mPhysicWorld->setBallPosition(holdPosition(side, mPhysicWorld->getBlobPosition(side).x));
	mPhysicWorld->setBallVelocity(Vector2(0, 0));
	mPhysicWorld->setBallGravity(1.f);
}

void DuelMatch::serveInput()
{
	const PlayerSide side = mServe.server;
	PlayerInput& in = mTransformedInput[side];
	const bool up = in.up;
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	bool& forward = side == LEFT_PLAYER ? in.right : in.left;
	bool& backward = side == LEFT_PLAYER ? in.left : in.right;

	switch (mServe.phase)
	{
	case Serve::HOLD:
	{
		// the serve zone: a server beyond it walks back (the ball would touch the net)
		const float x = mPhysicWorld->getBlobPosition(side).x;
		const float zone = side == LEFT_PLAYER ? Serve::ZONE_NET : RIGHT_PLANE - Serve::ZONE_NET;
		const float beyond = (x - zone) * dir;
		if (beyond > 0.f)
		{
			forward = false;
			backward = true;
			in.up = false;
			mServe.upBefore = up;
			mServe.step = -1;   // stays 0 after ++step at the end of the step until in position
			mPhysicWorld->ignoreBlobCollision(side, 2);
			break;
		}
		else if (beyond > -BLOBBY_SPEED)
			forward = false;

		// in position behind the serve line: a press fixes the arrow (for the
		// underhand serve if it was chosen with the power button)
		const bool press = up && !mServe.upBefore;
		mServe.upBefore = up;
		in.up = false;
		mPhysicWorld->ignoreBlobCollision(side, 2);
		// a client of a dedicated server (mRemote) never changes the phase on its own:
		// the press reaches the server a few steps later, and until then every update
		// put back the phase guessed here (the arrow and the gauge flashed)
		if (!mRemote && (press || mServe.step >= Serve::AUTO_LOCK))
		{
			const float aim = press ? Serve::aim(mServe.step) : 0.f;
			if (press && (mServe.under || mForcedServe == FORCE_SKYBALL || mForcedServe == FORCE_UNDER))
			{
				// the underhand serve: charged while jump is held, like the toss
				// (training, always the skyball: every press)
				mServe.phase = Serve::LOCK;
				mServe.power = -2.f - aim;   // (LOCK: the underhand serve and its arrow, -3 .. -1)
				mServe.chargeStep = 0;
			}
			else if (!press)
			{
				// nobody pressed for 10 s: a middle toss, straight up
				mServe.power = 0.5f;
				toss(side, 0.f);
			}
			else
			{
				// the arrow is fixed: the gauge swings while jump is held
				mServe.phase = Serve::CHARGE;
				mServe.power = aim;   // (CHARGE: the fixed arrow, until the release)
				mServe.chargeStep = 0;
			}
		}
		break;
	}
	case Serve::CHARGE:
	{
		// standing still, holding: the release is the toss
		in.up = in.left = in.right = false;
		mPhysicWorld->ignoreBlobCollision(side, 2);
		if (!mRemote && (!up || mServe.chargeStep >= Serve::AUTO_RELEASE || mServe.step >= Serve::AUTO_LOCK))
		{
			const float aim = mServe.power;
			mServe.power = Serve::charge(mServe.chargeStep);
			if (mForcedServe == FORCE_FLOAT)
				mServe.power = 0.f;   // training: the perfect float
			else if (mForcedServe == FORCE_SPIKE)
				mServe.power = 1.f;   // training: the perfect spike
			mServe.upBefore = up;
			mEvents.emplace_back(MatchEvent::SERVE_LOCK, side, mServe.power);
			toss(side, aim);
		}
		break;
	}
	case Serve::LOCK:
	{
		// holding the underhand serve: the release locks it and starts the
		// swing (Serve::swing): down and back, a breath, forward and up into
		// the touch from below (at the top of the gauge: the skyball, longer)
		in.up = in.left = in.right = false;
		mPhysicWorld->ignoreBlobCollision(side, 2);
		if (mRemote)
			break;   // the swing and its shot: the server's (see HOLD)
		if (mServe.striking)
		{
			++mServe.strikeStep;
			if (mServe.strikeStep >= mServe.strikeTotal)
				underhandShot(side, mServe.strikePower, mServe.strikeAim);
			break;
		}
		if (!up || mServe.chargeStep >= Serve::AUTO_RELEASE || mServe.step >= Serve::AUTO_LOCK)
		{
			const float aim = -2.f - mServe.power;
			const float power = mForcedServe == FORCE_SKYBALL ? 1.f : Serve::charge(mServe.chargeStep);
			mServe.upBefore = up;
			mServe.jumpBlocked = up;
			mServe.striking = true;
			mServe.strikeStep = 0;
			mServe.strikeTotal = Serve::underSky(power) ? Serve::SKY_WIND_STEPS : Serve::UNDER_WIND_STEPS;
			mServe.strikePower = power;
			mServe.strikeAim = aim;
			mEvents.emplace_back(MatchEvent::SERVE_LOCK, side, -1.f - power);   // (< 0: underhand)
		}
		break;
	}
	case Serve::TOSS:
	{
		// the press that started the serve is no jump: it must be released first
		if (mServe.jumpBlocked)
		{
			if (up)
				in.up = false;
			else
				mServe.jumpBlocked = false;
		}
		if (mServe.hit)
			break;
		// the toss rises past the head: no touch until it is above it
		{
			const Vector2 ball = mPhysicWorld->getBallPosition();
			const float size = blobSize(side);
			const float headTop = GROUND_PLANE_HEIGHT - (BLOBBY_UPPER_SPHERE + BLOBBY_UPPER_RADIUS) * size;
			if (mServe.step < 40 && Serve::tossPassing(ball.y, mPhysicWorld->getBallVelocity().y, headTop))
				mPhysicWorld->ignoreBlobCollision(side, 2);
		}
		// the serve line: on the ground the server stays behind it (it walks
		// back if beyond); in a jump it may fly over it to meet the ball, but
		// landing beyond it before the touch is a service fault
		const Vector2 blob = mPhysicWorld->getBlobPosition(side);
		const bool grounded = blob.y >= GROUND_PLANE_HEIGHT - 0.5f;
		const float zone = side == LEFT_PLAYER ? Serve::ZONE_NET : RIGHT_PLANE - Serve::ZONE_NET;
		const float beyond = (blob.x - zone) * dir;
		if (!grounded)
			mServe.leapt = true;
		else if (mServe.leapt && beyond > 0.5f)
		{
			mLogic->onServiceFault(side);
			mEvents.emplace_back(MatchEvent::SERVICE_FAULT, side, mServe.power);
			endServe();
			break;
		}
		else
		{
			mServe.leapt = false;   // down behind the line: on foot again
			if (beyond > 0.f)
			{
				forward = false;
				backward = true;
			}
			else if (beyond > -BLOBBY_SPEED)
				forward = false;
		}
		break;
	}
	default:
		break;
	}
}

/* The toss: as high as the gauge says (Serve::tossHeight), leaning ahead or
   behind with the arrow, but always coming down in the server's own court:
   short of the net (the server must still be able to get under it) and off
   the back wall */
void DuelMatch::toss(PlayerSide side, float aim)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	mServe.phase = Serve::TOSS;
	mServe.step = -1;
	mLogic->onToss();
	const Vector2 pos = mPhysicWorld->getBallPosition();
	const Vector2 v = tossVelocity(side, mServe.power, aim, pos.x);
	mPhysicWorld->setBallVelocity(v);
	mPhysicWorld->setBallGravity(1.f);
	mFloat = FloatFlight();
	mSkyLong = NO_PLAYER;
	mSkyFall = false;
	mPhysicWorld->ignoreBlobCollision(side, Serve::TOSS_IGNORE);
	if (Serve::type(mServe.power) == Serve::FLOAT)
		mPhysicWorld->setBallAngularVelocity(0.f);   // a float has no spin, from the toss on
	(void)dir;
	mEvents.emplace_back(MatchEvent::SERVE_TOSS, side, mServe.power);
}

Vector2 DuelMatch::tossVelocity(PlayerSide side, float power, float aim, float x)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const float vy = -std::sqrt(2.f * BALL_GRAVITATION * Serve::tossHeight(power));
	const float back = dir > 0.f ? LEFT_PLANE + Serve::TOSS_BACK_MIN : RIGHT_PLANE - Serve::TOSS_BACK_MIN;
	const float ahead = dir > 0.f ? LEFT_PLANE + Serve::TOSS_AHEAD_MAX : RIGHT_PLANE - Serve::TOSS_AHEAD_MAX;
	// where it comes back down to the height it left at: it leaves from the
	// hands beside the blob, but goes up in front of the head (TOSS_FROM),
	// leaning from there with the arrow (forward lean follows the arrow deeper)
	const float flight = 2.f * -vy / BALL_GRAVITATION;
	const float from = x - dir * (Serve::HOLD_FORWARD - Serve::TOSS_FROM);
	const float leanAim = Serve::lean(aim);
	float fwdLean = leanAim;
	if (fwdLean > Serve::TOSS_SAFE_AIM)
	{
		const float excess = (fwdLean - Serve::TOSS_SAFE_AIM) / (1.f - Serve::TOSS_SAFE_AIM);
		fwdLean = Serve::TOSS_SAFE_AIM + excess * Serve::TOSS_BAD_RAMP;
	}
	const float leanRate = leanAim >= 0.f ? Serve::TOSS_AHEAD_LEAN : Serve::TOSS_LEAN;
	float end = from + dir * fwdLean * leanRate * flight;
	end = std::max(std::min(back, ahead), std::min(std::max(back, ahead), end));
	return Vector2((end - x) / flight, vy);
}

bool DuelMatch::serverRepositioning() const
{
	if (mServe.phase != Serve::HOLD)
		return false;
	const PlayerSide side = mServe.server;
	if (side != LEFT_PLAYER && side != RIGHT_PLAYER)
		return false;
	const float x = mPhysicWorld->getBlobPosition(side).x;
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const float zone = side == LEFT_PLAYER ? Serve::ZONE_NET : RIGHT_PLANE - Serve::ZONE_NET;
	return (x - zone) * dir > 0.f;
}

/* The underhand serve, at the end of its swing: from the hands, in the
   arrow's direction (\p aim), as fast as the gauge (\p power) says. Nothing
   helps it: too soft or too flat it goes into the net or the own court, too
   hard it is long (the back wall stays in play). At the top of the gauge the
   skyball: far above the screen, down almost straight as far from the hands
   as the arrow leaned (Serve::SKY_PER_RAD), the air moving it a little. */
Vector2 DuelMatch::underPosition(PlayerSide side, float blobX, float fwd, float down)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const float netLimit = NET_POSITION_X - NET_RADIUS - BALL_RADIUS - 2.f;
	float x = blobX + dir * fwd;
	x = side == LEFT_PLAYER ? std::min(x, netLimit) : std::max(x, RIGHT_PLANE - netLimit);
	x = std::max(LEFT_PLANE + BALL_RADIUS + 1.f, std::min(RIGHT_PLANE - BALL_RADIUS - 1.f, x));
	return Vector2(x, std::min(GROUND_PLANE_HEIGHT + down, GROUND_PLANE_HEIGHT_MAX - BALL_RADIUS - 1.f));
}

Vector2 DuelMatch::underVelocity(PlayerSide side, float power, float aim)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const float k = std::max(0.f, std::min(1.f, power));
	const float speed = Serve::UNDER_SPEED_LOW + (Serve::UNDER_SPEED_HIGH - Serve::UNDER_SPEED_LOW) * k;
	const float a = std::max(-1.f, std::min(1.f, aim)) * Serve::ARROW_ARC;   // from straight up, + ahead
	return Vector2(dir * speed * det::sin(a), -speed * det::cos(a));
}

void DuelMatch::underhandShot(PlayerSide side, float power, float aim)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	mServe.phase = Serve::TOSS;
	mServe.striking = false;
	mServe.step = -1;
	mServe.power = 0.5f;   // a plain serve from here on (no perfect trick)
	mServe.hit = true;
	mDrillT = 0;   // serve / receive training: its clock starts with the serve
	mLogic->onToss();
	const Vector2 blob = mPhysicWorld->getBlobPosition(side);
	const Vector2 pos = underPosition(side, blob.x, Serve::UNDER_HIT_FWD, Serve::UNDER_HIT_DOWN);
	mPhysicWorld->setBallPosition(pos);
	mFloat = FloatFlight();
	mSkyLong = NO_PLAYER;
	mSkyFall = false;
	mPhysicWorld->setBallGravity(1.f);
	if (Serve::underSky(power))
	{
		const float drift = Serve::SKY_DRIFT * (2.f * Serve::serveRand(mServe.id, 11) - 1.f);
		const float length = Serve::SKY_PER_RAD * std::max(-1.f, std::min(1.f, aim)) * Serve::ARROW_ARC + drift;
		mServe.sky = true;
		mSkyFall = true;
		mSkyLong = side;   // the back wall out of sight: back into the own half (skyLongStep)
		mPhysicWorld->setBallVelocity(skyShot(side, pos, pos.x + dir * length));
		mPhysicWorld->setBallGravity(1.f);
		mPhysicWorld->ignoreBlobCollision(side, 20);
		mEvents.emplace_back(MatchEvent::SERVE_TOSS, side, mServe.power);
		mEvents.emplace_back(MatchEvent::SERVE_HIT, side, mServe.power);
		mEvents.emplace_back(MatchEvent::SERVE_SKYBALL, side, mServe.power);
		return;
	}
	mPhysicWorld->setBallVelocity(underVelocity(side, power, aim));
	mPhysicWorld->setBallGravity(1.f);
	mPhysicWorld->ignoreBlobCollision(side, 20);
	mEvents.emplace_back(MatchEvent::SERVE_TOSS, side, mServe.power);
	mEvents.emplace_back(MatchEvent::SERVE_HIT, side, mServe.power);
}

void DuelMatch::serveHold()
{
	if (mServe.phase != Serve::HOLD && mServe.phase != Serve::LOCK && mServe.phase != Serve::CHARGE)
		return;
	const PlayerSide side = mServe.server;
	const Vector2 target = holdPosition(side, mPhysicWorld->getBlobPosition(side).x);
	if (mServe.phase == Serve::LOCK && mServe.striking)
	{
		// the swing of the underhand serve: down and back, a breath, forward
		float fwd = 0.f, down = 0.f;
		Serve::swing(serveStrikeProgress(), Serve::underSky(mServe.strikePower), fwd, down);
		mPhysicWorld->setBallPosition(underPosition(side, mPhysicWorld->getBlobPosition(side).x, fwd, down));
		mPhysicWorld->setBallVelocity(Vector2(0, 0));
		return;
	}
	// the ball follows the hands a moment late: carried, not glued
	const Vector2 cur = mPhysicWorld->getBallPosition();
	mPhysicWorld->setBallPosition(Vector2(cur.x + (target.x - cur.x) * 0.6f, target.y));
	mPhysicWorld->setBallVelocity(Vector2(0, 0));
}

int DuelMatch::flightSteps(Vector2 pos, Vector2 vel, float gravity)
{
	const float g = BALL_GRAVITATION * gravity;
	for (int t = 1; t <= 300; ++t)
	{
		pos += Vector2(0, 0.5f * g) + vel;
		vel.y += g;
		if (pos.x - BALL_RADIUS < LEFT_PLANE)
			vel.x = std::fabs(vel.x);
		if (pos.x + BALL_RADIUS > RIGHT_PLANE)
			vel.x = -std::fabs(vel.x);
		if (pos.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
			return t;
	}
	return 300;
}

/* The serve touch. A normal serve is the classic blobby hit: the gauge only
   chose how high the toss went (time to run and jump, where to meet it), the
   touch itself is the game's own physics, untouched. The perfect float is a normal hit (its trick is in the
   air), the perfect spike has its punch; the underhand serve and the skyball
   have their own flights (underhandShot). */
float DuelMatch::serveFactor(PlayerSide side, float power, const Vector2& pos, const Vector2& v, const Serve::Hit& hit)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	if (Serve::type(power) == Serve::FLOAT)
	{
		// the perfect float: fast, flat driven ball (FLOAT_SPEED = 0.98)
		// whose hang and dead play out in flight (floatStep)
		float f = std::min(Serve::FLOAT_SPEED, Serve::SPEED_CAP);
		if (v.x * dir < 0.f)
			f = std::min(f, 1.f);
		while (f > 0.82f && flightSteps(pos, v.scale(f), Serve::gravity(power)) < 36)
			f -= 0.02f;
		return f;
	}
	if (Serve::type(power) == Serve::SPIKE)
	{
		auto clamp01 = [](float x) { return std::max(0.f, std::min(1.f, x)); };
		const float fallNorm = clamp01((hit.fall - 4.f) / 10.f);
		const float runNorm = clamp01(hit.runup / 4.5f);
		const float liftNorm = clamp01(hit.lift / 150.f);
		float desiredMult = Serve::SPIKE_SPEED_MIN + 0.08f * liftNorm + 0.08f * runNorm + 0.02f * fallNorm;
		desiredMult = std::max(Serve::SPIKE_SPEED_MIN, std::min(Serve::SPIKE_SPEED_MAX, desiredMult));
		float s = desiredMult;
		if (v.x * dir < 0.f)
			s = std::min(s, 1.f);
		const float g = Serve::gravity(power);
		while (s > Serve::SPEED_FLOOR && flightSteps(pos, v.scale(s), g) < Serve::SPIKE_MIN_FLIGHT)
			s -= 0.02f;
		return s;
	}
	return 1.f;   // the classic hit
}

DuelMatch::SpikeLandingResult DuelMatch::simulateSpikeLanding(PlayerSide side, const Vector2& pos, Vector2 v,
                                                             float gravity, const FieldConfig& field)
{
	SpikeLandingResult res;
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const float g = BALL_GRAVITATION * gravity;
	const Vector2 netTop(NET_POSITION_X, NET_SPHERE_POSITION);
	Vector2 b = pos;

	for (int t = 1; t <= 300; ++t)
	{
		b += Vector2(0, 0.5f * g) + v;
		v.y += g;

		// Wall collision
		if (b.x - BALL_RADIUS <= LEFT_PLANE || b.x + BALL_RADIUS >= RIGHT_PLANE)
		{
			if (field.hasGoals() && (b.x - NET_POSITION_X) * dir > 0.f && b.y > field.goalTop)
			{
				res.valid = true;
				res.landingXPastNet = (b.x - NET_POSITION_X) * dir;
				res.flightSteps = t;
				return res;
			}
			return res;
		}

		// Net collision
		if (field.net)
		{
			const bool inNetZone = std::fabs(b.x - NET_POSITION_X) < BALL_RADIUS + NET_RADIUS + 4.f;
			const bool onTop = (b - netTop).length() < BALL_RADIUS + NET_RADIUS + 4.f;
			if ((inNetZone && b.y > NET_SPHERE_POSITION) || onTop)
				return res;
		}

		// Ground collision
		if (b.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
		{
			const float past = (b.x - NET_POSITION_X) * dir;
			if (past > BALL_RADIUS)
			{
				res.valid = true;
				res.landingXPastNet = past;
				res.flightSteps = t;
				return res;
			}
			return res;
		}
	}
	return res;
}

DuelMatch::BestSpikeFit DuelMatch::solveBestSpike(PlayerSide side, const Vector2& pos, float baseSpeed,
                                                 float baseGravity, float targetX, int minFlightSteps,
                                                 const FieldConfig& field, bool serve, bool varied)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	BestSpikeFit best;
	BestSpikeFit fallback;

	// the jump serve is hit from far back: at full pace only a ball with a lot
	// of topspin dives into the court, so it gets more spin and keeps its pace
	// (a slower ball costs a lot more than missing the wanted depth)
	static const float attackK[] = {1.00f, 0.96f, 0.92f, 0.86f, 0.80f};
	// an attack hit close to the net (the ninja's set, a power shot at the
	// net) needs the same topspin: with 1.15 at most nothing fast landed in
	// from there and every super smash failed ("no flight over the net")
	static const float attackSpin[] = {1.0f, 1.25f, 1.5f, 1.7f};
	static const float serveK[] = {1.00f, 0.96f, 0.92f, 0.86f};
	static const float serveSpin[] = {1.0f, 1.25f, 1.5f, 1.7f};
	const float* kRatios = serve ? serveK : attackK;
	const int kCount = serve ? 4 : 5;
	const float* spins = serve ? serveSpin : attackSpin;
	// the varied spike (solveVariedSpike) may land shorter than the plain one
	// at full pace: more topspin then
	static const float variedSpin[] = {1.0f, 1.25f, 1.5f, 1.7f, 2.0f, 2.35f, 2.7f};
	const int spinCount = varied ? 7 : 4;
	if (varied)
		spins = variedSpin;
	const float penalty = serve ? Serve::SPIKE_SERVE_SPEED_PENALTY : Serve::SPIKE_SPEED_PENALTY;

	for (int ki = 0; ki < kCount; ++ki)
	{
		const float kRatio = kRatios[ki];
		const float speed = baseSpeed * kRatio;
		for (int si = 0; si < spinCount; ++si)
		{
			const float spin = spins[si];
			const float g = baseGravity * spin;
			for (float angle = -0.20f; angle <= 0.755f; angle += 0.04f)
			{
				const Vector2 v(dir * speed * det::cos(angle), speed * det::sin(angle));
				SpikeLandingResult res = simulateSpikeLanding(side, pos, v, g, field);
				if (!res.valid)
					continue;

				const float score = std::abs(res.landingXPastNet - targetX) + (1.0f - kRatio) * penalty;

				if (res.flightSteps >= minFlightSteps)
				{
					if (score < best.score)
					{
						best.found = true;
						best.score = score;
						best.vel = v;
						best.gravity = g;
						best.landingXPastNet = res.landingXPastNet;
						best.flightSteps = res.flightSteps;
					}
				}

				if (score < fallback.score)
				{
					fallback.found = true;
					fallback.score = score;
					fallback.vel = v;
					fallback.gravity = g;
					fallback.landingXPastNet = res.landingXPastNet;
					fallback.flightSteps = res.flightSteps;
				}
			}
		}
	}

	if (best.found)
		return best;
	return fallback;
}

DuelMatch::BestSpikeFit DuelMatch::solveVariedSpike(PlayerSide side, const Vector2& pos, float baseSpeed,
                                                   float baseGravity, float targetX, int minFlightSteps,
                                                   const FieldConfig& field, bool serve, float a, float b, float c, float d)
{
	// the plain spike first (it often can't reach its target: it lands as
	// short as its pace allows, always in the same place), then the place it
	// really lands moved by the spread
	const BestSpikeFit plain = solveBestSpike(side, pos, baseSpeed, baseGravity, targetX, minFlightSteps, field, serve);
	if (!plain.found)
		return plain;
	const float moved = Serve::spikeVariedTarget(plain.landingXPastNet, serve, a, b, c, d);
	const BestSpikeFit fit = solveBestSpike(side, pos, baseSpeed, baseGravity, moved, minFlightSteps, field, serve, true);
	return fit.found ? fit : plain;
}

bool DuelMatch::serveLands(PlayerSide side, const Vector2& pos, const Vector2& v, float gravity, int minSteps)
{
	SpikeLandingResult res = simulateSpikeLanding(side, pos, v, gravity, FieldConfig());
	return res.valid && res.flightSteps >= minSteps;
}

Vector2 DuelMatch::serveShot(PlayerSide side, float power, const Vector2& pos, const Vector2& v)
{
	float gravity;
	return serveShot(side, power, pos, v, gravity);
}

Vector2 DuelMatch::serveShot(PlayerSide side, float power, const Vector2& pos, const Vector2& v, float& gravity,
                             bool grounded, const Serve::Hit& hit)
{
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	gravity = Serve::gravity(power);
	Vector2 out = v.scale(serveFactor(side, power, pos, v, hit));
	if (out.x * dir <= 0.5f)
		return out;   // backwards or straight up: no help
	const float speed = out.length();
	const float aim = det::atan2(out.y, out.x * dir);   // forward frame, negative = up
	auto at = [&](float a) { return Vector2(dir * speed * det::cos(a), speed * det::sin(a)); };
	switch (Serve::type(power))
	{
	case Serve::FLOAT:
	{
		// a little higher: it looks like it goes deep; but never off the
		// screen (its trick must be seen): the climb is cut at FLOAT_TOP
		const float g = BALL_GRAVITATION * Serve::gravity(power);
		const float room = std::max(0.f, pos.y - Serve::FLOAT_TOP);
		const float maxUp = std::sqrt(2.f * g * room);
		// (and never faster over the court than FLOAT_PACE_MAX)
		auto slow = [&](Vector2 f) { if (std::fabs(f.x) > Serve::FLOAT_PACE_MAX) f.x = dir * Serve::FLOAT_PACE_MAX; return f; };
		auto capped = [&](float a) { Vector2 f = at(a); if (f.y < -maxUp) f.y = -maxUp; return slow(f); };
		const float a0 = std::max(-1.3f, aim - Serve::FLOAT_LIFT);
		const Vector2 f = capped(a0);
		// does a ball leaving at \p v get over the net with \p margin px to spare?
		auto overNet = [&](Vector2 v, float margin)
		{
			const Vector2 netTop(NET_POSITION_X, NET_SPHERE_POSITION);
			const float clear = BALL_RADIUS + NET_RADIUS + 4.f + margin;
			Vector2 b = pos;
			for (int t = 1; t <= 300; ++t)
			{
				b += Vector2(0, 0.5f * g) + v;
				v.y += g;
				if ((b - netTop).length() < clear)
					return false;
				if (std::fabs(b.x - NET_POSITION_X) < clear && b.y > NET_SPHERE_POSITION - margin)
					return false;
				if (b.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
					return (b.x - NET_POSITION_X) * dir > BALL_RADIUS;
				if ((b.x - NET_POSITION_X) * dir > clear)
					return true;
			}
			return false;
		};
		if (grounded)
		{
			// met from the ground (the usual float: no jump) the head pushes the
			// falling toss up, a lob. The float is a flat, driven ball instead:
			// the lowest line that clears the net with a little room, at a
			// float's pace, so it breaks and dives right past the net (floatStep)
			const float s = Serve::FLOAT_GROUND_SPEED;   // its own pace, however the head met it
			auto line = [&](float a) { Vector2 c(dir * s * det::cos(a), s * det::sin(a)); if (c.y < -maxUp) c.y = -maxUp; return slow(c); };
			for (float a = -0.05f; a >= -1.3f; a -= 0.03f)
			{
				const Vector2 c = line(a);
				if (overNet(c, Serve::FLOAT_GROUND_CLEAR))
					return c;
			}
		}
		// a flat touch that would not get over (into the net): it climbs as much as it needs
		if (overNet(f, 0.f))
			return f;
		for (float a = a0 - 0.05f; a >= -1.3f; a -= 0.05f)
		{
			const Vector2 c = capped(a);
			if (overNet(c, 0.f))
				return c;
		}
		return f;
	}
	case Serve::SPIKE:
	{
		// Target-driven best-fit solver guided by impact dx, jump lift, and directional input
		const float targetX = Serve::spikeTargetX(hit.dx, hit.lift, hit.runup, hit.inputDir, true);
		const float baseSpeed = out.length();
		const float baseGravity = Serve::gravity(power);

		BestSpikeFit fit = solveVariedSpike(side, pos, baseSpeed, baseGravity, targetX,
		                                    Serve::SPIKE_MIN_FLIGHT_STEPS, FieldConfig(), true, pos.x, pos.y, v.x, v.y);
		if (fit.found)
		{
			gravity = fit.gravity;
			return fit.vel;
		}
		return out;
	}
	default:
		return out;
	}
}

/* The skyball: straight up far above the screen (top at SKY_TOP), down
   almost straight at \p land (beyond a wall: it hits it, out). The flight is exact (the physics
   steps the ball like this: y += vy + g/2, its fall held: skyFallStep). */
Vector2 DuelMatch::skyShot(PlayerSide side, const Vector2& pos, float land)
{
	(void)side;
	const float g = BALL_GRAVITATION;
	const float vy = -std::sqrt(2.f * g * std::max(1.f, pos.y - Serve::SKY_TOP));
	const float ground = GROUND_PLANE_HEIGHT_MAX - BALL_RADIUS;
	const float t = (float)Serve::skyFlightSteps(pos.y, vy, g, ground);
	return Vector2((land - pos.x) / t, vy);
}

/* The perfect float, after the touch until the ball touches anything:
   it leaves driven and clean without spin (angularVelocity = 0) and flies its
   plain line, the one the receiver reads; just before it dies it carries a
   little above it (the hang: it seems to go deep). Past breakAt it drops
   dead: a small push down, and in FLOAT_BREAK_STEPS steps the gravity goes up
   to FLOAT_DROP_GRAVITY while the air brakes its pace. */
void DuelMatch::floatStep()
{
	if (!mFloat.active)
		return;
	if (mFloat.t < 0)
	{
		mFloat.t = 0;   // the step of the serve touch: its own contact is no end
		return;
	}
	bool contact = !mLogic->isBallValid();
	for (const MatchEvent& e : mLastEvents)
		if (e.event == MatchEvent::BALL_HIT_BLOB || e.event == MatchEvent::BALL_HIT_GROUND ||
		    e.event == MatchEvent::BALL_HIT_NET || e.event == MatchEvent::BALL_HIT_NET_TOP || e.event == MatchEvent::BALL_HIT_WALL)
			contact = true;
	if (contact)
	{
		mFloat.active = false;
		mPhysicWorld->setBallGravity(1.f);
		mPhysicWorld->setBallAngularVelocity(STANDARD_BALL_ANGULAR_VELOCITY);
		return;
	}
	++mFloat.t;
	Vector2 v = mPhysicWorld->getBallVelocity();
	float gravity = mPhysicWorld->getBallGravity();
	floatAdvance(mFloat, mPhysicWorld->getBallPosition(), v, gravity);
	mPhysicWorld->setBallGravity(gravity);
	mPhysicWorld->setBallVelocity(v);
	mPhysicWorld->setBallAngularVelocity(0.f);
}

/* One step of the float's air, on its own (floatStep for the ball, floatLanding
   for its future): from the ball at \p pos with velocity \p v and gravity
   factor \p gravity, the velocity and gravity of the next step. */
void DuelMatch::floatAdvance(FloatFlight& f, const Vector2& pos, Vector2& v, float& gravity)
{
	const float past = (pos.x - NET_POSITION_X) * f.dir;
	if (!f.broken)
	{
		// the plain flight (the physics at FLOAT_BASE_GRAVITY, the pace kept),
		// lifted by the hang just before the break: its height over the line
		// is a function of how far the ball is, hang(past), and the step
		// changes the vertical speed by its second difference, so the ball is
		// exactly hang(past) over its line at every step (in a replay too)
		const float pace = std::max(1.f, f.pace);
		const float from = f.breakAt - Serve::FLOAT_HANG_LEAD * pace;
		auto hang = [&](float x)
		{
			const float u = std::max(0.f, std::min(1.f, (x - from) / (Serve::FLOAT_HANG_RISE * pace)));
			return -Serve::FLOAT_HANG * u * u * (3.f - 2.f * u);
		};
		const float step = v.x * f.dir;
		v.y += (hang(past + step) - hang(past)) - (hang(past) - hang(past - step));

		// past breakAt (in sight or falling, or at the latest FLOAT_BREAK_LAST) it dies
		if ((past > f.breakAt && (pos.y > Serve::FLOAT_BREAK_TOP || v.y > 0.f)) || past > Serve::FLOAT_BREAK_LAST)
		{
			f.broken = true;
			f.breakT = 0;
			v.y += Serve::FLOAT_BREAK_KICK;
		}
		return;
	}
	if (f.breakT < Serve::FLOAT_BREAK_STEPS)
	{
		// the dead: in a couple of steps the air lets it go and holds its pace
		++f.breakT;
		const float p = f.breakT / float(Serve::FLOAT_BREAK_STEPS);
		const float smoothP = p * p * (3.f - 2.f * p);
		v.x *= 1.f + (Serve::FLOAT_BREAK_DRAG_X - 1.f) * p;
		gravity = Serve::FLOAT_BASE_GRAVITY + (Serve::FLOAT_DROP_GRAVITY - Serve::FLOAT_BASE_GRAVITY) * smoothP;
	}
	else
	{
		v.x *= Serve::FLOAT_POST_DRAG_X;
		gravity = Serve::FLOAT_DROP_GRAVITY;
	}
	// it drops dead, it is not thrown down: the air holds its fall
	// (the next step's gravity included)
	v.y = std::min(v.y, Serve::FLOAT_FALL_MAX - BALL_GRAVITATION * gravity);
}

bool DuelMatch::floatLanding(Vector2& land, int& steps) const
{
	if (!mFloat.active)
		return false;
	FloatFlight f = mFloat;
	Vector2 pos = mPhysicWorld->getBallPosition(), v = mPhysicWorld->getBallVelocity();
	float gravity = mPhysicWorld->getBallGravity();
	for (steps = 0; steps < 300; ++steps)
	{
		// as PhysicWorld: the position, then the velocity; then floatStep
		const float g = BALL_GRAVITATION * gravity;
		pos += Vector2(0, 0.5f * g) + v;
		v.y += g;
		if (pos.y + BALL_RADIUS >= GROUND_PLANE_HEIGHT_MAX)
			break;
		floatAdvance(f, pos, v, gravity);
	}
	land = pos;
	return true;
}

/* A skyball, after the touch until anything touches it: if it gets to the
   opponent's back wall out of sight (above the screen) it comes back down
   into the server's half, SKY_BACK behind the net: the serve was out
   (serveFlightCheck: a serve back into the server's half untouched is a
   fault). Off the wall in sight it bounces and stays in play. */
void DuelMatch::skyLongStep()
{
	if (mSkyLong == NO_PLAYER)
		return;
	if (!mLogic->isBallValid())
	{
		mSkyLong = NO_PLAYER;
		return;
	}
	const PlayerSide opponent = mSkyLong == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	for (const MatchEvent& e : mLastEvents)
	{
		if (e.event == MatchEvent::BALL_HIT_WALL && e.side == opponent)
		{
			const float dir = mSkyLong == LEFT_PLAYER ? 1.f : -1.f;
			const Vector2 pos = mPhysicWorld->getBallPosition();
			if (pos.y + BALL_RADIUS >= 0.f)
			{
				mSkyLong = NO_PLAYER;   // in sight: a normal bounce
				return;
			}
			Vector2 v = mPhysicWorld->getBallVelocity();
			const float g = BALL_GRAVITATION;
			const float ground = GROUND_PLANE_HEIGHT_MAX - BALL_RADIUS;
			const float t = (float)Serve::skyFlightSteps(pos.y, v.y, g, ground);
			v.x = (NET_POSITION_X - dir * Serve::SKY_BACK - pos.x) / t;
			mPhysicWorld->setBallVelocity(v);
			mPhysicWorld->setBallGravity(1.f);
			mSkyLong = NO_PLAYER;
			return;
		}
		if (e.event == MatchEvent::BALL_HIT_BLOB || e.event == MatchEvent::BALL_HIT_GROUND ||
		    e.event == MatchEvent::BALL_HIT_NET || e.event == MatchEvent::BALL_HIT_NET_TOP)
		{
			mSkyLong = NO_PLAYER;
			return;
		}
	}
}

/* The skyball coming down: the air holds it, its fall speed stops at
   SKY_FALL_MAX until anything touches it (skyShot counts with it). */
void DuelMatch::skyFallStep()
{
	if (!mSkyFall)
		return;
	if (!mLogic->isBallValid())
	{
		mSkyFall = false;
		return;
	}
	for (const MatchEvent& e : mLastEvents)
		if (e.event == MatchEvent::BALL_HIT_BLOB || e.event == MatchEvent::BALL_HIT_GROUND ||
		    e.event == MatchEvent::BALL_HIT_NET || e.event == MatchEvent::BALL_HIT_NET_TOP)
		{
			mSkyFall = false;
			return;
		}
	mPhysicWorld->setBallGravity(1.f);
	Vector2 v = mPhysicWorld->getBallVelocity();
	if (v.y > Serve::SKY_FALL_MAX)
	{
		v.y = Serve::SKY_FALL_MAX;
		mPhysicWorld->setBallVelocity(v);
	}
}

void DuelMatch::serveTouched(PlayerSide side, int before, int after)
{
	if (mServe.phase != Serve::TOSS || side != mServe.server || after <= before)
		return;
	if (mServe.hit)
	{
		// a second touch of the server: service fault
		mLogic->onServiceFault(side);
		mEvents.emplace_back(MatchEvent::SERVICE_FAULT, side, mServe.power);
		endServe();
		return;
	}
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const Vector2 ballPos = mPhysicWorld->getBallPosition();
	if ((ballPos.x - NET_POSITION_X) * dir > -(BALL_RADIUS + NET_RADIUS + 4.f))
	{
		mLogic->onServiceFault(side);
		mEvents.emplace_back(MatchEvent::SERVICE_FAULT, side, mServe.power);
		endServe();
		return;
	}
	mServe.hit = true;
	mDrillT = 0;   // serve / receive training: its clock starts with the serve
	// the power of the gauge: the speed of the player's hit (serveFactor)
	float shotGravity = 1.f;
	const Vector2 touch = mPhysicWorld->getBallVelocity();
	const Vector2 blob = mPhysicWorld->getBlobPosition(side);
	const bool grounded = blob.y >= GROUND_PLANE_HEIGHT - 1.f;
	// what the server put into it: the toss coming down (it left at the
	// toss's speed, mServe.step steps ago), the run-up, the jump
	Serve::Hit hit;
	hit.fall = -std::sqrt(2.f * BALL_GRAVITATION * Serve::tossHeight(mServe.power)) + BALL_GRAVITATION * mServe.step;
	hit.runup = mPhysicWorld->getBlobVelocity(side).x * dir;
	hit.lift = GROUND_PLANE_HEIGHT - blob.y;
	hit.dx = (ballPos.x - blob.x) * dir;
	int inDir = 0;
	if (side == LEFT_PLAYER)
	{
		if (mTransformedInput[side].right) inDir += 1;
		if (mTransformedInput[side].left) inDir -= 1;
	}
	else
	{
		if (mTransformedInput[side].left) inDir += 1;
		if (mTransformedInput[side].right) inDir -= 1;
	}
	hit.inputDir = inDir;
	const Vector2 v = serveShot(side, mServe.power, ballPos, touch, shotGravity, grounded, hit);
	mPhysicWorld->setBallVelocity(v);
	mPhysicWorld->setBallGravity(shotGravity);
	mSkyLong = NO_PLAYER;
	mSkyFall = false;
	// a perfect spike builds towards rising tempo (adds 1 progress unit, not an immediate level skip)
	const float fwd = side == LEFT_PLAYER ? 1.f : -1.f;
	if (mTempoOn && !mServe.sky && Serve::type(mServe.power) == Serve::SPIKE && v.x * fwd > 0.5f)
	{
		addTempoProgress(1);
		mTempoRaiseStep = mStepCount;
	}
	// the perfect float plays its trick in the air (floatStep), only when it goes forward
	mFloat = FloatFlight();
	if (!mServe.sky && Serve::type(mServe.power) == Serve::FLOAT && v.x * dir > 0.5f)
	{
		mFloat.active = true;
		mFloat.dir = dir;
		mFloat.pace = std::fabs(v.x);
		mFloat.t = -1;
		mPhysicWorld->setBallAngularVelocity(0.f);   // a real float does not spin in flight
		// where it dies: FLOAT_BREAK_AT +- FLOAT_BREAK_VAR past the net (the same
		// in a replay), always before it would come down by itself, before the back wall
		const int id = mServe.id;
		float breakAt = Serve::FLOAT_BREAK_AT + Serve::FLOAT_BREAK_VAR * (2.f * Serve::serveRand(id, 20) - 1.f);
		{
			const float g = BALL_GRAVITATION * shotGravity;
			Vector2 b = mPhysicWorld->getBallPosition(), bv = v;
			for (int t = 0; t < 400 && b.y + BALL_RADIUS < GROUND_PLANE_HEIGHT_MAX; ++t)
			{
				b += Vector2(0, 0.5f * g) + bv;
				bv.y += g;
			}
			const float landPast = (b.x - NET_POSITION_X) * dir;
			breakAt = std::max(Serve::FLOAT_BREAK_MIN, std::min(breakAt, landPast - Serve::FLOAT_BREAK_BEFORE));
			breakAt = std::min(breakAt, Serve::FLOAT_BREAK_CAP);
		}
		mFloat.breakAt = breakAt;
	}
	// the ball must leave the blob before it can touch it again (serveAfter):
	// a ball still against the body would be hit again by the physics and
	// lose the serve's flight
	mPhysicWorld->ignoreBlobCollision(side, 8);
	mEvents.emplace_back(MatchEvent::SERVE_HIT, side, mServe.power);
}

void DuelMatch::serveFlightCheck()
{
	if (mServeFlight == NO_PLAYER)
		return;
	if (!mLogic->isBallValid())
	{
		mServeFlight = NO_PLAYER;
		return;
	}
	const float dir = mServeFlight == LEFT_PLAYER ? 1.f : -1.f;
	if ((mPhysicWorld->getBallPosition().x - NET_POSITION_X) * dir < 0.f)
	{
		// back in the server's half and nobody touched it: the serve was out
		const PlayerSide server = mServeFlight;
		mServeFlight = NO_PLAYER;
		mLogic->onServiceFault(server);
		mEvents.emplace_back(MatchEvent::SERVICE_FAULT, server, mServe.power);
	}
}

void DuelMatch::serveAfter()
{
	if (mServe.phase == Serve::NONE)
		return;
	if (!mLogic->isBallValid())
	{
		endServe();
		return;
	}
	if (mServe.phase == Serve::TOSS)
	{
		const float dir = mServe.server == LEFT_PLAYER ? 1.f : -1.f;
		if ((mPhysicWorld->getBallPosition().x - NET_POSITION_X) * dir > 0.f)
		{
			if (!mServe.hit)
			{
				// the toss went straight over without being touched: service fault
				const PlayerSide server = mServe.server;
				mLogic->onServiceFault(server);
				mEvents.emplace_back(MatchEvent::SERVICE_FAULT, server, mServe.power);
				endServe();
				return;
			}
			mServeFlight = mServe.server;   // until the receiver touches it
			endServe();   // over the net: a normal rally from here
			return;
		}
		// after the touch: no contact with the server while the ball is still
		// against its body (a real second touch comes once it has left)
		if (mServe.hit)
		{
			const Vector2 ball = mPhysicWorld->getBallPosition();
			const Vector2 blob = mPhysicWorld->getBlobPosition(mServe.server);
			const float lower = (ball - (blob + Vector2(0, BLOBBY_LOWER_SPHERE))).length() - BALL_RADIUS - BLOBBY_LOWER_RADIUS;
			const float upper = (ball - (blob - Vector2(0, BLOBBY_UPPER_SPHERE))).length() - BALL_RADIUS - BLOBBY_UPPER_RADIUS;
			if (std::min(lower, upper) < 6.f)
				mPhysicWorld->ignoreBlobCollision(mServe.server, 2);
		}
	}
	if (mServe.phase == Serve::CHARGE || (mServe.phase == Serve::LOCK && !mServe.striking))
		++mServe.chargeStep;
	++mServe.step;
}
