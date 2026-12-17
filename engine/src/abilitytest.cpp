/*=============================================================================
Blobby Volley 2 - headless checks of the special abilities (Blobby Volley Enhanced)

Runs the real DuelMatch / PhysicWorld / bots without graphics:
  blobby-abilitytest [data dir]   (data dir: api.lua, bot_api.lua, rules/, scripts/)
Built only on demand (EXCLUDE_FROM_ALL); on Android push it with the .so files
and run it with adb shell.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include <cmath>
#include <functional>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <random>
#include <vector>

#include <sys/stat.h>
#include <physfs.h>

#include "Abilities.h"
#include "Backup.h"
#include "MatchHistory.h"
#include "PlatformFiles.h"
#include "Zip.h"
#include "DuelMatch.h"
#include "DuelMatchState.h"
#include "FileSystem.h"
#include "GameConstants.h"
#include "InputSource.h"
#include "LanSession.h"
#include <SDL_timer.h>
#include "MatchEvents.h"
#include "PhysicWorld.h"
#include "PlayerIdentity.h"
#include "ScriptedInputSource.h"
#include "Tutorial.h"
#include "NetworkMessage.h"
#include "GenericIO.h"
#include "MatchSettings.h"
#include "Serve.h"
#include "raknet/RakClient.h"
#include "raknet/PacketEnumerations.h"
#include "raknet/BitStream.h"

namespace
{
	int gFails = 0;
	int gChecks = 0;

	void check(bool ok, const std::string& what)
	{
		++gChecks;
		if (!ok)
		{
			++gFails;
			std::cout << "  FAIL: " << what << "\n";
		}
	}

	struct Setup
	{
		std::unique_ptr<DuelMatch> match;
		std::shared_ptr<InputSource> in[MAX_PLAYERS];
	};

	Setup makeMatch()
	{
		Setup s;
		s.match.reset(new DuelMatch(false, "default.lua", 15));
		s.match->setPlayers(PlayerIdentity{}, PlayerIdentity{});
		s.in[LEFT_PLAYER] = std::make_shared<InputSource>();
		s.in[RIGHT_PLAYER] = std::make_shared<InputSource>();
		s.match->setInputSources(s.in[LEFT_PLAYER], s.in[RIGHT_PLAYER]);
		s.match->abilities().setEnabled(true);
		s.match->abilities().setCooldownScale(0.05f);
		return s;
	}

	/// the ball in play at \p ball with \p vel, blobs on the ground at \p lx / \p rx
	void place(DuelMatch& m, Vector2 ball, Vector2 vel, Vector2 left, Vector2 right, int touchesL = 0, int touchesR = 0)
	{
		DuelMatchState st = m.getState();
		st.worldState.ballPosition = ball;
		st.worldState.ballVelocity = vel;
		st.worldState.blobPosition[LEFT_PLAYER] = left;
		st.worldState.blobPosition[RIGHT_PLAYER] = right;
		st.worldState.blobVelocity[LEFT_PLAYER] = Vector2(0, 0);
		st.worldState.blobVelocity[RIGHT_PLAYER] = Vector2(0, 0);
		st.logicState.isGameRunning = true;
		st.logicState.isBallValid = true;
		st.logicState.hitCount[LEFT_PLAYER] = touchesL;
		st.logicState.hitCount[RIGHT_PLAYER] = touchesR;
		st.playerInput[LEFT_PLAYER] = PlayerInput();
		st.playerInput[RIGHT_PLAYER] = PlayerInput();
		m.setState(st);
	}

	/// place, one step (the match learns the ball's half), place again
	void settle(DuelMatch& m, Vector2 ball, Vector2 vel, Vector2 left, Vector2 right, int touchesL = 0, int touchesR = 0)
	{
		place(m, ball, vel, left, right, touchesL, touchesR);
		m.step();
		place(m, ball, vel, left, right, touchesL, touchesR);
	}

	/// the touch before was the player's own (the ninja's shadow then sets)
	void firstTouchByPlayer(DuelMatch& m, PlayerSide side)
	{
		DuelMatchState st = m.getState();
		st.flow.firstTouchByPlayer[side] = true;
		m.setState(st);
	}

	/// the ball kept still high up in the left half until every power is ready
	void warmUp(DuelMatch& m)
	{
		for (int i = 0; i < 400; ++i)
		{
			place(m, Vector2(100, 60), Vector2(0, 0), Vector2(300, GROUND_PLANE_HEIGHT), Vector2(600, GROUND_PLANE_HEIGHT));
			m.step();
		}
	}

	bool hasEvent(const DuelMatch& m, MatchEvent::EventType type, PlayerSide side = NO_PLAYER)
	{
		for (const MatchEvent& e : m.getEvents())
			if (e.event == type && (side == NO_PLAYER || e.side == side))
				return true;
		return false;
	}

	const float GROUND = GROUND_PLANE_HEIGHT;

	// ------------------------------------------------------------------ jetpack
	void testJetpack()
	{
		std::cout << "jetpack after a point\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::JETPACK);
		warmUp(m);
		check(m.abilities().ready(RIGHT_PLAYER), "jetpack ready before the point");

		// the right player scores: the ball drops on the left floor, far from the blob
		settle(m, Vector2(150, 400), Vector2(0, 6), Vector2(330, GROUND), Vector2(600, GROUND));
		int steps = 0;
		while (!m.getBallDown() && steps < 200)
		{
			m.step();
			++steps;
		}
		check(m.getBallDown(), "the point was scored");
		check(m.getServingPlayer() == RIGHT_PLAYER, "the right player serves");
		check(!m.useAbility(RIGHT_PLAYER), "no power while the ball is dead");

		// the bot keeps trying the jetpack and holds jump: the serve must still come
		s.in[RIGHT_PLAYER]->setInput(PlayerInput(false, false, true));
		bool served = false;
		int i = 0;
		for (; i < 900 && !served; ++i)
		{
			m.useAbility(RIGHT_PLAYER);
			m.step();
			served = hasEvent(m, MatchEvent::RESET_BALL);
		}
		std::printf("  serve after %d steps\n", i);
		check(served, "the serve comes although the bot holds jump and spams the jetpack");
		check(!m.abilities().active(RIGHT_PLAYER, Ability::JETPACK), "no jetpack running after the point");
		s.in[RIGHT_PLAYER]->setInput(PlayerInput());
	}

	// ------------------------------------------------------------------ shield
	/* The shield saves a ball under a blob in the air (it jumped over it): the
	   ball rises through the blob, it is not hit from below (that sent it
	   straight back down for a point against) */
	void testShieldUnderJump()
	{
		std::cout << "shield under a jumping blob\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::SHIELD);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::POWER_SHOT);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER), "shield armed");
		// the ball comes down at x 200, the blob is high in the air right over it
		const Vector2 high(200, GROUND - 150);
		settle(m, Vector2(200, GROUND - 40), Vector2(0, 6), high, Vector2(600, GROUND));
		DuelMatchState st = m.getState();
		st.worldState.blobVelocity[LEFT_PLAYER] = Vector2(0, -2);
		m.setState(st);
		bool point = false, touched = false;
		float top = 1e9f;
		for (int i = 0; i < 90; ++i)
		{
			m.step();
			point = point || hasEvent(m, MatchEvent::PLAYER_ERROR) || m.getBallDown();
			touched = touched || hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER);
			top = std::min(top, m.getBallPosition().y);
		}
		std::printf("  ball top after the save %.0f px, touched by the blob: %d, point: %d\n", top, touched, point);
		check(!point, "no point against after the save under a jumping blob");
		check(!touched, "the saved ball rises through the blob above it");
		check(top < GROUND - 250, "... high up, a real second chance");
	}

	// --------------------------------------------------------------- power shot
	void testPowerShot()
	{
		std::cout << "power shot\n";
		std::mt19937 rng(7);
		std::uniform_real_distribution<float> U(0.f, 1.f);
		int tries = 0, touched = 0, fired = 0, over = 0, inside = 0;
		float vmin = 1e9f, vmax = 0.f;
		std::vector<float> depths;
		for (int t = 0; t < 300; ++t)
		{
			Setup s = makeMatch();
			DuelMatch& m = *s.match;
			m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
			m.abilities().setAbility(RIGHT_PLAYER, Ability::GIANT);
			warmUp(m);
			if (!m.useAbility(LEFT_PLAYER))
			{
				check(false, "power shot could not be armed");
				continue;
			}
			// the blob on the ground or high in a jump, the ball falling on its head
			const float bx = 50.f + 300.f * U(rng);
			const bool jump = U(rng) < 0.4f;
			const float by = jump ? GROUND - 60.f - 80.f * U(rng) : GROUND;
			const Vector2 ball(bx + (U(rng) - 0.5f) * 60.f, by - 150.f);
			const Vector2 vel((U(rng) - 0.5f) * 6.f, 4.f + 6.f * U(rng));
			settle(m, ball, vel, Vector2(bx, by), Vector2(780, GROUND), (int)(U(rng) * 3));
			++tries;
			bool hit = false;
			for (int i = 0; i < 80 && !hit; ++i)
			{
				m.step();
				hit = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER);
			}
			if (!hit)
				continue;
			++touched;
			if (m.abilities().active(LEFT_PLAYER, Ability::POWER_SHOT))
				continue;   // still armed: no flight over the net from there
			++fired;
			if (m.getBallDown())
			{
				++inside;   // a point in the same step (the ball touched the floor too): slowed by the point
				continue;
			}
			const float v = m.getBallVelocity().length();
			vmin = std::min(vmin, v);
			vmax = std::max(vmax, v);
			// where does it come down?
			bool down = false;
			for (int i = 0; i < 300 && !down; ++i)
			{
				m.step();
				if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER))
				{
					++over;   // the right blob took it: it was over
					++inside;
					down = true;
				}
				else if (hasEvent(m, MatchEvent::BALL_HIT_GROUND))
				{
					const float x = m.getBallPosition().x;
					if (x > NET_POSITION_X)
					{
						++over;
						++inside;
						depths.push_back(x - NET_POSITION_X);
					}
					down = true;
				}
				else if (hasEvent(m, MatchEvent::BALL_HIT_WALL, RIGHT_PLAYER))
				{
					++over;   // over, but off the back wall
					down = true;
				}
				else if (hasEvent(m, MatchEvent::BALL_HIT_NET) || hasEvent(m, MatchEvent::BALL_HIT_NET_TOP))
					down = true;
			}
		}
		const float normal = BALL_COLLISION_VELOCITY * Abilities::POWER_SHOT_MAX;
		float dmin = 1e9f, dmax = 0.f;
		for (float d : depths) { dmin = std::min(dmin, d); dmax = std::max(dmax, d); }
		std::printf("  %d touches, %d fired (%.0f%%), speed %.2f..%.2f (at most %.2f), "
		            "%d over the net, %d inside the court, landing %.0f..%.0f px beyond the net\n",
		            touched, fired, 100.f * fired / std::max(1, touched), vmin, vmax, normal, over, inside, dmin, dmax);
		check(vmax <= normal + 0.05f, "never faster than the maximum");
		check(inside >= fired * 97 / 100, "it lands in the other court");
	}

	// --------------------------------------------------------------------- orbs
	void testOrbs()
	{
		std::cout << "guardian orbs\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::ORBS);
		warmUp(m);
		check(m.useAbility(RIGHT_PLAYER), "orbs activated");
		const Vector2 blob(620, GROUND);
		place(m, Vector2(100, 60), Vector2(0, 0), Vector2(200, GROUND), blob);
		m.step();
		int alive = 0;
		for (int i = 0; i < Abilities::ORB_COUNT; ++i)
		{
			Vector2 o;
			if (m.orb(RIGHT_PLAYER, i, o))
			{
				++alive;
				check(o.x > NET_POSITION_X && o.y < GROUND_PLANE_HEIGHT_MAX, "orb in the own half, above the floor");
			}
		}
		check(alive == Abilities::ORB_COUNT, "all orbs");

		// a ball of the opponent flies into the leftmost orb
		auto shootAtOrb = [&](int touchesR, bool& hitOrb, Vector2& after)
		{
			int best = -1;
			Vector2 o, bestPos;
			for (int i = 0; i < Abilities::ORB_COUNT; ++i)
				if (m.orb(RIGHT_PLAYER, i, o) && (best < 0 || o.x < bestPos.x))
				{
					best = i;
					bestPos = o;
				}
			hitOrb = false;
			if (best < 0)
				return;
			// the ball waits high in the right half (far above the orbs), so the
			// match already knows it is there: no touch reset when it is moved
			Vector2 target;
			for (int k = 0; k < 3; ++k)
			{
				place(m, Vector2(700, 60), Vector2(0, 0), Vector2(200, GROUND), blob, 1, touchesR);
				m.step();
			}
			m.orb(RIGHT_PLAYER, best, target);
			// shot at the orb from 70 px (it moves about 8 px a step)
			place(m, target - Vector2(70, 0), Vector2(14, -BALL_GRAVITATION * 0.5f), Vector2(200, GROUND), blob, 1, touchesR);
			for (int i = 0; i < 8 && !hitOrb; ++i)
			{
				m.step();
				hitOrb = m.abilities().fx(RIGHT_PLAYER).orbHit == 24;
			}
			after = m.getBallVelocity();
		};

		bool hit = false;
		Vector2 after;
		for (int attempt = 0; attempt < 6 && !hit; ++attempt)
			shootAtOrb(0, hit, after);
		check(hit, "an orb was hit");
		if (hit)
		{
			const float speed = after.length();
			std::printf("  ball after the orb: (%.2f, %.2f), speed %.2f (at most %.2f), touches L %d R %d, orbs left %d\n",
			            after.x, after.y, speed, BALL_COLLISION_VELOCITY,
			            m.getTouches(LEFT_PLAYER), m.getTouches(RIGHT_PLAYER), m.getWorld().orbCount(RIGHT_PLAYER));
			check(after.x < 0.f, "the ball flies back to the left");
			check(speed < BALL_COLLISION_VELOCITY * 1.05f, "a soft lob, no smash");
			check(m.getTouches(RIGHT_PLAYER) == 0, "no touch counted for the orbs' side");
			check(m.getWorld().orbCount(RIGHT_PLAYER) == Abilities::ORB_COUNT - 1, "the orb burst");
			// where does it land?
			bool down = false, left = false;
			for (int i = 0; i < 300 && !down; ++i)
			{
				m.step();
				if (hasEvent(m, MatchEvent::BALL_HIT_GROUND) || hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER))
				{
					down = true;
					left = m.getBallPosition().x < NET_POSITION_X;
				}
			}
			check(left, "the returned ball comes down in the opponent's court");
		}

		// a ball of the own team (touches > 0) passes through
		bool passHit = false;
		for (int attempt = 0; attempt < 3; ++attempt)
		{
			bool h = false;
			shootAtOrb(1, h, after);
			passHit = passHit || h;
		}
		check(!passHit, "the own team's ball passes through the orbs");
	}

	// --------------------------------------------------------------- heavy ball
	void testHeavyBall()
	{
		std::cout << "heavy ball\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::HEAVY_BALL);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::GIANT);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER), "heavy ball armed");
		// the shooter's touch makes it heavy
		settle(m, Vector2(305, GROUND - 160.f), Vector2(0, 4), Vector2(300, GROUND), Vector2(600, GROUND));
		bool hit = false;
		for (int i = 0; i < 60 && !hit; ++i)
		{
			m.step();
			hit = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER);
		}
		check(hit && m.heavyAgainst() == RIGHT_PLAYER, "the ball is heavy against the opponent");
		// the opponent's reception and the next two touches, in its half
		float speed[3] = {0.f, 0.f, 0.f};
		for (int k = 0; k < 3; ++k)
		{
			settle(m, Vector2(595, GROUND - 160.f), Vector2(0, 4), Vector2(300, GROUND), Vector2(600, GROUND), 0, k);
			bool touched = false;
			for (int i = 0; i < 60 && !touched; ++i)
			{
				m.step();
				touched = hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER);
			}
			speed[k] = m.getBallVelocity().length() / BALL_COLLISION_VELOCITY;
		}
		std::printf("  the opponent's touches: %.2f, %.2f, %.2f of a normal hit\n", speed[0], speed[1], speed[2]);
		for (int k = 0; k < 3; ++k)
			check(std::fabs(speed[k] - Abilities::HEAVY_BALL_FACTORS[k]) < 0.02f, "touch " + std::to_string(k + 1) + " at its heavy speed");
		check(speed[0] < speed[1] && speed[1] < speed[2], "the reception is the heaviest, then lighter and lighter");
	}

	/* The heavy ball ends when its shooter touches it again after it went
	   over: a block at the net, with the ball still in the victim's half,
	   used to leave it heavy, block after block */
	void testHeavyBallBlock()
	{
		std::cout << "heavy ball: the shooter's block makes it light again\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::HEAVY_BALL);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::GIANT);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER), "heavy ball armed");
		settle(m, Vector2(305, GROUND - 160.f), Vector2(0, 4), Vector2(300, GROUND), Vector2(600, GROUND));
		bool hit = false;
		for (int i = 0; i < 60 && !hit; ++i)
		{
			m.step();
			hit = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER);
		}
		check(hit && m.heavyAgainst() == RIGHT_PLAYER, "the ball is heavy against the opponent");
		// over the net, in the victim's half (a while: the shooter's touch is
		// long over when the block comes)
		for (int i = 0; i < 40; ++i)
		{
			place(m, Vector2(600, 150), Vector2(0, 0), Vector2(300, GROUND), Vector2(700, GROUND));
			m.step();
		}
		check(m.heavyAgainst() == RIGHT_PLAYER, "still heavy in the victim's half");
		// the victim's attack at the net: the shooter blocks it while the ball
		// is still on the victim's side (a few heights: the first touch beyond the net)
		const DuelMatchState heavy = m.getState();
		bool block = false;
		float blockX = 0.f;
		for (int h = 150; h <= 230 && !(block && blockX > NET_POSITION_X); h += 4)
		{
			m.setState(heavy);
			const Vector2 blocker(NET_POSITION_X - NET_RADIUS - BLOBBY_LOWER_RADIUS - 1.f, GROUND - (float)h);
			place(m, Vector2(NET_POSITION_X + 30.f, GROUND - (float)h - 45.f), Vector2(-6.f, 0.f), blocker, Vector2(700, GROUND), 0, 2);
			block = false;
			for (int i = 0; i < 12 && !block; ++i)
			{
				m.step();
				block = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER);
				blockX = m.getBallPosition().x - m.getBallVelocity().x;   // where it was touched
			}
		}
		std::printf("  the block touched the ball at x %.0f (net %.0f)\n", blockX, NET_POSITION_X);
		check(block && blockX > NET_POSITION_X, "the shooter blocks at the net, the ball on the other side");
		check(m.heavyAgainst() == NO_PLAYER, "the block ends the heavy ball");
	}

	/* Super blob (in place of the old extra touches in the picker): faster,
	   a quicker, slightly higher jump, harder hits; over at the end of the point */
	void testSuperBlob()
	{
		std::cout << "super blob\n";
		check(Abilities::count() == 10 && Ability::SUPER_BLOB == (Ability)9, "the super blob takes the last slot of the picker");
		check(std::string(Abilities::info(Ability::SUPER_BLOB).id) == "super", "its id");
		check(Abilities::fromId("extra") == Ability::SUPER_BLOB, "an old save with the extra touches gets the super blob");
		check(std::string(Abilities::info(Ability::EXTRA_TOUCHES).id) == "extra", "the extra touches stay in the code (legacy)");
		// how far a blob walks and how high it jumps, with or without the power
		auto measure = [](bool super, float& walked, float& top, float& hitSpeed)
		{
			// the ball kept still high in the other half (no point is played)
			// (the ball far above the other half: it takes ~150 steps to come down,
			// no point is played while it measures)
			auto hold = [](DuelMatch&) {};
			Setup s = makeMatch();
			DuelMatch& m = *s.match;
			m.abilities().setAbility(LEFT_PLAYER, Ability::SUPER_BLOB);
			m.abilities().setAbility(RIGHT_PLAYER, Ability::GIANT);
			warmUp(m);
			if (super)
			{
				check(m.useAbility(LEFT_PLAYER), "super blob activated");
				check(std::fabs(m.speedFactor(LEFT_PLAYER) - Abilities::SUPER_SPEED) < 1e-4f, "faster");
				check(std::fabs(m.jumpFactor(LEFT_PLAYER) - Abilities::SUPER_JUMP) < 1e-4f, "a quicker jump");
				check(std::fabs(m.gravityFactor(LEFT_PLAYER) - Abilities::SUPER_GRAVITY) < 1e-4f, "its own gravity");
			}
			settle(m, Vector2(700, -2600), Vector2(0, 0), Vector2(100, GROUND), Vector2(600, GROUND));
			s.in[LEFT_PLAYER]->setInput(PlayerInput(false, true, false));
			for (int i = 0; i < 20; ++i)
			{
				hold(m);
				m.step();
			}
			walked = m.getBlobPosition(LEFT_PLAYER).x - 100.f;
			{
				DuelMatchState st = m.getState();
				st.worldState.blobPosition[LEFT_PLAYER] = Vector2(200, GROUND);
				m.setState(st);
			}
			s.in[LEFT_PLAYER]->setInput(PlayerInput(false, false, true));
			top = GROUND;
			for (int i = 0; i < 45; ++i)
			{
				hold(m);
				m.step();
				top = std::min(top, m.getBlobPosition(LEFT_PLAYER).y);
			}
			s.in[LEFT_PLAYER]->setInput(PlayerInput());
			for (int i = 0; i < 40; ++i)
			{
				hold(m);
				m.step();
			}
			check(!super || m.abilities().active(LEFT_PLAYER, Ability::SUPER_BLOB), "still super for the hit");
			// a ball dropped on its head
			settle(m, Vector2(200, GROUND - 160.f), Vector2(0, 4), Vector2(200, GROUND), Vector2(600, GROUND));
			hitSpeed = 0.f;
			for (int i = 0; i < 60 && hitSpeed == 0.f; ++i)
			{
				m.step();
				if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER))
					hitSpeed = m.getBallVelocity().length() / BALL_COLLISION_VELOCITY;
			}
		};
		float w0, t0, h0, w1, t1, h1;
		measure(false, w0, t0, h0);
		measure(true, w1, t1, h1);
		std::printf("  20 steps: %.0f px walked (normal %.0f); jump %.0f px high (normal %.0f); a hit %.2f (normal %.2f)\n",
		            w1, w0, GROUND - t1, GROUND - t0, h1, h0);
		check(std::fabs(w1 - w0 * Abilities::SUPER_SPEED) < 2.f, "it walks SUPER_SPEED times as far");
		check(std::fabs((GROUND - t1) - (GROUND - t0) * Abilities::SUPER_HEIGHT) < 6.f, "it jumps SUPER_HEIGHT times as high");
		{
			// at the top, by the net: no room for a ball between its foot and the net
			const float foot = t1 + BLOBBY_LOWER_SPHERE + BLOBBY_LOWER_RADIUS;
			const float gap = (NET_SPHERE_POSITION - NET_RADIUS) - foot;
			std::printf("  top of the super jump: foot %.0f px over the net (a ball is %.0f)\n", gap, 2 * BALL_RADIUS);
			check(gap < 2 * BALL_RADIUS - 10.f, "no ball passes between the super blob's foot and the net");
		}
		check(std::fabs(h1 - h0 * Abilities::SUPER_HIT) < 0.02f, "its hits are SUPER_HIT harder");
		// over with the point
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::SUPER_BLOB);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER), "super blob activated");
		m.abilities().endAll();
		check(!m.abilities().active(LEFT_PLAYER, Ability::SUPER_BLOB) && m.speedFactor(LEFT_PLAYER) == 1.f,
		      "the point ends it");
	}

	/* A spike blocked at once: the attacker, still at the net, can play the
	   ball the block sends back (a power shot ignores the attacker's body for
	   a moment so it doesn't hit it on the way out; a quick block used to go
	   straight through it: a sure point) */
	void testBlockedSpikeIsPlayable()
	{
		std::cout << "a quick block: the attacker can play it back\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		// the attacker in the air at the net, the ball just blocked coming back at its head
		const Vector2 attacker(NET_POSITION_X - 60.f, GROUND - 150.f);
		place(m, Vector2(attacker.x + 30.f, attacker.y - 75.f), Vector2(-6.f, 2.f), attacker, Vector2(NET_POSITION_X + 50.f, GROUND - 150.f), 1, 1);
		DuelMatchState st = m.getState();
		st.worldState.ignoreBlob[LEFT_PLAYER] = 15;   // the power shot left 2 steps ago
		m.setState(st);
		bool touched = false;
		for (int i = 0; i < 15 && !touched; ++i)
		{
			m.step();
			touched = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER);
		}
		check(touched, "the attacker plays the blocked ball");
	}

	/* The ninja's shadow sets where a standing player is: at the back of the
	   court too (it smashes from there), never over the net */
	void testNinjaStandingSet()
	{
		std::cout << "ninja: the set for a player standing at the back\n";
		int nearPlayer = 0, over = 0, sets = 0;
		for (int k = 0; k < 14; ++k)
		{
			Setup s = makeMatch();
			DuelMatch& m = *s.match;
			m.abilities().setAbility(LEFT_PLAYER, Ability::NINJA);
			m.abilities().setAbility(RIGHT_PLAYER, Ability::GIANT);
			warmUp(m);
			check(m.useAbility(LEFT_PLAYER), "ninja activated");
			const float player = 70.f + 8.f * (k % 4);
			const float bx = 250.f + 7.f * k;
			settle(m, Vector2(bx, 200), Vector2(0.25f * ((k % 7) - 3), -2.f - 0.5f * (k % 3)), Vector2(player, GROUND),
			       Vector2(700, GROUND), 1, 0);
			firstTouchByPlayer(m, LEFT_PLAYER);
			s.in[LEFT_PLAYER]->setInput(PlayerInput(false, false, false));
			bool set = false;
			for (int i = 0; i < 150 && !set; ++i)
			{
				m.step();
				if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER) && !m.getWorld().lastTouchByClone(LEFT_PLAYER))
					break;
				set = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER) && m.getWorld().lastTouchByClone(LEFT_PLAYER);
			}
			if (!set)
				continue;
			++sets;
			const float at = m.getBlobPosition(LEFT_PLAYER).x;
			Vector2 b = m.getBallPosition(), v = m.getBallVelocity();
			const float head = GROUND - BLOBBY_UPPER_SPHERE - BLOBBY_UPPER_RADIUS - BALL_RADIUS;
			bool crossed = false;
			for (int i = 0; i < 300; ++i)
			{
				b += Vector2(0, 0.5f * BALL_GRAVITATION) + v;
				v.y += BALL_GRAVITATION;
				crossed = crossed || b.x > NET_POSITION_X;
				if (v.y > 0 && b.y >= head)
					break;
			}
			std::printf("  player at %.0f: the set comes down at x %.0f%s\n", at, b.x, crossed ? " (over the net)" : "");
			if (crossed)
				++over;
			else if (std::fabs(b.x - at) < 90.f)
				++nearPlayer;
		}
		std::printf("  %d sets, %d at the player, %d over the net\n", sets, nearPlayer, over);
		check(sets >= 6, "the shadow sets the ball");
		check(over == 0, "the set never goes over the net");
		check(nearPlayer >= sets - 1, "a standing player gets the set where it is");
	}

	/* The ninja's shadow sets for where the player is going: running at the
	   net (a run-up) from the back of the court, the set comes down close to
	   the net; never over it */
	void testNinjaRunUpSet()
	{
		std::cout << "ninja: the set for a run-up\n";
		int nearNet = 0, over = 0, sets = 0;
		for (int k = 0; k < 14; ++k)
		{
			Setup s = makeMatch();
			DuelMatch& m = *s.match;
			m.abilities().setAbility(LEFT_PLAYER, Ability::NINJA);
			m.abilities().setAbility(RIGHT_PLAYER, Ability::GIANT);
			warmUp(m);
			check(m.useAbility(LEFT_PLAYER), "ninja activated");
			// the player received the ball (one touch), it comes down in the
			// middle of the half; the player starts deep and runs at the net
			const float bx = 250.f + 7.f * k;
			settle(m, Vector2(bx, 200), Vector2(0.25f * ((k % 7) - 3), -2.f - 0.5f * (k % 3)), Vector2(40.f + 10.f * (k % 4), GROUND),
			       Vector2(700, GROUND), 1, 0);
			firstTouchByPlayer(m, LEFT_PLAYER);
			s.in[LEFT_PLAYER]->setInput(PlayerInput(false, true, false));
			bool set = false;
			for (int i = 0; i < 150 && !set; ++i)
			{
				m.step();
				if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER) && !m.getWorld().lastTouchByClone(LEFT_PLAYER))
					break;   // the player got there first: no set to look at
				set = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER) && m.getWorld().lastTouchByClone(LEFT_PLAYER);
			}
			if (!set)
				continue;
			++sets;
			// where the set comes down to head height (or goes over)
			Vector2 b = m.getBallPosition(), v = m.getBallVelocity();
			const float head = GROUND - BLOBBY_UPPER_SPHERE - BLOBBY_UPPER_RADIUS - BALL_RADIUS;
			bool crossed = false;
			for (int i = 0; i < 300; ++i)
			{
				b += Vector2(0, 0.5f * BALL_GRAVITATION) + v;
				v.y += BALL_GRAVITATION;
				crossed = crossed || b.x > NET_POSITION_X;
				if (v.y > 0 && b.y >= head)
					break;
			}
			std::printf("  ball at %.0f: the set comes down at x %.0f%s\n", bx, b.x, crossed ? " (over the net)" : "");
			if (crossed)
				++over;
			else if (b.x > NET_POSITION_X - 160.f)
				++nearNet;
		}
		std::printf("  %d sets, %d close to the net, %d over it\n", sets, nearNet, over);
		check(sets >= 8, "the shadow sets the ball");
		check(over == 0, "the set never goes over the net");
		check(nearNet >= sets - 2, "a run-up gets the set close to the net");
	}

	// ------------------------------------------------------------- rising tempo
	void testTempo()
	{
		std::cout << "rising tempo (experimental)\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setEnabled(false);
		m.setTempoEnabled(true);
		float flightTop = 0.f;   // highest point of the last flight before the net
		int flightSteps = 0;     // its steps until 40 px beyond the net
		// one touch of \p side (after \p touches of the team), towards the
		// net; \p smash: from a jump, flat over the net. Returns its speed
		// (x the normal hit)
		auto hitOver = [&](PlayerSide side, int touches, bool smash, bool atNet = false, bool back = false, bool quick = false)
		{
			float bx = atNet ? (side == LEFT_PLAYER ? 340.f : 460.f) : (side == LEFT_PLAYER ? 220.f : 580.f);
			if (back)
				bx = side == LEFT_PLAYER ? 80.f : 720.f;   // at the back wall
			const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
			// a block: the blob high in a jump at the net
			// a smash: high in a jump, the ball beside the head (a flat hit)
			const float by = atNet ? GROUND - 150.f : smash ? GROUND - 200.f : GROUND;
			// a normal hit: the ball already touching the head (the same hit at any tempo)
			const Vector2 ball = smash ? Vector2(bx + dir * 54.f, by - BLOBBY_UPPER_SPHERE - 12.f)
			                           : Vector2(bx + (back ? -dir : dir) * 30.f, by - BLOBBY_UPPER_SPHERE - 46.f);
			const Vector2 lb = side == LEFT_PLAYER ? Vector2(bx, by) : Vector2(100, GROUND);
			const Vector2 rb = side == RIGHT_PLAYER ? Vector2(bx, by) : Vector2(700, GROUND);
			// first the ball high in that half (the match learns its half, no touch;
			// a few steps, so a touch of the same side just before is not a double one)
			for (int k = 0; k < (quick ? 1 : 15); ++k)
			{
				place(m, Vector2(bx, 60), Vector2(0, 0), lb, rb);
				m.step();
			}
			place(m, ball, Vector2(0, 0), lb, rb, side == LEFT_PLAYER ? touches : 0, side == RIGHT_PLAYER ? touches : 0);

			float speed = 0.f;
			bool hit = false;
			for (int i = 0; i < 60 && !hit; ++i)
			{
				m.step();
				if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, side))
				{
					hit = true;
					speed = m.getBallVelocity().length() / BALL_COLLISION_VELOCITY;
				}
			}
			s.in[side]->setInput(PlayerInput());
			flightTop = 1e9f;
			flightSteps = 0;
			for (int i = 0; i < 120 && (m.getBallPosition().x - NET_POSITION_X) * dir < 40.f && !m.getBallDown(); ++i)
			{
				m.step();
				flightTop = std::min(flightTop, m.getBallPosition().y);
				++flightSteps;
			}
			return speed;
		};
		hitOver(LEFT_PLAYER, 0, false);   // the serve's flight does not count
		const int t0 = m.tempo();
		const float top0 = flightTop;
		const int steps0 = flightSteps;
		hitOver(RIGHT_PLAYER, 0, false);  // the first direct return: the chain starts
		const int t1 = m.tempo();
		hitOver(LEFT_PLAYER, 0, false);   // second direct return in a row: progress 1
		const int t2 = m.tempo();
		const float s3 = hitOver(RIGHT_PLAYER, 0, false); // third: progress 2
		const int t3 = m.tempo();
		hitOver(LEFT_PLAYER, 0, false);   // fourth: progress 3 (of 6: still calm)
		const int t4 = m.tempo();
		const int p4 = m.tempoProgress();
		const float top4 = flightTop;
		const int steps4 = flightSteps;
		// the right side sets: its 2nd touch -1 (tempo stays 1 with cushion), its 3rd touch -1 more (drops tempo to 0)
		hitOver(RIGHT_PLAYER, 1, false);
		const int t5 = m.tempo();
		const float s6 = hitOver(RIGHT_PLAYER, 2, false);
		const int t6 = m.tempo();
		// after a set one direct return starts the chain
		hitOver(LEFT_PLAYER, 0, false);
		const int t7 = m.tempo();
		const float timeScale7 = m.ballTimeScale();
		hitOver(RIGHT_PLAYER, 0, true);   // direct smash: progress 1
		const int t8 = m.tempo();
		// an attack of three touches: set (-1), closing smash (+1)
		hitOver(LEFT_PLAYER, 1, false);
		const int t9 = m.tempo();
		hitOver(LEFT_PLAYER, 2, true);
		const int t10 = m.tempo();
		// direct smash after it: progress 2
		hitOver(RIGHT_PLAYER, 0, true);
		const int t11 = m.tempo();
		// blocks at the net: progress 3 -> tempo level 1
		hitOver(LEFT_PLAYER, 0, false, true);
		const int t12a = m.tempo();
		hitOver(RIGHT_PLAYER, 0, false, true, false, true);   // straight back at once in flurry: counts once
		const int t12 = m.tempo();
		// a touch backwards, off the back wall, straight into the other court: a direct return
		hitOver(LEFT_PLAYER, 0, false, false, true);
		const int t13 = m.tempo();
		std::printf("  a touch backwards off the back wall into the other court: tempo %d -> %d\n", t12, t13);
		check(t12 == 1 && t13 == 1, "a touch backwards off the back wall straight over the net adds progress");
		// a duel at the net, both blobs in the air: the ball beaten back and forth.
		// It raises the tempo once it is over, always by the same: 2 for a long
		// one (4 touches), 1 for a short one (the opening block counts in)
		auto duel = [&](int touches)
		{
			m.setTempoLevel(0);
			hitOver(LEFT_PLAYER, 0, false, true);
			PlayerSide p = RIGHT_PLAYER;
			for (int k = 1; k < touches; ++k)
			{
				hitOver(p, 0, false, true, false, true);
				p = p == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
			}
			const int during = m.tempo();
			// then nobody touches it for a while (the ball held high in its half)
			const float hx = m.getBallPosition().x < NET_POSITION_X ? 200.f : 600.f;
			for (int i = 0; i < Abilities::TEMPO_DUEL_GAP + 5; ++i)
			{
				place(m, Vector2(hx, 60), Vector2(0, 0), Vector2(100, GROUND), Vector2(700, GROUND));
				m.step();
			}
			std::printf("  a duel at the net of %d touches: tempo %d during it, %d after it (progress %d)\n", touches, during,
			            m.tempo(), m.tempoProgress());
			return m.tempo() == 0 ? m.tempoProgress() : -1;
		};
		// the block that opens it adds its own unit (raiseTempo)
		check(duel(4) == 1 + Abilities::TEMPO_DUEL_LONG_RAISE, "a long duel at the net adds progress once it is over (no whole level)");
		check(duel(5) == 1 + Abilities::TEMPO_DUEL_LONG_RAISE, "... 5 touches the same");
		check(duel(2) == 1 + Abilities::TEMPO_DUEL_SHORT_RAISE, "a short duel at the net adds less");
		m.setTempoLevel(1);
		// a point: the tempo is back to 0 in the same step
		hitOver(RIGHT_PLAYER, 0, false);
		hitOver(LEFT_PLAYER, 0, false);
		const int beforePoint = m.tempo();
		place(m, Vector2(150, 420), Vector2(0, 8), Vector2(330, GROUND), Vector2(650, GROUND));
		int atPoint = -1;
		float clockAtPoint = 0.f;
		for (int i = 0; i < 60 && atPoint < 0; ++i)
		{
			m.step();
			if (hasEvent(m, MatchEvent::PLAYER_ERROR))
			{
				atPoint = m.tempo();
				clockAtPoint = m.getWorld().getBallTimeScale();
			}
		}
		std::printf("  tempo %d before a point, %d at it\n", beforePoint, atPoint);
		check(beforePoint > 0 && atPoint == 0 && std::fabs(clockAtPoint - 1.f) < 0.01f, "a point resets the tempo at once");
		std::printf("  tempo: after the serve %d, direct returns %d %d %d %d, set: 2nd touch %d, 3rd touch %d,"
		            " then one direct return %d, a direct smash %d; a 3-touch attack: set %d, smash %d;"
		            " a direct smash after it %d; a block at the net %d, one more at once %d\n",
		            t0, t1, t2, t3, t4, t5, t6, t7, t8, t9, t10, t11, t12a, t12);
		std::printf("  the same hit at tempo 0 and 1: top %.0f / %.0f px, %d / %d steps to the net; hit speeds %.2f %.2f\n",
		            top0, top4, steps0, steps4, s3, s6);
		check(t0 == 0 && t1 == 0 && t2 == 0 && t3 == 0 && t4 == 0 && p4 == 3,
		      "rising tempo requires sustained exchanges before level 1 (four direct returns are not enough)");
		check(t5 == 0 && t6 == 0, "a set lowers tempo progress (calm stays calm)");
		check(t7 == 0 && t8 == 0, "after a set the chain starts again");
		check(t12a == 1, "a block at the net completes progress to level 1");
		check(t12 == 1, "blocks bouncing at the net in a flurry raise it only once");
		check(std::fabs(s3 - 1.f) < 0.02f && std::fabs(s6 - 1.f) < 0.02f, "the hits keep their speed (no higher balls)");
		// Test flight trajectory and speed at tempo 2
		m.setTempoLevel(2);
		hitOver(LEFT_PLAYER, 0, false);
		const float top2 = flightTop;
		const int steps2 = flightSteps;
		check(std::fabs(top0 - top2) < 12.f, "the same flight at a higher tempo (same height)");
		check(steps2 < steps0, "... but faster");
		check(std::fabs(timeScale7 - 1.f) < 0.01f, "the ball's clock is normal at tempo 0");
		// Test tempo 2 cooldown: 2 soft volleys do NOT decrease tempo 2
		m.setTempoLevel(2);
		// Volley 1: 3-touch soft return (-2 progress)
		hitOver(LEFT_PLAYER, 1, false);
		hitOver(LEFT_PLAYER, 2, false);
		const int tempoV1 = m.tempo();
		// Volley 2: 3-touch soft return (-2 progress)
		hitOver(RIGHT_PLAYER, 1, false);
		hitOver(RIGHT_PLAYER, 2, false);
		const int tempoV2 = m.tempo();
		check(tempoV1 == 2 && tempoV2 == 2, "reaching tempo 2 does not decrease within 2 volleys");
		// Volley 3: 3rd soft volley drops it to tempo 1
		hitOver(LEFT_PLAYER, 1, false);
		const int tempoV3 = m.tempo();
		check(tempoV3 == 1, "a 3rd soft volley decreases tempo to level 1");

		// the super blob: its hits raise the tempo twice as much as the same hits without it
		auto progress = [&]()
		{
			int total = m.tempoProgress();
			for (int l = 0; l < m.tempo(); ++l)
				total += Abilities::tempoGap(l);
			return total;
		};
		m.abilities().setEnabled(true);
		m.abilities().setAbility(LEFT_PLAYER, Ability::SUPER_BLOB);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER), "super blob on for the tempo");
		m.setTempoLevel(0);
		hitOver(RIGHT_PLAYER, 0, false);   // a direct return: the chain on
		const int q0 = progress();
		hitOver(LEFT_PLAYER, 0, false);    // the super blob's direct return
		const int q1 = progress();
		hitOver(RIGHT_PLAYER, 0, false);   // the same without the power
		const int q2 = progress();
		hitOver(LEFT_PLAYER, 0, true);     // the super blob's direct smash
		const int q3 = progress();
		hitOver(RIGHT_PLAYER, 0, true);    // the same without the power
		const int q4 = progress();
		std::printf("  tempo progress: super blob's return +%d, a normal one +%d; super blob's smash +%d, a normal one +%d\n",
		            q1 - q0, q2 - q1, q3 - q2, q4 - q3);
		check(m.abilities().active(LEFT_PLAYER, Ability::SUPER_BLOB), "... still on");
		check(q1 - q0 == 2 * (q2 - q1) && q2 - q1 == 1 && q3 - q2 == 2 * (q4 - q3) && q4 - q3 == 1,
		      "a super blob's hit raises the tempo twice as much as the same hit without it");
	}
	// -------------------------------------------------------------------- ninja
	void testNinja()
	{
		std::cout << "ninja block\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::NINJA);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::GIANT);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER), "ninja activated");
		const float netX = NET_POSITION_X - NET_RADIUS - BLOBBY_LOWER_RADIUS - 2.f;
		auto cloneX = [&]() { Vector2 c; float st; return m.clone(LEFT_PLAYER, c, st) ? c.x : -1.f; };

		// the ball in the other half without a hit of the player: no block
		for (int i = 0; i < 90; ++i)
		{
			place(m, Vector2(520, 250), Vector2(0, 0), Vector2(100, GROUND), Vector2(700, GROUND));
			m.step();
		}
		std::printf("  no hit of the player: shadow at x %.0f\n", cloneX());
		check(std::fabs(cloneX() - netX) > 30.f, "no block without the player's smash");

		// after the ball went over, keep it in the other half near the net and
		// see when the shadow stands at the net (-1: never) and how high it jumps
		auto watchBlock = [&](int& step, float& minY)
		{
			for (int i = 0; i < 40 && m.getBallPosition().x < NET_POSITION_X + 40.f; ++i, ++step)
				m.step();
			int atNet = -1;
			minY = 1e9f;
			for (int i = 0; i < 90; ++i, ++step)
			{
				DuelMatchState st = m.getState();
				st.worldState.ballPosition = Vector2(520, 250);
				st.worldState.ballVelocity = Vector2(0, 0);
				m.setState(st);
				m.step();
				Vector2 c;
				float cs;
				if (m.clone(LEFT_PLAYER, c, cs))
				{
					if (atNet < 0 && std::fabs(c.x - netX) < 8.f)
						atNet = step;
					if (atNet >= 0)
						minY = std::min(minY, c.y);
				}
			}
			return atNet;
		};

		// the player smashes straight over the net (no set of the shadow): no block
		{
			settle(m, Vector2(345, GROUND - 255.f), Vector2(0, 0), Vector2(330, GROUND), Vector2(700, GROUND), 2, 0);
			s.in[LEFT_PLAYER]->setInput(PlayerInput(false, false, true));
			bool hit = false;
			for (int i = 0; i < 60 && !hit; ++i)
			{
				m.step();
				hit = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER) && !m.getWorld().lastTouchByClone(LEFT_PLAYER);
			}
			s.in[LEFT_PLAYER]->setInput(PlayerInput());
			int step = 0;
			float minY;
			const int atNet = watchBlock(step, minY);
			std::printf("  smash without the shadow's set: shadow at the net from step %d\n", atNet);
			check(hit && m.getBallPosition().x > NET_POSITION_X, "the direct smash went over");
			check(atNet < 0, "no block after a smash that was not on the shadow's set");
		}

		// the shadow sets, the player hits it over: the shadow waits, then blocks
		{
			settle(m, Vector2(140, 120), Vector2(0, 1), Vector2(340, GROUND), Vector2(700, GROUND), 0, 0);
			bool set = false;
			for (int i = 0; i < 150 && !set; ++i)
			{
				m.step();
				set = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER) && m.getWorld().lastTouchByClone(LEFT_PLAYER);
			}
			check(set, "the shadow set the ball");
			// the ball comes down: the player stands under it, a little behind
			for (int i = 0; i < 200; ++i)
			{
				m.step();
				if (m.getBallVelocity().y > 0.f && m.getBallPosition().y > 290.f)
					break;
			}
			{
				DuelMatchState st = m.getState();
				st.worldState.blobPosition[LEFT_PLAYER] = Vector2(std::max(60.f, m.getBallPosition().x - 24.f), GROUND);
				st.worldState.blobVelocity[LEFT_PLAYER] = Vector2(0, 0);
				m.setState(st);
			}
			int hitStep = -1, step = 0;
			for (; step < 40 && hitStep < 0; ++step)
			{
				m.step();
				if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER) && !m.getWorld().lastTouchByClone(LEFT_PLAYER))
					hitStep = step;
			}
			check(hitStep >= 0, "the player hit the shadow's set");
			float minY;
			const int atNet = watchBlock(step, minY);
			check(m.getBallPosition().x > NET_POSITION_X, "the hit went over");
			std::printf("  hit on the shadow's set at step %d, shadow at the net from step %d, highest %.0f px above the ground\n",
			            hitStep, atNet, GROUND - minY);
			check(atNet >= 0, "after the smash on its set the shadow goes to block");
			check(atNet - hitStep >= Abilities::NINJA_BLOCK_DELAY, "it waits a moment first");
			check(GROUND - minY > 60.f, "the shadow jumps to block");
		}
		// three touches used: the shadow never touches the ball (no fourth touch)
		Vector2 c;
		float st;
		m.clone(LEFT_PLAYER, c, st);
		settle(m, Vector2(c.x, c.y - 140.f), Vector2(0, 3), Vector2(60, GROUND), Vector2(700, GROUND), 3, 0);
		bool touched = false;
		for (int i = 0; i < 40; ++i)
		{
			m.step();
			touched = touched || hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER);
		}
		check(!touched, "with three touches used the shadow lets the ball pass");
	}

	// --------------------------------------------------------------------- bots
	/// how often the bot (right, skill 100) gets to a shot of the left player;
	/// \p jump: smashes from a jump, otherwise hits from the ground
	float botReturns(const std::string& script, bool power, int trials, bool jumpHits = true, int tempo = 0)
	{
		int returned = 0, shots = 0;
		std::mt19937 rng(3);
		std::uniform_real_distribution<float> U(0.f, 1.f);
		for (int t = 0; t < trials; ++t)
		{
			Setup s = makeMatch();
			DuelMatch& m = *s.match;
			auto bot = std::make_shared<ScriptedInputSource>("scripts/" + script, RIGHT_PLAYER, 0, &m);
			bot->setSkill(100);
			s.in[RIGHT_PLAYER] = bot;
			m.setInputSources(nullptr, bot);
			m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
			m.abilities().setAbility(RIGHT_PLAYER, Ability::GIANT);
			warmUp(m);
			if (tempo > 0)
				m.setTempoEnabled(true);
			// the bot gets ready while the left player has the ball
			const float bx = 220.f + 130.f * U(rng);
			for (int i = 0; i < 120; ++i)
			{
				DuelMatchState st = m.getState();
				Vector2 rb = st.worldState.blobPosition[RIGHT_PLAYER];
				place(m, Vector2(bx, 150), Vector2(0, 0), Vector2(bx, GROUND), rb, 2, 0);
				m.step();
			}
			if (power)
				m.useAbility(LEFT_PLAYER);
			m.setTempoLevel(tempo);
			DuelMatchState st = m.getState();
			if (jumpHits)
			{
				// a real jump (jump held from the ground) up to a ball hanging high
				// a little in front of the blob
				settle(m, Vector2(bx + 5.f + 20.f * U(rng), GROUND - 250.f - 30.f * U(rng)), Vector2(0, 0), Vector2(bx, GROUND),
				       st.worldState.blobPosition[RIGHT_PLAYER], 2, 0);
				s.in[LEFT_PLAYER]->setInput(PlayerInput(false, false, true));
			}
			else
				settle(m, Vector2(bx + 10.f + 20.f * U(rng), GROUND - 160.f), Vector2(0, 5), Vector2(bx, GROUND),
				       st.worldState.blobPosition[RIGHT_PLAYER], 2, 0);
			bool hitLeft = false;
			for (int i = 0; i < 60 && !hitLeft; ++i)
			{
				m.step();
				hitLeft = hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER);
			}
			s.in[LEFT_PLAYER]->setInput(PlayerInput());
			if (!hitLeft)
				continue;
			if (power && m.abilities().active(LEFT_PLAYER, Ability::POWER_SHOT))
				continue;
			bool over = false, back = false, done = false;
			const float botX = m.getBlobPosition(RIGHT_PLAYER).x;
			const Vector2 shotV = m.getBallVelocity();
			const Vector2 shotP = m.getBallPosition();
			if (power && std::getenv("BV_VERBOSE"))
				std::printf("    shot from (%.0f, %.0f), blob (%.0f, %.0f)\n", shotP.x, shotP.y,
				            m.getBlobPosition(LEFT_PLAYER).x, m.getBlobPosition(LEFT_PLAYER).y);
			for (int i = 0; i < 400 && !done; ++i)
			{
				m.step();
				over = over || m.getBallPosition().x > NET_POSITION_X;
				// returned: the bot plays it back over the net (any number of its
				// touches); missed: the ball is down first
				if (over && m.getBallPosition().x < NET_POSITION_X - BALL_RADIUS)
				{
					back = true;
					done = true;
					if (power && std::getenv("BV_VERBOSE"))
						std::printf("    bot at %.0f, shot (%.1f, %.1f), returned after %d steps\n", botX, shotV.x, shotV.y, i + 1);
				}
				else if (hasEvent(m, MatchEvent::BALL_HIT_GROUND) || m.getBallDown())
					done = true;
			}
			if (!over)
				continue;
			++shots;
			returned += back;
		}
		return shots ? float(returned) / shots : -1.f;
	}


	// ------------------------------------------------------------ advanced serve
	/// input given by a function of the step (a "human" with exact timing)
	struct FnInput : public InputSource
	{
		std::function<PlayerInputAbs()> fn;
		PlayerInputAbs getNextInput() override { return fn ? fn() : PlayerInputAbs(); }
	};

	struct ServeSetup
	{
		std::unique_ptr<DuelMatch> match;
		std::shared_ptr<InputSource> in[MAX_PLAYERS];
	};

	ServeSetup serveMatch(std::shared_ptr<InputSource> left, std::shared_ptr<InputSource> right)
	{
		ServeSetup s;
		s.match.reset(new DuelMatch(false, "default.lua", 15));
		s.match->setPlayers(PlayerIdentity{}, PlayerIdentity{});
		s.in[LEFT_PLAYER] = left ? left : std::make_shared<InputSource>();
		s.in[RIGHT_PLAYER] = right ? right : std::make_shared<InputSource>();
		s.match->setInputSources(s.in[LEFT_PLAYER], s.in[RIGHT_PLAYER]);
		s.match->setServeBeta(true);
		return s;
	}

	/// the advanced serve (the left player) to a toss of gauge \p power, the
	/// arrow at \p aim: (\p fromBelow: the power button first, the underhand
	/// serve) waits (HOLD) for the arrow, presses, holds (CHARGE / LOCK) until the
	/// gauge is there, lets go. True: it was the underhand serve (it returns
	/// at the release, the swing to the touch still to come)
	bool serveTo(DuelMatch& m, FnInput& in, float power, float aim = 0.f, bool fromBelow = false)
	{
		bool under = false;
		in.fn = [] { return PlayerInputAbs(); };
		for (int i = 0; i < 400 && m.servePhase() == Serve::HOLD; ++i)
		{
			if (fromBelow && i == 1)
				in.fn = [] { return PlayerInputAbs(false, false, false, 1); };   // the power button
			else if (i == 2)
				in.fn = [] { return PlayerInputAbs(); };
			if (i > 3 && std::fabs(Serve::aim(m.serveStep()) - aim) < 0.02f)
				in.fn = [] { return PlayerInputAbs(false, false, true); };
			m.step();
		}
		for (int i = 0; i < 400 && (m.servePhase() == Serve::CHARGE || m.servePhase() == Serve::LOCK) && !m.serveStriking(); ++i)
		{
			under = under || m.servePhase() == Serve::LOCK;
			if (i > 0 && std::fabs(Serve::charge(m.serveChargeStep()) - power) < 0.013f)
				in.fn = [] { return PlayerInputAbs(); };
			m.step();
		}
		in.fn = [] { return PlayerInputAbs(); };
		return under;
	}

	void testServe()
	{
		std::cout << "advanced serve\n";
		// --- no power on the serve (classic too): free from the first reception
		{
			ServeSetup s = serveMatch(nullptr, nullptr);
			DuelMatch& m = *s.match;
			m.setServeBeta(false);
			m.abilities().setEnabled(true);
			m.abilities().setCooldownScale(0.05f);
			m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
			m.abilities().setAbility(RIGHT_PLAYER, Ability::POWER_SHOT);
			m.setServingPlayer(LEFT_PLAYER);
			warmUp(m);
			check(m.powersLocked() && !m.useAbility(LEFT_PLAYER) && !m.useAbility(RIGHT_PLAYER), "no power for anybody during the serve");
			place(m, Vector2(600, 300), Vector2(0, 5), Vector2(200, GROUND), Vector2(600, GROUND), 1, 0);
			bool received = false;
			for (int i = 0; i < 60 && !received; ++i)
			{
				m.step();
				received = hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER);
			}
			check(received && !m.powersLocked() && m.useAbility(LEFT_PLAYER), "powers free after the first reception");
		}
		// --- hold: the ball rests on the head, nothing happens, the gauge swings
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			check(m.servePhase() == Serve::HOLD && m.server() == LEFT_PLAYER, "serve starts in HOLD");
			bool events = false;
			float lo = 1.f, hi = 0.f;
			for (int i = 0; i < 100; ++i)
			{
				m.step();
				events = events || !m.getEvents().empty();
				lo = std::min(lo, m.serveAim());
				hi = std::max(hi, m.serveAim());
			}
			const Vector2 ball = m.getBallPosition(), blob = m.getBlobPosition(LEFT_PLAYER);
			check(!events, "no event while the ball is held");
			check(std::fabs(ball.x - (blob.x + Serve::HOLD_FORWARD)) < 1.f && std::fabs(ball.y - (GROUND - Serve::HOLD_LIFT)) < 0.5f,
			      "the ball rests on the head, a little forward");
			check(lo < -0.97f && hi > 0.97f, "the arrow swings from behind to ahead");

			// walking to the net: stays in the serve zone, the ball clear of the net
			in->fn = [] { return PlayerInputAbs(false, true, false); };
			float maxX = 0.f, maxBall = 0.f;
			for (int i = 0; i < 120; ++i)
			{
				m.step();
				maxX = std::max(maxX, m.getBlobPosition(LEFT_PLAYER).x);
				maxBall = std::max(maxBall, m.getBallPosition().x);
			}
			std::printf("  holding and walking to the net: blob up to x = %.1f, ball up to x = %.1f\n", maxX, maxBall);
			check(maxX <= Serve::ZONE_NET + BLOBBY_SPEED + 0.01f, "the server stays in its serve zone while holding");
			check(maxBall + BALL_RADIUS < NET_POSITION_X - NET_RADIUS, "the ball in the hands never touches the net");
			check(m.servePhase() == Serve::HOLD, "walking does not serve");
		}

		// --- the toss rises past the head untouched: a server standing still
		// does not hit it from below at once (a "float" off the hands)
		for (float aim : {0.f, 0.5f, -0.5f})
		for (float power : {0.f, 0.5f, 1.f})
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			serveTo(m, *in, power, aim);
			int hitAt = -1;
			float top = 1e9f;
			for (int i = 0; i < 25 && hitAt < 0; ++i)
			{
				m.step();
				top = std::min(top, m.getBallPosition().y);
				if (m.serveHit())
					hitAt = i;
			}
			if (hitAt >= 0)
				std::printf("  toss gauge %.1f arrow %+.1f: hit after %d steps, the ball up to y %.0f\n", power, aim, hitAt, top);
			check(hitAt < 0, "the toss rises past a still server's head untouched");
		}

		// --- the serve line after the toss: on foot the server stays behind
		// it; it flies over it only in a jump, and coming down beyond it
		// without having hit the ball is a service fault
		for (bool leap : {false, true})
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			in->fn = [] { return PlayerInputAbs(false, true, false); };   // to the line while holding
			for (int i = 0; i < 120; ++i)
				m.step();
			const int phase0 = (int)m.servePhase();
			serveTo(m, *in, 0.5f, 0.f);
			// the toss taken far behind, high: never in the way of the blob
			{
				DuelMatchState st = m.getState();
				st.worldState.ballPosition = Vector2(50, 40);
				st.worldState.ballVelocity = Vector2(0, -8);
				m.setState(st);
			}
			if (std::getenv("BV_LINETRACE"))
				std::printf("    phase before %d after %d, blob x %.1f\n", phase0, (int)m.servePhase(), m.getBlobPosition(LEFT_PLAYER).x);
			in->fn = [leap] { return PlayerInputAbs(false, true, leap); };
			float groundMax = 0.f, airMax = 0.f, faultX = -1.f;
			bool hit = false;
			for (int i = 0; i < 75 && faultX < 0.f && m.getBallActive(); ++i)   // (the ball still in the air)
			{
				m.step();
				const Vector2 b = m.getBlobPosition(LEFT_PLAYER);
				hit = hit || m.serveHit();
				if (std::getenv("BV_LINETRACE") && i % 4 == 0)
					std::printf("    %d: phase %d hit %d blob (%.1f, %.1f) ball (%.0f, %.0f)\n", i, (int)m.servePhase(), (int)m.serveHit(),
					            b.x, b.y, m.getBallPosition().x, m.getBallPosition().y);
				float& top = b.y >= GROUND - 0.5f ? groundMax : airMax;
				top = std::max(top, b.x);
				if (hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER))
					faultX = b.x;
			}
			std::printf("  after the toss %s: on the ground up to x %.1f, in the air up to x %.1f, fault at x %.1f\n",
			            leap ? "jumping ahead" : "walking ahead", groundMax, airMax, faultX);
			if (!leap)
			{
				check(groundMax <= Serve::ZONE_NET + BLOBBY_SPEED + 0.01f, "after the toss, on foot: behind the serve line");
				check(faultX < 0.f, "... and no fault for walking up to it");
			}
			else
			{
				check(airMax > Serve::ZONE_NET + 40.f, "a jump flies over the serve line");
				check(!hit && faultX > Serve::ZONE_NET, "down beyond the line without a touch: service fault");
			}
		}

		// --- no attack on the serve: the receiver jumps lower until it touches it
		{
			auto jumper = std::make_shared<FnInput>();
			jumper->fn = [] { return PlayerInputAbs(false, false, true); };
			ServeSetup s = serveMatch(nullptr, jumper);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			float top = GROUND;
			for (int i = 0; i < 120; ++i)
			{
				m.step();
				top = std::min(top, m.getBlobPosition(RIGHT_PLAYER).y);
			}
			const float h = GROUND - top;
			std::printf("  the receiver's jump during the serve: %.0f px (normal %.0f)\n", h, BLOBBY_MAX_JUMP_HEIGHT);
			check(h < 0.6f * BLOBBY_MAX_JUMP_HEIGHT && h > 0.4f * BLOBBY_MAX_JUMP_HEIGHT, "the receiver jumps a little over half the height");
		}

		// --- the press fixes the arrow, holding swings the gauge, the release
		// is the toss: as high as the gauge, leaning with the arrow; the press
		// does not jump; a toss left to fall is a fault
		for (float aimWanted : {0.f, 0.6f, -0.6f})
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			for (int i = 0; i < 5; ++i)
				m.step();   // (a press needs the jump let go before)
			for (int i = 0; i < 400 && std::fabs(Serve::aim(m.serveStep()) - aimWanted) >= 0.02f; ++i)
				m.step();
			const float aimAt = Serve::aim(m.serveStep());
			in->fn = [] { return PlayerInputAbs(false, false, true); };   // jump held from now on
			m.step();
			check(m.servePhase() == Serve::CHARGE && std::fabs(m.serveAim() - aimAt) < 1e-4f, "the press fixes the arrow");
			check(std::fabs(m.servePower() - 0.5f) < 0.03f, "the charge starts in the middle (a quick release: a middle toss)");
			float lo = 1.f, hi = 0.f;
			float blobTop = GROUND;
			for (int i = 0; i < Serve::GAUGE_PERIOD + 5; ++i)
			{
				m.step();
				lo = std::min(lo, m.servePower());
				hi = std::max(hi, m.servePower());
				blobTop = std::min(blobTop, m.getBlobPosition(LEFT_PLAYER).y);
			}
			check(m.servePhase() == Serve::CHARGE && lo < 0.03f && hi > 0.97f, "holding: the gauge swings over the whole range");
			const float expected = Serve::charge(m.serveChargeStep());
			in->fn = [] { return PlayerInputAbs(true, false, false); };   // let go (and walk back)
			m.step();
			check(m.servePhase() == Serve::TOSS && hasEvent(m, MatchEvent::SERVE_LOCK, LEFT_PLAYER) &&
			      std::fabs(m.servePower() - expected) < 1e-4f, "the release locks the gauge: the toss");
			const float x0 = m.getBallPosition().x, y0 = m.getBallPosition().y;
			// the toss leaves from the hands beside the blob, aimed from in front of the head
			const float xRef = x0 - 0.5f * (Serve::HOLD_FORWARD - Serve::TOSS_FROM);
			// the release step already moved the ball: add what it rose in it
			const float vNow = m.getBallVelocity().y, vLaunch = vNow - BALL_GRAVITATION;
			const float risen = (vLaunch * vLaunch - vNow * vNow) / (2.f * BALL_GRAVITATION);
			float top = 1000.f, topX = x0;
			int steps = 0;
			PlayerSide errorSide = NO_PLAYER;
			in->fn = [] { return PlayerInputAbs(true, false, false); };
			while (m.servePhase() != Serve::NONE && steps < 400)
			{
				m.step();
				++steps;
				if (m.getBallPosition().y < top)
				{
					top = m.getBallPosition().y;
					topX = m.getBallPosition().x;
				}
				blobTop = std::min(blobTop, m.getBlobPosition(LEFT_PLAYER).y);
				if (hasEvent(m, MatchEvent::PLAYER_ERROR))
					for (const MatchEvent& e : m.getEvents())
						if (e.event == MatchEvent::PLAYER_ERROR)
							errorSide = e.side;
			}
			const float rise = y0 - top + risen;
			std::printf("  arrow %.2f, gauge %.2f: the toss rises %.0f px (expected %.0f), drifts %+.0f px to its top\n", aimAt,
			            expected, rise, Serve::tossHeight(expected), topX - x0);
			check(std::fabs(rise - Serve::tossHeight(expected)) < 12.f, "the toss rises as high as the gauge says");
			check(aimWanted == 0.f ? std::fabs(topX - xRef) < 2.f : (topX - xRef) * aimWanted > 10.f, "... leaning with the arrow");
			check(top > 60.f, "... and stays on the screen");
			check(blobTop >= GROUND - 0.01f, "the press and the hold do not jump");
			check(errorSide == LEFT_PLAYER && m.getScore(RIGHT_PLAYER) == 1, "a toss left to fall is a point for the opponent");
		}

		// --- the toss always comes down in the own court: never over the net,
		// never off the back wall, whatever the arrow and the gauge
		{
			bool ok = true;
			for (float x : {40.f, 150.f, 250.f, 302.f})
			for (float aim : {-1.f, -0.5f, 0.f, 0.5f, 0.79f})
			for (float power : {0.f, 0.5f, 1.f})
			{
				const Vector2 v = DuelMatch::tossVelocity(LEFT_PLAYER, power, aim, x);
				const float flight = 2.f * -v.y / BALL_GRAVITATION;
				const float end = x + v.x * flight;
				ok = ok && end >= Serve::TOSS_BACK_MIN - 0.5f && end <= Serve::TOSS_AHEAD_MAX + 0.5f;
				const Vector2 r = DuelMatch::tossVelocity(RIGHT_PLAYER, power, aim, RIGHT_PLANE - x);
				ok = ok && std::fabs(r.x + v.x) < 1e-3f;   // the same, mirrored
			}
			check(ok, "every toss stays within bounds (both sides)");
		}

		// --- the underhand serve: back + jump, charged like the toss; the ball
		// leaves the hands in the arrow's direction, as fast as the gauge says,
		// and nothing helps it: too steep falls short, too flat or too soft
		// goes into the net
		{
			struct UnderCase { float x, power; int aimStep; bool in; const char* what; };
			// (the serve line at x 110: nobody serves from further ahead)
			const UnderCase cases[] = {
				{105.f, 0.75f, 11, true, "middle, firm, a good arrow"},
				{40.f, 0.75f, 14, true, "far back, firm, a good arrow"},
				{110.f, 0.5f, 14, true, "at the line, middle gauge, a good arrow"},
				{105.f, 0.5f, 12, true, "middle, middle gauge (longer with the gauge: 1)"},
				{105.f, 0.7f, 12, true, "middle, firm (longer with the gauge: 2)"},
				{105.f, 0.85f, 12, true, "middle, hard (longer with the gauge: 3)"},
				{105.f, 0.75f, 2, false, "arrow too steep: short"},
				{105.f, 0.5f, 22, false, "arrow too flat: the net"},
				{105.f, 0.25f, 12, false, "too soft: the net"},
				{40.f, 0.f, 8, false, "soft from far back: short"},
				{110.f, 0.25f, 22, false, "flat, soft, at the line: the net"},
				{105.f, 0.5f, -6, false, "arrow behind: the own court"},
			};
			bool allUnder = true, asExpected = true, slow = true, noSky = true;
			float softLand = 0.f, midLand = 0.f, hardLand = 0.f;
			for (const UnderCase& c : cases)
			{
				auto in = std::make_shared<FnInput>();
				ServeSetup s = serveMatch(in, nullptr);
				DuelMatch& m = *s.match;
				m.setServingPlayer(LEFT_PLAYER);
				const float tx = c.x;
				DuelMatch* pm = &m;
				in->fn = [pm, tx] { const float bx = pm->getBlobPosition(LEFT_PLAYER).x; return PlayerInputAbs(bx > tx + 2.5f, bx < tx - 2.5f, false); };
				for (int i = 0; i < 120; ++i)
					m.step();
				const bool under = serveTo(m, *in, c.power, c.aimStep / 30.f, true);
				int swing = 0;
				while (swing < 300 && m.servePhase() == Serve::LOCK)
				{
					m.step();
					++swing;
				}
				noSky = noSky && !m.serveSkyball();
				float land = 0.f, top = 1e9f;
				int fault = 0, landK = -1;
				bool net = false;
				for (int k = 0; k < 500 && (landK < 0 || k < landK + 120) && m.getBallActive(); ++k)
				{
					m.step();
					top = std::min(top, m.getBallPosition().y);
					if (std::getenv("BV_UTRACE") && k % 4 == 0)
						std::printf("    u %d ball (%.0f, %.0f) v (%.2f, %.2f)\n", k, m.getBallPosition().x, m.getBallPosition().y,
						            m.getBallVelocity().x, m.getBallVelocity().y);
					if (hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER))
						fault = 1;
					net = net || hasEvent(m, MatchEvent::BALL_HIT_NET) || hasEvent(m, MatchEvent::BALL_HIT_NET_TOP);
					if (land == 0.f && (hasEvent(m, MatchEvent::BALL_HIT_GROUND) || hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER)))
					{
						land = m.getBallPosition().x;
						landK = k;
					}
				}
				const bool goesIn = !fault && land > NET_POSITION_X + BALL_RADIUS;
				std::printf("  underhand from x %.0f, gauge %.2f, arrow %+.2f (%s): swing %d steps, top y %.0f, down at x %.0f%s%s\n",
				            c.x, c.power, c.aimStep / 30.f, c.what, swing, top, land, net ? ", net" : "", fault ? ", FAULT" : "");
				allUnder = allUnder && under;
				asExpected = asExpected && goesIn == c.in;
				slow = slow && swing >= Serve::UNDER_WIND_STEPS - 2 && swing <= Serve::UNDER_WIND_STEPS + 2;
				if (c.x == 105.f && c.aimStep == 12)
					(c.power < 0.6f ? softLand : c.power < 0.8f ? midLand : hardLand) = land;
			}
			check(allUnder, "back + jump: the underhand serve");
			check(slow, "... half a second of swing from the release to the touch");
			check(asExpected, "a good arrow goes over; too steep, too flat, too soft from far, too flat at the line: a fault");
			check(softLand < midLand && midLand < hardLand, "... the more the gauge, the longer it goes");
			check(noSky, "... and below the top of the gauge never a skyball");
		}
		{
			// jump alone (no back) at the same arrow: the toss, not the underhand serve
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			const bool under = serveTo(m, *in, 0.5f, 0.3f, false);
			check(!under && m.servePhase() == Serve::TOSS, "jump alone: the toss, whatever the arrow");
		}
		{
			// the power button in HOLD: on, off, on again (no power is used)
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			bool toggles = true;
			for (int k = 0; k < 3; ++k)
			{
				in->fn = [] { return PlayerInputAbs(false, false, false, 1); };
				m.step();
				in->fn = [] { return PlayerInputAbs(); };
				m.step();
				toggles = toggles && m.serveUnderChosen() == (k % 2 == 0);
			}
			check(toggles && m.servePhase() == Serve::HOLD, "the power button switches the underhand serve on and off");
		}

		// --- auto lock after AUTO_LOCK steps at 0.5
		{
			ServeSetup s = serveMatch(nullptr, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			int steps = 0;
			while (m.servePhase() == Serve::HOLD && steps < 1000)
			{
				m.step();
				++steps;
			}
			check(steps == Serve::AUTO_LOCK + 1 && m.servePhase() == Serve::TOSS && std::fabs(m.servePower() - 0.5f) < 1e-4f,
			      "no press: a middle toss after 10 s");
		}

		// --- a second touch of the server is a fault
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			serveTo(m, *in, 0.3f);   // straight up, a middle toss   // stands still: the ball comes down on its head
			bool hit = false;
			for (int i = 0; i < 200 && !hit; ++i)
			{
				m.step();
				if (std::getenv("BV_UTRACE") && i % 3 == 0)
					std::printf("    t %d phase %d ball (%.0f, %.0f) v (%.2f, %.2f) blob (%.0f, %.0f) touches %d\n", i, (int)m.servePhase(),
					            m.getBallPosition().x, m.getBallPosition().y, m.getBallVelocity().x, m.getBallVelocity().y,
					            m.getBlobPosition(LEFT_PLAYER).x, m.getBlobPosition(LEFT_PLAYER).y, m.getTouches(LEFT_PLAYER));
				hit = hasEvent(m, MatchEvent::SERVE_HIT, LEFT_PLAYER);
			}
			check(hit, "the toss comes down on the standing server: its one touch");
			std::printf("  standing still: the ball leaves at (%.1f, %.1f)\n", m.getBallVelocity().x, m.getBallVelocity().y);
			for (int i = 0; i < 12; ++i)
				m.step();
			// the ball back on the head (as if it fell back from the net)
			const Vector2 blob = m.getBlobPosition(LEFT_PLAYER);
			DuelMatchState st = m.getState();
			st.worldState.ballPosition = Vector2(blob.x + 10.f, blob.y - 90.f);
			st.worldState.ballVelocity = Vector2(0, 4);
			m.setState(st);
			const int before = m.getScore(RIGHT_PLAYER);
			bool fault = false;
			for (int i = 0; i < 20 && !fault; ++i)
			{
				m.step();
				fault = hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER);
			}
			check(fault, "a second touch of the server is a service fault");
			check(m.getScore(RIGHT_PLAYER) == before + 1 && m.servePhase() == Serve::NONE, "... a point for the opponent, the serve is over");
		}

		// --- hitting the serve into the server's own back wall is an immediate fault
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			serveTo(m, *in, 0.3f);
			bool hit = false;
			for (int i = 0; i < 300 && !hit; ++i)
			{
				m.step();
				hit = hasEvent(m, MatchEvent::SERVE_HIT, LEFT_PLAYER);
			}
			check(hit, "serve hit before back-wall check");
			DuelMatchState st = m.getState();
			st.worldState.ballPosition = Vector2(LEFT_PLANE + BALL_RADIUS + 4.f, 220.f);
			st.worldState.ballVelocity = Vector2(-12.f, -2.f);
			m.setState(st);
			const int before = m.getScore(RIGHT_PLAYER);
			bool fault = false;
			for (int i = 0; i < 10 && !fault; ++i)
			{
				m.step();
				fault = hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER);
			}
			check(fault, "serving into the own back wall is an immediate service fault");
			check(m.getScore(RIGHT_PLAYER) == before + 1 && m.servePhase() == Serve::NONE, "... back-wall fault ends the serve and scores");
		}

		// --- the skyball: the underhand serve charged to the top of the gauge,
		// served from \p x with the arrow at \p aim (in its underhand stretch)
		auto skyball = [&](float x, float aim, int& fault, float& top, int& above, float& landX, int& tempoMax, int& swing, bool& wall)
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setTempoEnabled(true);
			m.setServingPlayer(LEFT_PLAYER);
			DuelMatch* pm = &m;
			in->fn = [pm, x] { const float bx = pm->getBlobPosition(LEFT_PLAYER).x; return PlayerInputAbs(bx > x + 2.5f, bx < x - 2.5f, false); };
			for (int i = 0; i < 120; ++i)
				m.step();
			bool sky = false;
			const bool under = serveTo(m, *in, 1.f, aim, true);
			swing = 0;
			while (swing < 400 && m.servePhase() == Serve::LOCK)
			{
				m.step();
				++swing;
			}
			wall = false;
			sky = under && hasEvent(m, MatchEvent::SERVE_SKYBALL, LEFT_PLAYER) && m.serveSkyball();
			std::printf("  skyball: the ball leaves at (%.1f, %.1f)\n", m.getBallVelocity().x, m.getBallVelocity().y);
			fault = 0;
			top = 1e9f;
			above = 0;
			landX = 0.f;
			tempoMax = m.tempo();
			int landK = -1;
			for (int k = 0; k < 600 && (landK < 0 || k < landK + 150) && m.getBallActive(); ++k)
			{
				m.step();
				if (landX != 0.f && landK < 0)
					landK = k;
				top = std::min(top, m.getBallPosition().y);
				if (std::getenv("BV_SKYTRACE") && k % 10 == 0)
					std::printf("    sky %d: ball (%.0f, %.0f) v (%.2f, %.2f) g %.2f\n", k, m.getBallPosition().x, m.getBallPosition().y,
					            m.getBallVelocity().x, m.getBallVelocity().y, m.getBallGravity());
				if (m.getBallPosition().y < 0.f)
					++above;
				tempoMax = std::max(tempoMax, m.tempo());
				if (hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER))
					fault = 1;
				wall = wall || hasEvent(m, MatchEvent::BALL_HIT_WALL, RIGHT_PLAYER);
				// where it comes down: the first contact (the ground, the net, or the receiver standing there)
				if (landX == 0.f && (hasEvent(m, MatchEvent::BALL_HIT_GROUND) || hasEvent(m, MatchEvent::BALL_HIT_NET) ||
				    hasEvent(m, MatchEvent::BALL_HIT_NET_TOP) || hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER)))
					landX = m.getBallPosition().x;
			}
			return sky;
		};

		// --- the perfect float met from the ground (no jump): \p walk where the
		// blob goes under the falling toss, \p jump to compare with the jump
		auto floatServe = [&](float walk, bool jump, int& fault, float& landX, Vector2& out)
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			serveTo(m, *in, 0.f);
			check(Serve::type(m.servePower()) == Serve::FLOAT, "the bottom of the gauge: a perfect float lock");
			const float target = m.getBlobPosition(LEFT_PLAYER).x + walk;
			DuelMatch* pm = &m;
			in->fn = [pm, target, jump] {
				const bool up = jump && pm->getBallVelocity().y > 0.f && pm->getBallPosition().y > 120.f;
				const float x = pm->getBlobPosition(LEFT_PLAYER).x;
				return PlayerInputAbs(x > target + 2.5f, x < target - 2.5f, up);
			};
			bool hit = false;
			for (int i = 0; i < 300 && !hit; ++i)
			{
				m.step();
				hit = hasEvent(m, MatchEvent::SERVE_HIT, LEFT_PLAYER);
			}
			out = m.getBallVelocity();
			in->fn = [] { return PlayerInputAbs(false, false, false); };
			fault = 0;
			landX = 0.f;
			for (int k = 0; k < 400 && landX == 0.f; ++k)
			{
				const Vector2 before = m.getBallPosition();
				m.step();
				if (std::getenv("BV_FLOATTRACE") && k % 6 == 0)
					std::printf("    float %d: ball (%.0f, %.0f) v (%.2f, %.2f) g %.2f\n", k, m.getBallPosition().x, m.getBallPosition().y,
					            m.getBallVelocity().x, m.getBallVelocity().y, m.getBallGravity());
				if (hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER))
					fault = 1;
				if (hasEvent(m, MatchEvent::BALL_HIT_GROUND) || hasEvent(m, MatchEvent::BALL_HIT_NET) ||
				    hasEvent(m, MatchEvent::BALL_HIT_NET_TOP) || hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER))
				{
					// (a point and the next serve in the same step: where it was)
					landX = hasEvent(m, MatchEvent::RESET_BALL) ? before.x : m.getBallPosition().x;
					if (std::getenv("BV_FLOATTRACE"))
						std::printf("    float down at step %d: ground %d net %d tape %d receiver %d, ball (%.0f, %.0f)\n", k,
						            (int)hasEvent(m, MatchEvent::BALL_HIT_GROUND), (int)hasEvent(m, MatchEvent::BALL_HIT_NET),
						            (int)hasEvent(m, MatchEvent::BALL_HIT_NET_TOP), (int)hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER),
						            m.getBallPosition().x, m.getBallPosition().y);
				}
			}
			std::fflush(stdout);
			return hit;
		};
		for (float walk : {-150.f, -100.f, -60.f, -30.f, 0.f, 12.f, 24.f})
			for (bool jump : {false, true})
			{
				int fault;
				float landX;
				Vector2 out;
				const bool hit = floatServe(walk, jump, fault, landX, out);
				std::printf("  float %s, walk %+3.0f: hit %d, leaves (%.1f, %.1f), down at x %.0f, fault %d\n",
				            jump ? "jump  " : "ground", walk, hit, out.x, out.y, landX, fault);
				// (the float of the authoritative-multiplayer branch, and its test)
				if (walk >= -30.f && walk <= 12.f)
					check(hit && !fault && landX > NET_POSITION_X, jump ? "a perfect float in the jump goes over the net"
					      : "a perfect float met from the ground (also from behind the ball) goes over the net");
			}
		{
			// the arrow's steps: 1/30 of its swing each
			auto A = [](int n) { return n / 30.f; };
			struct SkyCase { float x, aim; int expect; const char* what; };   // expect: 0 in, 1 fault
			// (from the serve line at x 110 at most)
			const SkyCase cases[] = {
				{100.f, A(9), 0, "middle, a short lean"}, {100.f, A(11), 0, "middle, a middle lean"}, {100.f, A(13), 0, "middle, a longer lean"},
				{110.f, A(14), 0, "at the line, leaning just right (near the back wall, in play)"},
				{110.f, A(20), 1, "at the line, leaning far (the back wall out of sight: back into the own half)"},
				{40.f, A(3), 1, "far back, nearly straight up (short: own half)"},
				{110.f, A(27), 1, "at the line, leaning much too far (back over the net)"},
				{100.f, A(-6), 1, "the arrow behind (own half)"},
			};
			bool allSky = true, high = true, longOut = true, noTempo = true, ordered = true, asExpected = true, slow = true, wallInPlay = false;
			float last = 0.f;
			for (const SkyCase& c : cases)
			{
				int fault, above, tempoMax, swing;
				float top, landX;
				bool wall;
				const bool sky = skyball(c.x, c.aim, fault, top, above, landX, tempoMax, swing, wall);
				std::printf("  skyball from x %.0f, %s: swing %d steps, top y = %.0f, %d steps above the screen, down at x %.0f%s, fault %d\n",
				            c.x, c.what, swing, top, above, landX, wall ? " (off the back wall)" : "", fault);
				allSky = allSky && sky;
				high = high && top < -350.f;
				longOut = longOut && above > 75;
				noTempo = noTempo && tempoMax == 0;
				slow = slow && swing >= Serve::SKY_WIND_STEPS - 2 && swing <= Serve::SKY_WIND_STEPS + 2;
				const bool in = !fault && landX > NET_POSITION_X + BALL_RADIUS;
				asExpected = asExpected && (c.expect ? fault == 1 : in);
				if (c.x == 100.f && c.aim > 0.f)
				{
					ordered = ordered && landX > last;
					last = landX;
				}
				if (wall && in)
					wallInPlay = true;
			}
			check(allSky, "the underhand serve charged to the top is a skyball");
			check(slow, "... a second of charged swing from the release to the touch");
			check(high, "the skyball goes far above the screen");
			check(longOut, "... and stays out of sight a long time (over a second)");
			check(ordered, "... as far as the arrow leans");
			check(asExpected, "a good lean: in the other half; too little, too much or behind: a fault");
			(void)wallInPlay;
			check(noTempo, "the skyball does not raise the tempo");
		}
		{
			// the top of the gauge with a toss (not underhand): no skyball, from the ground either
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			serveTo(m, *in, 1.f);
			const float target = m.getBlobPosition(LEFT_PLAYER).x + 9.f;
			DuelMatch* pm = &m;
			in->fn = [pm, target] { return PlayerInputAbs(false, pm->getBlobPosition(LEFT_PLAYER).x < target - 2.5f, false); };
			bool sky = false, hit = false;
			for (int i = 0; i < 300 && !hit; ++i)
			{
				m.step();
				hit = hasEvent(m, MatchEvent::SERVE_HIT, LEFT_PLAYER);
				sky = sky || hasEvent(m, MatchEvent::SERVE_SKYBALL);
			}
			check(hit && !sky, "a spike toss met with the head from the ground is no skyball any more");
		}

		// --- serve / receive training: DRILL steps after the serve touch the next
		// serve starts, the same server, no point (advanced and classic serve)
		for (bool beta : {true, false})
		for (PlayerSide server : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			const int DRILL = 60;   // shorter than any serve's flight: the drill stops it in the air
			auto in = std::make_shared<FnInput>();
			ServeSetup s = server == LEFT_PLAYER ? serveMatch(in, nullptr) : serveMatch(nullptr, in);
			s.match.reset(new DuelMatch(false, "training.lua", 15));   // no point when it lands
			s.match->setPlayers(PlayerIdentity{}, PlayerIdentity{});
			s.match->setInputSources(s.in[LEFT_PLAYER], s.in[RIGHT_PLAYER]);
			DuelMatch& m = *s.match;
			m.setServeBeta(beta);
			m.setFixedServer(server);
			m.setDrill(DRILL);
			m.setServingPlayer(server);
			int reps = 0, hitStep = -1, step = 0, wrong = 0;
			bool sameServer = true;
			for (; step < 3000 && reps < 3; ++step)
			{
				// lock at once and stand: the toss falls on the head (classic: the ball
				// waits in the air, the server jumps to it)
				// (advanced: pressed with the arrow straight up, let go at once: a low toss straight down on the head)
				in->fn = [&m, beta] { return PlayerInputAbs(false, false, beta ? m.servePhase() == Serve::HOLD && m.serveStep() > 5 &&
				                                                                  std::fabs(Serve::aim(m.serveStep())) < 0.02f
				                                                               : !m.getLogic()->isGameRunning()); };
				m.step();
				if (std::getenv("BV_DRILLTRACE") && !beta && step % 20 == 0 && step < 400)
					std::printf("    drill %d: running %d valid %d left %d ball (%.0f, %.0f) blob (%.0f, %.0f)\n", step,
					            (int)m.getLogic()->isGameRunning(), (int)m.getLogic()->isBallValid(), m.drillLeft(),
					            m.getBallPosition().x, m.getBallPosition().y, m.getBlobPosition(server).x, m.getBlobPosition(server).y);
				if (hitStep < 0 && (beta ? hasEvent(m, MatchEvent::SERVE_HIT, server) : hasEvent(m, MatchEvent::BALL_HIT_BLOB, server)))
					hitStep = step;
				if (hasEvent(m, MatchEvent::RESET_BALL))
				{
					if (hitStep >= 0 && std::abs(step - hitStep - DRILL) > 1)
						++wrong;
					sameServer = sameServer && m.getServingPlayer() == server && (!beta || m.servePhase() == Serve::HOLD);
					++reps;
					hitStep = -1;
				}
			}
			std::printf("  drill (%s serve, %s serves): %d repetitions in %d steps, %d off time\n", beta ? "advanced" : "classic",
			            server == LEFT_PLAYER ? "left" : "right", reps, step, wrong);
			check(reps == 3 && wrong == 0, "training drill: the next serve comes DRILL steps after the serve touch");
			check(sameServer && m.getScore(LEFT_PLAYER) + m.getScore(RIGHT_PLAYER) == 0, "... always the same server, no point");
		}

		// --- training drill with an underhand serve: clock starts on launch
		{
			const int DRILL = 60;
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			s.match.reset(new DuelMatch(false, "training.lua", 15));
			s.match->setPlayers(PlayerIdentity{}, PlayerIdentity{});
			s.match->setInputSources(s.in[LEFT_PLAYER], s.in[RIGHT_PLAYER]);
			DuelMatch& m = *s.match;
			m.setServeBeta(true);
			m.setFixedServer(LEFT_PLAYER);
			m.setDrill(DRILL);
			m.setServingPlayer(LEFT_PLAYER);
			const bool under = serveTo(m, *in, 0.5f, 0.3f, true);
			for (int i = 0; i < 300 && m.servePhase() == Serve::LOCK; ++i)
				m.step();
			check(under && m.drillLeft() >= 0 && m.drillLeft() <= DRILL, "underarm serve starts the training drill clock");
		}

		// --- serve training: the gauge forced to a special serve
		{
			bool floatOk = true, spikeOk = true, skyOk = true, underOk = true;
			for (int f = DuelMatch::FORCE_FLOAT; f < DuelMatch::FORCE_COUNT; ++f)
			for (float power : {0.3f, 0.6f})
			{
				auto in = std::make_shared<FnInput>();
				ServeSetup s = serveMatch(in, nullptr);
				DuelMatch& m = *s.match;
				m.setServingPlayer(LEFT_PLAYER);
				m.setForcedServe(DuelMatch::ForcedServe(f));
				serveTo(m, *in, power, 0.f);   // a toss straight up, a middle gauge
				bool sky = false;
				for (int i = 0; i < 300 && m.servePhase() == Serve::LOCK; ++i)
				{
					m.step();
					sky = sky || hasEvent(m, MatchEvent::SERVE_SKYBALL, LEFT_PLAYER);
				}
				if (f == DuelMatch::FORCE_FLOAT)
					floatOk = floatOk && m.servePhase() == Serve::TOSS && Serve::type(m.servePower()) == Serve::FLOAT;
				else if (f == DuelMatch::FORCE_SPIKE)
					spikeOk = spikeOk && m.servePhase() == Serve::TOSS && Serve::type(m.servePower()) == Serve::SPIKE;
				else if (f == DuelMatch::FORCE_UNDER)
					underOk = underOk && !sky && m.serveHit() && !m.serveSkyball();   // from below, the gauge as it was
				else
					skyOk = skyOk && sky && m.serveSkyball();
			}
			check(underOk, "training, forced underhand: every press is an underhand serve (no skyball at a middle gauge)");
			check(floatOk, "training, forced float: every toss is a perfect float");
			check(spikeOk, "training, forced spike: every toss is a perfect spike");
			check(skyOk, "training, forced skyball: every press is a skyball");
		}

		// --- a serve that comes back untouched (off the back wall) was out
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			serveTo(m, *in, 0.3f);   // straight up, a middle toss
			bool hit = false;
			for (int i = 0; i < 300 && !hit; ++i)
			{
				m.step();
				hit = hasEvent(m, MatchEvent::SERVE_HIT, LEFT_PLAYER);
			}
			// the serve over the net...
			DuelMatchState st = m.getState();
			st.worldState.ballPosition = Vector2(430, 200);
			st.worldState.ballVelocity = Vector2(2, 0);
			m.setState(st);
			m.step();
			const bool over = m.servePhase() == Serve::NONE;
			// ... and back towards the server's half, untouched (off the back wall)
			st = m.getState();
			st.worldState.ballPosition = Vector2(470, 200);
			st.worldState.ballVelocity = Vector2(-9, 0);
			m.setState(st);
			const int before = m.getScore(RIGHT_PLAYER);
			bool fault = false;
			for (int i = 0; i < 20 && !fault; ++i)
			{
				m.step();
				fault = hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER);
			}
			check(fault, "a second touch of the server is a service fault");
			check(m.getScore(RIGHT_PLAYER) == before + 1 && m.servePhase() == Serve::NONE, "... a point for the opponent, the serve is over");
		}

		// --- hitting the serve into the server's own back wall is an immediate fault
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			serveTo(m, *in, 0.3f);
			bool hit = false;
			for (int i = 0; i < 300 && !hit; ++i)
			{
				m.step();
				hit = hasEvent(m, MatchEvent::SERVE_HIT, LEFT_PLAYER);
			}
			check(hit, "serve hit before back-wall check");
			DuelMatchState st = m.getState();
			st.worldState.ballPosition = Vector2(LEFT_PLANE + BALL_RADIUS + 4.f, 220.f);
			st.worldState.ballVelocity = Vector2(-12.f, -2.f);
			m.setState(st);
			const int before = m.getScore(RIGHT_PLAYER);
			bool fault = false;
			for (int i = 0; i < 10 && !fault; ++i)
			{
				m.step();
				fault = hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER);
			}
			check(fault, "serving into the own back wall is an immediate service fault");
			check(m.getScore(RIGHT_PLAYER) == before + 1 && m.servePhase() == Serve::NONE, "... back-wall fault ends the serve and scores");
		}

		// --- a serve that comes back untouched (off the back wall) was out
		{
			auto in = std::make_shared<FnInput>();
			ServeSetup s = serveMatch(in, nullptr);
			DuelMatch& m = *s.match;
			m.setServingPlayer(LEFT_PLAYER);
			serveTo(m, *in, 0.3f);   // straight up, a middle toss
			bool over = false;
			for (int i = 0; i < 300 && !over; ++i)
			{
				m.step();
				over = m.serveHit() || m.servePhase() == Serve::NONE;
				if (m.servePhase() == Serve::TOSS && m.serveHit())
					over = false;
				if (m.serveHit() || m.servePhase() == Serve::NONE)
					if (m.getBallPosition().x > NET_POSITION_X + 10.f)
						over = true;
			}
			// the ball over there, flying back towards the server's half untouched
			DuelMatchState st = m.getState();
			st.worldState.ballPosition = Vector2(470, 200);
			st.worldState.ballVelocity = Vector2(-9, 0);
			m.setState(st);
			const int before = m.getScore(RIGHT_PLAYER);
			bool fault = false;
			for (int i = 0; i < 40 && !fault; ++i)
			{
				m.step();
				fault = hasEvent(m, MatchEvent::SERVICE_FAULT, LEFT_PLAYER);
			}
			check(over && fault && m.getScore(RIGHT_PLAYER) == before + 1, "a serve back in the server's half untouched is a service fault");
		}

		// --- a normal serve is the classic hit: the gauge (the toss) adds no
		// speed and is not slowed: the game's own physics
		{
			Serve::Hit soft, hard;
			soft.fall = 4.f; soft.runup = 0.f; soft.lift = 0.f;
			hard.fall = 30.f; hard.runup = 9.f; hard.lift = 300.f;   // beyond anything real
			const Vector2 lobPos(150.f, 300.f), lob(6.f, -9.f);   // a long flight: no anti-ace slowing
			const float low = DuelMatch::serveFactor(LEFT_PLAYER, 0.2f, lobPos, lob, soft);
			const float highHard = DuelMatch::serveFactor(LEFT_PLAYER, 0.9f, lobPos, lob, hard);
			std::printf("  normal serve touch: low toss standing x%.2f, high toss running and jumping x%.2f\n", low, highHard);
			check(std::fabs(low - 1.f) < 1e-4f && std::fabs(highHard - 1.f) < 1e-4f, "a normal serve is the classic hit (no gauge, toss, run-up or jump bonus)");
			// ... whatever the touch: no slowing, no bonus
			bool classic = true;
			for (float x : {120.f, 220.f, 300.f})
			for (float y : {90.f, 200.f, 330.f})
			for (float vx : {4.f, 9.f, 14.f})
			for (float vy : {-12.f, -4.f, 0.f, 6.f})
			for (float power : {0.3f, 0.6f, 0.9f})
			{
				const Vector2 pos(x, y), v(vx, vy);
				const Vector2 out = DuelMatch::serveShot(LEFT_PLAYER, power, pos, v);
				classic = classic && std::fabs(DuelMatch::serveFactor(LEFT_PLAYER, power, pos, v, hard) - 1.f) < 1e-4f
				          && std::fabs(out.x - v.x) < 1e-4f && std::fabs(out.y - v.y) < 1e-4f;
			}
			check(classic, "... the touch leaves the ball exactly as the physics sent it");
		}

		// --- the power: the same touch, faster for a spike; the float as fast as a normal hit
		{
			float speeds[3];
			const float powers[3] = {0.01f, 0.5f, 0.99f};
			for (int k = 0; k < 3; ++k)
				speeds[k] = DuelMatch::serveFactor(LEFT_PLAYER, powers[k], Vector2(200, 300), Vector2(6, -8));
			std::printf("  speed of the same touch: float x%.2f, half power x%.2f, spike x%.2f\n", speeds[0], speeds[1], speeds[2]);
			check(speeds[1] < speeds[2] && speeds[2] <= Serve::SPEED_CAP, "power orders the speed, capped");
			check(DuelMatch::serveFactor(LEFT_PLAYER, 0.99f, Vector2(200, 300), Vector2(-6, -8)) <= 1.f, "no bonus for a ball played backwards");
			// from a jump: the spike goes down like a smash, the float up, both still over
			const Vector2 jumpPos(230, 160), touch(11, -7);
			float spikeG = 1.f;
			const Vector2 spike = DuelMatch::serveShot(LEFT_PLAYER, 0.99f, jumpPos, touch, spikeG);
			const Vector2 normal = DuelMatch::serveShot(LEFT_PLAYER, 0.5f, jumpPos, touch);
			const Vector2 flt = DuelMatch::serveShot(LEFT_PLAYER, 0.01f, jumpPos, touch);
			std::printf("  from a jump: float (%.1f, %.1f), normal (%.1f, %.1f), spike (%.1f, %.1f)\n",
			            flt.x, flt.y, normal.x, normal.y, spike.x, spike.y);
			{
				float g2 = 1.f;
				const Vector2 up = DuelMatch::serveShot(LEFT_PLAYER, 0.99f, Vector2(280, 200), Vector2(3, -13), g2);
				std::printf("  spike from (280, 200) touched upwards: leaves (%.1f, %.1f) g %.2f\n", up.x, up.y, g2);
			}
			check(spike.y / spike.x > normal.y / normal.x + 0.1f, "the perfect spike is turned down");
			check(DuelMatch::serveLands(LEFT_PLAYER, jumpPos, spike, spikeG, Serve::SPIKE_MIN_FLIGHT), "... and still lands in");
			check(flt.y / flt.x < normal.y / normal.x, "the perfect float leaves higher");
			// hit high (the top of the toss): the float stays on the screen
			const Vector2 high(230, 70);
			const Vector2 f2 = DuelMatch::serveShot(LEFT_PLAYER, 0.01f, high, Vector2(8, -10));
			const float top = high.y - f2.y * f2.y / (2.f * BALL_GRAVITATION * Serve::gravity(0.01f));
			std::printf("  float hit at y 70: top at y %.0f\n", top);
			check(top >= Serve::FLOAT_TOP - 1.f, "the float never climbs off the screen");
		}

		// --- the perfect float vs a normal serve from the exact same touch:
		// the float does not spin, waves, breaks past the net and lands shorter
		{
			float land[2] = {0.f, 0.f};
			bool broke = false;
			bool noSpin = true;
			DuelMatchState preHit;
			bool havePre = false;
			for (int k = 0; k < 2; ++k)
			{
				auto in = std::make_shared<FnInput>();
				// the receiver steps back to its wall: the ball lands free
				auto away = std::make_shared<FnInput>();
				away->fn = [] { return PlayerInputAbs(false, true, false); };
				ServeSetup s = serveMatch(in, away);
				DuelMatch& m = *s.match;
				m.setServingPlayer(LEFT_PLAYER);
				if (k == 0)
				{
					serveTo(m, *in, 0.f);
					in->fn = [&]() { return PlayerInputAbs(false, false, m.servePhase() == Serve::TOSS && m.getBallVelocity().y > 0.f && m.getBallPosition().y > 120.f); };
				}
				else
				{
					check(havePre, "captured pre-hit state for same-touch float/normal comparison");
					preHit.rally.power = 0.5f;
					m.setState(preHit);
					in->fn = [] { return PlayerInputAbs(false, false, false); };
				}
				bool hit = false;
				float floatRot = -1.f;
				for (int t = 0; t < 600; ++t)
				{
					const DuelMatchState snap = m.getState();
					m.step();
					if (k == 0 && !hit && hasEvent(m, MatchEvent::SERVE_HIT, LEFT_PLAYER))
					{
						preHit = snap;
						havePre = true;
					}
					hit = hit || hasEvent(m, MatchEvent::SERVE_HIT, LEFT_PLAYER);
					if (k == 0 && m.floatFlying())
					{
						if (floatRot < 0.f)
							floatRot = m.getBallRotation();
						else if (std::fabs(m.getBallRotation() - floatRot) > 1e-4f)
							noSpin = false;
					}
					if (k == 0 && m.floatFlying() && m.getBallGravity() > 1.2f)
						broke = true;
					if (hit && hasEvent(m, MatchEvent::BALL_HIT_GROUND))
					{
						land[k] = m.getBallPosition().x;
						break;
					}
				}
			}
			std::printf("  same touch: perfect float lands at x %.0f, half power at x %.0f, noSpin %d\n", land[0], land[1], (int)noSpin);
			check(noSpin, "the ball does not rotate during a float flight");
			check(broke, "the perfect float breaks and dives past the net");
			check(land[0] > NET_POSITION_X + BALL_RADIUS && land[0] < RIGHT_PLANE - BALL_RADIUS, "the float dies in the other court");
		}

		// --- the bots serve: one touch, over the net, flights long enough
		const char* only = std::getenv("BV_BOT");
		for (const char* script : {"reduced", "com_11", "axji-0-2", "hyp014", "gintonicV9"})
		if (!only || std::string(only) == script)
		for (int skill : {100, 40})
		{
			int ok = 0, faults = 0, shortest = 1000, types[3] = {0, 0, 0}, spikesDown = 0, jumpHits = 0, weak = 0, weakHigh = 0, skies = 0;
			const int SERVES = 40;
			for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
			{
				const PlayerSide other = side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
				ServeSetup s = serveMatch(nullptr, nullptr);
				auto bot = std::make_shared<ScriptedInputSource>(std::string("scripts/") + script + ".lua", side, 0, s.match.get());
				bot->setSkill(skill);
				bot->setWaitTime(0);
				s.in[side] = bot;
				s.match->setInputSources(side == LEFT_PLAYER ? s.in[side] : nullptr, side == RIGHT_PLAYER ? s.in[side] : nullptr);
				DuelMatch& m = *s.match;
				for (int n = 0; n < SERVES / 2; ++n)
				{
					m.setServingPlayer(side);
					int hitStep = -1, step = 0;
					bool fault = false, over = false;
					while (step < 1500)
					{
						m.step();
						++step;
						if (std::getenv("BV_TRACE") && n == 0 && m.servePhase() == Serve::TOSS && m.serveStep() < 12)
							std::printf("      toss %d: ball (%.0f, %.0f) blob (%.0f, %.0f) hit %d ev %d\n", m.serveStep(),
							            m.getBallPosition().x, m.getBallPosition().y, m.getBlobPosition(side).x, m.getBlobPosition(side).y,
							            (int)m.serveHit(), (int)m.getEvents().size());
						if (hasEvent(m, MatchEvent::SERVE_HIT, side))
						{
							hitStep = step;
							++types[Serve::type(m.servePower())];
							// hit in the air, on the way up or at the top of the jump
							if (m.getBlobPosition(side).y < GROUND - 1.f && m.getBlobVelocity(side).y <= 1.f)
								++jumpHits;
							// a serve not at the top of the gauge, hit with the head high in the jump
							if (Serve::type(m.servePower()) == Serve::NORMAL && m.servePower() <= 0.6f)
							{
								++weak;
								if (std::getenv("BV_SERVELOG"))
									std::printf("    power %.2f blob x %.0f rise %.0f vy %.1f ball leaves (%.1f, %.1f)\n", m.servePower(),
									            m.getBlobPosition(side).x, GROUND - m.getBlobPosition(side).y, m.getBlobVelocity(side).y,
									            m.getBallVelocity().x, m.getBallVelocity().y);
								if (GROUND - m.getBlobPosition(side).y > 0.5f * BLOBBY_MAX_JUMP_HEIGHT && m.getBlobVelocity(side).y <= 1.5f)
									++weakHigh;
							}
							// a spike must leave downwards, like a smash (a skyball goes up)
							if (m.serveSkyball())
								++skies;
							else if (Serve::type(m.servePower()) == Serve::SPIKE && m.getBallVelocity().y > 0.f)
								++spikesDown;
							if (std::getenv("BV_TRACE") && n == 0)
								std::printf("    (hit at serve step %d, phase %d)\n", m.serveStep(), (int)m.servePhase());
							if (Serve::type(m.servePower()) == Serve::SPIKE && std::getenv("BV_TRACE"))
								std::printf("    spike at (%.0f, %.0f) leaves (%.1f, %.1f) g %.2f blob (%.0f, %.0f)\n",
								            m.getBallPosition().x, m.getBallPosition().y, m.getBallVelocity().x, m.getBallVelocity().y,
								            m.getBallGravity(), m.getBlobPosition(side).x, m.getBlobPosition(side).y);
						}
						const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
						if (!over && hitStep >= 0 && (m.getBallPosition().x - NET_POSITION_X) * dir > 0.f)
							over = true;
						if (hasEvent(m, MatchEvent::SERVICE_FAULT) || (hasEvent(m, MatchEvent::BALL_HIT_GROUND) && !over))
						{
							if (std::getenv("BV_FAULTLOG"))
								std::printf("    fault: power %.2f hit %d at step %d ball (%.0f, %.0f) blob x %.0f\n", m.servePower(),
								            hitStep >= 0, step, m.getBallPosition().x, m.getBallPosition().y, m.getBlobPosition(side).x);
							fault = true;
							break;
						}
						if (over && hasEvent(m, MatchEvent::BALL_HIT_GROUND))
						{
							shortest = std::min(shortest, step - hitStep);
							break;
						}
					}
					if (over && !fault)
						++ok;
					else
						++faults;
					// the next serve from a calm state: the opponent's half untouched
					(void)other;
				}
			}
			std::printf("  %-11s skill %3d: %2d/%d serves over the net (%d faults), float/normal/spike %d/%d/%d (%d skyballs, %d spikes downwards), %d hit in the jump, weaker serves hit high %d/%d, shortest flight %d steps\n",
			            script, skill, ok, SERVES, faults, types[0], types[1], types[2], skies, spikesDown, jumpHits, weakHigh, weak, shortest);
			if (skill == 100)
				check(spikesDown * 10 >= (types[2] - skies) * 8, std::string(script) + ": the bot smashes its perfect spikes downwards");
			if (skill == 100 && std::string(script) != "reduced")
				check(ok >= SERVES * 85 / 100, std::string(script) + ": a strong bot serves almost always over");
			check(ok >= SERVES / 2, std::string(script) + ": most serves go over");
			check(shortest >= Serve::SPIKE_MIN_FLIGHT - 2, std::string(script) + ": no serve flies shorter than a perfect spike may");
		}
	}

	/// a bot with the ninja: attacks coming in; how many rallies give the
	/// sequence bot -> shadow -> bot (super smash), and how often the bot took
	/// the second touch itself (it should leave it to the shadow)
	void testBotNinja()
	{
		std::cout << "bots with the ninja's shadow (team play)\n";
		const char* only = std::getenv("BV_BOT");
		for (const char* script : {"reduced", "com_11", "hyp014", "gintonicV9"})
		if (!only || std::string(only) == script)
		{
			int smashes = 0, stolen = 0, sets = 0, shadowJumps = 0, mateAttacks = 0;
			const int TRIALS = 20;
			std::mt19937 rng(7);
			std::uniform_real_distribution<float> U(0.f, 1.f);
			for (int t = 0; t < TRIALS; ++t)
			{
				Setup s = makeMatch();
				DuelMatch& m = *s.match;
				auto bot = std::make_shared<ScriptedInputSource>("scripts/" + std::string(script) + ".lua", RIGHT_PLAYER, 0, &m);
				bot->setSkill(100);
				bot->setWaitTime(0);
				s.in[RIGHT_PLAYER] = bot;
				m.setInputSources(nullptr, bot);
				m.abilities().setAbility(LEFT_PLAYER, Ability::GIANT);
				m.abilities().setAbility(RIGHT_PLAYER, Ability::NINJA);
				warmUp(m);
				// an easy ball over the net, the shadow on
				place(m, Vector2(330, 250), Vector2(4.f + 3.f * U(rng), -6.f - 3.f * U(rng)), Vector2(150, GROUND), Vector2(600, GROUND), 1, 0);
				m.useAbility(RIGHT_PLAYER);
				int before = 0;
				bool wasThere = false;
				for (int i = 0; i < 500; ++i)
				{
					m.step();
					const int touches = m.getTouches(RIGHT_PLAYER);
					if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER) && touches == 2 && before == 1)
					{
						if (m.getWorld().lastTouchByClone(RIGHT_PLAYER))
							++sets;
						else
							++stolen;
					}
					// the other way round: shadow, bot, shadow's attack
					if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER) && touches == 3 && m.getWorld().lastTouchByClone(RIGHT_PLAYER))
						++mateAttacks;
					before = touches;
					// after the shadow's set the third touch is the bot's: the shadow stays down
					{
						Vector2 c;
						float cs;
						if (touches == 2 && m.getWorld().lastTouchByClone(RIGHT_PLAYER) && m.clone(RIGHT_PLAYER, c, cs) && c.y < GROUND - 15.f)
							++shadowJumps;
					}
					if (m.abilities().fx(RIGHT_PLAYER).ninjaSmash == 30)
					{
						++smashes;
						break;
					}
					if (m.getBallPosition().x > NET_POSITION_X + 40.f)
						wasThere = true;
					if (m.getBallDown() || (wasThere && m.getBallPosition().x < NET_POSITION_X - 40.f))
						break;
				}
			}
			std::printf("  %-11s: %2d/%d super smashes, second touch by the shadow %d, taken by the bot %d, attacks of the shadow %d\n",
			            script, smashes, TRIALS, sets, stolen, mateAttacks);
			if (std::getenv("BV_ALWAYSTEAM"))
			{
				check(stolen * 4 <= sets + 1, std::string(script) + ": the bot leaves the second touch to its shadow");
				check(smashes * 10 >= TRIALS * 7, std::string(script) + ": bot, shadow and bot: the super smash comes off");
			}
			else
				// the shadow's set comes down where a super smash lands in
				// (DuelMatch::shadowSet): most of its sets become one
				check(smashes * 10 >= sets * 7, std::string(script) + ": the shadow's sets become super smashes");
			check(shadowJumps == 0, std::string(script) + ": the shadow leaves the third touch to the bot");
		}
	}

	/// the other way round: a ball that comes down by the shadow; the shadow
	/// receives, the bot sets, the shadow attacks
	void testBotMateFirst()
	{
		std::cout << "bots: the shadow receives, the bot sets, the shadow attacks\n";
		for (const char* script : {"reduced", "hyp014"})
		{
			int attacks = 0, over = 0;
			const int TRIALS = 12;
			for (int t = 0; t < TRIALS; ++t)
			{
				Setup s = makeMatch();
				DuelMatch& m = *s.match;
				auto bot = std::make_shared<ScriptedInputSource>("scripts/" + std::string(script) + ".lua", RIGHT_PLAYER, 0, &m);
				bot->setSkill(100);
				bot->setWaitTime(0);
				s.in[RIGHT_PLAYER] = bot;
				m.setInputSources(nullptr, bot);
				m.abilities().setAbility(LEFT_PLAYER, Ability::GIANT);
				m.abilities().setAbility(RIGHT_PLAYER, Ability::NINJA);
				warmUp(m);
				// the bot back at 690, the ball coming down near the net, by the shadow
				place(m, Vector2(380, 160), Vector2(1.5f + 0.1f * t, 0), Vector2(150, GROUND), Vector2(690, GROUND), 1, 0);
				m.useAbility(RIGHT_PLAYER);
				for (int i = 0; i < 400; ++i)
				{
					m.step();
					if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER) && m.getTouches(RIGHT_PLAYER) == 3
					    && m.getWorld().lastTouchByClone(RIGHT_PLAYER))
						++attacks;
					if (m.getBallPosition().x < NET_POSITION_X - 40.f && m.getTouches(RIGHT_PLAYER) == 0 && attacks > 0)
					{
						++over;
						break;
					}
					if (m.getBallDown())
						break;
				}
			}
			std::printf("  %-11s: the shadow's attack %d/%d, over the net %d\n", script, attacks, TRIALS, over);
			check(attacks * 2 >= TRIALS, std::string(script) + ": shadow, bot, shadow: the shadow attacks");
		}
	}

	// -------------------------------------------------------- state round-trip
	/// getState()/setState() must capture everything that affects future steps
	/// (abilities, the advanced serve/rally) - not just physics and score -
	/// otherwise a restored checkpoint silently diverges from a run that was
	/// never interrupted. This is the correctness property a LAN lockstep
	/// rollback (predict a late remote step, then replay from a checkpoint)
	/// depends on.
	void testStateRoundTrip()
	{
		std::cout << "state round-trip (abilities + serve/rally + clone/orbs/tempo)\n";

		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.setTempoEnabled(true);
		m.abilities().setAbilities(LEFT_PLAYER, {Ability::POWER_SHOT, Ability::ORBS});
		m.abilities().setAbility(RIGHT_PLAYER, Ability::NINJA);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER, 0), "power shot armed for the round-trip test");
		check(m.useAbility(LEFT_PLAYER, 1), "orbs activated for the round-trip test");
		check(m.useAbility(RIGHT_PLAYER, 0), "ninja activated for the round-trip test");

		settle(m, Vector2(300, 100), Vector2(1.5f, 4.f), Vector2(300, GROUND), Vector2(650, GROUND));
		for (int i = 0; i < 15; ++i)
			m.step();

		const DuelMatchState checkpoint = m.getState();

		// the reference run: steps on from the checkpoint, never restored
		std::vector<DuelMatchState> reference;
		for (int i = 0; i < 90; ++i)
		{
			m.step();
			reference.push_back(m.getState());
		}

		// restore the checkpoint and replay: with the same (idle) input on both
		// sides this must reproduce the reference run exactly, step by step
		m.setState(checkpoint);
		auto sameV = [](Vector2 x, Vector2 y) { return x.x == y.x && x.y == y.y; };
		int divergedAt = -1;
		for (int i = 0; i < 90 && divergedAt < 0; ++i)
		{
			m.step();
			const DuelMatchState a = m.getState();
			const DuelMatchState& b = reference[i];

			bool same =
				sameV(a.worldState.ballPosition, b.worldState.ballPosition) &&
				sameV(a.worldState.ballVelocity, b.worldState.ballVelocity) &&
				a.worldState.ballRotation == b.worldState.ballRotation &&
				sameV(a.worldState.blobPosition[LEFT_PLAYER], b.worldState.blobPosition[LEFT_PLAYER]) &&
				sameV(a.worldState.blobPosition[RIGHT_PLAYER], b.worldState.blobPosition[RIGHT_PLAYER]) &&
				a.logicState.leftScore == b.logicState.leftScore &&
				a.logicState.rightScore == b.logicState.rightScore &&
				a.logicState.hitCount[LEFT_PLAYER] == b.logicState.hitCount[LEFT_PLAYER] &&
				a.rally.phase == b.rally.phase &&
				a.rally.step == b.rally.step &&
				a.rally.power == b.rally.power &&
				a.flow.tempoOn == b.flow.tempoOn &&
				a.flow.tempo == b.flow.tempo &&
				a.flow.stepCount == b.flow.stepCount;
			for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
			{
				same = same && a.abilities.rawCount(side) == b.abilities.rawCount(side);
				for (int slot = 0; slot < a.abilities.rawCount(side) && same; ++slot)
					same = a.abilities.rawAbility(side, slot) == b.abilities.rawAbility(side, slot)
					    && a.abilities.rawCooldown(side, slot) == b.abilities.rawCooldown(side, slot)
					    && a.abilities.rawActive(side, slot) == b.abilities.rawActive(side, slot);
				// the ninja clone's own physics and the guardian orbs: both
				// live in PhysicWorld, not in AbilityState, and both are
				// genuinely persistent (not re-derived every step)
				same = same
				    && a.worldState.cloneActive[side] == b.worldState.cloneActive[side]
				    && sameV(a.worldState.clonePosition[side], b.worldState.clonePosition[side])
				    && sameV(a.worldState.cloneVelocity[side], b.worldState.cloneVelocity[side])
				    && a.worldState.orbs[side] == b.worldState.orbs[side]
				    && a.worldState.orbPhase[side] == b.worldState.orbPhase[side]
				    && a.worldState.orbCooldown[side] == b.worldState.orbCooldown[side];
			}

			if (!same)
				divergedAt = i + 1;
		}
		if (divergedAt >= 0)
			std::printf("  diverged %d step(s) after the restore\n", divergedAt);
		check(divergedAt < 0, "a restored checkpoint replays identically to an uninterrupted run");
	}

	// ------------------------------------------------------ LAN rollback core
	/// What LocalGameState::lanReconcile() does when a guessed remote step
	/// turns out wrong: restore the checkpoint (DuelMatch::setState) and
	/// replay with the now-known-correct input. This exercises that exact
	/// mechanism directly (checkpoint -> wrong guess -> rollback -> replay
	/// with the real input) without needing a real two-device LAN session -
	/// see MULTIPLAYER_SYSTEM_DESIGN.md / TODO.md for why that still needs a
	/// manual test on real devices.
	void testLanRollback()
	{
		std::cout << "LAN rollback: a mispredicted guess, corrected, converges\n";

		auto left = std::make_shared<FnInput>();
		auto right = std::make_shared<FnInput>();
		ServeSetup s = serveMatch(left, right);
		DuelMatch& m = *s.match;
		m.abilities().setEnabled(true);
		m.abilities().setCooldownScale(0.05f);
		m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::NINJA);
		m.setServingPlayer(LEFT_PLAYER);
		left->fn = [] { return PlayerInputAbs(); };

		// a "remote" input sequence no simple hold-last-value guess gets right:
		// jump taps a few steps apart (like LocalGameState::lanApplyStep's own
		// guess - "no new one-shot action" - this is a jump button, not a
		// one-shot power tap, so it is exactly the kind of thing a hold-last
		// guess gets wrong on the step it changes)
		std::vector<PlayerInputAbs> rightScript;
		for (int i = 0; i < 60; ++i)
			rightScript.push_back(PlayerInputAbs(false, false, (i / 7) % 2 == 0));

		auto playRight = [&](int count)
		{
			for (int k = 0; k < count; ++k)
			{
				PlayerInputAbs input = rightScript[k];
				right->fn = [input] { return input; };
				m.step();
			}
		};

		right->fn = [] { return PlayerInputAbs(); };
		for (int i = 0; i < 15; ++i)
			m.step();
		const DuelMatchState checkpoint = m.getState();

		// the reference: the real input, played once, from the checkpoint
		playRight((int)rightScript.size());
		const DuelMatchState reference = m.getState();

		// the correction: from the SAME checkpoint, replay with the real
		// input again (what lanReconcile does once it has it) - this must
		// reproduce the reference exactly, proving the checkpoint captured
		// everything needed to replay deterministically
		m.setState(checkpoint);
		playRight((int)rightScript.size());
		const DuelMatchState corrected = m.getState();

		auto sameV = [](Vector2 x, Vector2 y) { return x.x == y.x && x.y == y.y; };
		bool same =
			sameV(corrected.worldState.ballPosition, reference.worldState.ballPosition) &&
			sameV(corrected.worldState.ballVelocity, reference.worldState.ballVelocity) &&
			sameV(corrected.worldState.blobPosition[RIGHT_PLAYER], reference.worldState.blobPosition[RIGHT_PLAYER]) &&
			corrected.logicState.leftScore == reference.logicState.leftScore &&
			corrected.logicState.rightScore == reference.logicState.rightScore &&
			corrected.rally.phase == reference.rally.phase &&
			corrected.rally.step == reference.rally.step;
		for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			same = same && corrected.abilities.rawCount(side) == reference.abilities.rawCount(side);
			for (int slot = 0; slot < corrected.abilities.rawCount(side) && same; ++slot)
				same = corrected.abilities.rawAbility(side, slot) == reference.abilities.rawAbility(side, slot)
				    && corrected.abilities.rawCooldown(side, slot) == reference.abilities.rawCooldown(side, slot)
				    && corrected.abilities.rawActive(side, slot) == reference.abilities.rawActive(side, slot);
		}
		check(same, "rolling back to a checkpoint and replaying the real input reproduces the reference run");
	}

	// ----------------------------------------------------------- breakable wall
	void testBreakableWall()
	{
		std::cout << "breakable wall\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::WALL);
		warmUp(m);
		check(m.useAbility(RIGHT_PLAYER), "wall activated");
		check(m.abilityWallHp(RIGHT_PLAYER) == 3, "wall starts with 3 hp");

		// shoot a normal ball into the wall: 1st hit
		place(m, Vector2(450, 200), Vector2(10, 0), Vector2(100, GROUND), Vector2(700, GROUND));
		for (int i = 0; i < 15 && m.abilityWallHp(RIGHT_PLAYER) == 3; ++i)
			m.step();
		check(m.abilityWallHp(RIGHT_PLAYER) == 2, "1 hit taken: 2 hp left");
		check(m.abilities().fx(RIGHT_PLAYER).wallCracks == 1, "crack level 1");

		// 2nd hit
		place(m, Vector2(450, 200), Vector2(10, 0), Vector2(100, GROUND), Vector2(700, GROUND));
		for (int i = 0; i < 15 && m.abilityWallHp(RIGHT_PLAYER) == 2; ++i)
			m.step();
		check(m.abilityWallHp(RIGHT_PLAYER) == 1, "2 hits taken: 1 hp left");
		check(m.abilities().fx(RIGHT_PLAYER).wallCracks == 2, "crack level 2");

		// 3rd hit breaks the wall
		place(m, Vector2(450, 200), Vector2(10, 0), Vector2(100, GROUND), Vector2(700, GROUND));
		for (int i = 0; i < 15 && m.abilityWallHp(RIGHT_PLAYER) == 1; ++i)
			m.step();
		check(m.abilityWallHp(RIGHT_PLAYER) == 0, "3rd hit: 0 hp left");
		check(!m.abilities().active(RIGHT_PLAYER, Ability::WALL), "wall is consumed/broken after 3 hits");
		check(m.abilities().fx(RIGHT_PLAYER).wallBroken > 0, "wallBroken shatter fx triggered");

		// test super shot breaks wall immediately
		s = makeMatch();
		DuelMatch& m2 = *s.match;
		m2.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
		m2.abilities().setAbility(RIGHT_PLAYER, Ability::WALL);
		warmUp(m2);
		check(m2.useAbility(RIGHT_PLAYER), "fresh wall activated");
		// arm power shot and hit into the wall
		m2.abilities().fx(LEFT_PLAYER).ballTrail = 50; // simulate incoming super shot
		place(m2, Vector2(450, 200), Vector2(12, 0), Vector2(100, GROUND), Vector2(700, GROUND));
		for (int i = 0; i < 15 && m2.abilities().active(RIGHT_PLAYER, Ability::WALL); ++i)
			m2.step();
		check(!m2.abilities().active(RIGHT_PLAYER, Ability::WALL), "wall shattered immediately by super shot");
		check(m2.abilities().fx(RIGHT_PLAYER).wallBroken > 0, "super shot shatter fx triggered");
	}

	// ---------------------------------------------------------- shrink glimpses
	void testShrinkGlimpse()
	{
		std::cout << "shrink glimpses\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::SHRINK);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::POWER_SHOT);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER), "shrink activated");

		// during the first SHRINK_GLIMPSE_STEPS (pre-shrink warning glimpses):
		// the victim is NOT shrunk yet (size is 1.0)
		check(std::fabs(m.blobSize(RIGHT_PLAYER) - 1.0f) < 0.01f, "blob is still normal size during pre-warning glimpses");

		// advance past the first 90 steps while keeping ball in play
		for (int i = 0; i < Abilities::SHRINK_GLIMPSE_STEPS + 5; ++i)
		{
			place(m, Vector2(400, 50), Vector2(0, 0), Vector2(100, GROUND), Vector2(700, GROUND));
			m.step();
		}

		// now it is shrunk!
		check(std::fabs(m.blobSize(RIGHT_PLAYER) - Abilities::SHRINK_SCALE) < 0.01f, "blob shrinks to mini after the 3 glimpses");
	}

	// ---------------------------------------------------------- jetpack exhaust
	void testJetpackExhaust()
	{
		std::cout << "jetpack exhaust cushion\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::JETPACK);
		warmUp(m);
		check(m.useAbility(RIGHT_PLAYER), "jetpack activated");

		// place the right blob in mid-air hovering
		const Vector2 blobPos(600, 200);
		// place ball directly under the blob's feet in its exhaust zone
		const Vector2 ballPos(600, 260);
		place(m, ballPos, Vector2(0, 5), Vector2(150, GROUND), blobPos);
		m.step();

		check(m.abilities().fx(RIGHT_PLAYER).jetExhaustHit > 0, "jet exhaust deflected the ball under the blob");
		// ball must be sent back towards opponent with soft lob
		check(m.getBallVelocity().x < 0, "ball lobbed back over the net by jet exhaust");
	}

	// ---------------------------------------------------- extra touches
	void testExtraTouches()
	{
		std::cout << "extra touches (lasts until score)\n";
		Setup s = makeMatch();
		DuelMatch& m = *s.match;
		m.abilities().setAbility(LEFT_PLAYER, Ability::EXTRA_TOUCHES);
		m.abilities().setAbility(RIGHT_PLAYER, Ability::POWER_SHOT);
		warmUp(m);
		check(m.useAbility(LEFT_PLAYER), "extra touches activated");
		check(m.abilities().extraTouches(LEFT_PLAYER) == 2, "2 extra touches available");

		// Stays active across many steps without duration expiration while rally is running
		for (int i = 0; i < 200; ++i)
		{
			place(m, Vector2(100, 60), Vector2(0, 0), Vector2(300, GROUND), Vector2(600, GROUND));
			m.step();
		}
		check(m.abilities().active(LEFT_PLAYER, Ability::EXTRA_TOUCHES), "still active without duration expiration");

		// 4th touch (1st extra touch): uses up 1 extra touch cleanly
		const Vector2 blobPos(200, GROUND);
		const Vector2 ballPos(205, GROUND - 120);
		settle(m, ballPos, Vector2(0, 6), blobPos, Vector2(600, GROUND), 3, 0);
		for (int i = 0; i < 40; ++i)
		{
			m.step();
			if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, LEFT_PLAYER))
				break;
		}

		check(m.abilities().extraTouches(LEFT_PLAYER) == 1, "1 extra touch used, 1 remaining");
	}


	/* The bots answer every serve and save: a bot match (the left bot serves
	   as the forced serve says, the right bot too) counting the balls that
	   came into a bot's half while it neither moved nor jumped nor touched
	   until the ball was down. Before, hyp014 / darkself went idle after a
	   ball low by the floor (an underhand serve from the hands, a skyball
	   served without a touch, a shield save) and stood still. */
	void testBotsRespond()
	{
		std::cout << "bots answer the new serves and the shield\n";
		const char* only = std::getenv("BV_BOT");
		const char* names[] = {"free", "float", "spike", "skyball", "underhand"};
		for (const char* script : {"hyp014", "darkself", "gintonicV9", "reduced", "com_11", "Union", "axji-0-2"})
		if (!only || std::string(only) == script)
		for (DuelMatch::ForcedServe forced : {DuelMatch::FORCE_SKYBALL, DuelMatch::FORCE_UNDER, DuelMatch::FORCE_NONE})
		for (bool shield : {false, true})
		{
			if (shield && forced != DuelMatch::FORCE_NONE)
				continue;
			ServeSetup s = serveMatch(nullptr, nullptr);
			DuelMatch& m = *s.match;
			auto server = std::make_shared<ScriptedInputSource>("scripts/hyp014.lua", LEFT_PLAYER, 0, &m);
			auto bot = std::make_shared<ScriptedInputSource>(std::string("scripts/") + script + ".lua", RIGHT_PLAYER, 0, &m);
			server->setSkill(100);
			bot->setSkill(100);
			server->setWaitTime(0);
			bot->setWaitTime(0);
			m.setInputSources(server, bot);
			m.setForcedServe(forced);
			if (shield)
			{
				m.abilities().setEnabled(true);
				m.abilities().setAbility(LEFT_PLAYER, Ability::POWER_SHOT);
				m.abilities().setAbility(RIGHT_PLAYER, Ability::SHIELD);
				m.abilities().setCooldownScale(0.05f);
			}
			int arrivals = 0, idle = 0, saves = 0, savesAnswered = 0;
			bool watching = false, acted = false;
			float x0 = 0.f;
			int ballSide = 0;
			bool wasShield = false;
			int afterSave = -1;
			float saveX = 0.f;
			for (int step = 0; step < 30000 && m.winningPlayer() == NO_PLAYER; ++step)
			{
				if (shield && m.getBallActive() && !m.getBallDown() && m.abilities().ready(RIGHT_PLAYER))
					m.useAbility(RIGHT_PLAYER);
				m.step();
				const Vector2 blob = m.getBlobPosition(RIGHT_PLAYER);
				// a shield save: the bot plays on (moves or touches) within 2 s
				const bool sh = m.abilities().active(RIGHT_PLAYER, Ability::SHIELD);
				if (wasShield && !sh && m.getBallActive() && !m.getBallDown() && m.getBallVelocity().y < -10.f)
				{
					++saves;
					afterSave = 0;
					saveX = blob.x;
				}
				wasShield = sh;
				if (afterSave >= 0)
				{
					if (hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER) || std::fabs(blob.x - saveX) > 8.f || blob.y < GROUND - 5.f)
					{
						++savesAnswered;
						afterSave = -1;
					}
					else if (++afterSave > 150 || m.getBallDown())
						afterSave = -1;
				}
				// a ball into the bot's half: did it do anything about it?
				const int side = m.getBallPosition().x > NET_POSITION_X ? 1 : -1;
				if (side == 1 && ballSide == -1 && m.getBallActive() && !m.getBallDown())
				{
					watching = true;
					acted = false;
					x0 = blob.x;
					++arrivals;
				}
				ballSide = side;
				if (watching)
				{
					if (std::fabs(blob.x - x0) > 6.f || blob.y < GROUND - 5.f || hasEvent(m, MatchEvent::BALL_HIT_BLOB, RIGHT_PLAYER))
						acted = true;
					if (m.getBallDown() || side == -1)
					{
						watching = false;
						if (!acted)
							++idle;
					}
				}
			}
			std::printf("  %-10s vs %-9s serves%s: %d balls into its half, %d left standing", script,
			            names[forced], shield ? " (shield)" : "", arrivals, idle);
			if (shield)
				std::printf("; shield saves %d, answered %d", saves, savesAnswered);
			std::printf("\n");
			check(arrivals >= 10, std::string(script) + ": enough balls in its half");
			// (before the fix hyp014 stood still for 3 .. 9 % of them)
			check(idle <= std::max(1, arrivals / 40), std::string(script) + " never stands still (at most 1 ball or 2.5%)");
			if (shield && saves > 0)
				check(saves - savesAnswered <= 1, std::string(script) + " plays on after its shield saves");
		}
	}


	/* Two LAN sessions on this phone (127.0.0.1): they connect, a pause is
	   asked and answered, both powers go across and the match starts on both. */
	/// LAN between two processes (two machines, Windows and the Android
	/// emulator): BV_LANPAIR=host, or BV_LANPAIR=<host address> for the guest.
	/// The lobby, the powers, the start, then BV_TIMEOUT seconds (default 20)
	/// of the match traffic: the host's snapshots, the guest's inputs
	void testLanPair(const std::string& target)
	{
		const bool isHost = target == "host";
		const unsigned seconds = std::getenv("BV_TIMEOUT") ? (unsigned)std::atoi(std::getenv("BV_TIMEOUT")) : 20u;
		std::cout << "\n=== LAN pair as " << (isHost ? "host" : "guest of " + target) << " ===\n";
		LanSettings settings;
		LanPlayer me;
		me.name = isHost ? "host" : "guest";
		auto s = isHost ? LanSession::host(settings, me) : LanSession::join(target, me);
		check(s != nullptr, "LAN pair: the session opens");
		if (!s)
			return;
		auto pump = [&](std::function<bool()> done, unsigned ms) {
			const unsigned start = SDL_GetTicks();
			while (SDL_GetTicks() - start < ms && s->status() != LanSession::Status::CLOSED)
			{
				if (done())
					return true;
				s->poll();
				SDL_Delay(5);
			}
			return done();
		};
		const bool ready = pump([&] { return s->status() == LanSession::Status::READY; }, 60000);
		check(ready, "LAN pair: connected");
		if (!ready)
		{
			std::cout << "  error: " << s->error() << "\n";
			return;
		}
		std::cout << "  connected to '" << s->remote().name << "'\n";
		s->sendChat(LanSession::Chat::READY, "");
		check(pump([&] { return s->remoteReady(); }, 5000), "LAN pair: the other one is ready");
		s->sendPick(isHost ? 5 : 3);
		check(pump([&] { return s->remotePick() == (isHost ? 3 : 5); }, 5000), "LAN pair: the power goes across");
		if (isHost)
		{
			// the guest's pick is in: the start
			s->sendStart(5, 3);
			pump([] { return false; }, 300);
		}
		else
			check(pump([&] { return s->hasMatchStarted(); }, 5000), "LAN pair: the guest gets the start");

		// the match traffic
		int sent = 0, got = 0, lastStep = -1, outOfOrder = 0, powers = 0;
		DuelMatchState state;
		const int sets[2] = {0, 0};
		const unsigned start = SDL_GetTicks();
		unsigned last = 0;
		while (SDL_GetTicks() - start < seconds * 1000u && s->status() == LanSession::Status::READY)
		{
			s->poll();
			const unsigned now = SDL_GetTicks();
			if (now - last >= 13)
			{
				last = now;
				if (isHost)
				{
					s->sendSnapshot(sent++, state, {}, sets);
					if (s->hasNewRemotePower())
					{
						++powers;
						s->consumeRemotePower(s->latestRemotePowerSeq());
					}
				}
				else
				{
					PlayerInputAbs in((sent / 50) % 2 == 0, (sent / 50) % 2 == 1, sent % 30 == 0);
					// a power tap now and then: a new sequence number
					const uint8_t power = (sent % 200 == 100) ? (uint8_t)1 : (uint8_t)0;
					s->sendClientInput(LanSession::Step::from(in, power), power);
					++sent;
				}
			}
			LanSession::Snapshot snap;
			while (!isHost && s->takeSnapshot(snap))
			{
				++got;
				if (snap.step < lastStep)
					++outOfOrder;
				lastStep = std::max(lastStep, snap.step);
			}
			SDL_Delay(1);
		}
		if (isHost)
			got = s->packetsIn();
		std::cout << "  " << sent << " sent, " << got << " received, ping " << s->ping() << " ms";
		if (isHost)
			std::cout << ", powers " << powers;
		else
			std::cout << ", last snapshot " << lastStep << ", out of order " << outOfOrder;
		std::cout << "\n";
		check(s->status() == LanSession::Status::READY, "LAN pair: still connected after the match traffic");
		if (!isHost)
			check(got > sent / 3, "LAN pair: the host's snapshots arrive");
		else
			check(powers > 0 || seconds < 5, "LAN pair: the guest's power taps arrive");
		// both stay until the other has seen the end
		pump([] { return false; }, 1500);
		s->close();
	}

	void testLanLoopback()
	{
		std::cout << "LAN session on the loopback\n";
		LanSettings settings;
		LanPlayer a, b;
		a.name = "host";
		b.name = "guest";
		// the host's blob with the rainbow glow, the guest's with the dark aura
		a.oscillate = a.glow = true;
		b.aura = b.darkAura = true;
		auto host = LanSession::host(settings, a);
		check(host != nullptr, "LAN: the host opens its port");
		if (!host)
			return;
		auto guest = LanSession::join("127.0.0.1", b);
		auto pump = [&](std::function<bool()> done, int ms) {
			const unsigned start = SDL_GetTicks();
			// done() once per round: it may take what it waits for (takePauseAsk)
			while (SDL_GetTicks() - start < (unsigned)ms)
			{
				if (done())
					return true;
				host->poll();
				guest->poll();
				SDL_Delay(5);
			}
			return done();
		};
		const bool ready = pump([&] { return host->status() == LanSession::Status::READY && guest->status() == LanSession::Status::READY; }, 8000);
		check(ready, "LAN: host and guest connect");
		if (!ready)
			return;
		// the look goes across with its glows (the opponent saw none before)
		check(guest->remote().oscillate && guest->remote().glow && !guest->remote().aura && !guest->remote().darkAura,
		      "LAN: the guest sees the host's rainbow glow");
		check(host->remote().aura && host->remote().darkAura && !host->remote().glow && !host->remote().oscillate,
		      "LAN: the host sees the guest's auras");
		// a pause asked during a rally, then declined
		guest->sendPauseAsk(true);
		bool ask = false;
		check(pump([&] { return host->takePauseAsk(ask); }, 2000) && ask, "LAN: the host gets the pause asked");
		host->sendPauseAsk(false);
		check(pump([&] { return guest->takePauseAsk(ask); }, 2000) && !ask, "LAN: the guest gets the answer");
		// lobby: both ready; the powers; the start
		host->sendChat(LanSession::Chat::READY, "");
		guest->sendChat(LanSession::Chat::READY, "");
		check(pump([&] { return host->remoteReady() && guest->remoteReady(); }, 3000), "LAN: both see the other ready");
		guest->sendPick(3);
		host->sendPick(5);
		check(pump([&] { return host->remotePick() == 3 && guest->remotePick() == 5; }, 3000), "LAN: the powers go across");
		host->sendStart(5, 3);
		check(pump([&] { return guest->hasMatchStarted(); }, 3000), "LAN: the guest gets the start");
		// a while longer: nothing breaks with the words said again before the start
		pump([] { return false; }, 1500);
		check(host->status() == LanSession::Status::READY && guest->status() == LanSession::Status::READY,
		      "LAN: both still connected");
		guest->close();
		host->close();
	}

	void testBots()
	{
		std::cout << "bots against power shots (skill 100)\n";
		const char* only = std::getenv("BV_BOT");
		float sum = 0.f, tempoSum = 0.f;
		int n = 0;
		for (const char* script : {"hyp014", "gintonicV9", "reduced", "Union", "com_11"})
		if (!only || std::string(only) == script)
		{
			const float normal = botReturns(script, false, 60);
			const float power = botReturns(script, true, 60);
			const float normalLow = botReturns(script, false, 40, false);
			const float powerLow = botReturns(script, true, 40, false);
			std::printf("  %-12s smash from a jump: returns %.0f%% normal, %.0f%% power shots;"
			            " hit from the ground: %.0f%% normal, %.0f%% power\n",
			            script, 100.f * normal, 100.f * power, 100.f * normalLow, 100.f * powerLow);
			sum += power;
			++n;
			const float fastRally = botReturns(script, false, 60, true, Abilities::TEMPO_MAX);
			std::printf("  %-12s normal smashes at the highest tempo: returns %.0f%%\n", script, 100.f * fastRally);
			tempoSum += fastRally;
		}
		if (n > 1)
		{
			// the aim: the best bots return most power smashes (about 80 %), not all
			const float avg = sum / n;
			std::printf("  on average %.0f%% of the power smashes come back\n", 100.f * avg);
			check(avg >= 0.65f && avg <= 0.95f, "bots return most power smashes, not all (65..95 %)");
			std::printf("  on average %.0f%% of the normal smashes come back at the highest tempo\n", 100.f * tempoSum / n);
			check(tempoSum / n < 0.95f, "a high tempo troubles the bots too");
		}
	}
}

