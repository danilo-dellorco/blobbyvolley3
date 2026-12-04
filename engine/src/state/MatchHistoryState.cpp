/*=============================================================================
Blobby Volley 3 - match history screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "MatchHistoryState.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <sstream>

#include <SDL.h>

#include "IMGUI.h"
#include "InputManager.h"
#include "RenderManager.h"
#include "SettingsState.h"
#include "LocalGameState.h"
#include "MatchSets.h"
#include "TextManager.h"
#include "UiKit.h"
#include "View.h"

namespace
{
	constexpr int PER_PAGE = 7;
	constexpr float LIST_TOP = 78.f;
	constexpr float TEXT_TOP = 68.f, TEXT_BOTTOM = 490.f;
	constexpr float LINE_H = 19.f;
	constexpr float WRAP = 710.f;

	/// greedy word wrap with the proportional font, keeping the indent
	std::vector<std::string> wrap(const std::string& text, unsigned flags, float width)
	{
		std::vector<std::string> out;
		std::istringstream in(text);
		std::string raw;
		while (std::getline(in, raw))
		{
			if (!raw.empty() && raw.back() == '\r')
				raw.pop_back();
			if (raw.empty())
			{
				out.push_back("");
				continue;
			}
			std::istringstream words(raw);
			std::string word, line;
			while (words >> word)
			{
				const std::string test = line.empty() ? word : line + " " + word;
				if (!line.empty() && RenderManager::textWidth(test, flags) > width)
				{
					out.push_back(line);
					line = "    " + word;
				}
				else
					line = test;
			}
			out.push_back(line);
		}
		return out;
	}

	std::string dateText(long long date)
	{
		const std::time_t t = (std::time_t)date;
		std::tm tm{};
#if defined(_WIN32)
		localtime_s(&tm, &t);
#else
		localtime_r(&t, &tm);
#endif
		char buf[32];
		std::strftime(buf, sizeof(buf), "%d/%m %H:%M", &tm);
		return buf;
	}
}

MatchHistoryState::MatchHistoryState(const std::string& open) : mOpenBase(open)
{
}

void MatchHistoryState::init()
{
	mEntries = MatchHistory::list();
	mOpen = -1;
	if (!mOpenBase.empty())
		for (std::size_t i = 0; i < mEntries.size(); ++i)
			if (mEntries[i].base == mOpenBase)
			{
				mPage = int(i) / PER_PAGE;
				openMatch(int(i));
			}
}

bool MatchHistoryState::pointerDown() const
{
#if BLOBBY_ON_MOBILE
	for (int d = 0; d < SDL_GetNumTouchDevices(); ++d)
	{
		const SDL_TouchID dev = SDL_GetTouchDevice(d);
		if (dev > 0 && SDL_GetNumTouchFingers(dev) > 0)
			return true;
	}
#endif
	return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
}

Vector2 MatchHistoryState::pointer()
{
#if BLOBBY_ON_MOBILE
	for (int d = 0; d < SDL_GetNumTouchDevices(); ++d)
	{
		const SDL_TouchID dev = SDL_GetTouchDevice(d);
		if (dev > 0 && SDL_GetNumTouchFingers(dev) > 0)
			if (SDL_Finger* f = SDL_GetTouchFinger(dev, 0))
				return InputManager::frameFromWindow(f->x, f->y);
	}
#endif
	return getInputMgr().position();
}

void MatchHistoryState::openMatch(int index)
{
	mOpen = index;
	mScroll = 0.f;
	mConfirmDelete = false;
	std::string text;
	if (!MatchHistory::read(mEntries[index].base + ".txt", text))
		text = getIMGUI().textMgr().translate("this match has no account");
	mLines = wrap(text, TF_SMALL_FONT, WRAP);
	getIMGUI().resetSelection();
}

void MatchHistoryState::step_impl()
{
	if (mOpen >= 0 && mOpen < (int)mEntries.size())
		stepMatch();
	else
		stepList();
}

void MatchHistoryState::stepList()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::screenBackground(g, 0.75f);
	ui::title(g, tm.translate("saved matches"));

	if (mEntries.empty())
		g.doText(GEN_ID, Vector2(400, 250), tm.translate("no matches yet: save a match to find it here"),
		         TF_ALIGN_CENTER | TF_SMALL_FONT);

	const int pages = std::max(1, (int(mEntries.size()) + PER_PAGE - 1) / PER_PAGE);
	mPage = std::max(0, std::min(mPage, pages - 1));
	float y = LIST_TOP;
	for (int i = mPage * PER_PAGE; i < std::min((int)mEntries.size(), (mPage + 1) * PER_PAGE); ++i)
	{
		const MatchHistory::Entry& e = mEntries[i];
		std::string label = dateText(e.date) + "   " + e.title;
		if (e.mode != "match")
			label += "  (" + tm.translate(e.mode) + ")";
		if (!e.completed)
			label += "  - " + tm.translate("unfinished");
		const bool open = ui::linkRow(g, y, label);
		// multi-set: the score of each set, after the title or under it
		if (!e.sets.empty())
		{
			const std::string sets = setScoresText(e.sets);
			const float after = ui::ROW_X0 + 24 + RenderManager::textWidth(label);
			if (after + RenderManager::textWidth(sets, TF_SMALL_FONT) < ui::VALUE_X1 - 48)
				g.doText(GEN_ID, Vector2(after, y + 21), sets, TF_SMALL_FONT | TF_HIGHLIGHT);
			else
				g.doText(GEN_ID, Vector2(ui::VALUE_X1 - 48, y + 37), sets, TF_ALIGN_RIGHT | TF_SMALL_FONT | TF_HIGHLIGHT);
		}
		if (open)
		{
			openMatch(i);
			return;
		}
		y += 58.f;
	}

	if (pages > 1)
	{
		g.doText(GEN_ID, Vector2(400, 494), std::to_string(mPage + 1) + " / " + std::to_string(pages), TF_ALIGN_CENTER | TF_SMALL_FONT);
		if (mPage > 0 && ui::button(g, Vector2(170, 560), tm.translate("newer"), false, 160))
			--mPage;
		if (mPage < pages - 1 && ui::button(g, Vector2(630, 560), tm.translate("older"), false, 160))
			++mPage;
	}
	if (ui::button(g, Vector2(400, 560), g.getText(TextManager::ST_BACK), false, 200) || is_exiting())
		switchState(new SettingsState(SettingsState::TAB_MORE));
}

void MatchHistoryState::stepMatch()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	const MatchHistory::Entry& e = mEntries[mOpen];
	ui::screenBackground(g, 0.8f);

	// the account, dragged with a finger (or the wheel)
	const float viewH = TEXT_BOTTOM - TEXT_TOP;
	const float total = mLines.size() * LINE_H + 10.f;
	const float maxScroll = std::max(0.f, total - viewH);
	const bool down = pointerDown();
	const Vector2 p = pointer();
	if (down && !mWasDown && p.y > TEXT_TOP && p.y < TEXT_BOTTOM)
	{
		mDragging = true;
		mDragY = p.y;
		mDragScroll = mScroll;
	}
	else if (down && mDragging)
		mScroll = mDragScroll + (mDragY - p.y);
	else if (!down)
		mDragging = false;
	mWasDown = down;
	if (getInputMgr().mouseWheelUp() || getInputMgr().isKeyPressed(SDLK_UP))
		mScroll -= 60.f;
	if (getInputMgr().mouseWheelDown() || getInputMgr().isKeyPressed(SDLK_DOWN))
		mScroll += 60.f;
	mScroll = std::max(0.f, std::min(mScroll, maxScroll));

	g.doOverlay(GEN_ID, Vector2(ui::ROW_X0 - 6, TEXT_TOP - 4), Vector2(ui::ROW_X1 + 6, TEXT_BOTTOM + 4), Color(8, 8, 16), 0.72f);
	float y = TEXT_TOP - mScroll;
	for (const std::string& line : mLines)
	{
		if (y > TEXT_TOP - LINE_H && y < TEXT_BOTTOM)
		{
			// the rallies stand out
			const bool head = line.compare(0, 6, "rally ") == 0 || line.compare(0, 8, "scambio ") == 0;
			g.doText(GEN_ID, Vector2(ui::ROW_X0 + 10, y), line, TF_SMALL_FONT | (head ? TF_HIGHLIGHT : 0));
		}
		y += LINE_H;
	}
	if (maxScroll > 0.f)
	{
		const float thumb = std::max(30.f, viewH * viewH / total);
		const float ty = TEXT_TOP + (viewH - thumb) * (mScroll / maxScroll);
		g.doOverlay(GEN_ID, Vector2(772, TEXT_TOP), Vector2(777, TEXT_BOTTOM), Color(255, 255, 255), 0.12f);
		g.doOverlay(GEN_ID, Vector2(772, ty), Vector2(777, ty + thumb), ui::ACCENT, 0.8f);
	}

	const float x0 = -static_cast<float>(View::offsetX());
	const float x1 = 800.f + static_cast<float>(View::offsetX());
	g.doOverlay(GEN_ID, Vector2(x0, 0), Vector2(x1, TEXT_TOP - 4.f), Color(8, 8, 16), 0.95f);
	ui::title(g, e.title);
	if (!e.sets.empty())
		g.doText(GEN_ID, Vector2(400, TEXT_TOP - 20), tm.translate("set scores") + ": " + setScoresText(e.sets),
		         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
	g.doOverlay(GEN_ID, Vector2(x0, TEXT_BOTTOM + 4.f), Vector2(x1, 600), Color(8, 8, 16), 0.95f);

	// buttons: two rows
	const float r1 = 520.f, r2 = 572.f;
	if (e.replay && ui::button(g, Vector2(150, r1), tm.translate("watch replay"), true, 240))
	{
		switchState(LocalGameState::watch("history:" + e.base, e.base));
		return;
	}
	if (ui::button(g, Vector2(400, r1), tm.translate("share text"), false, 220))
	{
		std::string text;
		MatchHistory::read(e.base + ".txt", text);
		mStatus = tm.translate(MatchHistory::share("Blobby Volley 3 - " + e.title, text) ? "sent" : "cannot share");
		mStatusTicks = SDL_GetTicks();
	}
	if (ui::button(g, Vector2(650, r1), tm.translate("share data"), false, 220))
	{
		std::string text;
		MatchHistory::read(e.base + ".jsonl", text);
		mStatus = tm.translate(MatchHistory::share("Blobby Volley 3 match log " + e.base, text) ? "sent" : "cannot share");
		mStatusTicks = SDL_GetTicks();
	}
	if (ui::button(g, Vector2(150, r2), g.getText(mConfirmDelete ? TextManager::TR_SURE : TextManager::RP_DELETE), false, 240))
	{
		if (mConfirmDelete)
		{
			MatchHistory::remove(e.base);
			mEntries.erase(mEntries.begin() + mOpen);
			mOpen = -1;
			mOpenBase.clear();
			return;
		}
		mConfirmDelete = true;
	}
	if (ui::button(g, Vector2(650, r2), g.getText(TextManager::ST_BACK), false, 220) || is_exiting())
	{
		mOpen = -1;
		mOpenBase.clear();
		g.resetSelection();
		return;
	}
	if (!mStatus.empty() && SDL_GetTicks() - mStatusTicks < 2500)
		g.doText(GEN_ID, Vector2(400, r2 - 10), mStatus, TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
}

const char* MatchHistoryState::getStateName() const
{
	return "MatchHistoryState";
}
