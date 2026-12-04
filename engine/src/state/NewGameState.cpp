/*=============================================================================
Blobby Volley 2 - match setup screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "NewGameState.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "BlobbyApp.h"
#include "FileSystem.h"
#include "IMGUI.h"
#include "IScriptableComponent.h"
#include "LocalGameState.h"
#include "RenderManager.h"
#include "TextManager.h"
#include "UiKit.h"
#include "Story.h"
#include "Abilities.h"
#include "MatchSets.h"

namespace
{
	// bot playing skill (config "*_bot_skill", ScriptedInputSource::setSkill)
	const int BOT_SKILL[] = {25, 50, 75, 100};
	const TextManager::STRING STRENGTH_NAME[] = {
		TextManager::OP_WEAK, TextManager::OP_MEDIUM, TextManager::OP_STRONG, TextManager::OP_EXPERT};
	constexpr int STRENGTH_COUNT = 4;

	const int SPEED_FPS[] = {50, 60, 75, 90, 105, 120};   // 75 = normal speed
	constexpr int SPEED_COUNT = 6;

	const int POINTS[] = {2, 5, 10, 15, 20, 25, 40, 50};
	constexpr int POINTS_COUNT = 8;

	const int SETS[] = {1, 3, 5};          ///< sets of the match (MatchSets.h)
	constexpr int SETS_COUNT = 3;

	const char* SIDE_PREFIX[2] = {"left", "right"};

	constexpr float FIRST_ROW = 56.f;
	constexpr float ROW_STEP = 48.f;

	template<int N>
	int closest(const int (&values)[N], int value)
	{
		int best = 0;
		for (int i = 1; i < N; ++i)
			if (std::abs(values[i] - value) < std::abs(values[best] - value))
				best = i;
		return best;
	}

	std::string prettyName(std::string file)
	{
		file = file.substr(0, file.rfind('.'));
		std::replace(file.begin(), file.end(), '_', ' ');
		return file;
	}
}

NewGameState::NewGameState() = default;
NewGameState::~NewGameState() = default;

void NewGameState::init()
{
	mConfig.loadFile("config.xml");

	mPlayers = FileSystem::getSingleton().enumerateFiles("scripts", ".lua", false);
	std::sort(mPlayers.begin(), mPlayers.end());
	mPlayers.insert(mPlayers.begin(), std::string());   // human

	for (int side = 0; side < 2; ++side)
	{
		const std::string p = SIDE_PREFIX[side];
		if (!mConfig.getBool(p + "_player_human"))
		{
			auto it = std::find(mPlayers.begin() + 1, mPlayers.end(), mConfig.getString(p + "_script_name"));
			mPlayer[side] = it == mPlayers.end() ? 0 : int(it - mPlayers.begin());
		}
		mStrength[side] = closest(BOT_SKILL, mConfig.getInteger(p + "_bot_skill", 50));
	}

	mRules = FileSystem::getSingleton().enumerateFiles("rules", ".lua", true);
	// the trainings have their own menu (Training)
	mRules.erase(std::remove_if(mRules.begin(), mRules.end(), [](const std::string& r) {
		return r == "training.lua" || r == "serve_training.lua" || r == "receive_training.lua";
	}), mRules.end());
	std::sort(mRules.begin(), mRules.end());
	auto rule = std::find(mRules.begin(), mRules.end(), mConfig.getString("rules", "default.lua"));
	if (rule == mRules.end())   // (a training was the last rules: the default ones)
		rule = std::find(mRules.begin(), mRules.end(), std::string("default.lua"));
	mRule = rule == mRules.end() ? 0 : int(rule - mRules.begin());

	mSpeed = closest(SPEED_FPS, mConfig.getInteger("gamefps", 75));
	mPoints = closest(POINTS, mConfig.getInteger("scoretowin", 15));
	mSets = closest(SETS, mConfig.getInteger("match_sets", 1));

	mBackgrounds = FileSystem::getSingleton().enumerateFiles("backgrounds", ".bmp", true);
	Story::filterBackgrounds(mBackgrounds);   // the classic one after the story
	std::sort(mBackgrounds.begin(), mBackgrounds.end());
	auto bg = std::find(mBackgrounds.begin(), mBackgrounds.end(), mConfig.getString("background"));
	mBackground = bg == mBackgrounds.end() ? 0 : int(bg - mBackgrounds.begin());
	mAbilities = mConfig.getBool(Abilities::CONFIG_ENABLED, true);
}

void NewGameState::save()
{
	for (int side = 0; side < 2; ++side)
	{
		const std::string p = SIDE_PREFIX[side];
		mConfig.setBool(p + "_player_human", mPlayer[side] == 0);
		if (mPlayer[side] != 0)
			mConfig.setString(p + "_script_name", mPlayers.at(mPlayer[side]));
		mConfig.setInteger(p + "_bot_skill", BOT_SKILL[mStrength[side]]);
		mConfig.setInteger(p + "_script_strength", 0);   // the skill layer does it
	}
	if (!mRules.empty())
		mConfig.setString("rules", mRules.at(mRule));
	mConfig.setInteger("gamefps", SPEED_FPS[mSpeed]);
	mConfig.setInteger("scoretowin", POINTS[mPoints]);
	mConfig.setInteger("match_sets", SETS[mSets]);
	if (!mBackgrounds.empty())
		mConfig.setString("background", mBackgrounds.at(mBackground));
	mConfig.setBool(Abilities::CONFIG_ENABLED, mAbilities);
	mConfig.saveFile("config.xml");
}

void NewGameState::step_impl()
{
	IMGUI& g = getIMGUI();
	g.doCursor();
	ui::screenBackground(g, 0.45f);
	ui::title(g, g.getText(TextManager::NG_TITLE), 14);

	float y = FIRST_ROW;
	const TextManager::STRING sideName[2] = {TextManager::OP_LEFT_PLAYER, TextManager::OP_RIGHT_PLAYER};
	for (int side = 0; side < 2; ++side)
	{
		const bool human = mPlayer[side] == 0;
		const std::string who = human ? g.getText(TextManager::NG_HUMAN) : mPlayers.at(mPlayer[side]);
		ui::stepper(g, y, g.getText(sideName[side]), who, mPlayer[side], mPlayers.size());
		y += ROW_STEP;
		ui::stepper(g, y, "  " + g.getText(TextManager::OP_DIFFICULTY), g.getText(STRENGTH_NAME[mStrength[side]]),
		            mStrength[side], STRENGTH_COUNT, !human);
		y += ROW_STEP;
	}

	if (!mRules.empty())
		ui::stepper(g, y, g.getText(TextManager::OP_RULES), prettyName(mRules.at(mRule)), mRule, mRules.size());
	y += ROW_STEP;

	std::stringstream speed;
	speed << SPEED_FPS[mSpeed] * 100 / 75 << "%";
	ui::stepper(g, y, g.getText(TextManager::OP_SPEED), speed.str(), mSpeed, SPEED_COUNT);
	y += ROW_STEP;

	ui::stepper(g, y, g.getText(TextManager::NG_POINTS), std::to_string(POINTS[mPoints]), mPoints, POINTS_COUNT);
	y += ROW_STEP;

	ui::stepper(g, y, g.textMgr().translate("match length"), g.textMgr().translate(setsKey(SETS[mSets])), mSets, SETS_COUNT);
	y += ROW_STEP;

	if (!mBackgrounds.empty() &&
	    ui::stepper(g, y, g.getText(TextManager::OP_BACKGROUND), prettyName(mBackgrounds.at(mBackground)),
	                mBackground, mBackgrounds.size()))
	{
		getApp().getRenderManager().setBackground("backgrounds/" + mBackgrounds.at(mBackground));
	}
	y += ROW_STEP;

	ui::toggle(g, y, g.getText(TextManager::ST_ABILITIES), mAbilities);

	if (ui::button(g, Vector2(220, 558), g.getText(TextManager::ST_BACK)) || is_exiting())
	{
		save();
		switchState(new MainMenuState());
		return;
	}

	if (ui::button(g, Vector2(580, 558), g.getText(TextManager::NG_PLAY), true, 260))
	{
		save();
		try
		{
			switchState(new LocalGameState());
		}
		catch (const ScriptException& except)
		{
			FILE* file = fopen("lualog.txt", "wb");
			if (file)
			{
				fprintf(file, "Lua Error: %s\n", except.luaerror.c_str());
				fclose(file);
			}
		}
	}
}

const char* NewGameState::getStateName() const
{
	return "NewGameState";
}
