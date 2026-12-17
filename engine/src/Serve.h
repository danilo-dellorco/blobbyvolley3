/*=============================================================================
Blobby Volley 2 - advanced serve (Blobby Volley Enhanced, experimental)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

/*! \brief Advanced serve (config "advanced_serve_beta", BATTUTA_SYSTEM_DESIGN.md).

	The server holds the ball on its head (HOLD) while an arrow swings from
	behind to ahead of it: the direction of the toss. Pressing jump fixes it;
	while jump is held (CHARGE) the gauge around the ball swings 0 -> 1 -> 0:
	releasing it is the toss, as high as the gauge says, leaning as the arrow
	said (tossVelocity). The ball must go over the net with ONE touch of the
	server. A second touch of the server or the ball on the ground in its half
	is a service fault. That touch is the classic blobby hit: the gauge only
	chooses how high the toss goes (time to run and jump, and where to meet
	it), the touch is the game's own physics. The ends of the gauge are the perfect float (the lowest toss)
	and the perfect spike (the highest). The arrow's last stretch ahead is the
	underhand serve: no toss, charged the same way (LOCK: jump held) and let
	go, a safe lob from the hands, higher and longer with the gauge; at the
	top of the gauge it is the skyball (underhandShot).

	Everything is counted in game steps, so bots, replays of the final point and
	the physics see the same gauge.
*/
namespace Serve
{
	constexpr const char* CONFIG = "advanced_serve_beta";
	constexpr const char* CONFIG_HIDE_OPPONENT = "hide_opponent_serve";

	/// HOLD: the arrow swings; CHARGE: jump held, the gauge swings; LOCK: the
	/// underhand serve about to go; TOSS: the ball in the air until it is over
	enum Phase { NONE = 0, HOLD, LOCK, TOSS, CHARGE };
	enum Type { FLOAT = 0, NORMAL, SPIKE };

	constexpr int GAUGE_PERIOD = 82;      ///< steps of a full swing 0 -> 1 -> 0 (1.1 s at 75 fps)
	constexpr int LOCK_STEPS = 15;        ///< freeze after the lock (0.2 s)
	constexpr int AUTO_LOCK = 750;        ///< no lock for 10 s: locked at 0.5
	constexpr int COUNTDOWN = 225;        ///< the last 3 s are counted down on screen
	constexpr float PERFECT = 0.025f;     ///< width of the perfect bands at both ends (about 2 steps)

	/// the ball in the hands: beside the blob, held low between the lowered
	/// arms (ahead of the blob centre, towards the net) ...
	constexpr float HOLD_FORWARD = 58.f;
	constexpr float HOLD_LIFT = 2.f;      ///< ... about at the height of its centre
	/// the toss leaves from the hands but is aimed as if from just ahead of
	/// the head (where the server meets it standing): this far ahead of the blob
	constexpr float TOSS_FROM = 22.f;
	/// the serve line: the left server stays at x <= 110 (well back in its
	/// half) while holding, and after the toss on the ground too. It
	/// crosses it only in a jump, and lands beyond it without having hit the
	/// ball: service fault
	constexpr float ZONE_NET = 110.f;
	/// the receiver's jump until its first touch of the serve: a little more
	/// than half the height (jump speed x 0.74): enough to dig and set, not to
	/// smash or block the serve
	constexpr float RECEIVE_JUMP = 0.70f;
	/// RECEIVE_JUMP only applies from here on, forward of the receiver's own
	/// back wall (0 = the wall, 1 = the net): a full jump is ballistic (the
	/// launch speed is locked in when it starts, from the jump factor at that
	/// moment), so a jump merely STARTED just inside the free zone can still
	/// drift forward past it while airborne and block/smash there at full
	/// height; keep this well below half the half-court so that drift can't
	/// reach the net
	constexpr float RECEIVE_JUMP_ZONE = 0.25f;
	constexpr float TOSS_VY = -13.6f;     ///< straight up, high: top at about y = 60 (time to jump)
	constexpr int TOSS_IGNORE = 3;        ///< the ball leaves the hands without touching it ...
	/// ... and while it still rises below the top of the server's head (it
	/// goes up past the head: the server cannot hit it from below at once)
	inline bool tossPassing(float ballY, float ballVy, float headTop)
	{
		return ballVy < 0.f && ballY + 31.5f > headTop - 2.f;   // (31.5: BALL_RADIUS)
	}
	/// the strength of a serve touch never goes past this (x the normal hit):
	/// the gauge, the toss, the run-up and the jump are small bonuses, never a
	/// rocket from a header
	constexpr float SPEED_CAP = 1.30f;
	/// a serve that would land too quickly is slowed a little, never below
	/// this: a ball grazed off the body does not stop in the air
	constexpr float SPEED_FLOOR = 0.90f;

