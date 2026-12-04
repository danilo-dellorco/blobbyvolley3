/*=============================================================================
Blobby Volley 3 - game controllers (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include <SDL.h>

#include "Vector.h"

/*! \class Gamepad
	\brief The game controllers (SDL_GameController: the same button names on
	every pad) and what their buttons do.

	In a match the actions below are read (PadInput.cpp, LocalGameState); each
	has one button or one direction of an axis, chosen in Settings -> controls
	-> controller and kept in config.xml ("pad_<action>"). The left stick
	always moves the blob too. In the menus the left stick or the d-pad moves
	a pointer, A taps and B goes back (InputManager): those are fixed.

	With two pads the first one plays the left blob and the second the right
	one; a single pad plays whichever side is human.
*/
class Gamepad
{
public:
	enum Action
	{
		LEFT,
		RIGHT,
		JUMP,
		POWER,     ///< use the power
		STACK,     ///< the final of the story: stack the mystery power
		PAUSE,
		ACTION_COUNT
	};
	/// English, see TextManager::translate
	static const char* actionName(Action a);
	/// what a binding is called on the screen ("a", "d-pad left", "r2"...)
	static std::string bindingLabel(const std::string& binding);

	Gamepad();
	~Gamepad();

	// bindings: "b:<SDL button name>" or "a:<SDL axis name><+|->"
	const std::string& binding(Action a) const { return mBinding[a]; }
	/// an input has one action only: the action that had it gets the old one of \p a
	void setBinding(Action a, const std::string& binding);
	void resetBindings();
	void saveBindings() const;

	/// before the events of a frame
	void beginFrame();
	/// a controller event (device, button, axis)
	void handleEvent(const SDL_Event& event);

	int count() const { return (int)mPads.size(); }
	std::string name(int pad) const;
	/// the pad of a side: -1 = every pad (less than two connected)
	int padFor(int side) const { return count() >= 2 ? (side == 0 ? 0 : 1) : -1; }

	/// the action is held (\p pad < 0: on any pad)
	bool active(Action a, int pad = -1) const;
	/// it went down in this frame, on any pad
	bool pressed(Action a) const;

	// the menus
	bool buttonHeld(SDL_GameControllerButton b) const;
	bool buttonPressed(SDL_GameControllerButton b) const;    ///< went down in this frame
	bool buttonReleased(SDL_GameControllerButton b) const;
	/// left stick and d-pad of all pads together, -1..1 each way, dead zone removed
	Vector2 stick() const;
	/// the binding of the button / axis that went down in this frame ("": none)
	const std::string& lastInput() const { return mLastInput; }

private:
	struct Pad
	{
		SDL_GameController* controller;
		SDL_JoystickID id;
		int axisState[SDL_CONTROLLER_AXIS_MAX];   ///< -1 / 0 / 1: beyond the threshold
	};
	void open(int deviceIndex);
	void close(SDL_JoystickID id);
	bool bindingActive(const std::string& binding, const Pad& pad) const;

	std::vector<Pad> mPads;
	std::string mBinding[ACTION_COUNT];
	std::string mLastInput;
	std::vector<std::string> mFrameInputs;   ///< every input that went down in this frame
	unsigned mPressed = 0, mReleased = 0;    ///< button bit masks of this frame
};