namespace
{
	std::vector<uint8_t> asBytes(const std::string& s)
	{
		return std::vector<uint8_t>(s.begin(), s.end());
	}

	bool writeDirFile(const std::string& name, const std::string& data)
	{
		PHYSFS_File* f = PHYSFS_openWrite(name.c_str());
		if (!f)
			return false;
		const bool ok = PHYSFS_writeBytes(f, data.data(), data.size()) == (PHYSFS_sint64)data.size();
		return PHYSFS_close(f) != 0 && ok;
	}

	std::string writeDirRead(const std::string& name)
	{
		PHYSFS_File* f = PHYSFS_openRead(name.c_str());
		if (!f)
			return "<missing>";
		std::string out((std::size_t)PHYSFS_fileLength(f), '\0');
		PHYSFS_readBytes(f, &out[0], out.size());
		PHYSFS_close(f);
		return out;
	}

	std::vector<uint8_t> zipOf(const std::vector<std::pair<std::string, std::string>>& files)
	{
		std::vector<Zip::Entry> entries;
		for (const auto& f : files)
			entries.push_back(Zip::Entry{f.first, asBytes(f.second)});
		return Zip::write(entries);
	}

	/// BV_BACKUP=<empty writable folder>: export, change, import, bad zips
	void testBackup(const std::string& dir)
	{
		std::cout << "\n=== backup: export and import ===\n";
		PlatformFiles::makeDir(dir);
		FileSystem::getSingleton().setWriteDir(dir);
		PHYSFS_mkdir("replays");

		const std::string config =
			"<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<userconfig>\n\t<var name=\"story_progress\" value=\"7\"/>\n</userconfig>\n";
		const std::string keys = "<userconfig>\n\t<var name=\"left_blobby_keyboard_left\" value=\"a\"/>\n</userconfig>\n";
		const std::string replay(5000, 'r');
		const std::string log = "{\"mode\":\"match\",\"date\":1764800000}\n{\"completed\":true,\"title\":\"you 15 : 9 bot\"}\n";
		check(writeDirFile("config.xml", config) && writeDirFile("inputconfig.xml", keys)
		      && writeDirFile("replays/saved.bvr", replay), "the test files are written");
		check(MatchHistory::write("match_20261204_100000.jsonl", log)
		      && MatchHistory::write("match_20261204_100000.txt", "a match"), "the test history is written");

		const std::vector<uint8_t> zip = Backup::create();
		std::vector<Zip::Entry> entries;
		std::string error;
		check(Zip::read(zip, entries, Backup::MAX_SIZE, error), "the export is a readable zip (" + error + ")");
		auto has = [&](const std::string& name)
		{
			for (const Zip::Entry& e : entries)
				if (e.name == name)
					return true;
			return false;
		};
		check(has("manifest.json") && has("config.xml") && has("inputconfig.xml") && has("replays/saved.bvr")
		      && has("history/match_20261204_100000.jsonl") && has("history/match_20261204_100000.txt"),
		      "the export holds manifest, settings, replay and history");
		if (FILE* f = std::fopen((dir + "/export.zip").c_str(), "wb"))
		{
			std::fwrite(zip.data(), 1, zip.size(), f);   // for a check with another zip tool
			std::fclose(f);
		}

		// the data changes after the export
		const std::string changed = "<userconfig>\n\t<var name=\"story_progress\" value=\"0\"/>\n</userconfig>\n";
		writeDirFile("config.xml", changed);
		PHYSFS_delete("replays/saved.bvr");
		MatchHistory::remove("match_20261204_100000");

		int files = 0;
		check(Backup::restore(zip, files) == Backup::Result::OK, "the import works");
		check(files == 5, "5 files are written back (" + std::to_string(files) + ")");
		check(writeDirRead("config.xml") == config, "config.xml is back (story progress 7)");
		check(writeDirRead("inputconfig.xml") == keys, "inputconfig.xml is back");
		check(writeDirRead("replays/saved.bvr") == replay, "the replay is back");
		std::string back;
		check(MatchHistory::read("match_20261204_100000.jsonl", back) && back == log, "the history is back");
		check(writeDirRead("backup_before_import/config.xml") == changed, "the replaced settings are kept aside");

		// bad files: nothing changes
		writeDirFile("config.xml", changed);
		const std::string manifest = "{\"game\":\"blobby3\",\"format\":1}";
		auto unchanged = [&](const std::vector<uint8_t>& bad, Backup::Result expected, const std::string& what)
		{
			int n = 0;
			const Backup::Result r = Backup::restore(bad, n);
			check(r == expected && writeDirRead("config.xml") == changed && n == 0,
			      what + ": refused (" + std::to_string((int)r) + "), nothing written");
		};
		unchanged(asBytes("this is not a zip at all, just some text"), Backup::Result::NOT_A_BACKUP, "not a zip");
		unchanged(zipOf({{"config.xml", config}}), Backup::Result::NOT_A_BACKUP, "no manifest");
		unchanged(zipOf({{"manifest.json", "{\"game\":\"other\",\"format\":1}"}, {"config.xml", config}}),
		          Backup::Result::NOT_A_BACKUP, "another game");
		unchanged(zipOf({{"manifest.json", "{\"game\":\"blobby3\",\"format\":99}"}, {"config.xml", config}}),
		          Backup::Result::NEWER_FORMAT, "a newer format");
		unchanged(zipOf({{"manifest.json", manifest}, {"config.xml", "<userconfig><var"}}),
		          Backup::Result::BROKEN, "broken config.xml");
		unchanged(zipOf({{"manifest.json", manifest}}), Backup::Result::NOT_A_BACKUP, "no config.xml");
		std::vector<uint8_t> cut = zip;
		cut.resize(cut.size() / 2);
		unchanged(cut, Backup::Result::NOT_A_BACKUP, "a cut zip");
		std::vector<uint8_t> flipped = zip;
		flipped[flipped.size() / 3] ^= 0xff;
		{
			int n = 0;
			const Backup::Result r = Backup::restore(flipped, n);
			check(r != Backup::Result::OK && writeDirRead("config.xml") == changed, "a damaged zip is refused");
		}

		// paths out of the data folders are left out
		check(Backup::restore(zipOf({{"manifest.json", manifest}, {"config.xml", config},
		                             {"../escape.txt", "x"}, {"history/../escape.txt", "x"},
		                             {"replays/../../escape.bvr", "x"}, {"/abs.txt", "x"}}), files)
		          == Backup::Result::OK && files == 1,
		      "only config.xml of a zip with bad paths is written (" + std::to_string(files) + ")");
		check(!PHYSFS_exists("escape.txt") && !PHYSFS_exists("escape.bvr"), "nothing escaped the folders");
		struct stat st;
		check(stat((dir + "/../escape.txt").c_str(), &st) != 0 && stat((dir + "/../escape.bvr").c_str(), &st) != 0,
		      "nothing was written next to the data folder");
	}
}

