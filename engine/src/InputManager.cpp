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
#include "InputManager.h"
#include "View.h"
#include "TouchArrows.h"
#include "TouchZone.h"

/* includes */
#include <algorithm>
#include <cmath>
#include <cassert>
#include <iostream>

#include <SDL.h>

#include "BlobbyApp.h"
#include "Global.h"
#include "UserConfig.h"
#include "RenderManager.h"
#include "InputDevice.h"
#include "input_device/JoystickPool.h"
#include "Gamepad.h"

/* implementation */

const unsigned int DOUBLE_CLICK_TIME = 200;

InputManager::InputManager(BlobbyApp* app) : mApp(app)
{
	// joystick (already initialised by SDL_Init in main; the Android port skips this)
#if !(defined __ANDROID__)
	SDL_InitSubSystem(SDL_INIT_JOYSTICK);
	SDL_JoystickEventState(SDL_ENABLE);
#endif
	mJoystickPool = std::unique_ptr<JoystickPool>{new JoystickPool()};
	mJoystickPool->probeJoysticks();
	mGamepad = std::unique_ptr<Gamepad>{new Gamepad()};

	mRunning = true;
	mWindowFocus = true;

	/// \todo init properly?
	mLastTextKey = "";
	mLastClickTime = 0;
	mMouseCaptured = false;
}

InputManager::~InputManager() = default;

std::unique_ptr<InputDevice> InputManager::beginGame(PlayerSide side, bool alone)
{
	// a pad plays on top of the configured device (touch on a phone)
	return createPadInput(this, createDevice(side, alone), side);
}

std::unique_ptr<InputDevice> InputManager::createDevice(PlayerSide side, bool alone)
{
	// Move Mouse to center of window
	int windowX = 0;
	int windowY = 0;
	SDL_GetWindowSize(mApp->getWindow(), &windowX, &windowY);
	SDL_WarpMouseInWindow(mApp->getWindow(), windowX / 2, windowY / 2);

	std::string prefix;
	if (side == LEFT_PLAYER)
		prefix = "left_blobby_";

	if (side == RIGHT_PLAYER)
		prefix = "right_blobby_";

	UserConfig config;
	///  \todo we need only read only access here!
	config.loadFile("inputconfig.xml");
	// determine which device is to be used
	std::string device = config.getString(prefix + "device");

	// load config for mouse
	if (device == "mouse")
	{
		int jumpbutton = config.getInteger(prefix + "mouse_jumpbutton");
		float sensitivity = config.getFloat(prefix + "mouse_sensitivity");
		return createMouseInput(this, side, jumpbutton, sensitivity);
	}
	// load config for keyboard

	else if (device == "keyboard")
	{
		SDL_Keycode lkey = SDL_GetKeyFromName((config.getString(prefix + "keyboard_left")).c_str());
		SDL_Keycode rkey = SDL_GetKeyFromName((config.getString(prefix + "keyboard_right")).c_str());
		SDL_Keycode jkey = SDL_GetKeyFromName((config.getString(prefix + "keyboard_jump")).c_str());
		if (alone)
		{
			// alone on the keyboard: the other side's keys too (WASD and the arrows)
			const std::string other = side == LEFT_PLAYER ? "right_blobby_" : "left_blobby_";
			return createKeyboardInput(this, lkey, rkey, jkey,
				SDL_GetKeyFromName(config.getString(other + "keyboard_left").c_str()),
				SDL_GetKeyFromName(config.getString(other + "keyboard_right").c_str()),
				SDL_GetKeyFromName(config.getString(other + "keyboard_jump").c_str()));
		}
		return createKeyboardInput(this, lkey, rkey, jkey);
	}
	// load config for joystick
	else if (device == "joystick")
	{
		JoystickAction laction(config.getString(prefix + "joystick_left"));
		JoystickAction raction(config.getString(prefix + "joystick_right"));
		JoystickAction jaction(config.getString(prefix + "joystick_jump"));
		return createJoystickInput(this, laction, raction, jaction);
	}
	// load config for touch
	else if (device == "touch")
	{
		// the touch settings (type, area) are saved by the settings screen and
		// the calibration in config.xml, not in inputconfig.xml: reading them
		// here kept the game on swipe whatever the player chose
		UserConfig touch;
		touch.loadFile("config.xml");
		float minX = touch.getFloat("touch_min_x", TouchZone::DEFAULT_MIN);
		float maxX = touch.getFloat("touch_max_x", TouchZone::DEFAULT_MAX);
		TouchZone::sanitize(minX, maxX);
		TouchArrows::reloadSettings();
		return createTouchInput(this, side, touch.getInteger("blobby_touch_type"), minX, maxX);
	}
	else
		std::cerr << "Error: unknown input device: " << device << std::endl;

	return nullptr;
}

