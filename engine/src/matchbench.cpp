/*=============================================================================
Blobby Volley 3 - headless bot vs bot matches with the match log (Blobby Volley Enhanced)

Runs whole matches of the real DuelMatch / PhysicWorld / bot scripts / bot
powers (BotAbilities, the same rules as in the game) without graphics and
writes the match log of every match (MatchLog: <out>/<name>.jsonl for the
analysis, <name>.txt to read), plus checks for things that must not happen
(ball or blob out of the field, a rally that never ends, NaN).

  blobby-matchbench [options]
    --data DIR        game data (api.lua, bot_api.lua, rules/, scripts/), default "data"
    --out DIR         where the logs go, default "bench_out"
    --matches N       default 10
    --name TEXT       file name prefix, default "bench"
    --left S[:K]      left bot script and skill (default hyp014:100)
    --right S[:K]     right bot script and skill (default hyp014:100)
    --lpowers LIST    comma separated power ids (power,ninja,jump,shrink,heavy,
    --rpowers LIST    orbs,shield,wall,giant,extra), "random" or "none" (default none);
                      "dark": the dark self's (the clone and three wild powers)
                      a script with SCRIPT_POWERS = true plays its powers itself
    --story N         the right side is story match N (script, skill, powers, points)
    --run R           the story's run for --story: story (default), ng+ or ng++
    --points N        default 15 (story: its own)
    --rules FILE      default default.lua
    --serve           advanced serve on
    --tempo           rising tempo on
    --cooldown P      power cooldowns in percent, default 100
    --server L|R      that side serves every rally (serve tests)
    --lock P          serve power the bots lock (BV_LOCKTARGET)
    --deep            the bots serve as deep as they can, off the back wall too (BV_SERVEDEEP)
    --seed S          random seed (default 1)
    --maxsec N        game seconds per match at most (default 900)
On Android (the emulator) push it with the .so files and run it with adb shell
(tools/bench/run_bench.ps1). The summary is printed at the end.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include <sys/stat.h>
#ifdef _WIN32
// (a Windows build of the bench: the POSIX calls it uses)
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
static int setenv(const char* key, const char* value, int) { return _putenv_s(key, value); }
#endif

#include "Abilities.h"
#include "BotAbilities.h"
#include "DuelMatch.h"
#include "FileSystem.h"
#include "GameConstants.h"
#include "InputSource.h"
#include "MatchLog.h"
#include "PlayerIdentity.h"
#include "ScriptedInputSource.h"
#include "Story.h"
#include "DarkSelf.h"

namespace
{
	struct Options
	{
		std::string data = "data", out = "bench_out", name = "bench";
		int matches = 10;
		std::string script[2] = {"hyp014", "hyp014"};
		int skill[2] = {100, 100};
		std::string powers[2] = {"none", "none"};
		int story = -1;
		int points = 15;
		std::string rules = "default.lua";
		bool serve = false, tempo = false;
		int cooldown = 100;
		PlayerSide server = NO_PLAYER;
		unsigned seed = 1;
		int maxSec = 900;
	};

	std::vector<std::string> split(const std::string& s, char sep)
	{
		std::vector<std::string> out;
		std::stringstream in(s);
		std::string part;
		while (std::getline(in, part, sep))
			if (!part.empty())
				out.push_back(part);
		return out;
	}

	std::vector<Ability> parsePowers(const std::string& list, std::mt19937& rnd)
	{
		std::vector<Ability> out;
		if (list == "none" || list.empty())
			return out;
		if (list == "random")
		{
			out.push_back((Ability)(rnd() % Abilities::count()));
			return out;
		}
		for (const std::string& id : split(list, ','))
		{
			const Ability a = Abilities::fromId(id);
			if (a == Ability::NONE)
				std::cerr << "unknown power " << id << "\n";
			else
				out.push_back(a);
		}
		return out;
	}

	bool finite(const Vector2& v)
	{
		return std::isfinite(v.x) && std::isfinite(v.y);
	}

	/// things that must not happen; a line in the log and a count
	struct Watchdog
	{
		int anomalies = 0;
		int lastNote = -1000;
		void check(DuelMatch& m, MatchLog& log, int step, int rallySteps)
		{
			std::string what;
			const Vector2 ball = m.getBallPosition();
			if (!finite(ball) || !finite(m.getBallVelocity()))
				what = "ball position or speed is not a number";
			else if (ball.x < LEFT_PLANE - 5.f || ball.x > RIGHT_PLANE + 5.f || ball.y > GROUND_PLANE_HEIGHT_MAX + 5.f)
				what = "ball out of the field";
			for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
			{
				const Vector2 b = m.getBlobPosition(p);
				if (!finite(b))
					what = "blob position is not a number";
				else if (b.x < LEFT_PLANE - 40.f || b.x > RIGHT_PLANE + 40.f || b.y > GROUND_PLANE_HEIGHT + 2.f)
					what = "blob out of the field";
			}
			// a very long rally is no error (two strong bots), but worth a line
			if (rallySteps == 75 * 90)
				log.note(m, "a rally of more than 90 s");
			if (!what.empty() && step - lastNote > 75)
			{
				lastNote = step;
				++anomalies;
				log.note(m, "ANOMALY: " + what);
				std::cout << "    ANOMALY at step " << step << ": " << what << "\n";
			}
		}
	};

	void writeFile(const std::string& path, const std::string& text)
	{
		std::ofstream f(path, std::ios::binary);
		f << text;
		if (!f)
			std::cerr << "cannot write " << path << "\n";
	}
}

int main(int argc, char* argv[])
{
	Options o;
	for (int i = 1; i < argc; ++i)
	{
		const std::string a = argv[i];
		auto next = [&]() -> std::string {
			if (i + 1 >= argc)
			{
				std::cerr << a << " needs a value\n";
				std::exit(2);
			}
			return argv[++i];
		};
		auto bot = [&](int side) {
			const std::vector<std::string> p = split(next(), ':');
			if (!p.empty())
				o.script[side] = p[0];
			if (p.size() > 1)
				o.skill[side] = std::atoi(p[1].c_str());
		};
		if (a == "--data") o.data = next();
		else if (a == "--out") o.out = next();
		else if (a == "--name") o.name = next();
		else if (a == "--matches") o.matches = std::atoi(next().c_str());
		else if (a == "--left") bot(LEFT_PLAYER);
		else if (a == "--right") bot(RIGHT_PLAYER);
		else if (a == "--lpowers") o.powers[LEFT_PLAYER] = next();
		else if (a == "--rpowers") o.powers[RIGHT_PLAYER] = next();
		else if (a == "--story") o.story = std::atoi(next().c_str());
		else if (a == "--run")
		{
			const std::string r = next();
			Story::overrideMode(r == "ng++" ? Story::Mode::PLUSPLUS : r == "ng+" ? Story::Mode::PLUS : Story::Mode::STORY);
		}
		else if (a == "--points") o.points = std::atoi(next().c_str());
		else if (a == "--rules") o.rules = next();
		else if (a == "--serve") o.serve = true;
		else if (a == "--tempo") o.tempo = true;
		else if (a == "--cooldown") o.cooldown = std::atoi(next().c_str());
		else if (a == "--server") o.server = next() == "R" ? RIGHT_PLAYER : LEFT_PLAYER;
		else if (a == "--lock") setenv("BV_LOCKTARGET", next().c_str(), 1);
		else if (a == "--deep") setenv("BV_SERVEDEEP", "1", 1);
		else if (a == "--seed") o.seed = (unsigned)std::strtoul(next().c_str(), nullptr, 10);
		else if (a == "--maxsec") o.maxSec = std::atoi(next().c_str());
		else
		{
			std::cerr << "unknown option " << a << " (see the top of matchbench.cpp)\n";
			return 2;
		}
	}

	FileSystem filesys(argv[0]);
	filesys.addToSearchPath(o.data);
	mkdir(o.out.c_str(), 0775);
	std::srand(o.seed);
	std::mt19937 rnd(o.seed);

	if (o.story >= 0)
	{
		const Story::Match& sm = Story::matches().at(o.story);
		o.script[RIGHT_PLAYER] = sm.script;
		o.skill[RIGHT_PLAYER] = sm.skill;
		o.points = sm.points;
		std::string list;
		for (Ability a : sm.powers)
			list += std::string(list.empty() ? "" : ",") + Abilities::info(a).id;
		o.powers[RIGHT_PLAYER] = list.empty() ? "none" : list;
		std::cout << "story match " << o.story << ": " << sm.name << " (" << sm.script << " skill " << sm.skill
		          << ", powers " << o.powers[RIGHT_PLAYER] << ", to " << sm.points << ")\n";
	}

	int wins[2] = {0, 0}, points[2] = {0, 0}, anomalies = 0, unfinished = 0;
	long long steps = 0;
	for (int n = 0; n < o.matches; ++n)
	{
		const unsigned seed = o.seed * 1000u + (unsigned)n;
		std::srand(seed);
		DuelMatch m(false, o.rules, o.points);
		m.setTempoEnabled(o.tempo);
		m.setServeBeta(o.serve);
		std::shared_ptr<InputSource> in[MAX_PLAYERS];
		MatchLog::Setup setup;
		setup.mode = o.story >= 0 ? "bench-story" : "bench";
		setup.rules = o.rules;
		setup.points = o.points;
		setup.serveBeta = m.serveBeta();
		setup.tempo = o.tempo;
		setup.cooldown = o.cooldown;
		setup.story = o.story;
		if (o.story >= 0)
			setup.storyName = Story::matches().at(o.story).name;
		setup.seed = seed;
		std::vector<Ability> powers[MAX_PLAYERS];
		for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			auto bot = std::make_shared<ScriptedInputSource>("scripts/" + o.script[p] + ".lua", p, 0, &m);
			bot->setSkill(o.skill[p]);
			bot->setWaitTime(0);
			in[p] = bot;
			powers[p] = o.powers[p] == "dark" ? std::vector<Ability>{Ability::NINJA} : parsePowers(o.powers[p], rnd);
			MatchLog::Player& pl = setup.player[p];
			pl.name = o.script[p] + (p == LEFT_PLAYER ? " (L)" : " (R)");
			pl.bot = true;
			pl.script = o.script[p];
			pl.skill = o.skill[p];
			pl.powers = powers[p];
		}
		m.setPlayers(PlayerIdentity{setup.player[LEFT_PLAYER].name}, PlayerIdentity{setup.player[RIGHT_PLAYER].name});
		m.setInputSources(in[LEFT_PLAYER], in[RIGHT_PLAYER]);
		setup.abilities = !powers[LEFT_PLAYER].empty() || !powers[RIGHT_PLAYER].empty();
		if (setup.abilities)
		{
			m.abilities().setEnabled(true);
			m.abilities().setCooldownScale(o.cooldown / 100.f);
			for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
				m.abilities().setAbilities(p, powers[p]);
		}
		DarkSelfPowers dark[MAX_PLAYERS] = {DarkSelfPowers(seed * 3u + 1u), DarkSelfPowers(seed * 7u + 5u)};
		for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
			if (o.powers[p] == "dark")
				dark[p].setup(m.abilities(), p);
		// like the game: no power on the first serve; the coin decides who serves
		if (!m.serveBeta())
			m.lockPowers();
		m.setServingPlayer(o.server != NO_PLAYER ? o.server : (rnd() & 1) ? RIGHT_PLAYER : LEFT_PLAYER);
		if (o.server != NO_PLAYER)
			m.setFixedServer(o.server);

		MatchLog log;
		log.begin(setup);
		m.setLog(&log);
		BotAbilities botPowers(seed | 1u);
		Watchdog dog;
		int step = 0, rallyStart = 0;
		const int maxSteps = o.maxSec * 75;
		while (step < maxSteps && m.winningPlayer() == NO_PLAYER)
		{
			// the bots' powers, as LocalGameState::abilityInput does it
			for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
				if (o.powers[p] == "dark")
					dark[p].step(m.abilities(), p);
			if (m.abilities().enabled())
				for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
				{
					auto bot = std::static_pointer_cast<ScriptedInputSource>(in[p]);
					if (bot->scriptPowers())
					{
						// the script's own choices (darkself.lua)
						int slot = 0;
						std::string reason;
						while (bot->takePowerRequest(slot, reason))
							if (m.abilities().ready(p, slot) && !m.getBallDown() && !m.powersLocked())
								m.useAbility(p, slot, "script: " + reason);
						continue;
					}
					for (int slot = 0; slot < m.abilities().slots(p); ++slot)
					{
						if (!m.abilities().ready(p, slot) || m.getBallDown() || m.powersLocked())
							continue;
						std::string reason;
						if (botPowers.wants(m, p, slot, reason))
							m.useAbility(p, slot, reason);
					}
				}
			m.step();
			++step;
			for (const MatchEvent& e : m.getEvents())
				if (e.event == MatchEvent::RESET_BALL)
					rallyStart = step;
			dog.check(m, log, step, step - rallyStart);
		}
		const bool completed = m.winningPlayer() != NO_PLAYER;
		log.finish(m, completed);
		m.setLog(nullptr);

		char file[64];
		std::snprintf(file, sizeof(file), "%s_%03d", o.name.c_str(), n);
		writeFile(o.out + "/" + file + ".jsonl", log.technical());
		writeFile(o.out + "/" + file + ".txt", log.human("en"));

		const int l = m.getScore(LEFT_PLAYER), r = m.getScore(RIGHT_PLAYER);
		points[0] += l;
		points[1] += r;
		if (completed)
			++wins[m.winningPlayer()];
		else
			++unfinished;
		anomalies += dog.anomalies;
		steps += step;
		std::printf("  %s: %s %d : %d %s  (%.0f s, %d anomalies)\n", file, o.script[0].c_str(), l, r, o.script[1].c_str(),
		            step / 75.f, dog.anomalies);
		std::fflush(stdout);
	}
	std::printf("\n%d matches: left won %d, right won %d, unfinished %d; points %d : %d; %.1f game minutes; %d anomalies\n",
	            o.matches, wins[0], wins[1], unfinished, points[0], points[1], steps / 75.f / 60.f, anomalies);
	std::printf("logs in %s (tools/bench/analyze.py)\n", o.out.c_str());
	return anomalies ? 1 : 0;
}
