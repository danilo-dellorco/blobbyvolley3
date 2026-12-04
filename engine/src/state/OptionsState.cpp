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
#include "OptionsState.h"

#include <algorithm>

#include "SettingsState.h"

/* includes */
#include <sstream>
#include <string>

#include "State.h"
#include "RenderManager.h"
#include "InputManager.h"
#include "SpeedController.h"
#include "SoundManager.h"
#include "BlobbyApp.h"
#include "Blood.h"
#include "IMGUI.h"
#include "FileSystem.h"

/* implementation */
InputOptionsState::InputOptionsState() = default;
InputOptionsState::~InputOptionsState() = default;

void InputOptionsState::save()
{
	//left data:
	mOptionConfig.setString("left_blobby_device", mLeftDevice);
	mOptionConfig.setInteger("left_blobby_mouse_jumpbutton", mLeftMouseJumpbutton);
	mOptionConfig.setFloat("left_blobby_mouse_sensitivity", mLeftMouseSensitivity);
	mOptionConfig.setString("left_blobby_keyboard_left", mLeftKeyboard[IA_LEFT]);
	mOptionConfig.setString("left_blobby_keyboard_right", mLeftKeyboard[IA_RIGHT]);
	mOptionConfig.setString("left_blobby_keyboard_jump", mLeftKeyboard[IA_JUMP]);
	mOptionConfig.setString("left_blobby_joystick_left", mLeftJoystick[IA_LEFT]);
	mOptionConfig.setString("left_blobby_joystick_right", mLeftJoystick[IA_RIGHT]);
	mOptionConfig.setString("left_blobby_joystick_jump", mLeftJoystick[IA_JUMP]);
	//right data:
	mOptionConfig.setString("right_blobby_device", mRightDevice);
	mOptionConfig.setInteger("right_blobby_mouse_jumpbutton", mRightMouseJumpbutton);
	mOptionConfig.setFloat("right_blobby_mouse_sensitivity", mRightMouseSensitivity);
	mOptionConfig.setString("right_blobby_keyboard_left", mRightKeyboard[IA_LEFT]);
	mOptionConfig.setString("right_blobby_keyboard_right", mRightKeyboard[IA_RIGHT]);
	mOptionConfig.setString("right_blobby_keyboard_jump", mRightKeyboard[IA_JUMP]);
	mOptionConfig.setString("right_blobby_joystick_left", mRightJoystick[IA_LEFT]);
	mOptionConfig.setString("right_blobby_joystick_right", mRightJoystick[IA_RIGHT]);
	mOptionConfig.setString("right_blobby_joystick_jump", mRightJoystick[IA_JUMP]);
	mOptionConfig.saveFile("inputconfig.xml");

	// the touch type lives in config.xml, with the rest of the touch settings
	UserConfig touch;
	touch.loadFile("config.xml");
	touch.setInteger("blobby_touch_type", mBlobbyTouchType);
	touch.saveFile("config.xml");
}