void InputManager::updateInput()
{
	mUp = false;
	mDown = false;
	mLeft = false;
	mRight = false;
	mSelect = false;
	mBackground = false;
	mExit = false;
	mClick = false;
	mMouseWheelUp = false;
	mMouseWheelDown = false;
	mUnclick = false;
	mLastMouseButton = -1;
	mTaps.clear();

	mLastActionKey = SDLK_UNKNOWN;

	mLastTextKey = "";
	bool hasTextInput = false;
	mLastJoyAction = "";
	mGamepad->beginFrame();
	// Init GUI Events for buffered Input
	SDL_PumpEvents();
	SDL_Event event;
	SDL_JoystickUpdate();

	// process all SDL events
	while (SDL_PollEvent(&event))
	{
		switch (event.type)
		{
			case SDL_QUIT:
				mRunning = false;
				break;
			case SDL_APP_WILLENTERBACKGROUND:
				mBackground = true;
				std::cerr << "LIFECYCLE: entering background" << std::endl;
				break;
			case SDL_APP_DIDENTERFOREGROUND:
				std::cerr << "LIFECYCLE: back in foreground" << std::endl;
				break;
			case SDL_APP_LOWMEMORY:
				// a frequent precursor of the OS killing the app outright on
				// older phones (and of a LAN host's game thread going with it)
				std::cerr << "LIFECYCLE: LOW MEMORY WARNING" << std::endl;
				break;
			case SDL_APP_TERMINATING:
				std::cerr << "LIFECYCLE: terminating" << std::endl;
				mRunning = false;
				break;
			case SDL_CONTROLLERDEVICEADDED:
			case SDL_CONTROLLERDEVICEREMOVED:
			case SDL_CONTROLLERBUTTONDOWN:
			case SDL_CONTROLLERBUTTONUP:
			case SDL_CONTROLLERAXISMOTION:
				mGamepad->handleEvent(event);
				break;
			case SDL_JOYDEVICEADDED:
				mJoystickPool->openJoystick(event.jdevice.which);
				break;
			case SDL_JOYDEVICEREMOVED:
				mJoystickPool->closeJoystick(event.jdevice.which);
				break;
			case SDL_KEYDOWN:
#if BLOBBY_ON_DESKTOP
				// F11 or Alt+Enter: window <-> full screen, kept in config.xml
				if (event.key.keysym.sym == SDLK_F11 ||
				    (event.key.keysym.sym == SDLK_RETURN && (event.key.keysym.mod & KMOD_ALT)))
				{
					if (!event.key.repeat)
						toggleFullscreen();
					break;
				}
#endif
				mLastActionKey = event.key.keysym.sym;
				switch (event.key.keysym.sym)
				{
					case SDLK_UP:
						mUp = true;
						break;

					case SDLK_DOWN:
						mDown = true;
						break;

					case SDLK_LEFT:
						mLeft = true;
						break;

					case SDLK_RIGHT:
						mRight = true;
						break;

					case SDLK_RETURN:
						mLastTextKey = "return";
					case SDLK_SPACE:
						mSelect = true;
						break;

					case SDLK_ESCAPE:
					case SDLK_AC_BACK:
						mExit = true;
						break;
					case SDLK_BACKSPACE:
						mLastTextKey = "backspace";
						break;
					case SDLK_DELETE:
						mLastTextKey = "del";
						break;
					case SDLK_v:
						// CTRL + v -> Paste
						if ((event.key.keysym.mod & KMOD_CTRL) != 0)
						{
							mLastTextKey = "paste";
						}
						break;

					default:
						if (event.key.keysym.sym >= 32 && event.key.keysym.sym <= 126)
						{
							if (mLastTextKey == "backspace" || mLastTextKey == "del" ||
							    mLastTextKey == "return" || mLastTextKey == "paste")
								mLastTextKey.clear();
							mLastTextKey += (char)event.key.keysym.sym;
						}
						break;
				}
				break;

			case SDL_TEXTINPUT:
				if (!hasTextInput)
				{
					mLastTextKey.clear();
					hasTextInput = true;
				}
				mLastTextKey += std::string(event.text.text);
				break;
			// Workaround because SDL has a bug in Version 2.0.1,
			// so that we can't use mouse here
#if BLOBBY_ON_DESKTOP
			case SDL_MOUSEBUTTONDOWN:
				mLastMouseButton = event.button.button;
				switch (event.button.button)
				{
					case SDL_BUTTON_LEFT:
						mClick = true;

						if(SDL_GetTicks() - mLastClickTime < DOUBLE_CLICK_TIME )
						{
							mDoubleClick = true;
						}

						mLastClickTime = SDL_GetTicks();
						break;
				}
				break;
#elif BLOBBY_ON_MOBILE
			case SDL_FINGERDOWN:
				mClick = true;

				if(SDL_GetTicks() - mLastClickTime < DOUBLE_CLICK_TIME )
				{
						mDoubleClick = true;
				}

				mLastClickTime = SDL_GetTicks();
				mTouchPos = frameFromWindow(event.tfinger.x, event.tfinger.y);
				mHasTouchPos = true;
				addTap(event.tfinger.x, event.tfinger.y);
				// a finger coming down on an on-screen button belongs to it until it
				// is lifted (a finger that slides over the button keeps moving the blob)
				if (insideBlocker(event.tfinger.x, event.tfinger.y))
					mButtonFingers.insert(event.tfinger.fingerId);
				break;
			case SDL_FINGERMOTION:
				mTouchPos = frameFromWindow(event.tfinger.x, event.tfinger.y);
				mHasTouchPos = true;
				break;
			case SDL_FINGERUP:
				mTouchPos = frameFromWindow(event.tfinger.x, event.tfinger.y);
				mHasTouchPos = true;
				mUnclick = true;
				mButtonFingers.erase(event.tfinger.fingerId);
				break;
#endif
			case SDL_MOUSEWHEEL:
				if (event.wheel.y < 0) {
					mMouseWheelDown = true;
				}
				else
				{
					mMouseWheelUp = true;
				}
				break;

			case SDL_MOUSEBUTTONUP:
				mUnclick = true;
				break;

			case SDL_JOYAXISMOTION:
			case SDL_JOYBUTTONDOWN:
			{
				// a game controller is read as one (Gamepad), not as raw buttons
				if (SDL_GameControllerFromInstanceID(event.jbutton.which))
					break;
				JoystickAction joyAction(event.jbutton.which,
					JoystickAction::NONE, event.jbutton.button);

				// Handle Axis
				if (event.type == SDL_JOYAXISMOTION)
				{
					if (abs(event.jaxis.value) > 10000)
					{
						if (event.jaxis.value > 0)
							joyAction.number = event.jaxis.axis + 1;

						if (event.jaxis.value < 0)
							joyAction.number = -(event.jaxis.axis + 1);

						joyAction.type = JoystickAction::AXIS;
						mLastJoyAction = joyAction.toString();
					}
				}
				// Handle Buttons
				else if (event.type == SDL_JOYBUTTONDOWN)
				{
					joyAction.type = JoystickAction::BUTTON;
					mLastJoyAction = joyAction.toString();
				}

				switch (joyAction.toKeyAction())
				{
					case KeyAction::UP:
						mUp = true;
						break;

					case KeyAction::DOWN:
						mDown = true;
						break;

					case KeyAction::LEFT:
						mLeft = true;
						break;

					case KeyAction::RIGHT:
						mRight = true;
						break;

					case KeyAction::SELECT:
						mLastTextKey = "return";
						mSelect = true;
						break;
					case KeyAction::BACK:
						mExit = true;
						break;
					default:
						break;
				}
				break;
			}

			case SDL_WINDOWEVENT:
				switch (event.window.event)
				{
					case SDL_WINDOWEVENT_FOCUS_LOST:
						mWindowFocus = false;
						std::cerr << "LIFECYCLE: window focus lost" << std::endl;
						break;

					case SDL_WINDOWEVENT_FOCUS_GAINED:
						mWindowFocus = true;
						std::cerr << "LIFECYCLE: window focus gained" << std::endl;
						break;
				}
		}
	}
	updatePadPointer();
}

