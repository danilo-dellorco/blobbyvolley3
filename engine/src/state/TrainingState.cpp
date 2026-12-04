/*=============================================================================
Blobby Volley 3 - the Training menu (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "TrainingState.h"

#include <string>

#include "BlobbyApp.h"
#include "IMGUI.h"
#include "GuideState.h"
#include "LocalGameState.h"
#include "RenderManager.h"
#include "TextManager.h"
#include "Tutorial.h"
#include "UiKit.h"

namespace
{
	const Color DONE_COLOR{90, 200, 110};
	const Color OPEN_COLOR{110, 110, 130};
	const Color CHALLENGE_COLOR{200, 120, 230};

	std::string tr(IMGUI& g, const char* english)
	{
		return g.textMgr().translate(english);
	}

	/// a wide row: a coloured edge, the title, a line under it; true when tapped
	bool row(IMGUI& g, float y, float h, const std::string& title, const std::string& line, const Color& edge,
	         bool selected, const std::string& right = "")
	{
		g.doOverlay(g.getNextId(), Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X1, y + h), Color(10, 10, 24), selected ? 0.9f : 0.7f);
		g.doOverlay(g.getNextId(), Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X0 + 6, y + h), edge, 1.f);
		if (selected)
			g.doOverlay(g.getNextId(), Vector2(ui::ROW_X0 + 6, y + h - 3), Vector2(ui::ROW_X1, y + h), ui::ACCENT, 1.f);
		g.doText(g.getNextId(), Vector2(ui::ROW_X0 + 22, y + (h > 60.f ? 10.f : 2.f)), title, TF_NORMAL);
		g.doText(g.getNextId(), Vector2(ui::ROW_X0 + 22, y + h - (h > 60.f ? 30.f : 17.f)), line, TF_SMALL_FONT);
		if (!right.empty())
			g.doText(g.getNextId(), Vector2(ui::ROW_X1 - 16, y + h / 2 - 8), right, TF_SMALL_FONT | TF_HIGHLIGHT | TF_ALIGN_RIGHT);
		return g.doClickArea(g.getNextId(), Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X1, y + h));
	}

	LocalGameState::TrainMode modeOf(int lesson)
	{
		switch (Tutorial::info(lesson).mode)
		{
		case Tutorial::Mode::SERVE: return LocalGameState::TRAIN_SERVE;
		case Tutorial::Mode::RECEIVE: return LocalGameState::TRAIN_RECEIVE;
		default: return LocalGameState::TRAIN_FREE;
		}
	}
}

TrainingState::TrainingState(bool tutorial, int lesson) : mTutorial(tutorial), mLast(lesson)
{
	if (lesson >= 0 && lesson < Tutorial::COUNT)
		mSection = Tutorial::info(lesson).section;
	for (int i = 0; i < Tutorial::COUNT; ++i)
	{
		mLearned[i] = Tutorial::learned(i);
		mLearnedCount += mLearned[i] && !Tutorial::info(i).optional ? 1 : 0;
	}
}

TrainingState::~TrainingState() = default;

void TrainingState::step_impl()
{
	IMGUI& g = getIMGUI();
	g.doCursor();
	ui::screenBackground(g, 0.5f);
	if (mTutorial)
	{
		stepTutorial();
		return;
	}
	ui::title(g, tr(g, "training"), 14);

	// the four ways to train, one wide row each
	struct Entry { const char* title; const char* line; };
	static const Entry ENTRIES[] = {
		{"tutorial", "the basics, one task at a time"},
		{"free training", "play freely: no score, quick powers"},
		{"serve training", "you serve again and again"},
		{"receive training", "the bot serves, you receive"},
		{nullptr, "the rules, the powers, the serve"},   // the game guide
	};
	const int learned = mLearnedCount;
	const int required = Tutorial::requiredCount();
	float y = 80.f;
	for (int i = 0; i < 5; ++i)
	{
		const std::string right = i == 0 ? std::to_string(learned) + " / " + std::to_string(required) : "";
		const Color edge = i == 0 ? (learned >= required ? DONE_COLOR : ui::ACCENT) : OPEN_COLOR;
		const std::string title = ENTRIES[i].title ? tr(g, ENTRIES[i].title) : g.getText(TextManager::GUIDE_TITLE);
		if (row(g, y, 74.f, title, tr(g, ENTRIES[i].line), edge, false, right))
		{
			if (i == 0)
			{
				mTutorial = true;
				return;
			}
			if (i == 4)
			{
				switchState(new GuideState());
				return;
			}
			const LocalGameState::TrainMode mode = i == 1 ? LocalGameState::TRAIN_FREE
			                                     : i == 2 ? LocalGameState::TRAIN_SERVE : LocalGameState::TRAIN_RECEIVE;
			switchState(LocalGameState::training(mode));
			return;
		}
		y += 84.f;
	}

	if (ui::button(g, Vector2(400, 558), g.getText(TextManager::ST_BACK)) || is_exiting())
		switchState(new MainMenuState());
}

/* The tutorial: its three sections (the basics, the physics, advanced and
   new), each with its lessons learned so far; a tap opens its lessons */
