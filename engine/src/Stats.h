/*=============================================================================
Blobby Volley 3 - statistics and achievements (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include "TextManager.h"

/*! \brief Statistics of the local matches of one human player against a
	bot, and achievements unlocked by them, by the story, the endless mode
	and the tutorial. Everything is stored in config.xml (keys "stat_*" and
	"ach_<id>"). The names are English, translated (TextManager::translate). */
namespace Stats
{
	/// one finished match, seen from the human player
	struct MatchRecord
	{
		bool won = false;
		int pointsFor = 0;
		int pointsAgainst = 0;
		int maxDeficit = 0;        ///< worst score difference while behind
		int longestRally = 0;      ///< net crossings in the longest rally
		int powersUsed = 0;
		unsigned powersMask = 0;   ///< bit i = ability i used
		bool champion = false;     ///< this match won the tournament
		int smashes = 0;
		int aces = 0;              ///< points the bot never touched
		int bestStreak = 0;        ///< points in a row
		int powerPoints = 0;       ///< points won with a power
		int perfects = 0;          ///< perfect serves (float, spike, skyball) locked
		int floats = 0, spikes = 0, skyballs = 0;
		int faults = 0;            ///< service faults
		int maxTempo = 0;          ///< top level of the rising tempo reached
		bool powersOn = false;     ///< the match had powers
		bool advancedServe = false;
		bool bestOfThree = false;
		bool normal = false;       ///< a match of the menu (not story, endless, dark self...)
		int botSkill = 0;          ///< 0..100
		bool storyBoss = false;    ///< a won story match that ends a chapter
		bool story = false;        ///< a won story match
	};

	enum Section { MATCHES, PLAY, SERVE, POWERS, STORY, TRAINING, SECTIONS };

	/// a running total an achievement counts towards
	enum class Counter { NONE, PLAYED, WON, POINTS, POWERS, SMASHES, PERFECTS, ENDLESS, LESSONS, COUNT };

	struct Achievement
	{
		const char* id;            ///< config key "ach_<id>"; the old ids are kept
		Section section;
		const char* name;          ///< English
		const char* desc;          ///< English
		Counter counter;           ///< NONE: a condition of one match (or of the story)
		int target;                ///< for a counter
	};

	const std::vector<Achievement>& achievements();
	const char* sectionName(int section);   ///< English

	/// store a match; returns the achievements it unlocked (indices)
	std::vector<int> record(const MatchRecord& match);

	/// the achievements of the story, the endless mode and the tutorial (they
	/// do not need a match): unlocks those reached, returns them (indices)
	std::vector<int> sync();

	/// values for the statistics screen
	struct Totals
	{
		int played = 0, won = 0, points = 0, powers = 0, longestRally = 0;
		int counters[(int)Counter::COUNT] = {};
		std::vector<bool> unlocked;
	};
	Totals load();

	constexpr int MARATHON_RALLY = 15;   ///< net crossings for the marathon achievement
	constexpr int POWER_USER = 50;       ///< powers for the power user achievement
}
