/*=============================================================================
Blobby Volley 3 - game controller as game input (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "InputDevice.h"

#include "Gamepad.h"
#include "InputManager.h"

/*! \class PadInputDevice
	\brief A game controller on top of the configured device (touch, keys...):
	while a pad moves or jumps it is the input, else the other device is, so
	nothing has to be switched when a pad is connected.
*/
class PadInputDevice : public InputDevice
{
	public:
		PadInputDevice(InputManager* inputMgr, std::unique_ptr<InputDevice> other, PlayerSide side)
			: InputDevice(inputMgr), mOther(std::move(other)), mSide(side) {}
		~PadInputDevice() override = default;

		PlayerInputAbs transferInput() override
		{
			// (always asked: it keeps its own state from frame to frame)
			const PlayerInputAbs other = mOther ? mOther->transferInput() : PlayerInputAbs();
			const Gamepad& pads = mInputManager->gamepad();
			if (pads.count() == 0)
				return other;
			const int pad = pads.padFor(mSide);
			const bool left = pads.active(Gamepad::LEFT, pad);
			const bool right = pads.active(Gamepad::RIGHT, pad);
			const bool jump = pads.active(Gamepad::JUMP, pad);
			if (left || right || jump)
				return PlayerInputAbs(left, right, jump);
			return other;
		}

	private:
		std::unique_ptr<InputDevice> mOther;
		PlayerSide mSide;
};

std::unique_ptr<InputDevice> createPadInput(InputManager* inputMgr, std::unique_ptr<InputDevice> other, PlayerSide side)
{
	return std::unique_ptr<InputDevice>{new PadInputDevice(inputMgr, std::move(other), side)};
}
