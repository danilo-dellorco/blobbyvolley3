/*=============================================================================
Blobby Volley 2
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

/* header include */
#include "InputDevice.h"

/* other includes */
#include "InputManager.h"

// ********************************************************************************************************
// 		Interface Definition
// ********************************************************************************************************

/*! \class KeyboardInputDevice
	\brief Ingame keyboard input
*/
class KeyboardInputDevice : public InputDevice
{
	private:
		SDL_Keycode mLeftKey;
		SDL_Keycode mRightKey;
		SDL_Keycode mJumpKey;
		SDL_Keycode mAltLeftKey;
		SDL_Keycode mAltRightKey;
		SDL_Keycode mAltJumpKey;
		bool pressed(SDL_Keycode key, SDL_Keycode alt) const;
	public:
		~KeyboardInputDevice() override = default;
		KeyboardInputDevice(InputManager* inputMgr, SDL_Keycode leftKey, SDL_Keycode rightKey, SDL_Keycode jumpKey,
		                    SDL_Keycode altLeft, SDL_Keycode altRight, SDL_Keycode altJump);
		PlayerInputAbs transferInput() override;
};

// ********************************************************************************************************
// 		Class Implementation
// ********************************************************************************************************

// -------------------------------------------------------------------------------------------------
//		Creator Function
// -------------------------------------------------------------------------------------------------

std::unique_ptr<InputDevice> createKeyboardInput(InputManager* inputMgr, SDL_Keycode left, SDL_Keycode right, SDL_Keycode jump,
                                                 SDL_Keycode altLeft, SDL_Keycode altRight, SDL_Keycode altJump)
{
	return std::unique_ptr<InputDevice>{new KeyboardInputDevice(inputMgr, left, right, jump, altLeft, altRight, altJump)};
}

// -------------------------------------------------------------------------------------------------
// 		Keyboard Input Device
// -------------------------------------------------------------------------------------------------

KeyboardInputDevice::KeyboardInputDevice(InputManager* inputMgr, SDL_Keycode leftKey, SDL_Keycode rightKey, SDL_Keycode jumpKey,
                                         SDL_Keycode altLeft, SDL_Keycode altRight, SDL_Keycode altJump)
	: InputDevice(inputMgr), mLeftKey(leftKey), mRightKey(rightKey), mJumpKey(jumpKey),
	  mAltLeftKey(altLeft), mAltRightKey(altRight), mAltJumpKey(altJump)
{
}

bool KeyboardInputDevice::pressed(SDL_Keycode key, SDL_Keycode alt) const
{
	return mInputManager->isKeyPressed(key) || (alt != SDLK_UNKNOWN && mInputManager->isKeyPressed(alt));
}

PlayerInputAbs KeyboardInputDevice::transferInput()
{
	return {pressed(mLeftKey, mAltLeftKey),
		    pressed(mRightKey, mAltRightKey),
		    pressed(mJumpKey, mAltJumpKey)};
}


