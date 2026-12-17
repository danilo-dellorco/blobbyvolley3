/*=============================================================================
Blobby Volley 2 - settings screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <utility>
#include <vector>

#include "State.h"
#include "UserConfig.h"
#include "Color.h"

/*! \class SettingsState
	\brief Tabbed, touch friendly settings (game / graphics / controls / network).

	Every change is applied immediately (language, volume, style, background,
	screen mode, ...) and written to config.xml when leaving the screen
	(back button or the Android back key). Match setup (players, rules,
	speed, points) lives in NewGameState.
*/
class SettingsState : public State
{
public:
	enum Tab { TAB_GAME = 0, TAB_AUDIO, TAB_GRAPHICS, TAB_CONTROLS, TAB_NETWORK, TAB_MORE, TAB_COUNT };

	explicit SettingsState(int tab = TAB_GAME);
	~SettingsState() override;
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	void save();
	void leave();

	void stepGame(float y);
	void stepAudio(float y);   ///< volume, mute, music
	void stepGraphics(float y);
	void stepControls(float y);
	void stepNetwork(float y);
	void stepMore(float y);   ///< replays, credits

	UserConfig mConfig;
	int mTab;

	// game
	std::vector<std::pair<std::string, std::string>> mLanguages; ///< code, name
	int mLanguage = 0;
	int mVolume = 10;          ///< 0..10
	bool mMute = false;
	bool mMusicMenu = true, mMusicGame = true;
	int mMusicVolume = 5;      ///< 0..10
	int mSpeed = 2;            ///< index in ui::SPEED_FPS
	int mFrameRate = 3;        ///< index in ui::FRAME_RATES (120)
	bool mConfirmStoryReset = false;   ///< the reset row asks once more
	bool mBlood = false;
	bool mShowFPS = false;
	bool mAbilities = false;
	int mCooldownStep = 3;   ///< index in Abilities::COOLDOWN_STEPS
	bool mDraft = false;
	bool mTempo = false;       ///< Abilities::CONFIG_TEMPO (experimental)
	bool mServeBeta = false;   ///< Serve::CONFIG (experimental)
	bool mHideOpponentServe = false; ///< Serve::CONFIG_HIDE_OPPONENT
	bool mVibration = true, mVibHits = true, mVibPowers = true, mVibPoints = true;

	// graphics
	std::vector<std::string> mStyles;
	int mStyle = 0;
	int mScreenMode = 0;       ///< 0 stretch, 1 bands
	std::vector<std::string> mBalls;
	int mBall = 0;
	bool mShadow = true;
	bool mImpactFx = true;     ///< GameFx::CONFIG_IMPACT
	bool mFinalCine = true;    ///< GameFx::CONFIG_FINAL
	std::vector<std::string> mBackgrounds;
	int mBackground = 0;

	// controls
	int mTouchType = 0;
	int mTouchPreset = 0;
	float mTouchMinX = 0.06f;
	float mTouchMaxX = 0.38f;
	bool mArrowsVisible = true;   ///< TouchArrows::CONFIG_VISIBLE
	bool mArrowsHaptic = false;   ///< Haptics::CONFIG_ARROWS

	// network
	std::string mName[2];
	unsigned mNamePos[2] = {0, 0};
	int mNetworkSide = 0;
	bool mQuickChat = true;    ///< QuickChat::CONFIG

	// more
	bool mAutoUpdate = true;
	bool mBetaUpdates = false;   ///< the beta channel (UpdateChecker::CONFIG_BETA)
};