namespace
{
	/* The tutorial's lessons with the ball launcher (Tutorial.cpp): a player
	   waits on the lesson's mark, then plays with a given timing (steps
	   after the launch); the Coach says whether it was the lesson's shot */
	struct LessonRun
	{
		int jumpAt = -1000;       ///< the jump pressed (and held) at this step; <= -900: no jump
		int walkAt = -1000;       ///< walks into its own wall from this step on
		bool stillAtNet = false;  ///< pushes against the net, stops, jumps (the launch: DEAD_BALL)
	};

	bool lessonTry(int lesson, const LessonRun& run, const Tutorial::Feed* feed = nullptr)
	{
		DuelMatch m(false, "training.lua", 15);
		m.setPlayers(PlayerIdentity{}, PlayerIdentity{});
		auto in = std::make_shared<FnInput>();
		m.setInputSources(in, std::make_shared<InputSource>());
		const Tutorial::Feed& f = feed ? *feed : Tutorial::info(lesson).feed;
		m.setFeed(LEFT_PLAYER, DuelMatch::Feed(Vector2(f.x, f.y), Vector2(f.vx, f.vy), f.onJump));
		Tutorial::Coach coach(lesson, LEFT_PLAYER);
		// the timed launch comes in the step its wait reaches FEED_HANG (the
		// first step counts 1)
		const int launch = DuelMatch::FEED_HANG - 1;
		for (int step = 0; step < 900; ++step)
		{
			const int rel = step - launch;
			const float x = m.getBlobPosition(LEFT_PLAYER).x;
			bool left = false, right = false, up = false;
			if (run.stillAtNet)
			{
				right = step < 60;
				up = step >= 70;
			}
			else
			{
				if (rel < 0 && x < f.mark - 2.25f)
					right = true;
				else if (rel < 0 && x > f.mark + 2.25f)
					left = true;
				if (run.jumpAt > -900 && rel >= run.jumpAt)
					up = true;
				if (run.walkAt > -900 && rel >= run.walkAt)
				{
					left = true;
					right = false;
				}
			}
			in->fn = [=] { return PlayerInputAbs(left, right, up); };
			m.step();
			coach.step(m);
			if (coach.progress() > 0)
				return true;
			if ((rel > 0 || (run.stillAtNet && step > 75)) && !m.feedWaiting())
				for (const MatchEvent& e : m.getEvents())
					if (e.event == MatchEvent::RESET_BALL)
						return false;   // the next ball: this one was not it
		}
		return false;
	}