#if BLOBBY_ON_DESKTOP
void InputOptionsState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400.0, 300.0), "background");
	imgui.doOverlay(GEN_ID, Vector2(0.0, 0.0), Vector2(800.0, 600.0));

	std::string lastActionKey = getInputMgr().getLastActionKey();

	// left player side:
	handlePlayerInput(LEFT_PLAYER, lastActionKey, mLeftMouseJumpbutton, mLeftKeyboard, mLeftJoystick);

	//right player side:
	handlePlayerInput(RIGHT_PLAYER, lastActionKey, mRightMouseJumpbutton, mRightKeyboard, mRightJoystick);

	//check if a capture window is open, to set all widgets inactive:
	if (!mLeftKeyboard[IA_LEFT].empty() && !mLeftKeyboard[IA_RIGHT].empty() && !mLeftKeyboard[IA_JUMP].empty() && !mLeftJoystick[IA_LEFT].empty() &&
		 !mLeftJoystick[IA_RIGHT].empty() && !mLeftJoystick[IA_JUMP].empty() && mLeftMouseJumpbutton != -1 && !mRightKeyboard[IA_LEFT].empty() &&
		 !mRightKeyboard[IA_RIGHT].empty() && !mRightKeyboard[IA_JUMP].empty() && !mRightJoystick[IA_LEFT].empty() && !mRightJoystick[IA_RIGHT].empty() &&
		 !mRightJoystick[IA_JUMP].empty() && mRightMouseJumpbutton != -1)
	{
		imgui.doCursor(true);
		imgui.doInactiveMode(false);
	}
	else
	{
		imgui.doInactiveMode(true);
		imgui.doCursor(false);
	}

	//Capture dialogs:
	getMouseInput(mLeftMouseJumpbutton, TextManager::OP_JUMPING);

	getKeyboardInput(mLeftKeyboard[IA_LEFT], TextManager::OP_MOVING_LEFT, lastActionKey);
	getKeyboardInput(mLeftKeyboard[IA_RIGHT], TextManager::OP_MOVING_RIGHT, lastActionKey);
	getKeyboardInput(mLeftKeyboard[IA_JUMP], TextManager::OP_JUMPING, lastActionKey);

	getJoystickInput(mLeftJoystick[IA_LEFT], TextManager::OP_MOVING_LEFT);
	getJoystickInput(mLeftJoystick[IA_RIGHT], TextManager::OP_MOVING_RIGHT);
	getJoystickInput(mLeftJoystick[IA_JUMP], TextManager::OP_JUMPING);

	getMouseInput(mRightMouseJumpbutton, TextManager::OP_JUMPING);

	getKeyboardInput(mRightKeyboard[IA_LEFT], TextManager::OP_MOVING_LEFT, lastActionKey);
	getKeyboardInput(mRightKeyboard[IA_RIGHT], TextManager::OP_MOVING_RIGHT, lastActionKey);
	getKeyboardInput(mRightKeyboard[IA_JUMP], TextManager::OP_JUMPING, lastActionKey);

	getJoystickInput(mRightJoystick[IA_LEFT], TextManager::OP_MOVING_LEFT);
	getJoystickInput(mRightJoystick[IA_RIGHT], TextManager::OP_MOVING_RIGHT);
	getJoystickInput(mRightJoystick[IA_JUMP], TextManager::OP_JUMPING);

	if (imgui.doButton(GEN_ID, Vector2(224.0, 530.0), TextManager::LBL_OK))
	{
		save();
		switchState(new SettingsState(SettingsState::TAB_CONTROLS));
	}
	if (imgui.doButton(GEN_ID, Vector2(424.0, 530.0), TextManager::LBL_CANCEL))
	{
		switchState(new SettingsState(SettingsState::TAB_CONTROLS));
	}
}

void InputOptionsState::handlePlayerInput(PlayerSide player, std::string& lastActionKey, int& mouse, std::string keyboard[], std::string joystick[])
{
	IMGUI& imgui = getIMGUI();

	TextManager::STRING p_str = (player == LEFT_PLAYER) ? TextManager::OP_LEFT_PLAYER : TextManager::OP_RIGHT_PLAYER;
	std::string& device = (player == LEFT_PLAYER) ? mLeftDevice : mRightDevice;
	int base_x = (player == LEFT_PLAYER) ? 0 : 400;
	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 10.0), p_str);

	if (imgui.doButton(GEN_ID, Vector2(base_x + 80.0, 60.0), getDeviceName(device)))
	{
		if (device == "mouse")
		{
			device = "keyboard";
		}
		else if (device == "keyboard")
		{
			device = "joystick";
		}
		else if (device == "joystick")
		{
			if (mRightDevice != "mouse" && mLeftDevice != "mouse")
			{
				device = "mouse";
			}
			else
			{
				device = "keyboard";
			}
		}
	}
	//if mouse device is selected:
	if (device == "mouse")
	{
		handleMouseInput(base_x, mouse, player == LEFT_PLAYER ? mLeftMouseSensitivity : mRightMouseSensitivity);
	}
	if ((mouse == -2) && (getInputMgr().getLastMouseButton() == -1))
		mouse = -1;
	//if keyboard device is selected:
	if (device == "keyboard")
	{
		handleKeyboardInput(base_x, lastActionKey, keyboard);
	}
	//if joystick device is selected:
	if (device == "joystick")
	{
		handleJoystickInput(base_x, joystick);
	}
}

