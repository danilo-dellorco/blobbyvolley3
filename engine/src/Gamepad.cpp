/*=============================================================================
Blobby Volley 3 - game controllers (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Gamepad.h"

#include <algorithm>
#include <cmath>
#include <iostream>

#include "UserConfig.h"

namespace
{
	constexpr int AXIS_ON = 19000;       ///< an axis counts as pressed beyond this (of 32767)
	constexpr int AXIS_OFF = 13000;      ///< ... and as released below this
	constexpr float STICK_DEAD = 0.22f;  ///< dead zone of the pointer

	const char* const CONFIG_KEY[Gamepad::ACTION_COUNT] = {
		"pad_left", "pad_right", "pad_jump", "pad_power", "pad_stack", "pad_pause"};
	const char* const DEFAULT[Gamepad::ACTION_COUNT] = {
		"b:dpleft", "b:dpright", "b:a", "b:x", "b:y", "b:start"};

	struct Parsed
	{
		bool valid = false;
		bool axis = false;
		int id = 0;
		int dir = 1;
	};

	Parsed parse(const std::string& binding)
	{
		Parsed p;
		if (binding.size() < 3 || binding[1] != ':')
			return p;
		if (binding[0] == 'b')
		{
			const SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(binding.c_str() + 2);
			if (b == SDL_CONTROLLER_BUTTON_INVALID)
				return p;
			p.id = b;
			p.valid = true;
		}
		else if (binding[0] == 'a')
		{
			const char sign = binding[binding.size() - 1];
			if (sign != '+' && sign != '-')
				return p;
			const SDL_GameControllerAxis a =
				SDL_GameControllerGetAxisFromString(binding.substr(2, binding.size() - 3).c_str());
			if (a == SDL_CONTROLLER_AXIS_INVALID)
				return p;
			p.axis = true;
			p.id = a;
			p.dir = sign == '+' ? 1 : -1;
			p.valid = true;
		}
		return p;
	}

	float axisValue(SDL_GameController* c, SDL_GameControllerAxis a)
	{
		const float v = SDL_GameControllerGetAxis(c, a) / 32767.f;
		if (std::fabs(v) < STICK_DEAD)
			return 0.f;
		return (v > 0 ? 1.f : -1.f) * (std::fabs(v) - STICK_DEAD) / (1.f - STICK_DEAD);
	}
}

const char* Gamepad::actionName(Action a)
{
	static const char* const names[ACTION_COUNT] = {"move left", "move right", "jump", "use power", "stack power", "pause"};
	return names[a];
}

std::string Gamepad::bindingLabel(const std::string& binding)
{
	static const char* const table[][2] = {
		{"b:dpleft", "d-pad left"}, {"b:dpright", "d-pad right"}, {"b:dpup", "d-pad up"}, {"b:dpdown", "d-pad down"},
		{"b:leftshoulder", "l1"}, {"b:rightshoulder", "r1"}, {"a:lefttrigger+", "l2"}, {"a:righttrigger+", "r2"},
		{"b:leftstick", "l3"}, {"b:rightstick", "r3"}, {"b:back", "select"}, {"b:guide", "home"},
		{"a:leftx-", "left stick left"}, {"a:leftx+", "left stick right"}, {"a:lefty-", "left stick up"}, {"a:lefty+", "left stick down"},
		{"a:rightx-", "right stick left"}, {"a:rightx+", "right stick right"}, {"a:righty-", "right stick up"},
		{"a:righty+", "right stick down"},
	};
	for (const auto& row : table)
		if (binding == row[0])
			return row[1];
	return binding.size() > 2 ? binding.substr(2) : std::string("-");
}

Gamepad::Gamepad()
{
	for (int a = 0; a < ACTION_COUNT; ++a)
		mBinding[a] = DEFAULT[a];
	try
	{
		UserConfig config;
		config.loadFile("config.xml");
		for (int a = 0; a < ACTION_COUNT; ++a)
		{
			const std::string saved = config.getString(CONFIG_KEY[a], DEFAULT[a]);
			if (parse(saved).valid)
				mBinding[a] = saved;
		}
	}
	catch (std::exception& e)
	{
		std::cerr << "gamepad: " << e.what() << std::endl;
	}
	// the pads already there (SDL also sends an "added" event for each: open() ignores a second one)
	for (int i = 0; i < SDL_NumJoysticks(); ++i)
		open(i);
}

Gamepad::~Gamepad()
{
	for (Pad& p : mPads)
		SDL_GameControllerClose(p.controller);
}

void Gamepad::setBinding(Action a, const std::string& binding)
{
	if (!parse(binding).valid)
		return;
	for (int o = 0; o < ACTION_COUNT; ++o)
		if (o != a && mBinding[o] == binding)
			mBinding[o] = mBinding[a];
	mBinding[a] = binding;
}

void Gamepad::resetBindings()
{
	for (int a = 0; a < ACTION_COUNT; ++a)
		mBinding[a] = DEFAULT[a];
}

void Gamepad::saveBindings() const
{
	UserConfig config;
	config.loadFile("config.xml");
	for (int a = 0; a < ACTION_COUNT; ++a)
		config.setString(CONFIG_KEY[a], mBinding[a]);
	config.saveFile("config.xml");
}

void Gamepad::open(int deviceIndex)
{
	if (!SDL_IsGameController(deviceIndex))
		return;
	const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(deviceIndex);
	for (const Pad& p : mPads)
		if (p.id == id)
			return;
	SDL_GameController* c = SDL_GameControllerOpen(deviceIndex);
	if (!c)
	{
		std::cerr << "gamepad: cannot open controller " << deviceIndex << ": " << SDL_GetError() << std::endl;
		return;
	}
	Pad pad;
	pad.controller = c;
	pad.id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
	std::fill(pad.axisState, pad.axisState + SDL_CONTROLLER_AXIS_MAX, 0);
	mPads.push_back(pad);
	std::cerr << "gamepad: connected " << name((int)mPads.size() - 1) << std::endl;
}

void Gamepad::close(SDL_JoystickID id)
{
	for (std::size_t i = 0; i < mPads.size(); ++i)
		if (mPads[i].id == id)
		{
			SDL_GameControllerClose(mPads[i].controller);
			mPads.erase(mPads.begin() + i);
			std::cerr << "gamepad: disconnected" << std::endl;
			return;
		}
}

std::string Gamepad::name(int pad) const
{
	if (pad < 0 || pad >= count())
		return std::string();
	const char* n = SDL_GameControllerName(mPads[pad].controller);
	return n ? n : "controller";
}

void Gamepad::beginFrame()
{
	mPressed = mReleased = 0;
	mLastInput.clear();
	mFrameInputs.clear();
}

void Gamepad::handleEvent(const SDL_Event& event)
{
	switch (event.type)
	{
		case SDL_CONTROLLERDEVICEADDED:
			open(event.cdevice.which);
			break;
		case SDL_CONTROLLERDEVICEREMOVED:
			close(event.cdevice.which);
			break;
		case SDL_CONTROLLERBUTTONDOWN:
		{
			mPressed |= 1u << event.cbutton.button;
			const char* n = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)event.cbutton.button);
			if (n)
			{
				mLastInput = std::string("b:") + n;
				mFrameInputs.push_back(mLastInput);
			}
			break;
		}
		case SDL_CONTROLLERBUTTONUP:
			mReleased |= 1u << event.cbutton.button;
			break;
		case SDL_CONTROLLERAXISMOTION:
			for (Pad& p : mPads)
			{
				if (p.id != event.caxis.which || event.caxis.axis >= SDL_CONTROLLER_AXIS_MAX)
					continue;
				int& state = p.axisState[event.caxis.axis];
				const int v = event.caxis.value;
				const int now = v > AXIS_ON ? 1 : v < -AXIS_ON ? -1 : (std::abs(v) < AXIS_OFF ? 0 : state);
				if (now != state && now != 0)
				{
					const char* n = SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)event.caxis.axis);
					if (n)
					{
						mLastInput = std::string("a:") + n + (now > 0 ? "+" : "-");
						mFrameInputs.push_back(mLastInput);
					}
				}
				state = now;
			}
			break;
		default:
			break;
	}
}

bool Gamepad::bindingActive(const std::string& binding, const Pad& pad) const
{
	const Parsed p = parse(binding);
	if (!p.valid)
		return false;
	if (!p.axis)
		return SDL_GameControllerGetButton(pad.controller, (SDL_GameControllerButton)p.id) != 0;
	return SDL_GameControllerGetAxis(pad.controller, (SDL_GameControllerAxis)p.id) * p.dir > AXIS_ON;
}

bool Gamepad::active(Action a, int pad) const
{
	for (int i = 0; i < count(); ++i)
	{
		if (pad >= 0 && i != pad)
			continue;
		if (bindingActive(mBinding[a], mPads[i]))
			return true;
		// the left stick always moves the blob
		if (a == LEFT || a == RIGHT)
		{
			const int x = SDL_GameControllerGetAxis(mPads[i].controller, SDL_CONTROLLER_AXIS_LEFTX);
			if (a == LEFT ? x < -AXIS_ON : x > AXIS_ON)
				return true;
		}
	}
	return false;
}

bool Gamepad::pressed(Action a) const
{
	return std::find(mFrameInputs.begin(), mFrameInputs.end(), mBinding[a]) != mFrameInputs.end();
}

bool Gamepad::buttonHeld(SDL_GameControllerButton b) const
{
	for (const Pad& p : mPads)
		if (SDL_GameControllerGetButton(p.controller, b))
			return true;
	return false;
}

bool Gamepad::buttonPressed(SDL_GameControllerButton b) const
{
	return (mPressed & (1u << b)) != 0;
}

bool Gamepad::buttonReleased(SDL_GameControllerButton b) const
{
	return (mReleased & (1u << b)) != 0;
}

Vector2 Gamepad::stick() const
{
	float x = 0.f, y = 0.f;
	for (const Pad& p : mPads)
	{
		x += axisValue(p.controller, SDL_CONTROLLER_AXIS_LEFTX);
		y += axisValue(p.controller, SDL_CONTROLLER_AXIS_LEFTY);
		x += SDL_GameControllerGetButton(p.controller, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) -
		     SDL_GameControllerGetButton(p.controller, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
		y += SDL_GameControllerGetButton(p.controller, SDL_CONTROLLER_BUTTON_DPAD_DOWN) -
		     SDL_GameControllerGetButton(p.controller, SDL_CONTROLLER_BUTTON_DPAD_UP);
	}
	return Vector2(std::max(-1.f, std::min(1.f, x)), std::max(-1.f, std::min(1.f, y)));
}