	void testTutorial()
	{
		std::cout << "\n== tutorial: the lessons of the ball launcher\n";
		// '#' a timing that counts, '.' one that does not
		auto sweep = [](int lesson, int from, int to, bool walk) {
			std::string line;
			int n = 0;
			for (int j = from; j <= to; ++j)
			{
				LessonRun r;
				(walk ? r.walkAt : r.jumpAt) = j;
				const bool ok = lessonTry(lesson, r);
				n += ok ? 1 : 0;
				line += ok ? '#' : '.';
			}
			std::cout << "  " << Tutorial::info(lesson).id << " " << (walk ? "walk" : "jump") << " at "
			          << from << ".." << to << ": " << line << "\n";
			return n;
		};
		check(lessonTry(Tutorial::LOB, LessonRun()), "lob: standing on the mark, the head sends it over");
		check(sweep(Tutorial::SMASH, 0, 70, false) >= 10, "smash: 10 jump timings or more");
		check(sweep(Tutorial::BLOCK, -40, 20, false) >= 10, "block: 10 jump timings or more");
		check(sweep(Tutorial::BACK_WALL, 20, 110, false) >= 8, "off the back wall: 8 jump timings or more");
		check(sweep(Tutorial::CORNER, 0, 100, true) >= 8, "corner squeeze: 8 walk timings or more");
		LessonRun still;
		still.stillAtNet = true;
		if (std::getenv("BV_DEADSEARCH"))
		{
			// the launcher's balls that make the dead ball for a blob still at the net
			std::cout.setf(std::ios::fixed);
			std::cout.precision(1);
			for (float x0 = 440.f; x0 <= 500.f; x0 += 2.f)
				for (float y0 = 290.f; y0 <= 470.f; y0 += 2.f)
					for (float vx = -3.f; vx <= 0.f; vx += 0.5f)
						for (float vy = -12.f; vy <= -5.f; vy += 1.f)
						{
							const Tutorial::Feed f = {x0, y0, vx, vy, true, 360.f};
							if (lessonTry(Tutorial::DEAD_BALL, still, &f))
								std::cout << "  dead ball: " << x0 << " " << y0 << " " << vx << " " << vy << "\n";
						}
		}
		check(lessonTry(Tutorial::DEAD_BALL, still), "dead ball: still against the net, the jump launches it, dead past the net");
	}

