/*=============================================================================
Blobby Volley 3 - statistics screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "StatsState.h"

#include <algorithm>
#include <string>
#include <vector>

#include "IMGUI.h"
#include "TextManager.h"
#include "UiKit.h"

namespace
{
	constexpr int VISIBLE_ROWS = 6;
	constexpr float ROW_H = 46.f;
	constexpr float ROW_PITCH = 52.f;
	constexpr float LIST_Y = 198.f;
}

void StatsState::init()
{
	Stats::sync();
	mTotals = Stats::load();
}

void StatsState::step_impl()
{
	IMGUI& g = getIMGUI();
	ui::screenBackground(g);
	ui::title(g, g.getText(TextManager::STAT_TITLE), 14.f);

	// overall match statistics: two columns
	const std::pair<TextManager::STRING, int> rows[] = {
		{TextManager::STAT_PLAYED, mTotals.played},
		{TextManager::STAT_WON, mTotals.won},
		{TextManager::STAT_POINTS, mTotals.points},
		{TextManager::STAT_POWERS, mTotals.powers},
		{TextManager::STAT_RALLY, mTotals.longestRally},
	};
	for (int i = 0; i < 5; ++i)
	{
		const float x = i < 3 ? 50.f : 430.f;
		const float yy = 54.f + (i < 3 ? i : i - 3) * 26.f;
		g.doText(GEN_ID, Vector2(x, yy), g.getText(rows[i].first) + ": " + std::to_string(rows[i].second), TF_SMALL_FONT);
	}

	const auto& list = Stats::achievements();
	int totalUnlocked = 0;
	for (std::size_t i = 0; i < list.size(); ++i)
		if (i < mTotals.unlocked.size() && mTotals.unlocked[i])
			++totalUnlocked;
	g.doText(GEN_ID, Vector2(430.f, 54.f + 2 * 26.f),
	         g.getText(TextManager::ACH_TITLE) + ": " + std::to_string(totalUnlocked) + " / " + std::to_string(list.size()),
	         TF_SMALL_FONT | TF_HIGHLIGHT);

	// section tabs
	std::vector<std::string> tabs;
	tabs.reserve(Stats::SECTIONS);
	for (int s = 0; s < Stats::SECTIONS; ++s)
		tabs.push_back(g.textMgr().translate(Stats::sectionName(s)));
	const int newSection = ui::tabBar(g, tabs, mSection, 138.f);
	if (newSection != mSection)
	{
		mSection = newSection;
		mScroll = 0;
	}

	// achievements in the selected section
	std::vector<int> indices;
	int sectionUnlocked = 0;
	for (int i = 0; i < (int)list.size(); ++i)
	{
		if (list[i].section == mSection)
		{
			indices.push_back(i);
			if (i < (int)mTotals.unlocked.size() && mTotals.unlocked[i])
				++sectionUnlocked;
		}
	}

	const int maxOffset = std::max(0, (int)indices.size() - VISIBLE_ROWS);
	mScroll = std::max(0, std::min(mScroll, maxOffset));
	const int end = std::min((int)indices.size(), mScroll + VISIBLE_ROWS);
	float y = LIST_Y;
	for (int k = mScroll; k < end; ++k)
	{
		const int idx = indices[k];
		const Stats::Achievement& a = list[idx];
		const bool on = idx < (int)mTotals.unlocked.size() && mTotals.unlocked[idx];
		g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X1, y + ROW_H), Color(10, 10, 24), on ? 0.8f : 0.5f);
		g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X0 + 6, y + ROW_H),
		            on ? ui::ACCENT : Color(60, 60, 80), 1.f);
		g.doText(GEN_ID, Vector2(ui::ROW_X0 + 18, y + 2), g.textMgr().translate(a.name), on ? TF_HIGHLIGHT : TF_NORMAL);
		g.doText(GEN_ID, Vector2(ui::ROW_X0 + 18, y + 25), g.textMgr().translate(a.desc), TF_SMALL_FONT);
		if (a.counter != Stats::Counter::NONE)
		{
			const int val = std::min(mTotals.counters[(int)a.counter], a.target);
			g.doText(GEN_ID, Vector2(ui::ROW_X1 - 14, y + 13),
			         std::to_string(val) + " / " + std::to_string(a.target),
			         TF_ALIGN_RIGHT | TF_SMALL_FONT | (on ? TF_HIGHLIGHT : 0));
		}
		y += ROW_PITCH;
	}

	g.doText(GEN_ID, Vector2(ui::ROW_X0 + 6, 542.f),
	         std::to_string(sectionUnlocked) + " / " + std::to_string(indices.size()),
	         TF_SMALL_FONT | TF_HIGHLIGHT);
	ui::scrollButtons(g, Vector2(705, 552), mScroll, maxOffset);
	if (ui::button(g, Vector2(400, 552), g.getText(TextManager::ST_BACK)) || is_exiting())
		switchState(new MainMenuState());
}

const char* StatsState::getStateName() const
{
	return "StatsState";
}
