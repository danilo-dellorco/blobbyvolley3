/*=============================================================================
Blobby Volley 2
Copyright (C) 2022 Daniel Knobe (daniel-knobe@web.de)
Copyright (C) 2022 Erik Schultheis (erik-schultheis@freenet.de)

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
#include "BlobbyApp.h"
#include "Global.h"
#include "SpeedController.h"
#include "RenderManager.h"
#include "BlobParts.h"

/* includes */
#include <string>
#include <cassert>

#include "state/State.h"
#include "state/GameState.h"
#include "SoundManager.h"
#include "BlobbyDebug.h"
#include "IUserConfigReader.h"
#include "IMGUI.h"
#include "FileSystem.h"

/* implementation */
void BlobbyApp::switchToState(std::unique_ptr<State> newState)
{
	assert(newState != nullptr);
	mStateToSwitchTo = std::move(newState);
	mStateToSwitchTo->setApp(this);
}

State& BlobbyApp::getCurrentState() const
{
	return *mCurrentState;
}

const char* BlobbyApp::getCurrenStateName() const
{
	return mCurrentState->getStateName();
}

void BlobbyApp::step()
{
	// desktop: the screens outside a match always show the mouse pointer (the
	// system one is hidden, RenderManager); many were made for touch and do
	// not ask for it. A match asks itself, where the mouse may be playing
	if (BLOBBY_ON_DESKTOP && dynamic_cast<GameState*>(mCurrentState.get()) == nullptr)
		mIMGUI->doCursor();

	// perform a state step
	mCurrentState->step_impl();

	// check if we should switch to a new state
	if( mStateToSwitchTo != nullptr )
	{
		// maybe this debug statuses will help pinpointing crashes faster
		DEBUG_STATUS( std::string("switching to state ") + mStateToSwitchTo->getStateName());

		// if yes, set that new state
		// use swap so the states do not get destroyed here
		mCurrentState = std::move( mStateToSwitchTo );
		mIMGUI->resetSelection();
		mCurrentState->init();
	}
	updateMusic();

	// frame rate: the loop follows the state (locked to the game speed or
	// at the chosen rate); the display request is renewed now and then, as
	// Android forgets it when the window comes back from the background
	if (SpeedController* speed = SpeedController::getMainInstance())
	{
		speed->setRenderRate((float)mMaxFps);
		speed->setLockedToGame(mCurrentState->lockedToGameSpeed());
		const Uint32 now = SDL_GetTicks();
		if (mFrameRateRequested == 0 || now - mFrameRateRequested > 2000)
		{
			getRenderManager().requestFrameRate((float)mMaxFps);
			mFrameRateRequested = now ? now : 1;
		}
	}
}

void BlobbyApp::reloadFrameRate()
{
	auto config = IUserConfigReader::createUserConfigReader("config.xml");
	mMaxFps = config->getInteger(CONFIG_MAX_FPS, 120);
	mFrameRateRequested = 0;
}

void BlobbyApp::reloadMusicSettings()
{
	auto config = IUserConfigReader::createUserConfigReader("config.xml");
	mMusicMenu = config->getBool("music_menu", true);
	mMusicGame = config->getBool("music_game", true);
	mSoundManager->setMusicVolume(config->getFloat("music_volume", 0.5f));
}

void BlobbyApp::updateMusic()
{
	if (mStartupFrames < 2)
	{
		++mStartupFrames;
		return;   // let the first frames draw and process input before loading music_menu.wav
	}
	const State::Music music = mCurrentState->music();
	const char* track = SoundManager::MUSIC_MENU;
	float speed = 1.f;
	bool on = mMusicMenu;
	if (music != State::Music::MENU)
	{
		track = music == State::Music::TRIUMPH ? SoundManager::MUSIC_TRIUMPH
		      : music == State::Music::EMPEROR || music == State::Music::DARK ? SoundManager::MUSIC_EMPEROR
		      : music == State::Music::FRIEND ? SoundManager::MUSIC_MENU
		      : music == State::Music::BOSS ? SoundManager::MUSIC_BOSS : SoundManager::MUSIC_MATCH;
		speed = music == State::Music::FRIEND ? SoundManager::MUSIC_FRIEND_SPEED
		      : music == State::Music::DARK ? SoundManager::MUSIC_DARK_SPEED : 1.f;
		on = mMusicGame;
	}
	if (music == State::Music::SILENCE)
		on = false;
	mSoundManager->playMusic(on ? track : "", speed);
}

BlobbyApp::BlobbyApp(std::unique_ptr<State> initState, const IUserConfigReader& config) :
	mCurrentState(std::move(initState)),
	mSoundManager( new SoundManager ),
	mInputMgr( new InputManager(this) )
{
	mCurrentState->setApp(this);

	mSoundManager->setVolume(config.getFloat("global_volume"));
	mSoundManager->setMute(config.getBool("mute"));
	/// \todo play sound is misleading. what we actually want to do is load the sound
	mSoundManager->playSound(SoundManager::IMPACT, 0.0);
	mSoundManager->playSound(SoundManager::WHISTLE, 0.0);
	mMusicMenu = config.getBool("music_menu", true);
	mMusicGame = config.getBool("music_game", true);
	mSoundManager->setMusicVolume(config.getFloat("music_volume", 0.5f));
	mMaxFps = config.getInteger(CONFIG_MAX_FPS, 120);

	mIMGUI.reset(new IMGUI(mInputMgr.get()));
	mIMGUI->setTextMgr(config.getString("language"));

	setupRenderManager(config);
}

SoundManager& BlobbyApp::getSoundManager() const
{
	return *mSoundManager;
}

InputManager& BlobbyApp::getInputManager() const {
	return *mInputMgr;
}

IMGUI& BlobbyApp::getIMGUI() const
{
	return *mIMGUI;
}

SDL_Window* BlobbyApp::getWindow() const
{
	return mRenderMgr->getWindow();
}

RenderManager& BlobbyApp::getRenderManager() const
{
	return *mRenderMgr;
}

void BlobbyApp::setupRenderManager(const IUserConfigReader& config) {
	std::string device_name = config.getString("device");
	if(device_name == "SDL")
		mRenderMgr = RenderManager::createRenderManagerSDL();
	else if (device_name == "OpenGL")
		mRenderMgr = RenderManager::createRenderManagerGL2D();
	else if (device_name == "Null")
		mRenderMgr = RenderManager::createRenderManagerNull();
	else
	{
		std::cerr << "Warning: Unknown renderer selected!";
		std::cerr << "Falling back to SDL" << std::endl;
		mRenderMgr = RenderManager::createRenderManagerSDL();
	}

	bool fullscreen = config.getBool("fullscreen");
	bool shadows = config.getBool("show_shadow");
	RenderManager::setBallSet(config.getString(RenderManager::BALL_CONFIG_KEY, RenderManager::DEFAULT_BALL));
	mRenderMgr->init(BASE_RESOLUTION_X, BASE_RESOLUTION_Y, fullscreen);
	mRenderMgr->showShadow(shadows);
	for (int side = 0; side < MAX_PLAYERS; ++side)
		mRenderMgr->setBlobParts(side, BlobParts::fromConfig(config, side));

	std::string bg = std::string("backgrounds/") + config.getString("background");
	if (bg != "backgrounds/strand2.bmp" && FileSystem::getSingleton().exists(bg))
		mRenderMgr->setBackground(bg);
}