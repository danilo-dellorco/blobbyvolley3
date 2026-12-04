/*=============================================================================
Blobby Volley 3 - controller settings (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "GamepadState.h"

#include <string>

#include <SDL.h>

#include "Gamepad.h"
#include "IMGUI.h"
#include "InputManager.h"
#include "SettingsState.h"
#include "SoundManager.h"
#include "TextManager.h"
#include "UiKit.h"

namespace
{
	constexpr float FIRST_ROW = 118.f;
	constexpr float ROW_STEP = 54.f;
	constexpr unsigned CAPTURE_DELAY_MS = 250;
}

GamepadState::~GamepadState()
{
	getInputMgr().setPadCapture(false);
}

void GamepadState::stopCapture()
{
	mCapture = -1;
	getInputMgr().setPadCapture(false);
}

void GamepadState::step_impl()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	Gamepad& pads = getInputMgr().gamepad();
	ui::screenBackground(g, 0.6f);
	ui::title(g, tm.translate("controller"));

	// who is connected
	std::string status = tm.translate("no controller connected");
	if (pads.count() == 1)
		status = pads.name(0);
	else if (pads.count() > 1)
		status = "1: " + pads.name(0) + "   2: " + pads.name(1);
	g.doText(GEN_ID, Vector2(400, 58), status, TF_ALIGN_CENTER | TF_SMALL_FONT);
	g.doText(GEN_ID, Vector2(400, 82), tm.translate("menus: stick or d-pad moves the pointer, a taps, b goes back"),
	         TF_ALIGN_CENTER | TF_SMALL_FONT);

	// a row waits for its new button: the next one pressed on a pad
	if (mCapture >= 0 && SDL_GetTicks() - mCaptureStart > CAPTURE_DELAY_MS && !pads.lastInput().empty())
	{
		pads.setBinding((Gamepad::Action)mCapture, pads.lastInput());
		pads.saveBindings();
		playSound(SoundManager::WHISTLE, 0.4f);
		stopCapture();
	}

	float y = FIRST_ROW;
	for (int a = 0; a < Gamepad::ACTION_COUNT; ++a)
	{
		const Gamepad::Action action = (Gamepad::Action)a;
		const std::string value = mCapture == a ? tm.translate("press a button...")
		                                        : tm.translate(Gamepad::bindingLabel(pads.binding(action)));
		if (ui::linkRow(g, y, tm.translate(Gamepad::actionName(action)) + ":  " + value))
		{
			if (mCapture == a)
				stopCapture();   // tapped again: leave it as it is
			else
			{
				mCapture = a;
				mCaptureStart = SDL_GetTicks();
				getInputMgr().setPadCapture(true);
			}
		}
		y += ROW_STEP;
	}

	if (ui::button(g, Vector2(540, 548), tm.translate("default buttons"), false, 260))
	{
		stopCapture();
		pads.resetBindings();
		pads.saveBindings();
	}
	if (ui::button(g, Vector2(220, 548), g.getText(TextManager::ST_BACK), false, 240) || is_exiting())
	{
		stopCapture();
		switchState(new SettingsState(SettingsState::TAB_CONTROLS));
	}
}

const char* GamepadState::getStateName() const
{
	return "GamepadState";
}