void TrainingState::stepTutorial()
{
	if (mSection >= 0)
	{
		stepSection();
		return;
	}
	IMGUI& g = getIMGUI();
	ui::title(g, tr(g, "tutorial"), 14);
	// the section of the first lesson not learned yet is the one to play next
	int next = -1;
	for (int i = 0; i < Tutorial::COUNT && next < 0; ++i)
		if (!mLearned[i] && !Tutorial::info(i).optional)
			next = Tutorial::info(i).section;
	float y = 100.f;
	for (int s = 0; s < Tutorial::SECTIONS; ++s)
	{
		const Tutorial::SectionInfo& sec = Tutorial::section(s);
		int learned = 0, required = 0;
		for (int i = sec.first; i <= sec.last; ++i)
			if (!Tutorial::info(i).optional)
			{
				++required;
				learned += mLearned[i] ? 1 : 0;
			}
		const Color edge = learned >= required ? DONE_COLOR : s == next ? ui::ACCENT : OPEN_COLOR;
		const std::string title = std::to_string(s + 1) + ". " + tr(g, sec.title);
		if (row(g, y, 90.f, title, tr(g, sec.line), edge, s == next,
		        std::to_string(learned) + " / " + std::to_string(required)))
		{
			mSection = s;
			mLast = -1;
			return;
		}
		y += 104.f;
	}
	// the reward of every lesson, the challenge too
	bool all = true;
	for (int i = 0; i < Tutorial::COUNT; ++i)
		all = all && mLearned[i];
	g.doText(g.getNextId(), Vector2(400, y + 20.f),
	         tr(g, all ? "unlocked: the graduate's cap!" : "every lesson, the challenge too: a cap for your blob"),
	         TF_ALIGN_CENTER | TF_SMALL_FONT | (all ? TF_HIGHLIGHT : 0));
	if (ui::button(g, Vector2(400, 562), g.getText(TextManager::ST_BACK)) || is_exiting())
		mTutorial = false;
}

/* The lessons of the open section: the next one to play highlighted, the
   learned ones marked, the optional challenge set apart */
void TrainingState::stepSection()
{
	IMGUI& g = getIMGUI();
	const Tutorial::SectionInfo& sec = Tutorial::section(mSection);
	ui::title(g, tr(g, sec.title), 14);
	// the first lesson not learned yet is the one to play next
	int next = -1;
	for (int i = sec.first; i <= sec.last && next < 0; ++i)
		if (!mLearned[i] && !Tutorial::info(i).optional)
			next = i;
	float y = 64.f;
	const float h = 46.f;
	for (int i = sec.first; i <= sec.last; ++i)
	{
		const Tutorial::Info& lesson = Tutorial::info(i);
		const bool done = mLearned[i];
		const std::string title = std::to_string(i - sec.first + 1) + ". " + tr(g, lesson.title);
		const Color edge = done ? DONE_COLOR : i == next ? ui::ACCENT : lesson.optional ? CHALLENGE_COLOR : OPEN_COLOR;
		const std::string right = done ? tr(g, "learned") : lesson.optional ? tr(g, "optional") : "";
		if (row(g, y, h, title, tr(g, lesson.task), edge, i == next || i == mLast, right))
		{
			switchState(LocalGameState::training(modeOf(i), i));
			return;
		}
		y += h + 4.f;
	}
	if (ui::button(g, Vector2(400, 562), g.getText(TextManager::ST_BACK)) || is_exiting())
		mSection = -1;
}

const char* TrainingState::getStateName() const
{
	return "TrainingState";
}
