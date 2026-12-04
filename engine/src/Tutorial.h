/*=============================================================================
Blobby Volley 3 - the tutorial: the basics, one task at a time (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "Global.h"
#include "Vector.h"

class DuelMatch;

/*! The tutorial (Training -> Tutorial): lessons in three sections, each
	asking for one thing (walk to a spot, jump, send the ball over, a smash,
	a serve...) a few times. Done, the lesson is learned (kept in config.xml).
	The lessons are played as a training match: the basics and the advanced
	ones against a soft bot; the physics ones with a ball launcher
	(DuelMatch::setFeed) that sends the same ball again and again, the one
	that makes the shot of the lesson possible (doc/PHYSICS.md). The
	Coach watches the match step by step and counts what was asked. */
namespace Tutorial
{
	enum Lesson
	{
		// the basics
		MOVE = 0,     ///< walk to the marked spots
		JUMP,         ///< jump
		HIT_OVER,     ///< send the ball over the net
		PASS,         ///< two touches or more, then over
		CLASSIC_SERVE,///< the classic serve: the floating ball over the net
		// the physics (the ball launcher)
		LOB,          ///< from the ground: the angle of the hit
		BACK_WALL,    ///< backwards, off the own back wall, over
		CORNER,       ///< the corner squeeze, |oB: walk into the wall, no jump
		BLOCK,        ///< send the launcher's smash back in the air at the net
		DEAD_BALL,    ///< challenge (optional): the lower body + the net top, dead just past the net
		// advanced and new
		SMASH,        ///< a hit in the air with the body, flat or down, over the net
		TEMPO,        ///< rising tempo up to level 2
		POWER,        ///< use a power
		SERVE,        ///< the advanced serve: arrow, charge, hit the toss over
		FLOAT,        ///< the perfect float
		SPIKE,        ///< the perfect spike
		UNDERHAND,    ///< the underhand serve (the green button)
		SKYBALL,      ///< the skyball
		RECEIVE,      ///< send the bot's serve back
		COUNT
	};

	enum Section { BASICS = 0, PHYSICS, ADVANCED, SECTIONS };

	/// the training match a lesson is played in
	enum class Mode { FREE, SERVE, RECEIVE };

	/// the ball of the launcher (no feed: x < 0) and the spot to wait on
	struct Feed
	{
		float x, y, vx, vy;
		bool onJump;   ///< launched by the player's jump (else after DuelMatch::FEED_HANG steps)
		float mark;    ///< where to stand (x, left side)
	};

	struct Info
	{
		const char* id;      ///< config key part ("tutorial_<id>")
		const char* title;   ///< english, translated with the lang files
		const char* task;    ///< what to do (english, translated)
		const char* how;     ///< how to do it, on the lesson's card (nullptr: nothing more)
		int goal;            ///< how many times
		Section section;
		Mode mode;
		bool advancedServe;  ///< the advanced serve on (the serve lessons)
		bool powers;         ///< the powers on (the power lesson)
		bool tempo;          ///< rising tempo on
		bool optional;       ///< a challenge: not needed to complete the tutorial
		Feed feed;
	};
	const Info& info(int lesson);
	bool hasFeed(int lesson);

	struct SectionInfo
	{
		const char* title;
		const char* line;
		int first, last;     ///< its lessons: first .. last (included)
	};
	const SectionInfo& section(int s);

	bool learned(int lesson);
	void setLearned(int lesson);
	/// the lessons learned, not counting the optional ones
	int learnedCount();
	/// the lessons that complete the tutorial (all but the optional ones)
	int requiredCount();
	/// every lesson learned, the optional ones too: the reward, the graduate's
	/// cap (the blob editor's hat REWARD_HAT) is unlocked
	bool allLearned();
	constexpr const char* REWARD_HAT = "graduate";

	/// watches the match of a lesson for its task, \p me the player's side
	class Coach
	{
	public:
		Coach(int lesson, PlayerSide me);
		/// after every game step
		void step(const DuelMatch& match);
		int lesson() const { return mLesson; }
		int progress() const { return mCount; }
		bool done() const { return mCount >= info(mLesson).goal; }
		/// the spot to walk to / to wait on (x on the sand), else < 0
		float marker() const;

	private:
		void count();
		void newBall();
		int mLesson;
		PlayerSide mMe;
		int mCount = 0;
		int mStep = 0;
		bool mGrounded = true;
		float mBallX = -1.f;
		bool mWasRunning = false;
		PlayerSide mLastToucher = NO_PLAYER;
		// the last touch of mine
		int mTouchesAtHit = 0;
		int mHitStep = -1000;
		bool mHitGrounded = true;
		float mHitBlobX = 0.f;
		float mHitHeight = 0.f;   ///< of the blob above the ground
		Vector2 mHitVel;
		bool mHitServe = false;   ///< the classic serve: the floating ball
		// my touches since the ball came into my half (the corner squeeze)
		int mContacts = 0;
		bool mAllGrounded = true;
		bool mWallAfterContact = false;
		bool mSqueeze = false;    ///< a contact, my back wall, a contact again
		bool mOverNet = false;    ///< my ball went over: where it lands (DEAD_BALL)
		int mServeKind = 0;       ///< see Tutorial.cpp: the kind of my serve on its way
		bool mUnderLocked = false;
		bool mReceiving = false;  ///< the opponent served: my return counts
	};
}