void InputOptionsState::handleKeyboardInput(int base_x, std::string& lastActionKey, std::string input[])
{
	auto& imgui = getIMGUI();

	if (imgui.doButton(GEN_ID, Vector2(base_x + 34, 350.0), TextManager::OP_SET_ALL))
		mSetKeyboard = base_x + 1;

	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 120.0), TextManager::OP_LEFT_KEY);
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 150.0), std::string("Key ")+input[IA_LEFT]) || mSetKeyboard == base_x + 1)
	{
		lastActionKey = "";
		mOldString = input[IA_LEFT];
		input[IA_LEFT] = "";
	}

	if (mSetKeyboard == base_x + 1)
		mSetKeyboard = base_x + 2;

	if (mSetKeyboard == base_x + 2 && !input[IA_LEFT].empty())
		mSetKeyboard = base_x + 3;

	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 190.0), TextManager::OP_RIGHT_KEY);
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 220.0), std::string("Key ")+input[IA_RIGHT]) || mSetKeyboard == base_x + 3)
	{
		lastActionKey = "";
		mOldString = input[IA_RIGHT];
		input[IA_RIGHT] = "";
	}

	if (mSetKeyboard == base_x + 3)
		mSetKeyboard = base_x + 4;

	if (mSetKeyboard == base_x + 4 && !input[IA_RIGHT].empty())
		mSetKeyboard = base_x + 5;

	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 260.0), TextManager::OP_JUMP_KEY );
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 290.0), std::string("Key ")+input[IA_JUMP]) || mSetKeyboard == base_x + 5)
	{
		lastActionKey = "";
		mOldString = input[IA_JUMP];
		input[IA_JUMP] = "";
	}

	if (mSetKeyboard == base_x + 5)
		mSetKeyboard = base_x + 6;

	if (mSetKeyboard == base_x + 6 && !input[IA_JUMP].empty())
		mSetKeyboard = 0;
}

void InputOptionsState::handleJoystickInput(int base_x, std::string input[])
{
	auto& imgui = getIMGUI();

	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 120.0), TextManager::OP_LEFT_BUTTON);
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 150.0), input[IA_LEFT]))
	{
		mOldString = input[IA_LEFT];
		input[IA_LEFT] = "";
	}
	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 190.0), TextManager::OP_RIGHT_BUTTON);
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 220.0), input[IA_RIGHT]))
	{
		mOldString = input[IA_RIGHT];
		input[IA_RIGHT] = "";
	}
	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 260.0), TextManager::OP_JUMP_BUTTON);
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 290.0), input[IA_JUMP]))
	{
		mOldString = input[IA_JUMP];
		input[IA_JUMP] = "";
	}
}

void InputOptionsState::handleMouseInput(int base_x, int& input, float& sens)
{
	auto& imgui = getIMGUI();

	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 120.0), TextManager::OP_JUMP_BUTTON);
	std::ostringstream text;
	if (input >= 0)
		text << "Button " << input;
	else
		text << "Button ";
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 150.0), text.str()))
	{
		mOldInteger = input;
		input = -2;
	}

	// sensitivity settings
	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 200), /*TextManager::OP_SENSITIVITY*/"SENSITIVITY");
	imgui.doScrollbar(GEN_ID, Vector2(base_x + 50, 240), sens);

}

void InputOptionsState::getInputPrompt(TextManager::STRING prompt, TextManager::STRING input)
{
	auto& imgui = getIMGUI();

	imgui.doOverlay(GEN_ID, Vector2(100.0, 150.0), Vector2(700.0, 450.0));
	imgui.doText(GEN_ID, Vector2(400.0, 250.0), prompt, TF_ALIGN_CENTER);
	imgui.doText(GEN_ID, Vector2(400.0, 300.0), input, TF_ALIGN_CENTER);
}