	/// BV_SERVER=<host>[:port]: what "scan for servers" does against a dedicated
	/// server (connect, ID_BLOBBY_SERVER_PRESENT), every packet printed
	void testServer(const std::string& target)
	{
		std::cout << "\n=== dedicated server: " << target << " ===\n";
		std::string host = target;
		int port = BLOBBY_PORT;
		const std::size_t colon = target.find(':');
		if (colon != std::string::npos)
		{
			host = target.substr(0, colon);
			port = std::atoi(target.c_str() + colon + 1);
		}
		RakClient client;
		check(client.Connect(host.c_str(), port, 0, 0, RAKNET_THREAD_SLEEP_TIME), "the client starts connecting");
		bool accepted = false, present = false;
		const unsigned start = SDL_GetTicks();
		while (SDL_GetTicks() - start < 4000 && !present)
		{
			while (packet_ptr packet = client.Receive())
			{
				const int id = packet->data[0];
				std::cout << "  packet " << id << " (" << packet->length << " bytes) from "
				          << packet->playerId.toString() << "\n";
				if (id == ID_CONNECTION_REQUEST_ACCEPTED)
				{
					accepted = true;
					RakNet::BitStream stream;
					stream.Write((unsigned char)ID_BLOBBY_SERVER_PRESENT);
					stream.Write(BLOBBY_VERSION_MAJOR);
					stream.Write(BLOBBY_VERSION_MINOR);
					client.Send(&stream, LOW_PRIORITY, RELIABLE_ORDERED, 0);
				}
				else if (id == ID_BLOBBY_SERVER_PRESENT)
					present = true;
			}
			SDL_Delay(5);
		}
		check(accepted, "the server accepts the connection");
		check(present, "the server answers ID_BLOBBY_SERVER_PRESENT");
		client.Disconnect(50);
	}
}

	/// BV_SERVERMATCH=<host>[:port] with BV_ROLE=open (the left player opens a
	/// game and starts it with the first that joins) or BV_ROLE=join (the right
	/// player joins the first open game): a whole match on a dedicated server
	/// with the Blobby 3 options (powers, advanced serve, rising tempo, best of
	/// BV_SETS, BV_POINTS points a set), played by a simple bot that also taps
	/// its power. One of each, on two machines (Windows, the Android emulator
	/// at 10.0.2.2), plays the other: the look sent and the one received, the
	/// picks, the power, the sets and the winner are checked
	void testServerMatch(const std::string& target)
	{
		const char* roleEnv = std::getenv("BV_ROLE");
		const bool opener = !roleEnv || std::string(roleEnv) != "join";
		const int sets = std::getenv("BV_SETS") ? std::atoi(std::getenv("BV_SETS")) : 3;
		const int points = std::getenv("BV_POINTS") ? std::atoi(std::getenv("BV_POINTS")) : 2;
		const unsigned timeoutMs = std::getenv("BV_TIMEOUT") ? (unsigned)std::atoi(std::getenv("BV_TIMEOUT")) * 1000u : 300000u;
		const PlayerSide mySide = opener ? LEFT_PLAYER : RIGHT_PLAYER;
		const std::string myName = opener ? "opener" : "joiner";
		// real parts (BlobParts::fromConfig: "gfx/blob/<category>_<name>_", the frame is appended)
		const std::vector<std::string> myParts = opener ? std::vector<std::string>{"gfx/blob/eyes_round_", "gfx/blob/hat_crown_"}
		                                                : std::vector<std::string>{"gfx/blob/eyes_happy_", "gfx/blob/hat_cap_"};
		const std::string theirPart = opener ? "gfx/blob/hat_cap_" : "gfx/blob/hat_crown_";
		std::cout << "\n=== dedicated server match: " << target << " as " << myName << " ===\n";

		std::string host = target;
		int port = BLOBBY_PORT;
		const std::size_t colon = target.find(':');
		if (colon != std::string::npos)
		{
			host = target.substr(0, colon);
			port = std::atoi(target.c_str() + colon + 1);
		}
		RakClient client;
		check(client.Connect(host.c_str(), port, 0, 0, RAKNET_THREAD_SLEEP_TIME), "the client starts connecting");

		bool accepted = false, inLobby = false, gameOpened = false, joined = false, started = false;
		bool rulesAsked = false, ready = false, picked = false, lookOk = false, settingsOk = false;
		bool powerUsed = false, won = false, iWon = false;
		int updates = 0, setPackets = 0, lastOwnSets = 0, lastOppSets = 0, setsToWin = 0;
		int ownScore = 0, oppScore = 0, maxTempo = 0, servesSeen = 0;
		unsigned powerTapAt = 0;
		DuelMatchState state;
		std::mt19937 rng(opener ? 1 : 2);
		const unsigned start = SDL_GetTicks();
		unsigned lastInput = 0, lastLog = 0;

		auto send = [&](RakNet::BitStream& stream) { client.Send(&stream, HIGH_PRIORITY, RELIABLE_ORDERED, 0); };

		while (SDL_GetTicks() - start < timeoutMs && !won)
		{
			while (packet_ptr packet = client.Receive())
			{
				const int id = packet->data[0];
				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);
				switch (id)
				{
				case ID_CONNECTION_REQUEST_ACCEPTED:
				{
					accepted = true;
					PlayerIdentity me(myName, Color(opener ? 220 : 40, 80, opener ? 40 : 220), false, mySide);
					RakNet::BitStream enter;
					makeEnterServerPacket(enter, me, false, myParts);
					send(enter);
					break;
				}
				case ID_CONNECTION_ATTEMPT_FAILED:
				case ID_CONNECTION_LOST:
				case ID_DISCONNECTION_NOTIFICATION:
				case ID_OPPONENT_DISCONNECTED:
					std::cout << "  connection ended: packet " << id << "\n";
					check(false, "the connection stays up to the end of the match");
					return;
				case ID_LOBBY:
				{
					auto in = createGenericReader(&stream);
					unsigned char type = 0;
					in->byte(type);
					if ((LobbyPacketType)type == LobbyPacketType::SERVER_STATUS)
					{
						inLobby = true;
						uint32_t waiting = 0;
						std::vector<unsigned int> speeds, ids;
						std::vector<std::string> rules, authors, names;
						in->uint32(waiting);
						in->generic<std::vector<unsigned int>>(speeds);
						in->generic<std::vector<std::string>>(rules);
						in->generic<std::vector<std::string>>(authors);
						in->generic<std::vector<unsigned int>>(ids);
						in->generic<std::vector<std::string>>(names);
						if (opener && !gameOpened)
						{
							// the fastest speed, the first rules (default.lua)
							const unsigned fastest = (unsigned)std::distance(speeds.begin(), std::max_element(speeds.begin(), speeds.end()));
							RakNet::BitStream open;
							open.Write((unsigned char)ID_LOBBY);
							open.Write((unsigned char)LobbyPacketType::OPEN_GAME);
							auto w = createGenericWriter(&open);
							w->uint32(fastest);
							w->uint32((unsigned)points);
							w->uint32(0u);
							w->generic<std::string>("");
							w->boolean(true);              // powers
							w->boolean(true);              // advanced serve
							w->boolean(true);              // rising tempo
							w->byte((unsigned char)sets);
							w->uint32(25u);                // cooldown: short, the power is ready in a short match too
							w->boolean(false);             // hide the opponent's serve
							send(open);
							gameOpened = true;
							std::cout << "  opened a game (speed " << speeds.at(fastest) << ", " << points << " points, best of " << sets << ")\n";
						}
						else if (!opener && !joined && !ids.empty())
						{
							RakNet::BitStream join;
							join.Write((unsigned char)ID_LOBBY);
							join.Write((unsigned char)LobbyPacketType::JOIN_GAME);
							auto w = createGenericWriter(&join);
							w->uint32(ids.front());
							w->generic<std::string>("");
							send(join);
							joined = true;
							std::cout << "  joined '" << names.front() << "'\n";
						}
					}
					else if ((LobbyPacketType)type == LobbyPacketType::GAME_STATUS)
					{
						uint32_t gameId = 0, speed = 0, rules = 0, score = 0;
						PlayerID creator;
						std::string name;
						std::vector<PlayerID> others;
						in->uint32(gameId);
						in->generic<PlayerID>(creator);
						in->string(name);
						in->uint32(speed);
						in->uint32(rules);
						in->uint32(score);
						in->generic<std::vector<PlayerID>>(others);
						if (opener && !started && !others.empty())
						{
							RakNet::BitStream go;
							go.Write((unsigned char)ID_LOBBY);
							go.Write((unsigned char)LobbyPacketType::START_GAME);
							auto w = createGenericWriter(&go);
							w->generic<PlayerID>(others.front());
							send(go);
							started = true;
							std::cout << "  starting the game with " << others.front().toString() << "\n";
						}
					}
					break;
				}
				case ID_RULES_CHECKSUM:
				{
					int checksum = 0, scoreToWin = 0;
					stream.Read(checksum);
					stream.Read(scoreToWin);
					check(scoreToWin == points, "the server plays the points asked for");
					// the rules are asked for: the download is part of the test
					RakNet::BitStream r;
					r.Write((unsigned char)ID_RULES);
					r.Write(true);
					send(r);
					rulesAsked = true;
					break;
				}
				case ID_RULES:
				{
					int length = 0;
					stream.Read(length);
					std::cout << "  rules received: " << length << " bytes\n";
					check(length > 0, "the rules file arrives");
					break;
				}
				case ID_GAME_READY:
				{
					int speed = 0, color = 0;
					char name[16];
					stream.Read(speed);
					stream.Read(name, sizeof(name));
					name[15] = 0;
					stream.Read(color);
					MatchSettings ms;
					settingsOk = ms.read(stream) && ms.abilities && ms.serveBeta && ms.tempo && ms.sets == sets;
					bool osc = true;
					std::vector<std::string> parts;
					lookOk = readBlobLook(stream, osc, parts) && parts.size() == 2 && parts[1] == theirPart;
					std::cout << "  game ready: opponent '" << name << "', speed " << speed << ", sets " << ms.sets
					          << ", parts " << (parts.empty() ? std::string("-") : parts[0]) << "\n";
					ready = true;
					RakNet::BitStream pick;
					pick.Write((unsigned char)ID_SERVER_PICK);
					pick.Write((unsigned char)(opener ? (int)Ability::JETPACK : (int)Ability::SHIELD));
					send(pick);
					break;
				}
				case ID_SERVER_PICK:
				{
					unsigned char own = 255, opp = 255;
					stream.Read(own);
					stream.Read(opp);
					const int mine = opener ? (int)Ability::JETPACK : (int)Ability::SHIELD;
					const int theirs = opener ? (int)Ability::SHIELD : (int)Ability::JETPACK;
					check(own == mine && opp == theirs, "both picks come back, the own one first");
					picked = true;
					break;
				}
				case ID_GAME_UPDATE:
				{
					unsigned time = 0;
					stream.Read(time);
					auto in = createGenericReader(&stream);
					in->generic<DuelMatchState>(state);
					++updates;
					ownScore = state.getScore(mySide);
					oppScore = state.getScore(mySide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER);
					maxTempo = std::max(maxTempo, state.flow.tempo);
					if (state.rally.phase != Serve::NONE)
						++servesSeen;
					if (powerTapAt && !powerUsed && (state.abilities.slotActive(mySide, 0) || state.abilities.cooldownLeft(mySide, 0) > 0.f))
					{
						powerUsed = true;
						std::cout << "  the power went off " << (SDL_GetTicks() - powerTapAt) << " ms after the tap\n";
					}
					break;
				}
				case ID_SERVER_SET:
				{
					unsigned char own = 0, opp = 0, toWin = 0;
					int a = 0, b = 0;
					stream.Read(own);
					stream.Read(opp);
					stream.Read(toWin);
					stream.Read(a);
					stream.Read(b);
					++setPackets;
					lastOwnSets = own;
					lastOppSets = opp;
					setsToWin = toWin;
					std::cout << "  set over " << a << ":" << b << ", sets " << int(own) << ":" << int(opp) << "\n";
					break;
				}
				case ID_WIN_NOTIFICATION:
				{
					int winner = NO_PLAYER;
					stream.Read(winner);
					won = true;
					iWon = winner == mySide;
					std::cout << "  match over: " << (iWon ? "won" : "lost") << "\n";
					break;
				}
				default:
					if (std::getenv("BV_VERBOSE"))
						std::cout << "  packet " << id << " (" << packet->length << " bytes)\n";
					break;
				}
			}

			// the bot: under the ball on its own half, a jump when it is close;
			// the power tapped when the ball is in play and it is ready, again every
			// second until it goes off (refused on the serve, before the reception)
			const unsigned now = SDL_GetTicks();
			if (picked && now - lastInput >= 10)
			{
				lastInput = now;
				const Vector2 ball = state.getBallPosition();
				const Vector2 blob = state.getBlobPosition(mySide);
				const float home = mySide == LEFT_PLAYER ? 200.f : 600.f;
				const bool ballMine = mySide == LEFT_PLAYER ? ball.x < 400.f : ball.x > 400.f;
				const float goal = ballMine ? ball.x + (mySide == LEFT_PLAYER ? -18.f : 18.f) : home;
				const bool left = blob.x > goal + 8.f, right = blob.x < goal - 8.f;
				// serving (advanced serve): hold jump a moment, then let go
				const bool serving = state.rally.phase != Serve::NONE && state.rally.server == mySide;
				const bool jump = serving ? (now / 400) % 2 == 0 : (ballMine && std::fabs(ball.x - blob.x) < 60.f && ball.y > 250.f);
				uint8_t power = 0;
				if (!powerUsed && (!powerTapAt || now - powerTapAt > 1000) && state.getBallActive() && !serving && state.abilities.ready(mySide, 0) && updates > 400)
				{
					power = 1;
					powerTapAt = now;
					std::cout << "  power tapped (update " << updates << ")\n";
				}
				PlayerInputAbs input(left, right, jump, power);
				// the server reads them as the client's own side; mirrored for the right one like the game does
				RakNet::BitStream in;
				in.Write((unsigned char)ID_INPUT_UPDATE);
				in.Write(now);
				input.writeTo(in);
				client.Send(&in, HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 0);
			}
			if (now - lastLog > 5000)
			{
				lastLog = now;
				std::cout << "  ... " << (now - start) / 1000 << " s: score " << ownScore << ":" << oppScore
				          << ", sets " << lastOwnSets << ":" << lastOppSets << ", tempo " << maxTempo
				          << ", " << updates << " updates, power " << (int)state.abilities.ability(mySide, 0) << " ready " << state.abilities.ready(mySide, 0) << " ball " << state.getBallActive() << std::endl;
			}
			SDL_Delay(2);
		}

		check(accepted, "the server accepts the connection");
		check(inLobby, "the lobby status arrives");
		check(opener ? gameOpened && started : joined, opener ? "the game is opened and started" : "the open game is joined");
		check(rulesAsked && ready, "the game gets ready (rules exchanged)");
		check(settingsOk, "ID_GAME_READY carries the Blobby 3 settings (powers, serve, tempo, sets)");
		check(lookOk, "ID_GAME_READY carries the opponent's look (BlobParts)");
		check(picked, "the powers are confirmed and the match starts");
		check(updates > 100, "game updates stream in");
		check(servesSeen > 0, "the advanced serve runs on the server");
		check(powerUsed, "the power tapped goes off on the server");
		check(won, "the match ends with a winner");
		if (sets > 1)
		{
			check(setsToWin == (sets + 1) / 2, "the sets to win match the best of chosen");
			check(setPackets >= setsToWin && std::max(lastOwnSets, lastOppSets) == setsToWin,
			      "the sets are counted up to the winner's");
			check((lastOwnSets > lastOppSets) == iWon, "the winner is the one with more sets");
		}
		client.Disconnect(50);
	}