	// The perfect float (knuckleball serve):
	// A serve with zero spin that leaves driven and clean and flies its plain
	// line (the one the eye expects), carries a little above it just before it
	// dies, then stalls past the net and drops dead, suddenly.
	constexpr float FLOAT_LIFT = 0.11f;          ///< radians upwards at the touch (down from 0.18 for flatter trajectory)
	constexpr float FLOAT_TOP = 50.f;            ///< it never climbs above this (stays on screen)
	constexpr float FLOAT_BREAK_TOP = 80.f;      ///< and breaks only below this (in sight) or falling
	constexpr float FLOAT_BREAK_LAST = 240.f;    ///< at the latest this far past the net (safety limit)
	constexpr float FLOAT_SPEED = 0.98f;         ///< its speed x the normal hit (fast, driven trajectory)
	constexpr float FLOAT_PACE_MAX = 7.0f;       ///< max horizontal pace (px a step)
	constexpr float FLOAT_GROUND_SPEED = 12.5f;  ///< met from the ground: a flat ball at this speed...
	constexpr float FLOAT_GROUND_CLEAR = 10.f;   ///< ... on the lowest line clearing the net by this much

	constexpr float FLOAT_BASE_GRAVITY = 0.72f;  ///< gravity multiplier of the flight before the break
	// where it dies: FLOAT_BREAK_AT +- FLOAT_BREAK_VAR px past the net (serveRand),
	// never under FLOAT_BREAK_MIN, always FLOAT_BREAK_BEFORE px before where it
	// would come down by itself and never past FLOAT_BREAK_CAP
	constexpr float FLOAT_BREAK_AT = 65.f;
	constexpr float FLOAT_BREAK_VAR = 55.f;
	constexpr float FLOAT_BREAK_MIN = 10.f;
	constexpr float FLOAT_BREAK_BEFORE = 60.f;
	constexpr float FLOAT_BREAK_CAP = 215.f;
	// the hang: up to FLOAT_HANG px above its line, rising in FLOAT_HANG_RISE
	// steps from FLOAT_HANG_LEAD steps before the break (it seems to go deep)
	constexpr float FLOAT_HANG = 7.f;
	constexpr float FLOAT_HANG_LEAD = 14.f;
	constexpr float FLOAT_HANG_RISE = 10.f;
	// the dead: a small push down, then in FLOAT_BREAK_STEPS steps the gravity
	// goes up to FLOAT_DROP_GRAVITY and the pace is braked to FLOAT_BREAK_DRAG_X
	// a step, then FLOAT_POST_DRAG_X a step until anything touches it
	constexpr float FLOAT_BREAK_KICK = 0.2f;
	constexpr int FLOAT_BREAK_STEPS = 2;
	constexpr float FLOAT_DROP_GRAVITY = 2.1f;
	constexpr float FLOAT_FALL_MAX = 13.f;       ///< px a step at most while it drops dead
	constexpr float FLOAT_BREAK_DRAG_X = 0.8f;
	constexpr float FLOAT_POST_DRAG_X = 0.958f;

	/// a number 0 .. 1 for the serve \p id and the draw \p k (the same in a replay)
	inline float serveRand(int id, unsigned k)
	{
		unsigned h = (unsigned)id * 2654435761u + k * 40503u;
		h ^= h >> 13;
		h *= 0x5bd1e995u;
		h ^= h >> 15;
		return (h % 10007u) / 10007.f;
	}

	// the perfect spike: the hit is turned down like a real smash, as far as
	// the ball still clears the net and lands in (at most SPIKE_TILT radians)
	constexpr float SPIKE_TILT = 1.0f;
	constexpr int SPIKE_MIN_FLIGHT = 20;        ///< a perfect spike may be quicker (0.27 s): a real smash
	constexpr float SPIKE_SPEED = 1.30f;        ///< legacy fallback punch (x the normal hit)
	constexpr float SPIKE_SPEED_MIN = 1.15f;    ///< min serveFactor desired multiplier for spike
	constexpr float SPIKE_SPEED_MAX = 1.30f;    ///< max serveFactor desired multiplier for spike

