/*=============================================================================
Blobby Volley 3 - controller settings (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "State.h"

/*! \class GamepadState
	\brief Settings -> controls -> controller: the connected pads and the
	button of every action of a match (Gamepad.h). A row is tapped, then the
	next button or stick direction pressed on the pad becomes its button.
*/
class GamepadState : public State
{
public:
	GamepadState() = default;
	~GamepadState() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	void stopCapture();
	int mCapture = -1;            ///< the action that waits for a button, -1 = none
	unsigned mCaptureStart = 0;   ///< SDL ticks: the press that chose the row is not the new button
};
