/*=============================================================================
Blobby Volley 3 - changelog screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "ChangelogState.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>

#include <SDL.h>

#include "FileRead.h"
#include "IMGUI.h"
#include "InputManager.h"
#include "RenderManager.h"
#include "SettingsState.h"
#include "TextManager.h"
#include "UiKit.h"
#include "UpdateChecker.h"
#include "View.h"

namespace
{
	constexpr float TOP = 68.f, BOTTOM = 525.f;
	constexpr float WRAP = 690.f;

	float height(int kind)
	{
		switch (kind)
		{
			case 0: return 38.f;   // version
			case 1: return 28.f;   // section
			case 4: return 12.f;   // gap
			default: return 19.f;  // entry lines
		}
	}

	std::string readText(const std::string& name)
	{
		FileRead file(name);
		const auto bytes = file.readRawBytes(file.length());
		return std::string(bytes.begin(), bytes.end());
	}

	/// greedy word wrap with the proportional font
	std::vector<std::string> wrap(const std::string& text, unsigned flags, float width)
	{
		std::vector<std::string> lines;
		std::istringstream words(text);
		std::string word, line;
		while (words >> word)
		{
			const std::string test = line.empty() ? word : line + " " + word;
			if (!line.empty() && RenderManager::textWidth(test, flags) > width)
			{
				lines.push_back(line);
				line = word;
			}
			else
				line = test;
		}
		if (!line.empty())
			lines.push_back(line);
		return lines;
	}

	/// Strips markdown tokens unsupported by Blobby's bitmap font (`#`, `>`, quotes, backticks, `**`).
	std::string sanitizeForFont(const std::string& s)
	{
		std::string out;
		out.reserve(s.size());
		for (std::size_t i = 0; i < s.size(); ++i)
		{
			const char c = s[i];
			if (c == '*' && i + 1 < s.size() && s[i + 1] == '*')
			{
				++i;
				continue;
			}
			if (c == '`' || c == '#' || c == '>')
				continue;
			if (c == '"')
			{
				out.push_back('\'');
				continue;
			}
			out.push_back(c);
		}
		return out;
	}

	std::string formatGithubRelease(const std::string& tag, const std::string& body)
	{
		std::ostringstream out;
		if (!tag.empty())
			out << "v" << tag << "\n";

		std::istringstream in(body);
		std::string line;
		while (std::getline(in, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();

			std::size_t start = line.find_first_not_of(" \t");
			if (start == std::string::npos)
			{
				out << "\n";
				continue;
			}
			line = line.substr(start);

			if (line[0] == '#')
			{
				std::size_t h = line.find_first_not_of("# \t");
				if (h != std::string::npos)
				{
					std::string title = sanitizeForFont(line.substr(h));
					if (!title.empty() && title.back() != ':')
						title.push_back(':');
					out << title << "\n";
				}
			}
			else if (line.size() >= 2 && (line[0] == '-' || line[0] == '*' || line[0] == '+') && line[1] == ' ')
			{
				out << "- " << sanitizeForFont(line.substr(2)) << "\n";
			}
			else
			{
				out << sanitizeForFont(line) << "\n";
			}
		}
		return out.str();
	}
}

bool ChangelogState::isPointerDown() const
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

Vector2 ChangelogState::getPointerPos()
{
#if BLOBBY_ON_MOBILE
	for (int d = 0; d < SDL_GetNumTouchDevices(); ++d)
	{
		const SDL_TouchID dev = SDL_GetTouchDevice(d);
		if (dev > 0 && SDL_GetNumTouchFingers(dev) > 0)
		{
			if (SDL_Finger* f = SDL_GetTouchFinger(dev, 0))
				return InputManager::frameFromWindow(f->x, f->y);
		}
	}
#endif
	return getInputMgr().position();
}

void ChangelogState::buildItems(const std::string& text, bool onlyFirstVersion)
{
	mItems.clear();
	std::istringstream in(text);
	std::string line;
	bool seenVersion = false;
	while (std::getline(in, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		const bool isVersion = line.size() > 1 && line[0] == 'v' && line[1] >= '0' && line[1] <= '9';
		if (isVersion)
		{
			if (onlyFirstVersion && seenVersion)
				break;
			seenVersion = true;
			mItems.push_back({Kind::VERSION, line});
		}
		else if (line.empty())
			mItems.push_back({Kind::GAP, ""});
		else if (line.back() == ':')
			mItems.push_back({Kind::SECTION, line});
		else
		{
			const bool entry = line.compare(0, 2, "- ") == 0;
			const auto parts = wrap(entry ? line.substr(2) : line, TF_SMALL_FONT, WRAP);
			for (std::size_t i = 0; i < parts.size(); ++i)
				mItems.push_back({i == 0 ? Kind::ENTRY : Kind::CONTINUED, parts[i]});
		}
	}

	mTotalHeight = 0.f;
	for (const auto& item : mItems)
		mTotalHeight += height((int)item.kind);
	mTotalHeight += 24.f;
}

void ChangelogState::loadLocalFallback()
{
	std::string text;
	try
	{
		text = readText("changelog_" + getIMGUI().textMgr().getLang() + ".txt");
	}
	catch (const std::exception&)
	{
		try
		{
			text = readText("changelog_en.txt");
		}
		catch (const std::exception& e)
		{
			std::cerr << "changelog: " << e.what() << std::endl;
		}
	}
	buildItems(text, true);
}

void ChangelogState::init()
{
	mItems.clear();
	mWaitingRemote = false;

	UpdateStatus st = UpdateChecker::status();
	if ((st == UpdateStatus::UpToDate || st == UpdateStatus::UpdateAvailable) && !UpdateChecker::releaseNotes().empty())
	{
		buildItems(formatGithubRelease(UpdateChecker::latestVersion(), UpdateChecker::releaseNotes()), false);
	}
	else
	{
		if (st == UpdateStatus::Idle || st == UpdateStatus::Error)
		{
			UpdateChecker::checkAsync(true);
			st = UpdateChecker::status();
		}
		if (st == UpdateStatus::Checking)
		{
			mWaitingRemote = true;
			buildItems(getIMGUI().textMgr().translate("loading changelog..."), false);
		}
		else
		{
			loadLocalFallback();
		}
	}

	mScrollY = 0.f;
	mVelocityY = 0.f;
	mWasPointerDown = false;
	mDraggingContent = false;
	mDraggingScrollbar = false;
	mLastFrameTicks = SDL_GetTicks();
}

void ChangelogState::step_impl()
{
	if (mWaitingRemote && UpdateChecker::status() != UpdateStatus::Checking)
	{
		mWaitingRemote = false;
		const UpdateStatus st = UpdateChecker::status();
		if ((st == UpdateStatus::UpToDate || st == UpdateStatus::UpdateAvailable) && !UpdateChecker::releaseNotes().empty())
			buildItems(formatGithubRelease(UpdateChecker::latestVersion(), UpdateChecker::releaseNotes()), false);
		else
			loadLocalFallback();
		mScrollY = 0.f;
		mVelocityY = 0.f;
	}

	IMGUI& g = getIMGUI();
	ui::screenBackground(g, 0.75f);

	const float viewH = BOTTOM - TOP;
	const float maxScroll = std::max(0.f, mTotalHeight - viewH);

	const unsigned int now = SDL_GetTicks();
	float dt = mLastFrameTicks == 0 ? 0.016f : (now - mLastFrameTicks) * 0.001f;
	if (dt > 0.05f) dt = 0.05f;
	if (dt < 0.001f) dt = 0.001f;
	mLastFrameTicks = now;

	const bool pointerDown = isPointerDown();
	const Vector2 ptr = getPointerPos();

	if (pointerDown && !mWasPointerDown)
	{
		if (ptr.y >= TOP && ptr.y <= BOTTOM)
		{
			if (maxScroll > 0.f && ptr.x >= 750.f && ptr.x <= 785.f)
			{
				mDraggingScrollbar = true;
				mVelocityY = 0.f;
			}
			else
			{
				mDraggingContent = true;
				mDragStartY = ptr.y;
				mScrollStartY = mScrollY;
				mLastDragY = ptr.y;
				mLastDragTime = now;
				mVelocityY = 0.f;
			}
		}
	}
	else if (pointerDown)
	{
		if (mDraggingScrollbar && maxScroll > 0.f)
		{
			const float trackH = BOTTOM - TOP;
			const float thumbH = std::max(36.f, trackH * (trackH / mTotalHeight));
			float ratio = (ptr.y - TOP - thumbH * 0.5f) / std::max(1.f, trackH - thumbH);
			if (ratio < 0.f) ratio = 0.f;
			if (ratio > 1.f) ratio = 1.f;
			mScrollY = ratio * maxScroll;
			mVelocityY = 0.f;
		}
		else if (mDraggingContent)
		{
			const float delta = mDragStartY - ptr.y;
			mScrollY = mScrollStartY + delta;

			const float dragDt = (now - mLastDragTime) * 0.001f;
			if (dragDt > 0.005f)
			{
				const float frameVel = (mLastDragY - ptr.y) / dragDt;
				mVelocityY = 0.6f * mVelocityY + 0.4f * frameVel;
				mLastDragY = ptr.y;
				mLastDragTime = now;
			}
		}
	}
	else if (mWasPointerDown)
	{
		if (mDraggingContent)
		{
			if (now - mLastDragTime > 80)
				mVelocityY = 0.f;
			if (mVelocityY > 2500.f) mVelocityY = 2500.f;
			if (mVelocityY < -2500.f) mVelocityY = -2500.f;
		}
		mDraggingContent = false;
		mDraggingScrollbar = false;
	}
	mWasPointerDown = pointerDown;

	if (getInputMgr().mouseWheelUp())
	{
		mScrollY -= 50.f;
		mVelocityY = 0.f;
	}
	if (getInputMgr().mouseWheelDown())
	{
		mScrollY += 50.f;
		mVelocityY = 0.f;
	}

	if (getInputMgr().isKeyPressed(SDLK_UP))
	{
		mScrollY -= 400.f * dt;
		mVelocityY = 0.f;
	}
	if (getInputMgr().isKeyPressed(SDLK_DOWN))
	{
		mScrollY += 400.f * dt;
		mVelocityY = 0.f;
	}
	if (getInputMgr().isKeyPressed(SDLK_PAGEUP))
	{
		mScrollY -= 350.f;
		mVelocityY = 0.f;
	}
	if (getInputMgr().isKeyPressed(SDLK_PAGEDOWN))
	{
		mScrollY += 350.f;
		mVelocityY = 0.f;
	}

	if (!mDraggingContent && !mDraggingScrollbar)
	{
		if (std::abs(mVelocityY) > 5.f)
		{
			mScrollY += mVelocityY * dt;
			mVelocityY *= std::pow(0.15f, dt);
			if (std::abs(mVelocityY) < 5.f)
				mVelocityY = 0.f;
		}
	}

	if (mScrollY < 0.f)
	{
		mScrollY = 0.f;
		mVelocityY = 0.f;
	}
	if (mScrollY > maxScroll)
	{
		mScrollY = maxScroll;
		mVelocityY = 0.f;
	}

	float y = TOP - mScrollY;
	for (const Item& item : mItems)
	{
		const float h = height((int)item.kind);
		if (y + h >= TOP - 6.f && y <= BOTTOM + 6.f)
		{
			switch (item.kind)
			{
				case Kind::VERSION:
					g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X1 - 18, y + 32), Color(10, 10, 24), 0.85f);
					g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X0 + 6, y + 32), ui::ACCENT, 1.f);
					g.doText(GEN_ID, Vector2(ui::ROW_X0 + 18, y + 4), item.text, TF_HIGHLIGHT);
					break;
				case Kind::SECTION:
					g.doText(GEN_ID, Vector2(ui::ROW_X0 + 6, y + 4), item.text, TF_SMALL_FONT | TF_HIGHLIGHT);
					break;
				case Kind::ENTRY:
					g.doOverlay(GEN_ID, Vector2(ui::ROW_X0 + 10, y + 6), Vector2(ui::ROW_X0 + 16, y + 12), ui::ACCENT, 1.f);
					g.doText(GEN_ID, Vector2(ui::ROW_X0 + 28, y + 2), item.text, TF_SMALL_FONT);
					break;
				case Kind::CONTINUED:
					g.doText(GEN_ID, Vector2(ui::ROW_X0 + 28, y + 2), item.text, TF_SMALL_FONT);
					break;
				case Kind::GAP:
					break;
			}
		}
		y += h;
	}

	const float x0 = -static_cast<float>(View::offsetX());
	const float x1 = 800.f + static_cast<float>(View::offsetX());
	g.doOverlay(GEN_ID, Vector2(x0, 0), Vector2(x1, TOP - 2.f), Color(8, 8, 16), 0.95f);
	ui::title(g, g.getText(TextManager::ST_CHANGELOG));

	g.doOverlay(GEN_ID, Vector2(x0, BOTTOM + 2.f), Vector2(x1, 600), Color(8, 8, 16), 0.95f);
	if (ui::button(g, Vector2(400, 560), g.getText(TextManager::ST_BACK), false, 220) || is_exiting())
	{
		if (mBackToMenu)
			switchState(new MainMenuState());
		else
			switchState(new SettingsState(SettingsState::TAB_MORE));
	}

	if (maxScroll > 0.f)
	{
		const float trackH = BOTTOM - TOP;
		const float thumbH = std::max(36.f, trackH * (trackH / mTotalHeight));
		const float scrollRatio = mScrollY / maxScroll;
		const float thumbY = TOP + scrollRatio * (trackH - thumbH);

		g.doOverlay(GEN_ID, Vector2(764, TOP), Vector2(770, BOTTOM), Color(255, 255, 255), 0.12f);
		const float thumbAlpha = (mDraggingContent || mDraggingScrollbar) ? 0.95f : 0.65f;
		g.doOverlay(GEN_ID, Vector2(764, thumbY), Vector2(770, thumbY + thumbH), ui::ACCENT, thumbAlpha);
	}
}

const char* ChangelogState::getStateName() const
{
	return "ChangelogState";
}