	// Super Spike & Attack Best-Fit Solver tuning constants:
	constexpr float SPIKE_MIN_X_LOW = 160.0f;       ///< min landing distance past net for low jumps (serve)
	constexpr float SPIKE_MIN_X_HIGH = 95.0f;       ///< min landing distance past net for high jumps (serve)
	constexpr float ATTACK_MIN_X_LOW = 130.0f;      ///< min landing distance past net for low jumps (power shot / smash)
	constexpr float ATTACK_MIN_X_HIGH = 65.0f;      ///< min landing distance past net for high jumps (power shot / smash)
	constexpr int SPIKE_MIN_FLIGHT_STEPS = 24;      ///< min defensible flight steps for jump serve spike (~0.32s)
	constexpr int ATTACK_MIN_FLIGHT_STEPS = 25;     ///< min defensible flight steps for attack power shot / smash (~0.33s)
	constexpr float SPIKE_SPEED_PENALTY = 100.0f;   ///< cost penalty per unit of (1.0 - kRatio) to strongly preserve pace
	constexpr float SPIKE_SERVE_SPEED_PENALTY = 400.0f;   ///< the same for the jump serve: its pace matters most
	constexpr float SPIKE_INPUT_BIAS = 35.0f;       ///< +/- px target bias from directional input (forward: short, back: deep)

	// the skyball: the underhand serve charged to the top of the gauge (no
	// jump, no toss: from the hands). The ball goes far above the screen (only
	// the marker on top shows where it is) and comes down almost straight, as
	// far from the hands as the arrow leaned (SKY_PER_RAD)
	constexpr float SKY_TOP = -960.f;           ///< top of the flight (the screen starts at y = 0): about 20 m
	/// coming down the air holds it (a real skyball falls fast with sharp plunge,
	/// its fall speed held at SKY_FALL_MAX for exciting read and defense):
	constexpr float SKY_FALL_MAX = 22.5f;
	/// steps of a skyball's flight from height \p y with speed \p vy (gravity
	/// \p g per step) until it is down at \p ground: the physics' integration
	/// (y += vy + g/2, vy += g) with the fall held at SKY_FALL_MAX
	inline int skyFlightSteps(float y, float vy, float g, float ground)
	{
		int t = 0;
		while (y < ground && t < 2000)
		{
			y += vy + 0.5f * g;
			vy = std::min(vy + g, SKY_FALL_MAX);
			++t;
		}
		return std::max(1, t);
	}
	/// how far it goes (px from the hands) for each radian the arrow leans
	/// ahead: a little lean is a long way (an arrow step, 1.8 degrees, is
	/// about 45 px); behind, it comes down in the own half. The air moves it
	/// SKY_DRIFT more or less, different every serve. The back wall stays in
	/// play: a long one hits it high up and comes back down in the receiver's
	/// half; far too long, it comes back over the net (serveFlightCheck)
	constexpr float SKY_PER_RAD = 1400.f;
	constexpr float SKY_DRIFT = 25.f;
	constexpr float SKY_BACK = 170.f;           ///< a skyball too long comes back down this far into the server's half

