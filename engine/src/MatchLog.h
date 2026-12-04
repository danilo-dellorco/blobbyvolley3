/*=============================================================================
Blobby Volley 3 - match log (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <utility>
#include <vector>

#include "Global.h"
#include "Vector.h"
#include "Abilities.h"
#include "MatchEvents.h"

class DuelMatch;

/*! \brief What happened in a match, for people and for machines.

	DuelMatch feeds it (setLog): every step (stepEnd: touches, serves, net,
	walls, points with the reason and the last two seconds of positions and
	inputs) and at the places where a power is used or does its job. The
	same log is written in two formats:
	- technical(): JSON Lines, one object per line (format "bv3-matchlog"):
	  a "match" header, the events in order, an "end" line with the result.
	  Steps are game steps (75 a second at normal speed). Meant for scripts
	  (tools/bench/analyze.py) and for reading after a bug.
	- human(): a plain text account of the match, rally by rally, in English
	  or Italian, only with the characters of the game font (shown in game).
	It does not depend on the graphics: the headless bench writes the same
	logs as a match on the phone.
*/
class MatchLog
{
public:
	struct Player
	{
		std::string name;
		bool bot = false;
		std::string script;           ///< bot script (no ".lua")
		int skill = 100;              ///< bot skill 0..100
		int strength = 0;             ///< bot script strength (difficulty)
		std::vector<Ability> powers;
	};
	struct Setup
	{
		std::string mode = "match";   ///< match, story, training, bench, ...
		std::string rules;
		int points = 0;
		int setsToWin = 0;            ///< 0 = a single set (MatchSets.h)
		int gameFps = 75;
		bool abilities = false;
		int cooldown = 100;           ///< percent
		bool serveBeta = false;
		bool tempo = false;
		int story = -1;               ///< story match index
		std::string storyName;
		long long date = 0;           ///< unix seconds
		unsigned seed = 0;            ///< bench: random seed
		Player player[MAX_PLAYERS];
	};

	void begin(const Setup& setup);
	const Setup& setup() const { return mSetup; }
	bool started() const { return mStarted; }

	// --- hooks (DuelMatch) ----------------------------------------------
	/// end of a match step: \p events of the step, \p errorSide the side that lost the rally (or NO_PLAYER)
	void stepEnd(const DuelMatch& m, const std::vector<MatchEvent>& events, PlayerSide errorSide);
	/// a power was activated (\p reason: why a bot used it, empty for a human)
	void powerUse(const DuelMatch& m, PlayerSide side, Ability a, const std::string& reason);
	/// a power did something (\p what: "fired", "kept", "saved", "burst", "blocked", ...)
	void powerFx(const DuelMatch& m, PlayerSide side, Ability a, const std::string& what, const std::string& detail = "");
	/// anything else worth a line (cinematics, settings changed in the pause menu, ...)
	void note(const DuelMatch& m, const std::string& text);
	/// a set is over (multi-set matches, LocalGameState): its final score
	void setEnd(int left, int right);
	/// the match is over (or was left): the result line
	void finish(const DuelMatch& m, bool completed);

	// --- output ---------------------------------------------------------
	std::string technical() const;
	/// \p lang "it" for Italian, anything else English
	std::string human(const std::string& lang) const;
	/// a one line title: "YOU 15 : 9 THE DIRECTOR" (the sets won in a multi-set match)
	std::string title() const;
	/// the score of every set played, a left one unfinished included (empty: a single set)
	std::vector<std::pair<int, int>> sets() const;
	/// file name base: "match_20261108_184205"
	std::string fileBase() const;

	int steps() const { return mStep; }
	int score(PlayerSide side) const { return mScore[side]; }
	bool finished() const { return mFinished; }

private:
	enum class Kind { SERVE, LOCK, TOSS, SERVE_HIT, FAULT, TOUCH, NET, WALL, POWER, POWER_FX, POWER_END, POINT, NOTE };
	struct Sample
	{
		int t;
		float bx, by, bvx, bvy;
		float lx, ly, rx, ry;
		int inL, inR;   ///< input bits: 1 left, 2 right, 4 jump
	};
	struct Entry
	{
		int t = 0;
		Kind kind = Kind::NOTE;
		PlayerSide side = NO_PLAYER;
		Ability ability = Ability::NONE;
		Vector2 ball, vel, blob;
		float value = 0.f;          ///< serve power, touch height above ground, ...
		int n = 0;                  ///< touch count, rally steps, ...
		int scoreL = 0, scoreR = 0;
		int tempo = 0;
		bool clone = false;
		bool air = false;
		std::string what;           ///< touch kind, power effect, point reason, ...
		std::string detail;
		std::vector<Sample> trace;  ///< POINT: the last moments
	};

	void add(const DuelMatch& m, Entry e);
	static std::string sideName(PlayerSide side);
	std::string who(PlayerSide side) const;
	static std::string clock(int step);
	std::string touchKind(const DuelMatch& m, PlayerSide side, int touches, bool clone) const;

	Setup mSetup;
	bool mStarted = false;
	bool mFinished = false;
	bool mCompleted = false;
	int mStep = 0;
	int mRallyStart = 0;
	int mRally = 0;
	int mRallyTouches = 0;
	int mScore[MAX_PLAYERS] = {0, 0};
	std::vector<std::pair<int, int>> mSetScores;   ///< the sets ended (setEnd)
	int mLastTouchStep[MAX_PLAYERS] = {-100, -100};
	int mPrevTouches[MAX_PLAYERS] = {0, 0};
	PlayerSide mLastToucher = NO_PLAYER;
	unsigned mActive[MAX_PLAYERS] = {0, 0};   ///< bit per Ability running / armed
	unsigned mUsedUp[MAX_PLAYERS] = {0, 0};   ///< ended by doing their job this step
	bool mPoweredTouch = false;               ///< a power shot / super smash fired in this step
	std::vector<Sample> mRing;                ///< the last samples (POINT trace)
	std::vector<Entry> mEntries;
	int mPowersUsed[MAX_PLAYERS] = {0, 0};
	int mTouches[MAX_PLAYERS] = {0, 0};
	int mFaults[MAX_PLAYERS] = {0, 0};
	int mLongestRally = 0;
};
