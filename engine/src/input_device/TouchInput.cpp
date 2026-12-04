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
#include <SDL_touch.h>
#include <algorithm>
#include <vector>
#include <cmath>
#include "InputManager.h"
#include "TouchArrows.h"
#include "TouchZone.h"

// fingers in the top band of the screen are HUD taps (pause button) and fingers
// on an on-screen button (ability) are skipped too: they are
// not movement / jump input
static const float HUD_BAND = 0.2f;

// ********************************************************************************************************
// 		Interface Definition
// ********************************************************************************************************

/*! \class TouchInputDevice
	\brief Ingame touch control
*/
class TouchInputDevice : public InputDevice
{
	public:
		~TouchInputDevice() override = default;
		TouchInputDevice(InputManager* inputMgr, PlayerSide player, int type, float minX, float maxX);
		PlayerInputAbs transferInput() override;

	private:
		PlayerSide mPlayer;
		int mMarkerX;
		int mTouchXPos;
		int mTouchType;
		float mMinX;
		float mMaxX;
};

// ********************************************************************************************************
// 		Class Implementation
// ********************************************************************************************************

// -------------------------------------------------------------------------------------------------
//		Creator Function
// -------------------------------------------------------------------------------------------------

std::unique_ptr<InputDevice> createTouchInput(InputManager* inputMgr, PlayerSide player, int type, float minX, float maxX)
{
	return std::unique_ptr<InputDevice>{new TouchInputDevice(inputMgr, player, type, minX, maxX)};
}

// -------------------------------------------------------------------------------------------------
// 		Keyboard Input Device
// -------------------------------------------------------------------------------------------------
TouchInputDevice::TouchInputDevice(InputManager* inputMgr, PlayerSide player, int type, float minX, float maxX)
	: InputDevice(inputMgr)
{
	mPlayer = player;
	mTouchXPos = (player == RIGHT_PLAYER) ? 600 : 200;
	mMarkerX = mTouchXPos;
	mTouchType = type;
	mMinX = minX;
	mMaxX = maxX;
	TouchZone::sanitize(mMinX, mMaxX);
}

PlayerInputAbs TouchInputDevice::transferInput()
{
	PlayerInputAbs input = PlayerInputAbs();

	// the fingers of every touch screen: a phone (or an emulator) can report
	// several touch devices, and the first one is not always the screen the
	// player touches (index 0 can be a pseudo device without fingers, a
	// foldable or a stylus digitizer adds others). Only the mouse's simulated
	// touches are left out
	std::vector<const SDL_Finger*> fingers;
	for (int d = 0; d < SDL_GetNumTouchDevices(); ++d)
	{
		const SDL_TouchID device = SDL_GetTouchDevice(d);
		if (device == SDL_MOUSE_TOUCHID)
			continue;
		for (int i = 0; i < SDL_GetNumTouchFingers(device); ++i)
			if (const SDL_Finger* finger = SDL_GetTouchFinger(device, i))
				fingers.push_back(finger);
	}

	const bool full = mInputManager->fullField();
	// a finger left over from a menu tap (play, resume) is not game input
	const bool suppressed = mInputManager->touchSuppressed();

	switch (mTouchType)
	{
	// ******************************************************************
	// Blobby moves to playerside finger, opponentside is the jumpbutton*
	// ******************************************************************
	case 0:
	{
		for (const SDL_Finger* finger : fingers)
		{

			if (suppressed || finger == nullptr || finger->y < HUD_BAND || mInputManager->touchBlocked(finger->id))
				continue;

			// zones are defined for the left player, the right one is mirrored
			const float x = TouchZone::mirrored(finger->x, mPlayer);

			// movement: linear wall..net map (TouchZone::target), the last finger wins
			if (TouchZone::inMoveZone(x, mMaxX))
				mTouchXPos = (int)std::lround(TouchZone::target(finger->x, mMinX, mMaxX, mPlayer, full));

			// jump: the far side of the screen, clear of the movement zone
			if (TouchZone::inJumpZone(x, mMaxX))
				input.setJump( true );
		}

		// the map already stays inside the blob limits; this only guards the
		// initial value after a switch between full field and net
		const int lo = full || mPlayer == LEFT_PLAYER ? 0 : (int)NET_POSITION_X;
		const int hi = full || mPlayer == RIGHT_PLAYER ? (int)RIGHT_PLANE : (int)NET_POSITION_X;
		mTouchXPos = std::max(lo, std::min(hi, mTouchXPos));
		mMarkerX = mTouchXPos;
		input.setTarget( mMarkerX, mPlayer );

		mInputManager->setMouseMarker(mMarkerX);
		break;
	}


	// *********************************************************************************
	// *playerside is divided in left/right move button, opponentside is the jumpbutton*
	// *********************************************************************************
	case 1:
	{
		for (const SDL_Finger* finger : fingers)
		{

			if (suppressed || finger == nullptr || finger->y < HUD_BAND || mInputManager->touchBlocked(finger->id))
				continue;

			// Check the playerside
			if (mPlayer == LEFT_PLAYER)
			{
				// If finger is on the playerside
				if (finger->x < 0.5) {
					// Left arrow
					if (finger->x < 0.25)
					{
						input.setLeft(true);
					}
					else
					{
						input.setRight(true);
					}
				}

				// If finger has a valid jump position
				if (finger->x > 0.7) {
					input.setJump(true);
				}
			}
			else
			{
				// If finger is on the playerside
				if (finger->x > 0.5) {
					// Left arrow
					if (finger->x < 0.75)
					{
						input.setLeft( true );
					}
					else
					{
						input.setRight( true );
					}
				}

				// If finger has a valid jump position
				if (finger->x < 0.3) {
					input.setJump( true );
				}
			}
		}
		// the on-screen arrows: lit while pressed, a tick on a new press
		// (the flags left 1, right 2, jump 4 are TouchArrows' zones)
		TouchArrows::pressed(mPlayer, input.getFlags() & (TouchArrows::LEFT | TouchArrows::RIGHT | TouchArrows::JUMP));
		break;
	}
	default:
		// **************************************
		// *An error happens we do no input here*
		// **************************************
		break;
	}
	return input;
}