	// the arrow (HOLD): from behind (-1) to ahead (1), starting straight up.
	// Jump fixes it for the toss (its lean); back + jump fixes it for the
	// underhand serve (the direction the ball leaves the hands in)
	constexpr int AIM_PERIOD = 120;      ///< steps of a full swing back -> ahead -> back (1.6 s)
	constexpr float ARROW_ARC = 0.95f;   ///< radians from straight up at the arrow's ends (aim -1 / 1)
	// the underhand serve, charged like the toss (LOCK: jump held), let go:
	// the server swings the ball down and back, a breath, then forward and up
	// from below: 0.43 s (UNDER_WIND_STEPS) from the release to the touch
	// (half a second felt a little slow), a second for the skyball (a blow
	// charged to the top)
	constexpr int UNDER_WIND_STEPS = 32;
	constexpr int SKY_WIND_STEPS = 75;
	/// where the ball is in the swing \p p (0 = the release .. 1 = the
	/// touch): its offset from the blob centre, \p fwd towards the net,
	/// \p down below it
	inline void swing(float p, bool sky, float& fwd, float& down)
	{
		const float holdF = HOLD_FORWARD, holdD = -HOLD_LIFT;
		const float backF = sky ? -4.f : 18.f, backD = 11.f;    // down and back, against the body
		const float hitF = 24.f, hitD = 4.f;                    // the touch, low in front of the belly (UNDER_HIT_*)
		const float back = sky ? 0.30f : 0.40f;                 // the back swing ...
		const float fwdAt = sky ? 0.86f : 0.80f;                // ... the breath, the forward swing
		const float sink = sky ? 6.f : 2.f;                     // the breath: drawn back a little more
		auto ease = [](float x) { x = std::max(0.f, std::min(1.f, x)); return x * x * (3.f - 2.f * x); };
		if (p < back)
		{
			const float e = ease(p / back);
			fwd = holdF + (backF - holdF) * e;
			down = holdD + (backD - holdD) * e;
		}
		else if (p < fwdAt)
		{
			const float e = ease((p - back) / (fwdAt - back));
			fwd = backF - sink * e;
			down = backD;
		}
		else
		{
			// the forward swing, faster and faster
			float x = (p - fwdAt) / (1.f - fwdAt);
			x = std::max(0.f, std::min(1.f, x));
			const float e = x * x;
			const float f0 = backF - sink;
			fwd = f0 + (hitF - f0) * e;
			down = backD + (hitD - backD) * e;
		}
	}
	/// the underhand serve: a soft ball from the hands in the arrow's
	/// direction, as fast as the gauge says. No help: it gets over only with
	/// the right lean and strength (just over the net); too soft, too steep or
	/// too flat is the net or the own court
	constexpr float UNDER_SPEED_LOW = 11.f;    ///< (a quarter of the gauge never gets over; half of it only with the right arc)
	constexpr float UNDER_SPEED_HIGH = 16.f;
	constexpr float UNDER_HIT_FWD = 24.f;    ///< the touch: this far ahead of the blob centre ...
	constexpr float UNDER_HIT_DOWN = 4.f;    ///< ... and this far below it
	constexpr int AUTO_RELEASE = 3 * 82; ///< CHARGE held this long: released by itself
	// the toss: its height from the gauge, its lean from the arrow
	/// px it rises at the bottom of the gauge (from the hands, low beside the blob) ...
	constexpr float TOSS_LOW = 150.f + 68.f;
	constexpr float TOSS_HIGH = 330.f + 68.f;   ///< ... at the top (it tops out at about y = 55)
	constexpr float TOSS_LEAN = 2.3f;          ///< px a step sideways at the full backward lean
	constexpr float TOSS_AHEAD_LEAN = 2.8f;    ///< px a step sideways at normal forward lean
	constexpr float TOSS_SAFE_AIM = 0.38f;     ///< max safe forward aim for a jump serve (lands at x ~ 230)
	constexpr float TOSS_BAD_RAMP = 1.6f;      ///< acceleration for excessive aim that drives toss directly into/over the net
	constexpr float TOSS_BACK_MIN = 45.f;      ///< it comes down at least this far from the own back wall...
	constexpr float TOSS_AHEAD_MAX = 520.f;    ///< forward bounds past the net

	/// the arrow after \p step steps of HOLD: -1 behind .. 1 ahead, straight up at the start
	inline float aim(int step)
	{
		const int n = ((step % AIM_PERIOD) + AIM_PERIOD + AIM_PERIOD / 4) % AIM_PERIOD;
		const float f = n / float(AIM_PERIOD);
		return -1.f + 2.f * (1.f - std::fabs(1.f - 2.f * f));
	}
	/// the lean of the toss for an arrow: -1 .. 1
	inline float lean(float aim) { return std::max(-1.f, std::min(1.f, aim)); }
	/// how far the toss rises for the gauge \p power
	inline float tossHeight(float power)
	{
		return TOSS_LOW + (TOSS_HIGH - TOSS_LOW) * std::max(0.f, std::min(1.f, power));
	}

	/// what the server put into its touch (the physics of the moment)
	struct Hit
	{
		float fall = 8.f;    ///< how fast the toss was coming down (px a step; a high toss falls faster)
		float runup = 0.f;   ///< the blob's speed towards the net (BLOBBY_SPEED walking)
		float lift = 0.f;    ///< the blob's height above the ground (a jump)
		float dx = 16.f;     ///< (ballPos.x - blobPos.x) * dir: distance of impact ahead of blob (px)
		int inputDir = 0;    ///< -1 away from net, 0 neutral, +1 towards net
	};