void InputOptionsState::getMouseInput(int& action, TextManager::STRING input)
{
	// if already set, do nothing
	if(action != -1)
		return;

	getInputPrompt(TextManager::OP_PRESS_MOUSE_BUTTON, input);
	action = getInputMgr().getLastMouseButton();
	if (is_exiting())
		action = mOldInteger;
}

void InputOptionsState::getKeyboardInput(std::string& action, TextManager::STRING input, std::string lastActionKey)
{
	// if already set, do nothing
	if (!action.empty())
		return;

	getInputPrompt(TextManager::OP_PRESS_KEY_FOR, input);
	action = std::move(lastActionKey);
	if (is_exiting())
		action = mOldString;
}

void InputOptionsState::getJoystickInput(std::string& action, TextManager::STRING input)
{
	// if already set, do nothing
	if (!action.empty())
		return;

	getInputPrompt(TextManager::OP_PRESS_BUTTON_FOR, input);
	action = getInputMgr().getLastJoyAction();
	if (is_exiting())
		action = mOldString;

}


TextManager::STRING InputOptionsState::getDeviceName(const std::string& device) const
{
	// dirty hack for languagesupport
	if (device[0] == 'k')
		return TextManager::OP_KEYBOARD;
	else if (device[0] == 'm')
		return TextManager::OP_MOUSE;
	return TextManager::OP_JOYSTICK;
}

#elif (defined __SWITCH__)
void InputOptionsState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400.0, 300.0), "background");
	imgui.doOverlay(GEN_ID, Vector2(0.0, 0.0), Vector2(800.0, 600.0));

	std::string lastActionKey = getInputMgr().getLastActionKey();

	// left player side:
	handlePlayerInput(LEFT_PLAYER, mLeftJoystick);

	//right player side:
	handlePlayerInput(RIGHT_PLAYER, mRightJoystick);

	//check if a capture window is open, to set all widgets inactive:
	if ( mLeftJoystick[IA_LEFT] != "" &&
		 mLeftJoystick[IA_RIGHT] != "" && mLeftJoystick[IA_JUMP] != "" && mRightJoystick[IA_LEFT] != "" && mRightJoystick[IA_RIGHT] != "" &&
		 mRightJoystick[IA_JUMP] != "")
	{
		imgui.doInactiveMode(false);
	}
	else
	{
		imgui.doInactiveMode(true);
	}

	//Capture dialogs:
	getJoystickInput(mLeftJoystick[IA_LEFT], TextManager::OP_MOVING_LEFT);
	getJoystickInput(mLeftJoystick[IA_RIGHT], TextManager::OP_MOVING_RIGHT);
	getJoystickInput(mLeftJoystick[IA_JUMP], TextManager::OP_JUMPING);

	getJoystickInput(mRightJoystick[IA_LEFT], TextManager::OP_MOVING_LEFT);
	getJoystickInput(mRightJoystick[IA_RIGHT], TextManager::OP_MOVING_RIGHT);
	getJoystickInput(mRightJoystick[IA_JUMP], TextManager::OP_JUMPING);

	if (imgui.doButton(GEN_ID, Vector2(224.0, 530.0), TextManager::LBL_OK))
	{
		save();
		switchState(new SettingsState(SettingsState::TAB_CONTROLS));
	}
	if (imgui.doButton(GEN_ID, Vector2(424.0, 530.0), TextManager::LBL_CANCEL))
	{
		switchState(new SettingsState(SettingsState::TAB_CONTROLS));
	}
}

void InputOptionsState::handlePlayerInput(PlayerSide player, std::string joystick[])
{
	IMGUI& imgui = getIMGUI();

	TextManager::STRING p_str = (player == LEFT_PLAYER) ? TextManager::OP_LEFT_PLAYER : TextManager::OP_RIGHT_PLAYER;
	std::string& device = (player == LEFT_PLAYER) ? mLeftDevice : mRightDevice;
	int base_x = (player == LEFT_PLAYER) ? 0 : 400;
	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 10.0), p_str);
	handleJoystickInput(base_x, joystick);
}

