/*=============================================================================
Blobby Volley 3 - endless mode data (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Endless.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "UserConfig.h"

namespace Endless
{

namespace
{
	/* Difficulty by wave (0-based). The story ends with hyp014 at skill 90-95,
	   so the run starts where its first boss was and reaches the top in 16 waves:
	     skill   40, +4 a wave, 100 from wave 15
	     script  reduced < com_11 < Union < gintonicV9 < hyp014, by skill
	     points  5, +1 a wave, 11 from wave 6
	     speed   112%, +2% a wave, 140% from wave 14
	   after that only the rival's power gets quicker (cooldownScale). */
	constexpr int FIRST_SKILL = 40, SKILL_STEP = 4;
	constexpr int FIRST_FPS = 84, MAX_FPS = 105;
	constexpr int TOP_WAVE = 15;                  ///< skill 100
	constexpr float MIN_COOLDOWN_SCALE = 0.6f;

	struct Run
	{
		Phase phase = Phase::IDLE;
		int wave = 0;
		bool inMatch = false;
		bool newRecord = false;
		std::vector<int> order;      ///< story matches still to meet in this round
		Story::Match opponent;
		int line = 0;                ///< which of the emperor's words between two waves
	};

	Run& run()
	{
		static Run r;
		return r;
	}

	int skillOf(int wave)
	{
		return std::min(100, FIRST_SKILL + SKILL_STEP * wave);
	}

	const char* scriptOf(int skill)
	{
		return skill < 50 ? "reduced" : skill < 60 ? "com_11" : skill < 70 ? "Union" : skill < 82 ? "gintonicV9" : "hyp014";
	}

	/// the rival of the current wave: every rival once (random order) before any comes back
	void prepare()
	{
		Run& r = run();
		const auto& story = Story::baseMatches();   // never the ng+ versions
		if (r.order.empty())
		{
			for (int i = 0; i < (int)story.size(); ++i)
				if (!Story::isFinal(i))
					r.order.push_back(i);
			for (int i = (int)r.order.size() - 1; i > 0; --i)
				std::swap(r.order[i], r.order[std::rand() % (i + 1)]);
		}
		const Story::Match& base = story.at(r.order.back());
		r.order.pop_back();

		Story::Match m = base;
		m.skill = skillOf(r.wave);
		m.script = scriptOf(m.skill);
		m.points = std::min(MAX_POINTS, FIRST_POINTS + r.wave);
		// one power only, one of its own
		m.powers = {base.powers.at(std::rand() % base.powers.size())};
		m.threat = std::min(10, 1 + r.wave * 9 / TOP_WAVE);
	m.sets = 0;
		m.pre.clear();
		m.win.clear();
		m.lose.clear();
		r.opponent = m;
	}

	const char* tip(Ability a)
	{
		switch (a)
		{
			case Ability::POWER_SHOT:    return "the power shot burns. stand deeper and meet it early.";
			case Ability::NINJA:         return "a clone is only a second body. watch the ball, not the blobs.";
			case Ability::JETPACK:       return "whoever flies leaves the sand empty. play it low.";
			case Ability::SHRINK:        return "when you are small, do not reach. move first, then jump.";
			case Ability::HEAVY_BALL:    return "a heavy ball dies fast. hit it close to the net.";
			case Ability::ORBS:          return "the orbs turn. wait for the gap, then go through it.";
			case Ability::SHIELD:        return "the shield saves one point only. win it twice.";
			case Ability::WALL:          return "the wall lasts a few seconds. keep the ball alive and wait.";
			case Ability::GIANT:         return "a giant covers the net, not the corners. play it deep.";
			case Ability::SUPER_BLOB:    return "the super blob burns out fast. keep the ball alive until it fades.";
			case Ability::EXTRA_TOUCHES: return "extra touches make them patient. be more patient.";
			default:                     return "watch the ball. the rest is noise.";
		}
	}
}

bool unlocked()
{
	return Story::completed();
}

Phase phase()
{
	return run().phase;
}

void start()
{
	Run& r = run();
	r = Run();
	r.phase = Phase::RUNNING;
	prepare();
}

int wave()
{
	return run().wave;
}

const Story::Match& opponent()
{
	return run().opponent;
}

int gameFps()
{
	return std::min(MAX_FPS, FIRST_FPS + run().wave * 3 / 2);
}

float cooldownScale()
{
	const int over = run().wave - TOP_WAVE;
	return over <= 0 ? 1.f : std::max(MIN_COOLDOWN_SCALE, 1.f - 0.04f * over);
}

void beginMatch()
{
	if (run().phase == Phase::RUNNING)
		run().inMatch = true;
}

bool inMatch()
{
	return run().inMatch;
}

void finish(bool won)
{
	Run& r = run();
	if (r.phase != Phase::RUNNING)
		return;
	r.inMatch = false;
	if (!won)
	{
		r.phase = Phase::OVER;
		return;
	}
	++r.wave;
	++r.line;
	if (r.wave > record())
	{
		UserConfig c;
		c.loadFile("config.xml");
		c.setInteger(CONFIG_RECORD, r.wave);
		c.saveFile("config.xml");
		r.newRecord = true;
	}
	prepare();
}

int record()
{
	UserConfig c;
	c.loadFile("config.xml");
	return std::max(0, c.getInteger(CONFIG_RECORD, 0));
}

bool newRecord()
{
	return run().newRecord;
}

const char* mentorLine()
{
	const Run& r = run();
	switch (r.phase)
	{
		case Phase::IDLE:
			return "so you want more. good. one rival after another, until someone stops you. i will be watching from the sand.";
		case Phase::OVER:
			if (r.newRecord)
				return "a new record. nobody has gone this far on my beach. not even me.";
			if (r.wave == 0)
				return "the first one already? shake the sand off and try again.";
			return "that is the end of this run. the sand does not remember, but i do. come back.";
		case Phase::RUNNING:
			break;
	}
	if (r.wave == 0)
		return "the first one. five points, a short match. warm up.";
	// a tip against the rival's power and a word of his own, in turn
	if (r.line % 2 == 1)
		return tip(r.opponent.powers.front());
	static const char* const words[] = {
		"good. again.",
		"you are still standing. so is the net. next.",
		"i played like this once. before the noise. keep going.",
		"the matches get longer now. breathe between the points.",
		"faster ball, same sand. trust your timing.",
		"i lost to you once. i want to see who else can.",
	};
	return words[(r.line / 2 - 1) % (sizeof(words) / sizeof(words[0]))];   // line >= 2 here
}

const Story::Look& mentorLook()
{
	return Story::baseMatches().back().look;
}

const char* mentorName()
{
	return Story::baseMatches().back().name;
}

}