void InputManager::padGameplay()
{
	mPadGameplayTicks = std::max(1u, (unsigned)SDL_GetTicks());
}

void InputManager::updatePadPointer()
{
	const unsigned now = SDL_GetTicks();
	const float dt = std::min(0.05f, (now - mPadTicks) / 1000.f);
	mPadTicks = now;
	// a finger or the mouse: the pointer of the pad goes away
	if (mClick)
		mPadPointer = false;
	// no pointer while a match is played (game steps do not come in every
	// frame: a short while after the last one still counts), nor while the
	// controller settings wait for a button
	const bool playing = mPadGameplayTicks && now - mPadGameplayTicks < 150;
	if (mGamepad->count() == 0 || playing || mPadCapture)
	{
		mPadPointer = false;
		return;
	}
	const Vector2 stick = mGamepad->stick();
	const bool tap = mGamepad->buttonPressed(SDL_CONTROLLER_BUTTON_A);
	const bool back = mGamepad->buttonPressed(SDL_CONTROLLER_BUTTON_B);
	if (stick.x != 0.f || stick.y != 0.f || tap || back)
		mPadPointer = true;
	if (!mPadPointer)
		return;
	// slow near the centre of the stick, fast at its edge
	const float speed = 620.f;
	mPadPos.x += stick.x * std::fabs(stick.x) * speed * dt;
	mPadPos.y += stick.y * std::fabs(stick.y) * speed * dt;
	const float side = (float)View::offsetX();   // wide screens: the frame is centred
	mPadPos.x = std::max(-side, std::min(BASE_RESOLUTION_X + side, mPadPos.x));
	mPadPos.y = std::max(0.f, std::min((float)BASE_RESOLUTION_Y, mPadPos.y));
	if (tap)
	{
		mClick = true;
		mLastClickTime = now;
		Tap t{mPadPos};
		mTaps.push_back(t);
	}
	if (mGamepad->buttonReleased(SDL_CONTROLLER_BUTTON_A))
		mUnclick = true;
	if (back)
		mExit = true;
}