void InputOptionsState::handleJoystickInput(int base_x, std::string input[])
{
	auto& imgui = getIMGUI();

	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 120.0), TextManager::OP_LEFT_BUTTON);
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 150.0), input[IA_LEFT]))
	{
		mConfirmButtonReleased = false;
		mOldString = input[IA_LEFT];
		input[IA_LEFT] = "";
	}
	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 190.0), TextManager::OP_RIGHT_BUTTON);
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 220.0), input[IA_RIGHT]))
	{
		mConfirmButtonReleased = false;
		mOldString = input[IA_RIGHT];
		input[IA_RIGHT] = "";
	}
	imgui.doText(GEN_ID, Vector2(base_x + 34.0, 260.0), TextManager::OP_JUMP_BUTTON);
	if (imgui.doButton(GEN_ID, Vector2(base_x + 50, 290.0), input[IA_JUMP]))
	{
		mConfirmButtonReleased = false;
		mOldString = input[IA_JUMP];
		input[IA_JUMP] = "";
	}
}

void InputOptionsState::getInputPrompt(TextManager::STRING prompt, TextManager::STRING input)
{
	auto& imgui = getIMGUI();

	imgui.doOverlay(GEN_ID, Vector2(100.0, 150.0), Vector2(700.0, 450.0));
	imgui.doText(GEN_ID, Vector2(400.0, 250.0), prompt, TF_ALIGN_CENTER);
	imgui.doText(GEN_ID, Vector2(400.0, 300.0), input, TF_ALIGN_CENTER);
}

void InputOptionsState::getJoystickInput(std::string& action, TextManager::STRING input)
{
	// if already set, do nothing
	if (action != "")
		return;

	action = InputManager::getSingleton()->getLastJoyAction();
	if(action == "") {
		mConfirmButtonReleased = true;
	}

	getInputPrompt(TextManager::OP_PRESS_BUTTON_FOR, input);
	if (!mConfirmButtonReleased) {
		action = "";
	}
	else if (InputManager::getSingleton()->exit()) {
		action = mOldString;
	}

}

#else

void InputOptionsState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400.0, 300.0), "background");
	imgui.doOverlay(GEN_ID, Vector2(0.0, 0.0), Vector2(800.0, 600.0));

	imgui.doText(GEN_ID, Vector2(43.0, 10.0), TextManager::OP_TOUCH_TYPE);
	if (imgui.doButton(GEN_ID, Vector2(70.0, 50.0), TextManager::OP_TOUCH_DIRECT))
		mBlobbyTouchType = 0;
	if (imgui.doButton(GEN_ID, Vector2(70.0, 100.0), TextManager::OP_TOUCH_ARROWS))
		mBlobbyTouchType = 1;
	if (mBlobbyTouchType == 0)
		imgui.doImage(GEN_ID, Vector2(52.0, 62.0), "gfx/pfeil_rechts.bmp");
	else
		imgui.doImage(GEN_ID, Vector2(52.0, 112.0), "gfx/pfeil_rechts.bmp");

	imgui.doOverlay(GEN_ID, Vector2(180.0, 150.0), Vector2(620.0, 490.0));
	imgui.doImage(GEN_ID, Vector2(400.0, 320.0), "background", Vector2(400.0, 300.0));

	// We draw the range of the touchsurfaces here
	if (mBlobbyTouchType == 0)
	{
		// Left arrowkey
		imgui.doOverlay(GEN_ID, Vector2(200.0 + 5.0, 170.0 + 100.0 + 5.0), Vector2(200.0 + 95.0 + 100.0, 170.0 + 295));
		imgui.doImage(GEN_ID, Vector2(289.0, 440.0), "gfx/pfeil_links.bmp");
		imgui.doImage(GEN_ID, Vector2(311.0, 440.0), "gfx/pfeil_rechts.bmp");
	}
	else
	{
		// Background is x: 200, y: 170, w: 400, h: 300

		// Left arrowkey
		imgui.doOverlay(GEN_ID, Vector2(200.0 + 5.0, 170.0 + 100.0 + 5.0), Vector2(200.0 + 95.0, 170.0 + 295));
		imgui.doImage(GEN_ID, Vector2(250.0, 440.0), "gfx/pfeil_links.bmp");

		// Right arrowkey
		imgui.doOverlay(GEN_ID, Vector2(200.0 + 5.0 + 100.0, 170.0 + 100.0 + 5.0), Vector2(200.0 + 95.0 + 100.0, 170.0 + 295));
		imgui.doImage(GEN_ID, Vector2(350.0, 440.0), "gfx/pfeil_rechts.bmp");
	}

	imgui.doOverlay(GEN_ID, Vector2(200.0 + 5.0 + 250.0, 170.0 + 100.0 + 5.0), Vector2(200.0 + 95.0 + 300.0, 170.0 + 295));
	imgui.doImage(GEN_ID, Vector2(525.0, 440.0), "gfx/pfeil_oben.bmp");


	if (imgui.doButton(GEN_ID, Vector2(224.0, 530.0), TextManager::LBL_OK))
	{
		save();
		switchState(new SettingsState(SettingsState::TAB_CONTROLS));
	}
	if (imgui.doButton(GEN_ID, Vector2(424.0, 530.0), TextManager::LBL_CANCEL))
	{
		switchState(new SettingsState(SettingsState::TAB_CONTROLS));
	}
}
#endif

