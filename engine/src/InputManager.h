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

#pragma once

#include <memory>
#include <utility>
#include <set>
#include <vector>

#include <SDL_keycode.h>
#include <SDL_touch.h>

#include "PlayerInput.h"
#include "Vector.h"
#include "BlobbyDebug.h"

enum class KeyAction
{
	UP,
	DOWN,
	LEFT,
	RIGHT,
	SELECT,
	BACK,
	NONE
};

class JoystickPool;
class Gamepad;
class InputDevice;
class BlobbyApp;
struct _SDL_Joystick;
typedef struct _SDL_Joystick SDL_Joystick;
struct JoystickAction;

/// \brief class for managing input
class InputManager : public ObjectCounter<InputManager>
{
	public:
		InputManager(BlobbyApp* app);
		~InputManager();

		/// \p alone: the only player on this keyboard (against a bot, LAN, online):
		/// the keys of both sides move this blob (WASD and the arrows)
		std::unique_ptr<InputDevice> beginGame(PlayerSide side, bool alone = false);

		bool running() const;
		void setEndBlobby();	// call to trigger the event that ends blobby, i.e. running will return false after this call.
		void updateInput();

		/// desktop: window <-> full screen (F11, Alt+Enter), saved as "fullscreen"
		void toggleFullscreen();
		void captureMouse( bool c );		// sets whether the mouse should be captured
		bool isMouseCaptured() const;

		// For GUI navigation (Gamepad, Joystick or Keyboard)
		bool up() const;
		bool down() const;
		bool left() const;
		bool right() const;
		bool select() const;
		bool background() const; // true in the frame the app is sent to background

		/// rules without a net (soccer): touch / mouse control the whole field
		void setFullField(bool full) { mFullField = full; }
		bool fullField() const { return mFullField; }
		bool exit() const; // extension for mouse included, so that right click = exit

		std::string getLastTextKey();
		std::string getLastActionKey() const;
		int getLastMouseButton() const { return mLastMouseButton; }
		std::string getLastJoyAction() const;

		// For GUI navigation (Mouse)
		Vector2 position();
		bool click() const;
		/// left button / finger currently held down
		bool pointerDown() const;
		bool doubleClick() const;
		bool mouseWheelUp() const;
		bool mouseWheelDown() const;
		bool unclick() const;

		// In-game input visualization (Mouse)
		void setMouseMarker(int target);

		/// a finger touching the screen in this frame (multi-touch, mobile only)
		struct Tap
		{
			Vector2 pos;      ///< in 800x600 frame coordinates
		};
		const std::vector<Tap>& taps() const { return mTaps; }

		/// screen areas (frame coordinates) of on-screen buttons: a finger that
		/// comes down there is no movement / jump input until it is lifted (one
		/// that only slides over a button still moves the blob)
		void setTouchBlockers(std::vector<std::pair<Vector2, Vector2>> rects) { mTouchBlockers = std::move(rects); }
		/// one more button area (kept until the next setTouchBlockers(); a repeat is not added twice)
		void addTouchBlocker(const Vector2& p1, const Vector2& p2)
		{
			for (const auto& r : mTouchBlockers)
				if (r.first == p1 && r.second == p2)
					return;
			mTouchBlockers.emplace_back(p1, p2);
		}
		/// that finger came down on a button
		bool touchBlocked(SDL_FingerID finger) const;
		/// \p x, \p y normalised window coordinates (SDL finger) inside a button area
		bool insideBlocker(float x, float y) const;
		/// fingers on the screen now (e.g. the one that tapped "play") are no
		/// game input until every finger has been lifted
		void suppressTouchUntilRelease() { mSuppressTouch = true; }
		/// true while those fingers are still down
		bool touchSuppressed();
		/// normalised window coordinates -> 800x600 frame coordinates
		static Vector2 frameFromWindow(float x, float y);

		// In-game input
		bool isKeyPressed(SDL_Keycode code) const;
		bool isJoyActionActive(const JoystickAction& action) const;

		bool windowFocus() const;

		SDL_Joystick* getJoystickById(int joyId);

		// Game controllers (Gamepad.h). In the menus a pad moves a pointer
		// (left stick / d-pad), A taps what is under it and B goes back; the
		// pointer is the position() and the click() of that frame, so every
		// screen works with it. A finger or the mouse takes over again
		Gamepad& gamepad() { return *mGamepad; }
		const Gamepad& gamepad() const { return *mGamepad; }
		/// the pointer of a pad is shown (IMGUI draws it)
		bool padPointer() const { return mPadPointer; }
		/// a match is played in this frame: the pad plays, it is no pointer
		void padGameplay();
		/// the controller settings wait for a button: no pointer, no tap
		void setPadCapture(bool on) { mPadCapture = on; }
	private:
		std::unique_ptr<InputDevice> createDevice(PlayerSide side, bool alone = false);   ///< as configured (inputconfig.xml)
		void updatePadPointer();
		std::unique_ptr<Gamepad> mGamepad;
		bool mPadPointer = false;
		bool mPadCapture = false;
		Vector2 mPadPos{400.f, 300.f};
		unsigned mPadTicks = 0;             ///< SDL ticks of the last pointer move
		unsigned mPadGameplayTicks = 0;     ///< ... of the last match step
		// Keyboard
		//static InputKeyMap mKeyMap[];	// Type for String <-convert-> SDLKey

		// GUI storage (because we need event based input for the GUI)
		bool mUp;
		bool mDown;
		bool mLeft;
		bool mRight;
		bool mSelect;
		bool mBackground;   // app is about to go to background (Android)
		bool mFullField = false;
		bool mExit;
		bool mClick;
		bool mDoubleClick;
		bool mMouseWheelUp;
		bool mMouseWheelDown;
		bool mUnclick;

		bool mWindowFocus;

		int mMouseX;
		int mMouseY;
		Vector2 mTouchPos;
		bool mHasTouchPos = false;
		int mLastClickTime;

		SDL_Keycode mLastActionKey;
		std::string mLastTextKey;

		int mLastMouseButton;
		std::string mLastJoyAction;

		bool mRunning;

		bool mMouseCaptured;

		BlobbyApp* mApp;
		std::unique_ptr<JoystickPool> mJoystickPool;

		std::vector<Tap> mTaps;
		std::vector<std::pair<Vector2, Vector2>> mTouchBlockers;
		std::set<SDL_FingerID> mButtonFingers;   ///< fingers that came down on a button
		bool mSuppressTouch = false;
		void addTap(float x, float y);
};