int main(int argc, char* argv[])
{
	FileSystem filesys(argv[0]);
	filesys.addToSearchPath(argc > 1 ? argv[1] : "data");

	if (std::getenv("BV_SPREADTMP"))
	{
		// TEMP: where spikes land; how many a blob standing still gets (its best spot)
		auto gap = [](Vector2 b, Vector2 v, float g, float x) {
			float closest = 1e9f; g *= BALL_GRAVITATION;
			for (int t = 0; t < 200 && b.y + BALL_RADIUS < GROUND_PLANE_HEIGHT_MAX; ++t)
			{
				b += Vector2(0, 0.5f * g) + v; v.y += g;
				const Vector2 up(x, GROUND_PLANE_HEIGHT - BLOBBY_UPPER_SPHERE), lo(x, GROUND_PLANE_HEIGHT + BLOBBY_LOWER_SPHERE);
				closest = std::min({closest, (b - up).length() - BLOBBY_UPPER_RADIUS - BALL_RADIUS, (b - lo).length() - BLOBBY_LOWER_RADIUS - BALL_RADIUS});
			}
			return closest;
		};
		for (int kind = 0; kind < 2; ++kind)
		{
			std::vector<std::pair<Vector2, Vector2>> shots; std::vector<float> gs;
			float mn = 1e9f, mx = -1e9f;
			for (int k = 0; k < 60; ++k)
			{
				Vector2 pos, v; float g = 1.f;
				if (kind == 0)
				{
					pos = Vector2(60.f + 3.1f * (k % 9), 150.f + 2.3f * (k % 7));
					const Vector2 touch(9.f + 0.37f * (k % 5), -6.f + 0.41f * (k % 6));
					Serve::Hit hit; hit.lift = 110.f + 3.f * (k % 4); hit.dx = 14.f + (k % 3); hit.runup = 3.f;
					v = DuelMatch::serveShot(LEFT_PLAYER, 0.99f, pos, touch, g, false, hit);
				}
				else
				{
					pos = Vector2(300.f + 4.f * (k % 9), 180.f + 3.f * (k % 7));
					const Vector2 vel(8.f + 0.5f * (k % 5), 6.f + 0.7f * (k % 6));
					const float tx = Serve::spikeTargetX(16.f, 120.f, 2.f, 0, false);
					const auto f = DuelMatch::solveVariedSpike(LEFT_PLAYER, pos, vel.length() * 1.4f, 1.f, tx, Serve::ATTACK_MIN_FLIGHT_STEPS, FieldConfig(), false, pos.x, pos.y, vel.x, vel.y);
					v = f.vel; g = f.gravity;
				}
				const auto res = DuelMatch::simulateSpikeLanding(LEFT_PLAYER, pos, v, g, FieldConfig());
				if (std::getenv("BV_SPREADV"))
					std::printf("  %s %2d: lands %.0f, %d steps, speed %.1f, angle %.0f deg, spin %.2f\n", kind ? "power" : "serve", k,
					            res.landingXPastNet, res.flightSteps, v.length(), std::atan2(v.y, v.x) * 57.3f, g);
				mn = std::min(mn, res.landingXPastNet); mx = std::max(mx, res.landingXPastNet);
				shots.push_back({pos, v}); gs.push_back(g);
			}
			int bestHits = 0; float bestX = 0;
			for (float x = 450.f; x <= 780.f; x += 5.f)
			{
				int hits = 0;
				for (size_t i = 0; i < shots.size(); ++i)
					hits += gap(shots[i].first, shots[i].second, gs[i], x) <= 0.f;
				if (hits > bestHits) { bestHits = hits; bestX = x; }
			}
			std::printf("%s: lands %.0f .. %.0f past the net; standing still the best spot (%.0f px past the net) gets %d/%zu\n",
			            kind == 0 ? "jump serve" : "power", mn, mx, bestX - NET_POSITION_X, bestHits, shots.size());
		}
		return 0;
	}

	if (std::getenv("BV_TUTORIAL"))
	{
		testTutorial();
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}

	if (const char* target = std::getenv("BV_SERVERMATCH"))
	{
		testServerMatch(target);
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}

	if (const char* target = std::getenv("BV_SERVER"))
	{
		testServer(target);
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}

	if (const char* dir = std::getenv("BV_BACKUP"))
	{
		testBackup(dir);
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}

	if (std::getenv("BV_TEAM"))
	{
		testBotNinja();
		if (std::getenv("BV_MATEFIRST"))
			testBotMateFirst();
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}
	if (const char* pair = std::getenv("BV_LANPAIR"))
	{
		testLanPair(pair);
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}
	if (std::getenv("BV_LAN"))
	{
		testLanLoopback();
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}
	if (std::getenv("BV_RESPOND"))
	{
		testBotsRespond();
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}
	if (std::getenv("BV_POWERS"))
	{
		testHeavyBall();
		testHeavyBallBlock();
		testSuperBlob();
		testNinjaRunUpSet();
		testNinjaStandingSet();
		testBlockedSpikeIsPlayable();
		testExtraTouches();
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}
	if (std::getenv("BV_SERVE"))
	{
		testServe();
		std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
		return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
	}
	if (!std::getenv("BV_BOT"))
	{
		testStateRoundTrip();
		testLanRollback();
		testJetpack();
		testPowerShot();
		testBreakableWall();
		testShrinkGlimpse();
		testJetpackExhaust();
		testExtraTouches();
		testOrbs();
		testHeavyBall();
		testHeavyBallBlock();
		testSuperBlob();
		testNinjaRunUpSet();
		testNinjaStandingSet();
		testBlockedSpikeIsPlayable();
		testShieldUnderJump();
		testTempo();
		testNinja();
	}
	testBots();
	testBotNinja();
	testBotsRespond();

	std::cout << "\n" << gChecks - gFails << "/" << gChecks << " checks passed\n";
	return gFails ? EXIT_FAILURE : EXIT_SUCCESS;
}
