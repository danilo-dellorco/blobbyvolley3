/*=============================================================================
Blobby Volley 3 - statistics and achievements (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Stats.h"

#include <algorithm>

#include "Abilities.h"
#include "Endless.h"
#include "Story.h"
#include "Tutorial.h"
#include "UserConfig.h"

namespace Stats
{

namespace
{
	/// same order as the list in achievements()
	enum Id
	{
		// matches
		FIRST_WIN, PLAYED_100, WINS_10, WINS_50, WINS_200, PERFECT, COMEBACK, GREAT_COMEBACK, EXPERT, BEST_OF_THREE,
		// rallies and shots
		MARATHON, ENDURANCE, ON_FIRE, UNSTOPPABLE, ACES, SMASHER, SMASHES_500, POINTS_1000, FULL_TEMPO,
		// serve
		FLOAT, SPIKE, SKYBALL, SERVE_MASTER, FLAWLESS, PERFECTS_100,
		// powers
		POWER_USER_ID, POWER_ADDICT, COLLECTOR, POWER_PLAY, PURE_SKILL,
		// story and endless
		STORY_FIRST, STORY_BOSS, CHAMPION, NG_PLUS, DARK_SELF, LAST_STAND, NG_PLUS_PLUS, ENDLESS_5, ENDLESS_10, ENDLESS_20,
		// training
		TUT_BASICS, TUT_PHYSICS, TUT_ALL, TUT_CHALLENGE,
		ID_COUNT
	};

	std::string achKey(const Achievement& a) { return std::string("ach_") + a.id; }

	const char* const COUNTER_KEY[] = {
		nullptr, "stat_played", "stat_won", "stat_points", "stat_powers", "stat_smashes", "stat_perfects",
		nullptr, nullptr,   // endless record, lessons: not in "stat_*"
	};

	/// every lesson of a tutorial section learned (the optional one apart)
	bool sectionLearned(int s)
	{
		const Tutorial::SectionInfo& sec = Tutorial::section(s);
		for (int i = sec.first; i <= sec.last; ++i)
			if (!Tutorial::info(i).optional && !Tutorial::learned(i))
				return false;
		return true;
	}

	bool challengeLearned()
	{
		for (int i = 0; i < Tutorial::COUNT; ++i)
			if (Tutorial::info(i).optional && Tutorial::learned(i))
				return true;
		return false;
	}

	void counters(const UserConfig& c, int* out)
	{
		for (int i = 0; i < (int)Counter::COUNT; ++i)
			out[i] = COUNTER_KEY[i] ? c.getInteger(COUNTER_KEY[i]) : 0;
		out[(int)Counter::ENDLESS] = Endless::record();
		out[(int)Counter::LESSONS] = Tutorial::learnedCount();
	}

	/// conditions that do not need a match
	bool globalReached(int id)
	{
		switch (id)
		{
		case NG_PLUS: return Story::ngPlusCompleted();
		case DARK_SELF: return Story::darkSelfBeaten();
		case LAST_STAND: return Story::emperorAuraUnlocked();
		case NG_PLUS_PLUS: return Story::ngPlusPlusCompleted();
		case CHAMPION: return Story::completed();
		case TUT_BASICS: return sectionLearned(Tutorial::BASICS);
		case TUT_PHYSICS: return sectionLearned(Tutorial::PHYSICS);
		case TUT_CHALLENGE: return challengeLearned();
		default: return false;
		}
	}

	/// conditions of one match
	bool matchReached(int id, const MatchRecord& m, unsigned mask)
	{
		const unsigned all = (1u << Abilities::count()) - 1;
		switch (id)
		{
		case FIRST_WIN: return m.won;
		case PERFECT: return m.won && m.pointsAgainst == 0 && m.pointsFor >= 5;
		case COMEBACK: return m.won && m.maxDeficit >= 5;
		case GREAT_COMEBACK: return m.won && m.maxDeficit >= 10;
		case EXPERT: return m.won && m.normal && m.botSkill >= 100;
		case BEST_OF_THREE: return m.won && m.bestOfThree;
		case MARATHON: return m.longestRally >= MARATHON_RALLY;
		case ENDURANCE: return m.longestRally >= 30;
		case ON_FIRE: return m.bestStreak >= 7;
		case UNSTOPPABLE: return m.bestStreak >= 12;
		case ACES: return m.aces >= 5;
		case SMASHER: return m.smashes >= 15;
		case FULL_TEMPO: return m.maxTempo >= Abilities::TEMPO_MAX;
		case FLOAT: return m.floats > 0;
		case SPIKE: return m.spikes > 0;
		case SKYBALL: return m.skyballs > 0;
		case SERVE_MASTER: return m.perfects >= 10;
		case FLAWLESS: return m.won && m.advancedServe && m.faults == 0 && m.perfects >= 5;
		case COLLECTOR: return (mask & all) == all;
		case POWER_PLAY: return m.powerPoints >= 5;
		case PURE_SKILL: return m.won && m.powersOn && m.powersUsed == 0;
		case STORY_FIRST: return m.story;
		case STORY_BOSS: return m.storyBoss;
		case CHAMPION: return m.champion;
		default: return false;
		}
	}

	/// unlocks what is reached; the indices of the new ones
	template<class Reached>
	std::vector<int> unlock(UserConfig& c, Reached reached)
	{
		int count[(int)Counter::COUNT];
		counters(c, count);
		std::vector<int> unlocked;
		const auto& list = achievements();
		for (int i = 0; i < (int)list.size(); ++i)
		{
			const Achievement& a = list[i];
			if (c.getBool(achKey(a)))
				continue;
			const bool done = a.counter != Counter::NONE ? count[(int)a.counter] >= a.target
			                                             : globalReached(i) || reached(i);
			if (done)
			{
				c.setBool(achKey(a), true);
				unlocked.push_back(i);
			}
		}
		return unlocked;
	}
}

const std::vector<Achievement>& achievements()
{
	using C = Counter;
	static const std::vector<Achievement> list = {
		// matches
		{"first_win", MATCHES, "first victory", "win a match", C::NONE, 0},
		{"played_100", MATCHES, "regular", "play 100 matches", C::PLAYED, 100},
		{"wins_10", MATCHES, "getting started", "win 10 matches", C::WON, 10},
		{"wins_50", MATCHES, "veteran", "win 50 matches", C::WON, 50},
		{"wins_200", MATCHES, "legend of the beach", "win 200 matches", C::WON, 200},
		{"perfect", MATCHES, "perfect game", "win without conceding a point", C::NONE, 0},
		{"comeback", MATCHES, "comeback", "win after being 5 points behind", C::NONE, 0},
		{"great_comeback", MATCHES, "never give up", "win after being 10 points behind", C::NONE, 0},
		{"expert", MATCHES, "giant slayer", "beat the expert bot in a match of the menu", C::NONE, 0},
		{"best_of_three", MATCHES, "two sets to one", "win a best of three", C::NONE, 0},
		// rallies and shots
		{"marathon", PLAY, "marathon", "a rally with 15 crossings of the net", C::NONE, 0},
		{"endurance", PLAY, "endless rally", "a rally with 30 crossings of the net", C::NONE, 0},
		{"on_fire", PLAY, "on fire", "7 points in a row", C::NONE, 0},
		{"unstoppable", PLAY, "unstoppable", "12 points in a row", C::NONE, 0},
		{"aces", PLAY, "untouchable", "5 points in a match the bot never touched", C::NONE, 0},
		{"smasher", PLAY, "smasher", "15 smashes in a match", C::NONE, 0},
		{"smashes_500", PLAY, "heavy hitter", "500 smashes", C::SMASHES, 500},
		{"points_1000", PLAY, "point machine", "score 1000 points", C::POINTS, 1000},
		{"full_tempo", PLAY, "full tempo", "reach the top level of the rising tempo", C::NONE, 0},
		// serve
		{"float", SERVE, "the floater", "a perfect float serve", C::NONE, 0},
		{"spike", SERVE, "the spiker", "a perfect spike serve", C::NONE, 0},
		{"skyball", SERVE, "to the sky", "a skyball serve", C::NONE, 0},
		{"serve_master", SERVE, "serve master", "10 perfect serves in a match", C::NONE, 0},
		{"flawless", SERVE, "flawless server", "win with the advanced serve: 5 perfect serves, no fault", C::NONE, 0},
		{"perfects_100", SERVE, "precision", "100 perfect serves", C::PERFECTS, 100},
		// powers
		{"power_user", POWERS, "power user", "use 50 powers", C::POWERS, POWER_USER},
		{"power_addict", POWERS, "power addict", "use 500 powers", C::POWERS, 500},
		{"collector", POWERS, "collector", "use every power at least once", C::NONE, 0},
		{"power_play", POWERS, "power play", "win 5 points with a power in a match", C::NONE, 0},
		{"pure_skill", POWERS, "pure skill", "win a match with powers without using one", C::NONE, 0},
		// story and endless
		{"story_first", STORY, "the journey begins", "win a match of the story", C::NONE, 0},
		{"story_boss", STORY, "boss beaten", "win the last match of a chapter", C::NONE, 0},
		{"champion", STORY, "champion", "beat the emperor", C::NONE, 0},
		{"ng_plus", STORY, "new game plus", "beat the transformed emperor", C::NONE, 0},
		{"dark_self", STORY, "face yourself", "beat your dark self", C::NONE, 0},
		{"last_stand", STORY, "the emperor's last stand", "win the last stand as the emperor", C::NONE, 0},
		{"ng_plus_plus", STORY, "trust regained", "finish the ng++: every rival's trust, without powers", C::NONE, 0},
		{"endless_5", STORY, "wave rider", "win 5 waves in a row in endless", C::ENDLESS, 5},
		{"endless_10", STORY, "tireless", "win 10 waves in a row in endless", C::ENDLESS, 10},
		{"endless_20", STORY, "endless legend", "win 20 waves in a row in endless", C::ENDLESS, 20},
		// training
		{"tut_basics", TRAINING, "first lessons", "learn every lesson of the basics", C::NONE, 0},
		{"tut_physics", TRAINING, "physicist", "learn every lesson of the physics", C::NONE, 0},
		{"tut_all", TRAINING, "graduate", "learn every lesson of the tutorial", C::LESSONS, Tutorial::requiredCount()},
		{"tut_challenge", TRAINING, "dead drop", "pass the optional challenge of the tutorial", C::NONE, 0},
	};
	return list;
}

const char* sectionName(int section)
{
	static const char* const NAMES[SECTIONS] = {
		"matches", "rallies", "serve", "powers", "story", "training"};
	return section >= 0 && section < SECTIONS ? NAMES[section] : "";
}

std::vector<int> record(const MatchRecord& m)
{
	UserConfig c;
	c.loadFile("config.xml");
	c.setInteger("stat_played", c.getInteger("stat_played") + 1);
	if (m.won)
		c.setInteger("stat_won", c.getInteger("stat_won") + 1);
	c.setInteger("stat_points", c.getInteger("stat_points") + m.pointsFor);
	c.setInteger("stat_powers", c.getInteger("stat_powers") + m.powersUsed);
	c.setInteger("stat_smashes", c.getInteger("stat_smashes") + m.smashes);
	c.setInteger("stat_perfects", c.getInteger("stat_perfects") + m.perfects);
	c.setInteger("stat_rally", std::max(c.getInteger("stat_rally"), m.longestRally));
	const unsigned mask = (unsigned)c.getInteger("stat_powers_mask") | m.powersMask;
	c.setInteger("stat_powers_mask", (int)mask);

	const std::vector<int> unlocked = unlock(c, [&](int id) { return matchReached(id, m, mask); });
	c.saveFile("config.xml");
	return unlocked;
}

std::vector<int> sync()
{
	UserConfig c;
	c.loadFile("config.xml");
	const unsigned mask = (unsigned)c.getInteger("stat_powers_mask");
	const MatchRecord none;
	const std::vector<int> unlocked = unlock(c, [&](int id) { return id == COLLECTOR && matchReached(id, none, mask); });
	if (!unlocked.empty())
		c.saveFile("config.xml");
	return unlocked;
}

Totals load()
{
	UserConfig c;
	c.loadFile("config.xml");
	Totals t;
	t.played = c.getInteger("stat_played");
	t.won = c.getInteger("stat_won");
	t.points = c.getInteger("stat_points");
	t.powers = c.getInteger("stat_powers");
	t.longestRally = c.getInteger("stat_rally");
	counters(c, t.counters);
	for (const auto& a : achievements())
		t.unlocked.push_back(c.getBool(achKey(a)));
	return t;
}

static_assert(sizeof(COUNTER_KEY) / sizeof(COUNTER_KEY[0]) == (int)Counter::COUNT, "a key for every counter");

}
