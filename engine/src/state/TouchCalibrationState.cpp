/*=============================================================================
Blobby Volley 2 - touch calibration (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "TouchCalibrationState.h"

#include <SDL_mouse.h>
#include <SDL_touch.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "BlobbyApp.h"
#include "Color.h"
#include "IMGUI.h"
#include "RenderManager.h"
#include "SettingsState.h"
#include "TextManager.h"
#include "UiKit.h"
#include "Vector.h"
#include "View.h"
#include "GameConstants.h"
#include "TouchZone.h"

namespace
{
	// the preview blob uses the real limits and speeds of the game
	const float BLOBBY_GROUND_Y = GROUND_PLANE_HEIGHT;

	// fingers above this are the buttons of the screen
	constexpr float COURT_TOP = 0.28f;

	/// frame x right under a finger at normalised window x \p fx
	float screenX(float fx)
	{
		return fx * View::width() - View::offsetX();
	}

	bool miniButton(IMGUI& g, const Vector2& p1, const Vector2& p2, const std::string& text, bool primary = false)
	{
		const bool hovered = g.isHovered(p1, p2);
		g.doOverlay(g.getNextId(), p1, p2, Color(15, 15, 30), hovered ? 0.85f : 0.65f);
		g.doOverlay(g.getNextId(), Vector2(p1.x, p2.y - 3), p2, primary ? ui::PRIMARY : ui::ACCENT, 1.0f);
		const float cx = (p1.x + p2.x) * 0.5f;
		const float cy = (p1.y + p2.y) * 0.5f;
		g.doText(g.getNextId(), Vector2(cx, cy - 8), text, TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		return g.doClickArea(g.getNextId(), p1, p2);
	}
}

TouchCalibrationState::TouchCalibrationState()
{
}

void TouchCalibrationState::init()
{
	mConfig.loadFile("config.xml");
	mMinX = mConfig.getFloat("touch_min_x", TouchZone::DEFAULT_MIN);
	mMaxX = mConfig.getFloat("touch_max_x", TouchZone::DEFAULT_MAX);
	TouchZone::sanitize(mMinX, mMaxX);

	mPreset = mConfig.getInteger("touch_preset", 0);
	if (mPreset < 0 || mPreset >= TouchZone::PRESET_COUNT)
		mPreset = 0;

	mBlobbyX = 0.5f * (TouchZone::BLOB_LO + TouchZone::BLOB_NET);
	mBlobbyY = BLOBBY_GROUND_Y;
	mBlobbyVy = 0.f;
	mLastFingerX = (mMinX + mMaxX) * 0.5f;
}

void TouchCalibrationState::applyPreset(int preset)
{
	mPreset = std::max(0, std::min(TouchZone::PRESET_COUNT - 1, preset));
	TouchZone::presetRange(mPreset, mMinX, mMaxX);   // custom keeps the current range
}

void TouchCalibrationState::save()
{
	mConfig.setFloat("touch_min_x", mMinX);
	mConfig.setFloat("touch_max_x", mMaxX);
	mConfig.setInteger("touch_preset", mPreset);
	mConfig.saveFile("config.xml");
}

void TouchCalibrationState::leave()
{
	save();
	switchState(new SettingsState(SettingsState::TAB_CONTROLS));
}

void TouchCalibrationState::step_impl()
{
	IMGUI& imgui = getIMGUI();

	imgui.doCursor();

	// Subtle background veil so the court remains clearly visible
	ui::screenBackground(imgui, 0.15f);

	// Draw net line & ground court line via IMGUI
	imgui.doOverlay(imgui.getNextId(), Vector2(0, 498), Vector2(800, 502), Color(255, 255, 255), 1.0f);
	imgui.doOverlay(imgui.getNextId(), Vector2(396, 316), Vector2(404, 500), Color(255, 230, 0), 1.0f);

	// ------------------------------------------------------------- Top Bar ---
	// Title
	ui::title(imgui, imgui.textMgr().translate("touch area calibration"), 14.f);

	// Top corner buttons: Reset on left, Back/Save on right
	if (ui::button(imgui, Vector2(90, 20), imgui.textMgr().translate("reset"), false, 110))
	{
		applyPreset(0);
	}
	if (ui::button(imgui, Vector2(710, 20), imgui.getText(TextManager::ST_BACK), true, 110) || is_exiting())
	{
		leave();
		return;
	}

	// Preset stepper (compact row at y=52, ends at y=98)
	int prevPreset = mPreset;
	std::string presetLabel = imgui.textMgr().translate(TouchZone::presetKey(mPreset));
	if (ui::stepper(imgui, 52.f, imgui.textMgr().translate("preset:"), presetLabel, mPreset, TouchZone::PRESET_COUNT))
	{
		if (mPreset != prevPreset)
			applyPreset(mPreset);
	}

	// ---------------------------------------------------- Margins Nudge / Set ---
	// Clean non-overlapping buttons row at y in [106, 140] (height 34 px)
	int minPercent = (int)std::lround(mMinX * 100.f);
	int maxPercent = (int)std::lround(mMaxX * 100.f);

	// every edit keeps 0 <= wall, wall + MIN_SPAN <= net <= MAX_NET
	using TouchZone::MIN_SPAN;
	using TouchZone::MAX_NET;
	auto setWall = [&](float v) { mMinX = std::max(0.f, std::min(mMaxX - MIN_SPAN, v)); mPreset = TouchZone::PRESET_CUSTOM; };
	auto setNet  = [&](float v) { mMaxX = std::min(MAX_NET, std::max(mMinX + MIN_SPAN, v)); mPreset = TouchZone::PRESET_CUSTOM; };

	// Left half (x in [30, 390]): Wall  [-] [wall: n%] [+] [set wall]
	char wallTxt[32];
	std::snprintf(wallTxt, sizeof(wallTxt), "%s: %d%%", imgui.textMgr().translate("wall").c_str(), minPercent);
	if (miniButton(imgui, Vector2(30, 106), Vector2(72, 140), "-"))
		setWall(mMinX - 0.01f);
	miniButton(imgui, Vector2(78, 106), Vector2(216, 140), wallTxt);   // value only
	if (miniButton(imgui, Vector2(222, 106), Vector2(264, 140), "+"))
		setWall(mMinX + 0.01f);
	if (miniButton(imgui, Vector2(270, 106), Vector2(390, 140), imgui.textMgr().translate("set wall"), true) && mHasLastFinger)
		setWall(mLastFingerX);

	// Right half (x in [410, 770]): Net
	char netTxt[32];
	std::snprintf(netTxt, sizeof(netTxt), "%s: %d%%", imgui.textMgr().translate("net").c_str(), maxPercent);
	if (miniButton(imgui, Vector2(410, 106), Vector2(452, 140), "-"))
		setNet(mMaxX - 0.01f);
	miniButton(imgui, Vector2(458, 106), Vector2(596, 140), netTxt);   // value only
	if (miniButton(imgui, Vector2(602, 106), Vector2(644, 140), "+"))
		setNet(mMaxX + 0.01f);
	if (miniButton(imgui, Vector2(650, 106), Vector2(770, 140), imgui.textMgr().translate("set net"), true) && mHasLastFinger)
		setNet(mLastFingerX);

	// Hint text: instructs player to test freely on court
	imgui.doText(imgui.getNextId(), Vector2(400, 150),
	             imgui.textMgr().translate("move thumb on court to test response"),
	             TF_ALIGN_CENTER | TF_HIGHLIGHT | TF_SMALL_FONT);

	// ------------------------------------------------------------- Court Touch ---
	// Any touch with y >= 165 tests blobby movement and jump on court!
	// same zones as the game (TouchZone), shown for the left player
	float touchX = -1.f;
	bool jump = false;
	mHasTouch = false;

	// every touch device (as in the game, TouchInput.cpp)
	for (int d = 0; d < SDL_GetNumTouchDevices(); ++d)
	{
		const SDL_TouchID device = SDL_GetTouchDevice(d);
		if (device == SDL_MOUSE_TOUCHID)
			continue;
		for (int i = 0; i < SDL_GetNumTouchFingers(device); ++i)
		{
			const SDL_Finger* f = SDL_GetTouchFinger(device, i);
			if (f == nullptr || f->y < COURT_TOP)
				continue;
			if (TouchZone::inMoveZone(f->x, mMaxX))
			{
				touchX = f->x;
				mHasTouch = true;
			}
			if (TouchZone::inJumpZone(f->x, mMaxX))
				jump = true;
		}
	}

	// Fallback to mouse on desktop
	if (!mHasTouch && !jump)
	{
		int mx = 0, my = 0;
		const Uint32 buttons = SDL_GetMouseState(&mx, &my);
		int winW = 0, winH = 0;
		if (SDL_Window* win = getApp().getWindow())
			SDL_GetWindowSize(win, &winW, &winH);
		if ((buttons & SDL_BUTTON(SDL_BUTTON_LEFT)) && winW > 0 && winH > 0 && my >= winH * COURT_TOP)
		{
			const float fx = std::max(0.f, std::min(1.f, (float)mx / (float)winW));
			if (TouchZone::inMoveZone(fx, mMaxX))
			{
				touchX = fx;
				mHasTouch = true;
			}
			jump = TouchZone::inJumpZone(fx, mMaxX);
		}
	}

	if (mHasTouch)
	{
		mLastFingerX = touchX;
		mHasLastFinger = true;
	}

	// blob: same rules as the match (PlayerInputAbs::toPlayerInput + PhysicWorld):
	// walks at BLOBBY_SPEED towards the linear target, jumps with the real impulse
	const float target = TouchZone::target(mLastFingerX, mMinX, mMaxX, LEFT_PLAYER, false);
	const float dist = std::abs(mBlobbyX - target);
	if (std::abs(mBlobbyX + BLOBBY_SPEED - target) < dist)
		mBlobbyX += BLOBBY_SPEED;
	else if (std::abs(mBlobbyX - BLOBBY_SPEED - target) < dist)
		mBlobbyX -= BLOBBY_SPEED;
	mBlobbyX = std::max(TouchZone::BLOB_LO, std::min(TouchZone::BLOB_NET, mBlobbyX));

	const bool grounded = mBlobbyY >= BLOBBY_GROUND_Y - 0.5f;
	if (jump && grounded)
		mBlobbyVy = BLOBBY_JUMP_ACCELERATION;
	if (!grounded || mBlobbyVy < 0.f)
	{
		mBlobbyY += mBlobbyVy;
		mBlobbyVy += GRAVITATION;
		if (mBlobbyY >= BLOBBY_GROUND_Y)
		{
			mBlobbyY = BLOBBY_GROUND_Y;
			mBlobbyVy = 0.f;
		}
	}

	// target marker on the floor (the blob walks to it)
	imgui.doOverlay(imgui.getNextId(), Vector2(target - 4, 496), Vector2(target + 4, 504), Color(0, 220, 255), 1.0f);

	// Draw player Blobby on the court via IMGUI queue
	imgui.doBlob(imgui.getNextId(), Vector2(mBlobbyX, mBlobbyY), Color(255, 255, 255), LEFT_PLAYER);

	// ------------------------------------------------------------- Bottom Bar ---
	// the bar spans the real screen: every marker sits right under the thumb
	const float TRACK_X0 = screenX(0.f);
	const float TRACK_X1 = screenX(1.f);
	constexpr float TRACK_Y0 = 552.f;
	constexpr float TRACK_Y1 = 568.f;

	imgui.doOverlay(imgui.getNextId(), Vector2(TRACK_X0, TRACK_Y0), Vector2(TRACK_X1, TRACK_Y1), Color(20, 20, 36), 0.85f);

	const float barMinX = screenX(mMinX);
	const float barMaxX = screenX(mMaxX);
	const float barSlack = screenX(mMaxX + TouchZone::MOVE_SLACK);
	const float barJump = screenX(TouchZone::jumpFrom(mMaxX));
	// linear range (cyan), held at the net (dim cyan), jump zone (orange)
	imgui.doOverlay(imgui.getNextId(), Vector2(barMinX, TRACK_Y0), Vector2(barMaxX, TRACK_Y1), Color(0, 220, 255), 0.50f);
	imgui.doOverlay(imgui.getNextId(), Vector2(barMaxX, TRACK_Y0), Vector2(barSlack, TRACK_Y1), Color(0, 220, 255), 0.18f);
	imgui.doOverlay(imgui.getNextId(), Vector2(barJump, TRACK_Y0), Vector2(TRACK_X1, TRACK_Y1), Color(255, 140, 0), 0.40f);

	// Wall marker (Green), Net marker (Yellow)
	imgui.doOverlay(imgui.getNextId(), Vector2(barMinX - 3, TRACK_Y0 - 6), Vector2(barMinX + 3, TRACK_Y1 + 6), Color(50, 240, 100), 1.0f);
	imgui.doOverlay(imgui.getNextId(), Vector2(barMaxX - 3, TRACK_Y0 - 6), Vector2(barMaxX + 3, TRACK_Y1 + 6), Color(255, 220, 0), 1.0f);

	// Live finger marker (bright when active, softer when released)
	const float barFingerX = screenX(mLastFingerX);
	imgui.doOverlay(imgui.getNextId(), Vector2(barFingerX - 3, TRACK_Y0 - 4), Vector2(barFingerX + 3, TRACK_Y1 + 4),
	                Color(255, 255, 255), mHasTouch ? 1.0f : 0.65f);

	// Bar labels
	char minTrackLbl[32];
	std::snprintf(minTrackLbl, sizeof(minTrackLbl), "%s %d%%", imgui.textMgr().translate("wall").c_str(), minPercent);
	imgui.doText(imgui.getNextId(), Vector2(std::max(10.f, barMinX - 30.f), TRACK_Y0 - 18.f), minTrackLbl, TF_SMALL_FONT);

	char maxTrackLbl[32];
	std::snprintf(maxTrackLbl, sizeof(maxTrackLbl), "%s %d%%", imgui.textMgr().translate("net").c_str(), maxPercent);
	imgui.doText(imgui.getNextId(), Vector2(std::min(700.f, barMaxX - 10.f), TRACK_Y0 - 18.f), maxTrackLbl, TF_SMALL_FONT);
}