// GUI-Methods
bool InputManager::up() const
{
	return mUp;
}

bool InputManager::down() const
{
	return mDown;
}

bool InputManager::left() const
{
	return mLeft;
}

bool InputManager::right() const
{
	return mRight;
}

bool InputManager::select() const
{
	return mSelect;
}

bool InputManager::background() const
{
	return mBackground;
}

bool InputManager::exit() const
{
	return mExit;
}

Vector2 InputManager::frameFromWindow(float x, float y)
{
	// window -> wide canvas -> centred 800x600 frame, like position()
	return Vector2(x * View::width() - View::offsetX(), y * BASE_RESOLUTION_Y);
}

void InputManager::addTap(float x, float y)
{
	// a finger coming down (no double tap any more: it set powers off by accident)
	Tap tap{frameFromWindow(x, y)};
	mTaps.push_back(tap);
}

bool InputManager::touchSuppressed()
{
	if (!mSuppressTouch)
		return false;
	int fingers = 0;
	for (int d = 0; d < SDL_GetNumTouchDevices(); ++d)
		fingers += SDL_GetNumTouchFingers(SDL_GetTouchDevice(d));
	if (fingers == 0)
		mSuppressTouch = false;   // all lifted: touches count again
	return mSuppressTouch;
}

bool InputManager::touchBlocked(SDL_FingerID finger) const
{
	return mButtonFingers.count(finger) > 0;
}