const char* InputOptionsState::getStateName() const
{
	return "InputOptionsState";
}

void InputOptionsState::init()
{
	mSetKeyboard = 0;
	mOptionConfig.loadFile("inputconfig.xml");
	//left data:
#ifdef __SWITCH__
	mLeftDevice = "joystick";
#else
	mLeftDevice = mOptionConfig.getString("left_blobby_device");
#endif
	mLeftMouseJumpbutton = mOptionConfig.getInteger("left_blobby_mouse_jumpbutton");
	mLeftMouseSensitivity = mOptionConfig.getFloat("left_blobby_mouse_sensitivity");
	mLeftKeyboard[IA_LEFT] = mOptionConfig.getString("left_blobby_keyboard_left");
	mLeftKeyboard[IA_RIGHT] = mOptionConfig.getString("left_blobby_keyboard_right");
	mLeftKeyboard[IA_JUMP] = mOptionConfig.getString("left_blobby_keyboard_jump");
	mLeftJoystick[IA_LEFT] = mOptionConfig.getString("left_blobby_joystick_left");
	mLeftJoystick[IA_RIGHT] = mOptionConfig.getString("left_blobby_joystick_right");
	mLeftJoystick[IA_JUMP] = mOptionConfig.getString("left_blobby_joystick_jump");
	//right data:
#ifdef __SWITCH__
	mRightDevice = "joystick";
#else
	mRightDevice = mOptionConfig.getString("right_blobby_device");
#endif
	mRightMouseJumpbutton = mOptionConfig.getInteger("right_blobby_mouse_jumpbutton");
	mRightMouseSensitivity = mOptionConfig.getFloat("right_blobby_mouse_sensitivity");
	mRightKeyboard[IA_LEFT] = mOptionConfig.getString("right_blobby_keyboard_left");
	mRightKeyboard[IA_RIGHT] = mOptionConfig.getString("right_blobby_keyboard_right");
	mRightKeyboard[IA_JUMP] = mOptionConfig.getString("right_blobby_keyboard_jump");
	mRightJoystick[IA_LEFT] = mOptionConfig.getString("right_blobby_joystick_left");
	mRightJoystick[IA_RIGHT] = mOptionConfig.getString("right_blobby_joystick_right");
	mRightJoystick[IA_JUMP] = mOptionConfig.getString("right_blobby_joystick_jump");
	//global data (config.xml, see save):
	UserConfig touch;
	touch.loadFile("config.xml");
	mBlobbyTouchType = touch.getInteger("blobby_touch_type");
}
