/*=============================================================================
Blobby Volley 3 - the tutorial: the basics, one task at a time (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Tutorial.h"

#include <cmath>
#include <string>

#include "DuelMatch.h"
#include "GameConstants.h"
#include "MatchEvents.h"
#include "Serve.h"
#include "UserConfig.h"

namespace Tutorial
{
	namespace
	{
		/* The balls of the launcher (left player). Each one was searched with a
		   replica of the physics (doc/PHYSICS.md, section 14) for the widest
		   window of the shot, waiting on the mark:
		   - LOB: lands at 175; standing still at 165-195 the head sends it over
		   - BACK_WALL: a high lob over the player (the arrow above the screen
		     shows it); from 275-295 a jump 0.25 s wide hits it backwards
		   - CORNER: off the back wall into the corner; from 95-110, walking
		     into the wall (or standing), 3-5 contacts squeeze it over
		   - BLOCK: a smash at -20 deg from high near the net; on 300-345 any
		     held jump from 0.5 s before the launch to 0.2 s after blocks it
		   - DEAD_BALL: rises along the pole; launched by the jump of a blob
		     standing still against the net (360), the lower body meets it on
		     the net top: dead just past the net in under 30 steps
		   - SMASH: a set falling near the net; from 300, a jump 0.3 s wide
		     meets it with the lower body: -16 .. +10 deg, over in 40-60 steps */
		const Feed NO_FEED = {-1.f, 0.f, 0.f, 0.f, false, -1.f};
		const Feed LOB_FEED = {600.f, 200.f, -5.f, -9.f, false, 180.f};
		const Feed BACK_FEED = {520.f, 100.f, -3.f, -12.f, false, 285.f};
		const Feed CORNER_FEED = {520.f, 100.f, -6.f, -8.f, false, 100.f};
		const Feed BLOCK_FEED = {600.f, 120.f, -12.331f, 4.488f, false, 315.f};   // 13.12 at -20 deg
		const Feed DEAD_FEED = {482.f, 326.f, -2.f, -7.f, true, 360.f};
		const Feed SMASH_FEED = {600.f, 200.f, -4.f, -8.f, false, 300.f};

		const Info LESSONS[COUNT] = {
			// the basics
			{"move", "move", "walk to the yellow mark", nullptr, 3, BASICS, Mode::FREE, false, false, false, false, NO_FEED},
			{"jump", "jumping", "jump: 3 times", "hold jump to fly high, tap it for a short hop",
			 3, BASICS, Mode::FREE, false, false, false, false, NO_FEED},
			{"hit", "over the net", "send the ball over the net", nullptr, 3, BASICS, Mode::FREE, false, false, false, false, NO_FEED},
			{"pass", "pass to yourself", "touch it twice, then send it over",
			 "the ball right above your head goes straight up: play it again",
			 2, BASICS, Mode::FREE, false, false, false, false, NO_FEED},
			{"classic_serve", "classic serve", "serve the floating ball over the net",
			 "stand a little behind it and jump: the further back you are, the flatter it flies",
			 3, BASICS, Mode::SERVE, false, false, false, false, NO_FEED},
			// the physics
			{"lob", "the angle of the hit", "from the ground, send the ball over the net",
			 "every hit has the same speed: the ball leaves straight away from the centre of your body. wait on the mark and do not jump",
			 3, PHYSICS, Mode::FREE, false, false, false, false, LOB_FEED},
			{"backwall", "off your back wall", "hit the ball backwards: off your wall, over the net",
			 "the ball flies over you: jump and meet it behind your head. the wall mirrors the shot forwards",
			 2, PHYSICS, Mode::FREE, false, false, false, false, BACK_FEED},
			{"corner", "the corner squeeze", "send the ball out of the corner without jumping",
			 "wait on the mark. when the ball drops into the corner, walk into your wall: squeezed between you and the wall, it pops over the net",
			 2, PHYSICS, Mode::FREE, false, false, false, false, CORNER_FEED},
			{"block", "block", "block the smash back over the net",
			 "stay on the mark, a little back from the net. jump early and hold: be up before the ball arrives",
			 2, PHYSICS, Mode::FREE, false, false, false, false, BLOCK_FEED},
			{"deadball", "challenge: the dead ball", "drop the ball dead just past the net",
			 "push against the net and stop. the ball starts with your jump: hold it, and let the ball hit the bottom of your body on top of the net",
			 1, PHYSICS, Mode::FREE, false, false, false, true, DEAD_FEED},
			// advanced and new
			{"smash", "smash", "smash a flat, fast ball over the net",
			 "jump from the mark and meet the ball with the bottom of your body: it leaves flat or down, the fastest shot there is",
			 3, ADVANCED, Mode::FREE, false, false, false, false, SMASH_FEED},
			{"tempo", "rising tempo", "raise the tempo to level 2",
			 "smashes and returns at once speed the ball up, more touches slow it down. the pips at the top show the level",
			 1, ADVANCED, Mode::FREE, false, false, true, false, NO_FEED},
			{"power", "powers", "tap the power button to use your power", nullptr,
			 1, ADVANCED, Mode::FREE, false, true, false, false, NO_FEED},
			{"serve", "serve", "jump fixes the arrow, hold to charge, hit the toss over", nullptr,
			 2, ADVANCED, Mode::SERVE, true, false, false, false, NO_FEED},
			{"float", "perfect float", "serve a perfect float",
			 "hold jump to charge and let go with the gauge at the very bottom: the ball sways, then dives",
			 1, ADVANCED, Mode::SERVE, true, false, false, false, NO_FEED},
			{"spike", "perfect spike", "serve a perfect spike",
			 "hold jump to charge and let go with the gauge at the very top: a fast serve down into the court",
			 1, ADVANCED, Mode::SERVE, true, false, false, false, NO_FEED},
			{"underhand", "underhand serve", "green button, then serve from below over the net", nullptr,
			 2, ADVANCED, Mode::SERVE, true, false, false, false, NO_FEED},
			{"skyball", "skyball", "serve a skyball",
			 "green button, then let go with the gauge at the very top: the ball goes up into the sky and drops almost straight",
			 1, ADVANCED, Mode::SERVE, true, false, false, false, NO_FEED},
			{"receive", "receive", "send the bot's serve back over the net", nullptr,
			 3, ADVANCED, Mode::RECEIVE, true, false, false, false, NO_FEED},
		};

		const SectionInfo SECTIONS_INFO[SECTIONS] = {
			{"the basics", "move, jump, hit, serve", MOVE, CLASSIC_SERVE},
			{"the physics", "every shot: the angle, the walls, the block", LOB, DEAD_BALL},
			{"advanced and new", "smash, rising tempo, powers, every serve", SMASH, RECEIVE},
		};

		/// the spots of the MOVE lesson, from the left back wall
		const float MOVE_SPOTS[] = {90.f, 330.f, 200.f};

		/// the kind of a serve of mine on its way (mServeKind)
		enum { SERVE_NONE = 0, SERVE_TOSS, SERVE_UNDER, SERVE_FLOAT, SERVE_SPIKE, SERVE_SKY };

		/// the dead ball: down at most this far past the net, this soon after the hit
		const float DEAD_PAST = 140.f;
		const int DEAD_STEPS = 30;

		std::string key(int lesson) { return std::string("tutorial_") + LESSONS[lesson].id; }
	}

	const Info& info(int lesson)
	{
		return LESSONS[lesson < 0 || lesson >= COUNT ? 0 : lesson];
	}

	bool hasFeed(int lesson)
	{
		return info(lesson).feed.x >= 0.f;
	}

	const SectionInfo& section(int s)
	{
		return SECTIONS_INFO[s < 0 || s >= SECTIONS ? 0 : s];
	}

	bool learned(int lesson)
	{
		UserConfig config;
		config.loadFile("config.xml");
		return config.getBool(key(lesson), false);
	}

	void setLearned(int lesson)
	{
		UserConfig config;
		config.loadFile("config.xml");
		config.setBool(key(lesson), true);
		config.saveFile("config.xml");
	}

	int learnedCount()
	{
		UserConfig config;
		config.loadFile("config.xml");
		int n = 0;
		for (int i = 0; i < COUNT; ++i)
			n += !LESSONS[i].optional && config.getBool(key(i), false) ? 1 : 0;
		return n;
	}

	bool allLearned()
	{
		UserConfig config;
		config.loadFile("config.xml");
		for (int i = 0; i < COUNT; ++i)
			if (!config.getBool(key(i), false))
				return false;
		return true;
	}

	int requiredCount()
	{
		int n = 0;
		for (int i = 0; i < COUNT; ++i)
			n += LESSONS[i].optional ? 0 : 1;
		return n;
	}

	Coach::Coach(int lesson, PlayerSide me) : mLesson(lesson), mMe(me)
	{
	}

	float Coach::marker() const
	{
		if (done())
			return -1.f;
		float x = -1.f;
		if (mLesson == MOVE)
			x = MOVE_SPOTS[mCount % 3];
		else if (hasFeed(mLesson))
			x = info(mLesson).feed.mark;
		if (x < 0.f)
			return x;
		return mMe == LEFT_PLAYER ? x : RIGHT_PLANE - x;
	}

	void Coach::count()
	{
		if (!done())
			++mCount;
	}

	void Coach::newBall()
	{
		mServeKind = SERVE_NONE;
		mUnderLocked = false;
		mReceiving = false;
		mLastToucher = NO_PLAYER;
		mContacts = 0;
		mAllGrounded = true;
		mWallAfterContact = false;
		mSqueeze = false;
		mOverNet = false;
	}

	void Coach::step(const DuelMatch& match)
	{
		if (done())
			return;
		++mStep;
		const PlayerSide other = mMe == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		const float dir = mMe == LEFT_PLAYER ? 1.f : -1.f;
		const Vector2 blob = match.getBlobPosition(mMe);
		const bool grounded = blob.y >= GROUND_PLANE_HEIGHT - 2.f;
		// the ball was waiting (the classic serve, the launcher) before this step
		const bool wasRunning = mWasRunning;
		mWasRunning = match.getBallActive();

		switch (mLesson)
		{
		case MOVE:
			if (grounded && std::fabs(blob.x - marker()) < 14.f)
				count();
			break;
		case JUMP:
			if (mGrounded && !grounded)
				count();
			break;
		case TEMPO:
			if (match.tempo() >= 2)
				count();
			break;
		default:
			break;
		}
		mGrounded = grounded;

		bool hit = false;
		for (const MatchEvent& e : match.getEvents())
		{
			switch (e.event)
			{
			case MatchEvent::BALL_HIT_BLOB:
				if (e.side == mMe && !hit)
				{
					// a contact sends several events: the first one of the step
					hit = true;
					mTouchesAtHit = match.getTouches(mMe);
					mHitStep = mStep;
					mHitGrounded = grounded;
					mHitBlobX = blob.x;
					mHitHeight = GROUND_PLANE_HEIGHT - blob.y;
					mHitVel = match.getBallVelocity();
					mHitServe = !wasRunning;
					// the corner squeeze: my back wall between two contacts
					if (mWallAfterContact)
						mSqueeze = true;
					mWallAfterContact = false;
					++mContacts;
					mAllGrounded = mAllGrounded && grounded;
				}
				if (e.side == mMe || e.side == other)
					mLastToucher = e.side;
				if (e.side == other)
				{
					newBall();
					mLastToucher = other;
				}
				break;
			case MatchEvent::BALL_HIT_WALL:
				if (e.side == mMe && mContacts > 0)
					mWallAfterContact = true;
				break;
			case MatchEvent::SERVE_LOCK:
				if (e.side == mMe)
					mUnderLocked = e.intensity < 0.f;
				break;
			case MatchEvent::SERVE_HIT:
				if (e.side == mMe)
				{
					// the toss serve's touch: the locked gauge says which serve it is
					const Serve::Type type = Serve::type(e.intensity);
					mServeKind = mUnderLocked ? SERVE_UNDER
					           : type == Serve::FLOAT ? SERVE_FLOAT : type == Serve::SPIKE ? SERVE_SPIKE : SERVE_TOSS;
					mLastToucher = mMe;
				}
				else if (e.side == other)
					mReceiving = true;
				break;
			case MatchEvent::SERVE_SKYBALL:
				if (e.side == mMe)
					mServeKind = SERVE_SKY;
				break;
			case MatchEvent::ABILITY_USED:
				if (e.side == mMe && mLesson == POWER)
					count();
				break;
			case MatchEvent::BALL_HIT_GROUND:
				// the dead ball: down just past the net, at once (the touch is
				// already over the net: no crossing to wait for)
				if (mLesson == DEAD_BALL && mLastToucher == mMe && mStep - mHitStep <= DEAD_STEPS)
				{
					const float past = (match.getBallPosition().x - NET_POSITION_X) * dir;
					if (past > 0.f && past <= DEAD_PAST)
						count();
				}
				newBall();
				break;
			case MatchEvent::RESET_BALL:
			case MatchEvent::SERVICE_FAULT:
				newBall();
				break;
			default:
				break;
			}
		}

		// the ball over the net from my half: what the last touch was worth
		const float ballX = match.getBallPosition().x;
		const bool crossed = mBallX >= 0.f && (mBallX - NET_POSITION_X) * dir < 0.f && (ballX - NET_POSITION_X) * dir >= 0.f;
		const bool back = mBallX >= 0.f && (mBallX - NET_POSITION_X) * dir >= 0.f && (ballX - NET_POSITION_X) * dir < 0.f;
		mBallX = ballX;
		if (back)
		{
			// back into my half untouched (off the far wall): a new ball for me
			mContacts = 0;
			mAllGrounded = true;
			mWallAfterContact = false;
			mSqueeze = false;
			mOverNet = false;
		}
		if (!crossed || mLastToucher != mMe || !match.getBallActive() || match.getBallDown())
			return;
		mOverNet = true;
		switch (mLesson)
		{
		case HIT_OVER:
			count();
			break;
		case PASS:
			if (mTouchesAtHit >= 2)
				count();
			break;
		case CLASSIC_SERVE:
			if (mHitServe)
				count();
			break;
		case LOB:
			if (mHitGrounded)
				count();
			break;
		case BACK_WALL:
			if (mHitVel.x * dir < 0.f)
				count();
			break;
		case CORNER:
			if (mSqueeze && mAllGrounded)
				count();
			break;
		case BLOCK:
			// up in the air (not a hop into a ball already low), at the net
			if (mHitHeight >= 60.f && mTouchesAtHit == 1 && std::fabs(mHitBlobX - NET_POSITION_X) <= 120.f)
				count();
			break;
		case SMASH:
			// in the air, forwards, flat or down: at most about 12 deg up
			if (!mHitGrounded && mHitVel.x * dir > 4.f && mHitVel.y > -2.8f)
				count();
			break;
		case SERVE:
			if (mServeKind == SERVE_TOSS || mServeKind == SERVE_FLOAT || mServeKind == SERVE_SPIKE)
				count();
			break;
		case FLOAT:
			if (mServeKind == SERVE_FLOAT)
				count();
			break;
		case SPIKE:
			if (mServeKind == SERVE_SPIKE)
				count();
			break;
		case UNDERHAND:
			if (mServeKind == SERVE_UNDER || mServeKind == SERVE_SKY)
				count();
			break;
		case SKYBALL:
			if (mServeKind == SERVE_SKY)
				count();
			break;
		case RECEIVE:
			if (mReceiving)
				count();
			break;
		default:
			break;
		}
		mServeKind = SERVE_NONE;
		mReceiving = false;
	}
}