bool InputManager::insideBlocker(float x, float y) const
{
	const Vector2 p = frameFromWindow(x, y);
	for (const auto& r : mTouchBlockers)
		if (p.x >= r.first.x && p.x <= r.second.x && p.y >= r.first.y && p.y <= r.second.y)
			return true;
	return false;
}

Vector2 InputManager::position()
{
	if (mPadPointer)
		return mPadPos;
	if (mHasTouchPos)
		return mTouchPos;
	int windowX = 0;
	int windowY = 0;

	SDL_GetMouseState(&mMouseX, &mMouseY);

	SDL_GetWindowSize(mApp->getWindow(), &windowX, &windowY);
	// window -> wide canvas -> centred 800x600 frame (may be < 0 or > 800 on the sides)
	mMouseX = (int)((((float)mMouseX) * ((float)View::width())) / windowX) - View::offsetX();
	mMouseY = (int)((((float)mMouseY) * ((float)BASE_RESOLUTION_Y)) / windowY);

	return Vector2(mMouseX, mMouseY);
}

bool InputManager::click() const
{
	return mClick;
}

bool InputManager::pointerDown() const
{
	if (mPadPointer)
		return mGamepad->buttonHeld(SDL_CONTROLLER_BUTTON_A);
	// on Android SDL also reports fingers as the left mouse button
	return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
}

bool InputManager::doubleClick() const
{
	return mDoubleClick;
}


bool InputManager::mouseWheelUp() const
{
	return mMouseWheelUp;
}

bool InputManager::mouseWheelDown() const
{
	return mMouseWheelDown;
}

bool InputManager::unclick() const
{
	return mUnclick;
}

bool InputManager::windowFocus() const
{
	return mWindowFocus;
}

bool InputManager::running() const
{
	return mRunning;
}

void InputManager::setEndBlobby()
{
	mRunning = false;
}

std::string InputManager::getLastTextKey()
{
	if (!mLastTextKey.empty())
	{
		return mLastTextKey;
	}
	else
		return "";
}

std::string InputManager::getLastActionKey() const
{
	return SDL_GetKeyName(mLastActionKey);
}

std::string InputManager::getLastJoyAction() const
{
	return mLastJoyAction;
}

void InputManager::toggleFullscreen()
{
	SDL_Window* window = mApp->getWindow();
	const bool full = !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);
	SDL_SetWindowFullscreen(window, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
	UserConfig config;
	config.loadFile("config.xml");
	config.setBool("fullscreen", full);
	config.saveFile("config.xml");
}

void InputManager::captureMouse( bool c )
{
	mMouseCaptured = c;
}

bool InputManager::isMouseCaptured() const
{
	return mMouseCaptured;
}

SDL_Joystick* InputManager::getJoystickById(int joyId)
{
	return mJoystickPool->getJoystick(joyId);
}

void InputManager::setMouseMarker(int target)
{
	mApp->getRenderManager().setMouseMarker(target);
}

bool InputManager::isKeyPressed(SDL_Keycode code) const
{
	const Uint8* keyState = SDL_GetKeyboardState(nullptr);
	return keyState[SDL_GetScancodeFromKey(code)];
}

bool InputManager::isJoyActionActive(const JoystickAction& action) const
{
	SDL_Joystick* joystick = mJoystickPool->getJoystick(action.joyid);

	if (joystick != nullptr)
	{
		switch (action.type)
		{
			case JoystickAction::AXIS:
				if (action.number < 0)
				{
					return (SDL_JoystickGetAxis(joystick, -action.number - 1) < -15000);
				}
				else if (action.number > 0)
				{
					return (SDL_JoystickGetAxis(joystick, action.number - 1) > 15000);
				}
				break;

			case JoystickAction::BUTTON:
				return SDL_JoystickGetButton(joystick, action.number);
			default:
				break;
		}
	}
	return false;
}