	/// Translates how the player strikes the ball (impact dx, jump lift, input direction)
	/// into a target landing distance in px beyond the net in the opponent's court.
	inline float spikeTargetX(float dx, float lift, float runup, int inputDir, bool isServe)
	{
		(void)runup;
		auto clamp01 = [](float v) { return std::max(0.f, std::min(1.f, v)); };
		const float dxNorm = std::max(-0.5f, std::min(1.0f, dx / 32.0f));
		const float liftNorm = clamp01(lift / 150.0f);

		const float courtHalf = 400.0f; // NET_POSITION_X
		const float minX = isServe
			? (SPIKE_MIN_X_LOW + (SPIKE_MIN_X_HIGH - SPIKE_MIN_X_LOW) * liftNorm)
			: (ATTACK_MIN_X_LOW + (ATTACK_MIN_X_HIGH - ATTACK_MIN_X_LOW) * liftNorm);
		const float maxX = isServe ? (courtHalf - 30.0f) : (courtHalf - 25.0f);

		const float depthT = clamp01(0.65f - 0.65f * dxNorm);
		float targetX = minX + (maxX - minX) * depthT;

		if (inputDir > 0)
			targetX -= SPIKE_INPUT_BIAS; // pressing forward (towards net) -> shorter shot
		else if (inputDir < 0)
			targetX += SPIKE_INPUT_BIAS; // pressing backward (away from net) -> deeper shot

		return std::max(minX, std::min(maxX, targetX));
	}
	/// the landing of a spike (power shot, clone smash, jump serve) moves at
	/// random up to SPIKE_LAND_SPREAD (about a blob and a half)
	/// either way along the court: the defender reads the flight and moves
	/// (no short lob under the net: unplayable)
	constexpr float SPIKE_LAND_SPREAD = 100.0f;

	/// where a spike lands, px past the net, from where its plain flight
	/// lands (\p plainX). The "chance" is a hash of the touch (\p a..d: the
	/// ball's position and speed at it), not a random generator: the same
	/// touch lands in the same place, so every LAN peer, a replay and the
	/// bots' predictions agree
	inline float spikeVariedTarget(float plainX, bool isServe, float a, float b, float c, float d)
	{
		uint32_t h = 2166136261u;
		for (float f : {a, b, c, d})
		{
			uint32_t bits;
			std::memcpy(&bits, &f, sizeof bits);
			h = (h ^ bits) * 16777619u;
			h ^= h >> 15;
		}
		auto mix = [](uint32_t x) { x *= 0x2c1b3c6du; x ^= x >> 12; x *= 0x297a2d39u; x ^= x >> 15; return x; };
		h = mix(h);
		const float u = (h & 0xffffffu) / float(0xffffff);   // 0 .. 1
		const float off = (2.f * u - 1.f) * SPIKE_LAND_SPREAD;
		const float lo = isServe ? 80.f : 45.f;               // never right on the net
		const float hi = isServe ? 400.f - 30.f : 400.f - 25.f;   // as spikeTargetX: short of the back wall
		float t = plainX + off;
		if (t < lo || t > hi)
			t = plainX - off;   // against a limit: the other side, so the spread stays as wide
		return std::max(lo, std::min(hi, t));
	}
	/// the gauge while jump is held (CHARGE), \p step steps after the press: it
	/// starts in the middle, goes up to the spike, down to the float and back:
	/// a quick press and release is a middle toss, never a perfect one by chance
	inline float charge(int step)
	{
		const float f = std::fmod(step / float(GAUGE_PERIOD) + 0.25f, 1.f);
		return 1.f - std::fabs(1.f - 2.f * f);
	}

	/// gauge after \p step steps of HOLD: linear triangle wave 0 -> 1 -> 0
	inline float gauge(int step)
	{
		const int n = ((step % GAUGE_PERIOD) + GAUGE_PERIOD) % GAUGE_PERIOD;
		const float f = n / float(GAUGE_PERIOD);
		return 1.f - std::fabs(1.f - 2.f * f);
	}

	inline Type type(float power)
	{
		if (power <= PERFECT)
			return FLOAT;
		if (power >= 1.f - PERFECT)
			return SPIKE;
		return NORMAL;
	}

	/// 0 at the low end of the gauge .. 1 at the high end, linear between the perfect bands
	inline float level(float power)
	{
		return std::max(0.f, std::min(1.f, (power - PERFECT) / (1.f - 2.f * PERFECT)));
	}

	/// the underhand serve let go at \p power is the skyball (the spike band)
	inline bool underSky(float power) { return power >= 1.f - PERFECT; }

	/// ball gravity of the serve's flight (1 = normal): a float drifts, a spike dives
	inline float gravity(float power)
	{
		switch (type(power))
		{
		case FLOAT: return FLOAT_BASE_GRAVITY;   // base gravity (0.72f) during float flight
		case SPIKE: return 1.10f;
		default: return 1.f;
		}
	}
}
