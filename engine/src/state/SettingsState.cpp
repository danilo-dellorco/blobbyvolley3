/*=============================================================================
Blobby Volley 2 - settings screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "SettingsState.h"

#include <algorithm>
#include <map>
#include <cmath>
#include <cstdlib>
#include <sstream>

#include <SDL.h>

#include "BlobbyApp.h"
#include "ChangelogState.h"
#include "Blood.h"
#include "FileSystem.h"
#include "GraphicStyle.h"
#include "IMGUI.h"
#include "OptionsState.h"
#include "RenderManager.h"
#include "SoundManager.h"
#include "SpeedController.h"
#include "TextManager.h"
#include "UpdateChecker.h"
#include "UiKit.h"
#include "Story.h"
#include "BlobEditorState.h"
#include "Abilities.h"
#include "Haptics.h"
#include "View.h"
#include "ReplaySelectionState.h"
#include "MatchHistoryState.h"
#include "BackupState.h"
#include "LocalGameState.h"
#include "TouchCalibrationState.h"
#include "GamepadState.h"
#include "Gamepad.h"
#include "TouchArrows.h"
#include "TouchZone.h"
#include "Serve.h"
#include "QuickChat.h"

namespace
{

	// first row below the tab bar and the row pitch
	constexpr float FIRST_ROW = 76.f;
	constexpr float ROW_STEP = 54.f;
}

SettingsState::SettingsState(int tab) : mTab(tab) {}
SettingsState::~SettingsState() = default;

void SettingsState::init()
{
	mConfig.loadFile("config.xml");

	// --- game
	const std::string lang = mConfig.getString("language");
	for (const auto& entry : TextManager::languageNames())
	{
		if (entry.first == lang)
			mLanguage = mLanguages.size();
		mLanguages.emplace_back(entry.first, entry.second);
	}
	mVolume = (int)std::lround(mConfig.getFloat("global_volume", 1.f) * 10);
	mMute = mConfig.getBool("mute");
	mMusicMenu = mConfig.getBool("music_menu", true);
	mMusicGame = mConfig.getBool("music_game", true);
	mMusicVolume = (int)std::lround(mConfig.getFloat("music_volume", 0.5f) * 10);
	mSpeed = ui::speedIndex(mConfig.getInteger("gamefps", 75));
	{
		const int fps = mConfig.getInteger(BlobbyApp::CONFIG_MAX_FPS, 120);
		for (int i = 0; i < ui::FRAME_RATE_COUNT; ++i)
			if (std::abs(ui::FRAME_RATES[i] - fps) < std::abs(ui::FRAME_RATES[mFrameRate] - fps))
				mFrameRate = i;
	}
	mBlood = mConfig.getBool("blood", true);
	mShowFPS = mConfig.getBool("showfps");
	mAbilities = mConfig.getBool(Abilities::CONFIG_ENABLED, true);
	{
		// nearest offered value to the stored percentage
		const int cooldown = mConfig.getInteger(Abilities::CONFIG_COOLDOWN, 100);
		for (int i = 0; i < Abilities::COOLDOWN_STEP_COUNT; ++i)
			if (std::abs(Abilities::COOLDOWN_STEPS[i] - cooldown) < std::abs(Abilities::COOLDOWN_STEPS[mCooldownStep] - cooldown))
				mCooldownStep = i;
	}
	mDraft = mConfig.getBool(Abilities::CONFIG_DRAFT, true);
	mTempo = mConfig.getBool(Abilities::CONFIG_TEMPO, true);
	mServeBeta = mConfig.getBool(Serve::CONFIG, true);
	mHideOpponentServe = mConfig.getBool(Serve::CONFIG_HIDE_OPPONENT, false);
	mVibration = mConfig.getBool(Haptics::CONFIG_ENABLED, true);
	mVibHits = mConfig.getBool(Haptics::CONFIG_HITS, true);
	mVibPowers = mConfig.getBool(Haptics::CONFIG_ABILITIES, true);
	mVibPoints = mConfig.getBool(Haptics::CONFIG_POINTS, true);

	// --- graphics
	mStyles = GraphicStyle::available();
	auto st = std::find(mStyles.begin(), mStyles.end(), GraphicStyle::current());
	mStyle = st == mStyles.end() ? 0 : int(st - mStyles.begin());
	mScreenMode = View::mode() == View::Mode::Bands ? 1 : 0;
	mBalls = RenderManager::availableBallSets();
	auto ball = std::find(mBalls.begin(), mBalls.end(), RenderManager::ballSet());
	mBall = ball == mBalls.end() ? 0 : int(ball - mBalls.begin());
	mShadow = mConfig.getBool("show_shadow", true);
	mImpactFx = mConfig.getBool(GameFx::CONFIG_IMPACT, true);
	mFinalCine = mConfig.getBool(GameFx::CONFIG_FINAL, true);

	mBackgrounds = FileSystem::getSingleton().enumerateFiles("backgrounds", ".bmp", true);
	Story::filterBackgrounds(mBackgrounds);   // the classic one after the story
	std::sort(mBackgrounds.begin(), mBackgrounds.end());
	auto bg = std::find(mBackgrounds.begin(), mBackgrounds.end(), mConfig.getString("background"));
	mBackground = bg == mBackgrounds.end() ? 0 : int(bg - mBackgrounds.begin());


	// --- controls
	mTouchType = mConfig.getInteger("blobby_touch_type");
	mTouchPreset = mConfig.getInteger("touch_preset", 0);
	mTouchMinX = mConfig.getFloat("touch_min_x", TouchZone::DEFAULT_MIN);
	mTouchMaxX = mConfig.getFloat("touch_max_x", TouchZone::DEFAULT_MAX);
	TouchZone::sanitize(mTouchMinX, mTouchMaxX);
	mArrowsVisible = mConfig.getBool(TouchArrows::CONFIG_VISIBLE, true);
	mArrowsHaptic = mConfig.getBool(Haptics::CONFIG_ARROWS, false);

	// --- network
	mName[0] = mConfig.getString("left_player_name");
	mName[1] = mConfig.getString("right_player_name");
	mNetworkSide = mConfig.getInteger("network_side");
	mQuickChat = QuickChat::enabled(mConfig);

	// --- more
	mAutoUpdate = mConfig.getBool(UpdateChecker::CONFIG_AUTO, true);
	mBetaUpdates = mConfig.getBool(UpdateChecker::CONFIG_BETA, std::string(BLOBBY3_VERSION).find('-') != std::string::npos);
}

void SettingsState::save()
{
	mConfig.setString("language", mLanguages.at(mLanguage).first);
	mConfig.setFloat("global_volume", mVolume / 10.f);
	mConfig.setBool("mute", mMute);
	mConfig.setBool("music_menu", mMusicMenu);
	mConfig.setBool("music_game", mMusicGame);
	mConfig.setFloat("music_volume", mMusicVolume / 10.f);
	mConfig.setInteger("gamefps", ui::SPEED_FPS[mSpeed]);
	mConfig.setInteger(BlobbyApp::CONFIG_MAX_FPS, ui::FRAME_RATES[mFrameRate]);
	mConfig.setBool("blood", mBlood);
	mConfig.setBool("showfps", mShowFPS);
	mConfig.setBool(Abilities::CONFIG_ENABLED, mAbilities);
	mConfig.setInteger(Abilities::CONFIG_COOLDOWN, Abilities::COOLDOWN_STEPS[mCooldownStep]);
	mConfig.setBool(Abilities::CONFIG_DRAFT, mDraft);
	mConfig.setBool(Abilities::CONFIG_TEMPO, mTempo);
	mConfig.setBool(Serve::CONFIG, mServeBeta);
	mConfig.setBool(Serve::CONFIG_HIDE_OPPONENT, mHideOpponentServe);
	mConfig.setBool(Haptics::CONFIG_ENABLED, mVibration);
	mConfig.setBool(Haptics::CONFIG_HITS, mVibHits);
	mConfig.setBool(Haptics::CONFIG_ABILITIES, mVibPowers);
	mConfig.setBool(Haptics::CONFIG_POINTS, mVibPoints);

	mConfig.setString(GraphicStyle::CONFIG_KEY, GraphicStyle::current());
	mConfig.setString(View::CONFIG_KEY, View::toString(View::mode()));
	mConfig.setString(RenderManager::BALL_CONFIG_KEY, RenderManager::ballSet());
	mConfig.setBool("show_shadow", mShadow);
	mConfig.setBool(GameFx::CONFIG_IMPACT, mImpactFx);
	mConfig.setBool(GameFx::CONFIG_FINAL, mFinalCine);
	if (!mBackgrounds.empty())
		mConfig.setString("background", mBackgrounds.at(mBackground));

	mConfig.setInteger("blobby_touch_type", mTouchType);
	mConfig.setInteger("touch_preset", mTouchPreset);
	mConfig.setFloat("touch_min_x", mTouchMinX);
	mConfig.setFloat("touch_max_x", mTouchMaxX);
	mConfig.setBool(TouchArrows::CONFIG_VISIBLE, mArrowsVisible);
	mConfig.setBool(Haptics::CONFIG_ARROWS, mArrowsHaptic);

	mConfig.setString("left_player_name", mName[0]);
	mConfig.setString("right_player_name", mName[1]);
	mConfig.setInteger("network_side", mNetworkSide);
	mConfig.setBool(QuickChat::CONFIG, mQuickChat);
	mConfig.setBool(UpdateChecker::CONFIG_AUTO, mAutoUpdate);
	UpdateChecker::setAutoCheck(mAutoUpdate);
	mConfig.setBool(UpdateChecker::CONFIG_BETA, mBetaUpdates);
	UpdateChecker::setBetaChannel(mBetaUpdates);

	// the story progress is written by its reset row into mConfig;
	// nothing to force here (a forced value would undo a reset)

	mConfig.saveFile("config.xml");
	Haptics::reloadSettings();
	getApp().reloadMusicSettings();
	getApp().reloadFrameRate();
}

void SettingsState::leave()
{
	SDL_StopTextInput();
	save();
	switchState(new MainMenuState());
}

void SettingsState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	imgui.doCursor();
	ui::screenBackground(imgui, 0.5f);

	// icons instead of labels: six labels do not fit in one font size
	// (gfx/tab_*.bmp, tools/assets/TabIcons.java), same order as enum Tab
	const std::vector<std::string> tabs{
		"gfx/tab_game.bmp", "gfx/tab_audio.bmp", "gfx/tab_graphics.bmp",
		"gfx/tab_controls.bmp", "gfx/tab_network.bmp", "gfx/tab_more.bmp",
	};
	int tab = ui::iconTabBar(imgui, tabs, mTab);
	if (tab != mTab)
	{
		SDL_StopTextInput();
		mTab = tab;
	}

	switch (mTab)
	{
		case TAB_GAME: stepGame(FIRST_ROW); break;
		case TAB_AUDIO: stepAudio(FIRST_ROW); break;
		case TAB_GRAPHICS: stepGraphics(FIRST_ROW); break;
		case TAB_CONTROLS: stepControls(FIRST_ROW); break;
		case TAB_NETWORK: stepNetwork(FIRST_ROW); break;
		case TAB_MORE: stepMore(FIRST_ROW); break;
		default: break;
	}

	if (ui::button(imgui, Vector2(400, 552), imgui.getText(TextManager::ST_BACK)) || is_exiting())
		leave();
}

void SettingsState::stepGame(float y)
{
	IMGUI& g = getIMGUI();
	// ten rows: tight enough to stay clear of the back button
	const float ROW_STEP = 44.f;

	if (ui::stepper(g, y, g.getText(TextManager::OP_LANGUAGE), mLanguages.at(mLanguage).second,
	                mLanguage, mLanguages.size()))
		g.setTextMgr(mLanguages.at(mLanguage).first);
	y += ROW_STEP;

	// game speed of every local match (also in the pause menu)
	ui::stepper(g, y, g.getText(TextManager::OP_SPEED), ui::speedLabel(mSpeed), mSpeed, ui::SPEED_COUNT);
	y += ROW_STEP;

	if (ui::toggle(g, y, g.getText(TextManager::OP_BLOOD), mBlood))
	{
		getApp().getRenderManager().getBlood().enable(mBlood);
		if (mBlood)
			getApp().getRenderManager().getBlood().spillBlood(Vector2(600, y + 20), 1.5, 2);
	}
	y += ROW_STEP;


	// frames per second of menus and local matches (the game speed is apart)
	if (ui::stepper(g, y, g.getText(TextManager::ST_FRAME_RATE), std::to_string(ui::FRAME_RATES[mFrameRate]) + " fps",
	                mFrameRate, ui::FRAME_RATE_COUNT))
		save();   // applied at once (BlobbyApp::reloadFrameRate)
	y += ROW_STEP;

	ui::toggle(g, y, g.getText(TextManager::ST_ABILITIES), mAbilities);
	y += ROW_STEP;

	// cooldown of every ability, in percent of the default
	const std::string cooldown = std::to_string(Abilities::COOLDOWN_STEPS[mCooldownStep]) + "%";
	ui::stepper(g, y, g.getText(TextManager::ST_AB_COOLDOWN), cooldown, mCooldownStep,
	            Abilities::COOLDOWN_STEP_COUNT, mAbilities);
	y += ROW_STEP;

	// choose the power from 3 random ones before each match
	ui::toggle(g, y, g.getText(TextManager::ST_DRAFT), mDraft);
	y += ROW_STEP;

	// experimental: direct returns speed the rally up, sets slow it down
	ui::toggle(g, y, g.textMgr().translate("rising tempo"), mTempo);
	y += ROW_STEP;

	// experimental: hold, power gauge, toss straight up, one touch
	ui::toggle(g, y, g.textMgr().translate("advanced serve"), mServeBeta);
	y += ROW_STEP;

	ui::toggle(g, y, g.textMgr().translate("hide opponent serve"), mHideOpponentServe);
}

void SettingsState::stepAudio(float y)
{
	IMGUI& g = getIMGUI();

	std::stringstream vol;
	vol << mVolume * 10 << "%";
	int volume = mVolume;
	if (ui::stepper(g, y, g.getText(TextManager::OP_VOLUME), vol.str(), volume, 11))
	{
		mVolume = volume;
		getApp().getSoundManager().setVolume(mVolume / 10.f);
		playSound(SoundManager::IMPACT, 1.0);
	}
	y += ROW_STEP;

	if (ui::toggle(g, y, g.getText(TextManager::OP_MUTE), mMute))
	{
		getApp().getSoundManager().setMute(mMute);
		if (!mMute)
			playSound(SoundManager::IMPACT, 1.0);
	}
	y += ROW_STEP;

	// background music, separately for the menus and the matches
	if (ui::toggle(g, y, g.getText(TextManager::ST_MUSIC_MENU), mMusicMenu))
	{
		save();   // applied at once (BlobbyApp::reloadMusicSettings)
	}
	y += ROW_STEP;
	if (ui::toggle(g, y, g.getText(TextManager::ST_MUSIC_GAME), mMusicGame))
		save();
	y += ROW_STEP;

	int music = mMusicVolume;
	if (ui::stepper(g, y, g.getText(TextManager::ST_MUSIC_VOLUME), std::to_string(mMusicVolume * 10) + "%", music, 11))
	{
		mMusicVolume = music;
		getApp().getSoundManager().setMusicVolume(mMusicVolume / 10.f);
	}
}

void SettingsState::stepGraphics(float y)
{
	IMGUI& g = getIMGUI();
	RenderManager& rm = getApp().getRenderManager();

	{
		static const std::map<std::string, std::map<std::string, std::string>> styleNames = {
			{"en", {{"flat", "flat"}, {"pixel", "pixel art"}, {"comic", "comic"}}},
			{"it", {{"flat", "flat"}, {"pixel", "pixel art"}, {"comic", "fumetto"}}},
			{"de", {{"flat", "flat"}, {"pixel", "pixel-art"}, {"comic", "comic"}}},
		};
		std::string label = mStyles.at(mStyle);
		auto lang = styleNames.find(g.textMgr().getLang());
		if (lang == styleNames.end())
			lang = styleNames.find("en");
		auto it = lang->second.find(label);
		if (it != lang->second.end())
			label = it->second;

		if (ui::stepper(g, y, g.getText(TextManager::OP_GRAPHIC_STYLE), label, mStyle, mStyles.size()))
		{
			GraphicStyle::apply(mStyles.at(mStyle));
			rm.reloadGraphics();
		}
	}
	y += ROW_STEP;

	{
		// display names of the built-in ball sets
		static const std::map<std::string, std::map<std::string, std::string>> names = {
			{"en", {{"default", "volleyball"}, {"classic", "classic white"}, {"beach", "beach ball"},
			        {"soccer", "football"}, {"basket", "basketball"}, {"tennis", "tennis"}}},
			{"it", {{"default", "pallavolo"}, {"classic", "bianco classico"}, {"beach", "da spiaggia"},
			        {"soccer", "calcio"}, {"basket", "basket"}, {"tennis", "tennis"}}},
			{"de", {{"default", "volleyball"}, {"classic", "klassisch weiss"}, {"beach", "wasserball"},
			        {"soccer", "fussball"}, {"basket", "basketball"}, {"tennis", "tennis"}}},
		};
		std::string label = mBalls.at(mBall);
		auto lang = names.find(g.textMgr().getLang());
		if (lang == names.end())
			lang = names.find("en");
		auto it = lang->second.find(label);
		if (it != lang->second.end())
			label = it->second;
		if (ui::stepper(g, y, g.getText(TextManager::ST_BALL), label, mBall, mBalls.size()))
		{
			RenderManager::setBallSet(mBalls.at(mBall));
			rm.reloadGraphics();
		}
		// preview: the selected ball spinning at the end of the label column
		const int frame = int(SDL_GetTicks() / 70) % 16 + 1;
		g.doImage(g.getNextId(), Vector2(ui::VALUE_X0 - 34.f, y + ui::ROW_H / 2), RenderManager::ballFile(frame), Vector2(40, 40));
		y += ROW_STEP;
	}

	const std::string modes[2] = {g.getText(TextManager::ST_STRETCHED), g.getText(TextManager::ST_BANDS)};
	if (ui::stepper(g, y, g.getText(TextManager::ST_SCREEN), modes[mScreenMode], mScreenMode, 2))
		View::setMode(mScreenMode == 1 ? View::Mode::Bands : View::Mode::Stretch); // target follows on refresh
	y += ROW_STEP;

	if (ui::toggle(g, y, g.getText(TextManager::OP_SHOW_SHADOW), mShadow))
		rm.showShadow(mShadow);
	y += ROW_STEP;

	if (!mBackgrounds.empty())
	{
		std::string name = mBackgrounds.at(mBackground);
		name = name.substr(0, name.rfind('.'));
		if (ui::stepper(g, y, g.getText(TextManager::OP_BACKGROUND), name, mBackground, mBackgrounds.size()))
			rm.setBackground("backgrounds/" + mBackgrounds.at(mBackground));
	}
	y += ROW_STEP;

	// light camera shake, flashes and squashed blobs on power hits
	ui::toggle(g, y, g.textMgr().translate("impact effects"), mImpactFx);
	y += ROW_STEP;
	// the last point in slow motion, its replay and the winner
	ui::toggle(g, y, g.textMgr().translate("final point cinematic"), mFinalCine);
	y += ROW_STEP;

	if (ui::linkRow(g, y, g.getText(TextManager::ST_CUSTOMIZE)))
	{
		save();
		switchState(new BlobEditorState());
	}
}

void SettingsState::stepControls(float y)
{
	IMGUI& g = getIMGUI();

	// index = blobby_touch_type, see TouchInput: 0 = swipe (blob under the finger), 1 = arrow keys
	const std::string types[2] = {g.getText(TextManager::OP_TOUCH_DIRECT), g.getText(TextManager::OP_TOUCH_ARROWS)};
	mTouchType = std::max(0, std::min(1, mTouchType));
	ui::stepper(g, y, g.getText(TextManager::OP_TOUCH_TYPE), types[mTouchType], mTouchType, 2);
	y += ROW_STEP;

	if (mTouchType == 0)
	{
		mTouchPreset = std::max(0, std::min(TouchZone::PRESET_COUNT - 1, mTouchPreset));
		const int prevPreset = mTouchPreset;
		const std::string presetStr = g.textMgr().translate(TouchZone::presetKey(mTouchPreset));
		if (ui::stepper(g, y, g.textMgr().translate("touch area:"), presetStr, mTouchPreset, TouchZone::PRESET_COUNT)
		    && mTouchPreset != prevPreset)
		{
			// "custom" keeps the calibrated range
			TouchZone::presetRange(mTouchPreset, mTouchMinX, mTouchMaxX);
			save();
		}
		y += ROW_STEP;

		if (ui::linkRow(g, y, g.textMgr().translate("calibrate touch area...")))
		{
			save();
			switchState(new TouchCalibrationState());
			return;
		}
		y += ROW_STEP;
	}
	else
	{
		// arrow keys: the arrows on the screen, a tick when one is pressed
		ui::toggle(g, y, g.textMgr().translate("show arrows"), mArrowsVisible);
		y += ROW_STEP;
		if (ui::toggle(g, y, g.textMgr().translate("arrow vibration"), mArrowsHaptic) && mArrowsHaptic)
		{
			save();
			Haptics::vibrate(Haptics::Event::ARROW);   // a sample
		}
		y += ROW_STEP;
	}

	// game controller: who is connected, the buttons of a match
	{
		const int pads = getInputMgr().gamepad().count();
		const std::string state = pads > 0 ? std::to_string(pads) : g.textMgr().translate("none connected");
		if (ui::linkRow(g, y, g.textMgr().translate("controller") + ":  " + state))
		{
			save();
			switchState(new GamepadState());
			return;
		}
		y += ROW_STEP;
	}

	// vibration: master switch and the kinds of events
	if (ui::toggle(g, y, g.getText(TextManager::ST_VIBRATION), mVibration) && mVibration)
	{
		save();
		Haptics::vibrate(Haptics::Event::ABILITY);   // a sample
	}
	y += ROW_STEP;
	if (mVibration)
	{
		ui::toggle(g, y, "  " + g.getText(TextManager::ST_VIB_HITS), mVibHits);
		y += ROW_STEP;
		ui::toggle(g, y, "  " + g.getText(TextManager::ST_VIB_POWERS), mVibPowers);
		y += ROW_STEP;
		ui::toggle(g, y, "  " + g.getText(TextManager::ST_VIB_POINTS), mVibPoints);
		y += ROW_STEP;
	}

#if BLOBBY_ON_DESKTOP
	// keyboard / joystick / mouse setup; on phones that screen only repeated
	// the touch type chosen above
	if (ui::linkRow(g, y, g.getText(TextManager::ST_ADVANCED)))
	{
		save();
		switchState(new InputOptionsState());
	}
#endif
}

void SettingsState::stepNetwork(float y)
{
	IMGUI& g = getIMGUI();
	const TextManager::STRING labels[2] = {TextManager::ST_NAME_LEFT, TextManager::ST_NAME_RIGHT};
	for (int side = 0; side < 2; ++side)
	{
		ui::rowLabel(g, y, g.getText(labels[side]));
		g.doEditbox(g.getNextId(), Vector2(ui::VALUE_X0 + 10, y + 4), 12, mName[side], mNamePos[side]);
		y += ROW_STEP;
	}

	const std::string sides[2] = {g.getText(TextManager::OP_LEFT), g.getText(TextManager::OP_RIGHT)};
	mNetworkSide = std::max(0, std::min(1, mNetworkSide));
	ui::stepper(g, y, g.getText(TextManager::OP_NETWORK_SIDE), sides[mNetworkSide], mNetworkSide, 2);
	y += ROW_STEP;
	// LAN lobby chat, the in-match button, the bots' reactions
	ui::toggle(g, y, g.textMgr().translate("chat and emotes"), mQuickChat);
}

void SettingsState::stepMore(float y)
{
	IMGUI& g = getIMGUI();
	// (the game guide is in Training)
	// the saved matches: what happened, their replays, share for a bug report
	if (ui::linkRow(g, y, g.textMgr().translate("saved matches")))
	{
		save();
		switchState(new MatchHistoryState());
		return;
	}
	y += ROW_STEP;
	if (ui::linkRow(g, y, g.textMgr().translate("export / import data")))
	{
		save();
		switchState(new BackupState());
		return;
	}
	y += ROW_STEP;
	if (ui::linkRow(g, y, g.getText(TextManager::ST_CHANGELOG) + "  -  v" + BLOBBY3_VERSION))
	{
		save();
		switchState(new ChangelogState());
		return;
	}
	y += ROW_STEP;
	if (ui::linkRow(g, y, g.getText(TextManager::MNU_LABEL_CREDITS)))
	{
		save();
		switchState(new CreditsState());
		return;
	}
	y += ROW_STEP;
	ui::toggle(g, y, g.textMgr().translate("auto update check"), mAutoUpdate);
	y += ROW_STEP;
	// the beta channel: switched on, a check at once
	{
		const bool was = mBetaUpdates;
		ui::toggle(g, y, g.textMgr().translate("beta updates"), mBetaUpdates);
		if (mBetaUpdates != was)
		{
			UpdateChecker::setBetaChannel(mBetaUpdates);
			UpdateChecker::checkAsync(true);
		}
	}
	y += ROW_STEP;
	{
		const UpdateStatus st = UpdateChecker::status();
		std::string label;
		switch (st)
		{
			case UpdateStatus::Checking:
				label = g.textMgr().translate("checking for updates...");
				break;
			case UpdateStatus::UpToDate:
				label = g.textMgr().translate("up to date") + " (v" + BLOBBY3_VERSION + ")";
				break;
			case UpdateStatus::UpdateAvailable:
				label = g.textMgr().translate("update available") + ": v" + UpdateChecker::latestVersion() + " (open)";
				break;
			case UpdateStatus::Error:
				label = g.textMgr().translate("update check failed (retry)");
				break;
			case UpdateStatus::Idle:
			default:
				label = g.textMgr().translate("check for updates");
				break;
		}
		if (ui::linkRow(g, y, label))
		{
			if (st == UpdateStatus::UpdateAvailable)
				UpdateChecker::openReleasePage();
			else
				UpdateChecker::checkAsync(true);
		}
	}
	y += ROW_STEP;
#ifdef BLOBBY_CHEATS
	// cheat: every story match open, up to the final (to test the emperor);
	// the ng+ and the ng++ started too, every match open up to their finals
	// (the ng+ emperor, granny pina), the map can switch to them
	{
		const int ngPlusLast = (int)Story::baseMatches().size() - 1;
		const bool unlocked = Story::baseProgress() >= (int)Story::baseMatches().size()
		                      && mConfig.getBool(Story::CONFIG_NGPP_STARTED, false)
		                      && mConfig.getInteger(Story::CONFIG_NGPLUS_PROGRESS, 0) >= ngPlusLast
		                      && mConfig.getInteger(Story::CONFIG_NGPP_PROGRESS, 0) >= Story::PP_PINA;
		if (ui::linkRow(g, y, std::string("unlock story, ng+, ng++ (debug)") + (unlocked ? "  -  ok!" : "")) && !unlocked)
		{
			const int target = (int)Story::baseMatches().size();
			Story::setBaseProgress(target);
			mConfig.setInteger(Story::CONFIG_PROGRESS, target);   // save() writes mConfig back
			mConfig.setBool("story_completed", true);
			mConfig.setBool(Story::CONFIG_NGPLUS_STARTED, true);
			mConfig.setBool(Story::CONFIG_NGPLUS_COMPLETED, true);   // (the dark self and the ng++ need it)
			mConfig.setInteger(Story::CONFIG_NGPLUS_PROGRESS, std::max(ngPlusLast, mConfig.getInteger(Story::CONFIG_NGPLUS_PROGRESS, 0)));
			mConfig.setBool(Story::CONFIG_DARKSELF_BEATEN, true);
			mConfig.setBool(Story::CONFIG_NGPP_STARTED, true);
			mConfig.setInteger(Story::CONFIG_NGPP_PROGRESS, std::max((int)Story::PP_PINA, mConfig.getInteger(Story::CONFIG_NGPP_PROGRESS, 0)));
			mBackgrounds = FileSystem::getSingleton().enumerateFiles("backgrounds", ".bmp", true);
			Story::filterBackgrounds(mBackgrounds);
			std::sort(mBackgrounds.begin(), mBackgrounds.end());
			playSound(SoundManager::WHISTLE, 0.6f);
		}
		y += ROW_STEP;
		// cheat: up to the last boss before the final, the final hidden again
		// (to test its reveal)
		if (ui::linkRow(g, y, "story: to the last boss (debug)"))
		{
			const int target = Story::chapters().at(Story::finalChapter()).first - 1;
			Story::setBaseProgress(target);
			mConfig.setInteger(Story::CONFIG_PROGRESS, target);
			mConfig.setBool(Story::CONFIG_FINAL_REVEALED, false);
			playSound(SoundManager::WHISTLE, 0.6f);
		}
		y += ROW_STEP;
		// cheat: the good ending reached (the ng++ offered on the map); a
		// second tap once it is started: its final (the emperor next)
		const bool ppStarted = mConfig.getBool(Story::CONFIG_NGPP_STARTED, false);
		if (ui::linkRow(g, y, ppStarted ? "ng++: to the final (debug)" : "ng++: unlock (debug)"))
		{
			mConfig.setBool("story_completed", true);
			mConfig.setBool(Story::CONFIG_NGPLUS_STARTED, true);
			mConfig.setBool(Story::CONFIG_NGPLUS_COMPLETED, true);
			mConfig.setBool(Story::CONFIG_DARKSELF_BEATEN, true);
			if (ppStarted)
				mConfig.setInteger(Story::CONFIG_NGPP_PROGRESS, Story::PP_EMPEROR);
			playSound(SoundManager::WHISTLE, 0.6f);
		}
		y += ROW_STEP;
	}
#endif
	// reset the story (tap twice: the second tap confirms); the classic
	// background stays unlocked
	const std::string reset = g.getText(mConfirmStoryReset ? TextManager::TR_SURE : TextManager::ST_RESET_STORY);
	if (ui::linkRow(g, y, reset))
	{
		if (mConfirmStoryReset)
		{
			Story::setBaseProgress(0);
			mConfig.setInteger(Story::CONFIG_PROGRESS, 0);   // save() writes mConfig back
			mConfirmStoryReset = false;
			playSound(SoundManager::IMPACT, 1.0f);
		}
		else
			mConfirmStoryReset = true;
	}
}

const char* SettingsState::getStateName() const
{
	return "SettingsState";
}
