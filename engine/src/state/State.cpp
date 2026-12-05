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
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

/* header include */
#include "State.h"

/* includes */
#include <algorithm>
#include <cstdio>

#include "LocalGameState.h"
#include "ReplaySelectionState.h"
#include "NetworkState.h"
#include "NetworkSearchState.h"
#include "LanMatchState.h"
#include "OptionsState.h"
#include "NewGameState.h"
#include "SettingsState.h"
#include "StoryState.h"
#include "StatsState.h"
#include "TrainingState.h"
#include "UiKit.h"
#include "UpdateChecker.h"
#include "RenderManager.h"
#include "ChangelogState.h"
#include "UserConfig.h"
#include "Global.h"

#include "BlobbyApp.h"
#include "SoundManager.h"
#include "IMGUI.h"
#include "TextManager.h"
#include "SpeedController.h"
#include "InputManager.h"
#include "IScriptableComponent.h"

/* implementation */

State::State() = default;

void State::playSound(const std::string& sound, float volume) {
	assert(m_App);
	m_App->getSoundManager().playSound(sound, volume);
}

bool State::is_exiting() const {
	return getInputMgr().exit();
}

bool State::is_backgrounding() const {
	return getInputMgr().background();
}

bool State::clicked() const {
	return getInputMgr().click();
}

void State::setApp(BlobbyApp* app) {
	assert(app);
	m_App = app;
}

void State::switchState(State* newState)
{
	assert(m_App);
	m_App->switchToState(std::unique_ptr<State>(newState));
}

BlobbyApp& State::getApp() const
{
	assert(m_App);
	return *m_App;
}

IMGUI& State::getIMGUI() const {
	return getApp().getIMGUI();
}

InputManager& State::getInputMgr() const {
	return getApp().getInputManager();
}

// --------------------------------------------------------------------------------------------------------------------------------
//  concrete implementation of MainMenuState and CreditsState
// -----------------------------------------------------------

MainMenuState::MainMenuState()
{
	// set main menu fps
	SpeedController::getMainInstance()->setGameSpeed(75);
}

MainMenuState::~MainMenuState() = default;

void MainMenuState::step_impl()
{
#ifdef BLOBBY_CHEATS
	if (std::getenv("BV_LEFTBOT"))
	{
		switchState(new LocalGameState());
		return;
	}
#endif
	IMGUI& imgui = getIMGUI();

	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400.0, 300.0), "background");
	imgui.doOverlay(GEN_ID, Vector2(0.0, 0.0), Vector2(800.0, 600.0));
	// a newer release on GitHub (UpdateChecker): the prompt in place of the menu
	UpdateChecker::autoCheck();
	const UpdateChecker::Install install = UpdateChecker::installState();
	if (UpdateChecker::shouldPrompt() || install == UpdateChecker::Install::Downloading ||
	    install == UpdateChecker::Install::Installing || install == UpdateChecker::Install::Restart)
	{
		stepUpdatePrompt();
		return;
	}
	// the title and three rows of two wide buttons, the whole block centred
	// on the screen (76 px above and below); exit is the small door in the
	// corner (and the back key)
	imgui.doImage(GEN_ID, Vector2(400.0, 174.0), "gfx/titel.bmp", Vector2(340, 196));
	const Vector2 half(186, 33);
	const float cx[2] = {205.f, 595.f}, cy[3] = {331.f, 411.f, 491.f};
	// the colours of the icons (tools/assets/generate.py: MENU_BASE)
	const Color TEAL(36, 168, 178), BLUE(52, 120, 220), PURPLE(150, 104, 220), ORANGE(232, 128, 46),
	            GREEN(60, 176, 110), SLATE(98, 116, 150);
	if (mVsPlayer)
	{
		// vs player: over the internet or in the local network
		if (ui::menuButton(imgui, Vector2(cx[0], cy[0]), half, "gfx/menu_online.bmp", imgui.getText(TextManager::MNU_LABEL_ONLINE), BLUE, true))
		{
			switchState(new OnlineSearchState());
			return;
		}
		if (ui::menuButton(imgui, Vector2(cx[1], cy[0]), half, "gfx/menu_lan.bmp", imgui.getText(TextManager::MNU_LABEL_LAN), GREEN, true))
		{
			// powers, advanced serve, coin toss: both phones play the match (LanSession)
			switchState(new LanMatchState());
			return;
		}
		if (ui::menuButton(imgui, Vector2(400, cy[1]), half, "gfx/menu_back.bmp", imgui.getText(TextManager::ST_BACK), SLATE) || is_exiting())
			mVsPlayer = false;
		return;
	}

	if (ui::menuButton(imgui, Vector2(cx[0], cy[0]), half, "gfx/menu_bot.bmp", imgui.getText(TextManager::MNU_VS_BOT), TEAL, true))
	{
		// match setup screen; it starts the LocalGameState
		switchState(new NewGameState());
		return;
	}
	if (ui::menuButton(imgui, Vector2(cx[1], cy[0]), half, "gfx/menu_player.bmp", imgui.getText(TextManager::MNU_VS_PLAYER), BLUE, true))
	{
		mVsPlayer = true;
		return;
	}
	if (ui::menuButton(imgui, Vector2(cx[0], cy[1]), half, "gfx/menu_tournament.bmp", imgui.getText(TextManager::MNU_LABEL_TOURNAMENT), PURPLE, true))
	{
		switchState(new StoryState());
		return;
	}
	// the free training, the serve / receive drills, the tutorial and the guide
	if (ui::menuButton(imgui, Vector2(cx[1], cy[1]), half, "gfx/menu_training.bmp", imgui.textMgr().translate("training"), ORANGE, true))
	{
		switchState(new TrainingState());
		return;
	}
	if (ui::menuButton(imgui, Vector2(cx[0], cy[2]), half, "gfx/menu_stats.bmp", imgui.getText(TextManager::MNU_LABEL_STATS), GREEN))
	{
		switchState(new StatsState());
		return;
	}
	if (ui::menuButton(imgui, Vector2(cx[1], cy[2]), half, "gfx/menu_options.bmp", imgui.getText(TextManager::MNU_LABEL_OPTIONS), SLATE))
	{
		switchState(new SettingsState());
		return;
	}
	// after "not now": a button in the corner opens the prompt again
	if (UpdateChecker::updateNotSkipped())
	{
		const std::string label = imgui.textMgr().translate("update") + " v" + UpdateChecker::latestVersion();
		const float w = std::max(220.f, (float)RenderManager::textWidth(label) + 48.f);
		if (ui::button(imgui, Vector2(20.f + w / 2, 46.f), label, true))
			UpdateChecker::reopenPrompt();
	}
	// exit (also the back key)
	if (ui::iconButton(imgui, Vector2(752, 46), "gfx/menu_exit.bmp", 56.f) || is_exiting())
		getInputMgr().setEndBlobby();
}

void MainMenuState::stepUpdatePrompt()
{
	using Install = UpdateChecker::Install;
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	const std::string latest = UpdateChecker::latestVersion();
	const Install install = UpdateChecker::installState();

	g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.55f);
	const Vector2 p1(180, 100), p2(620, 525);
	g.doOverlay(GEN_ID, p1, p2, Color(20, 16, 40), 0.95f);
	g.doOverlay(GEN_ID, p1, Vector2(p2.x, p1.y + 4), Color(255, 196, 40), 1.0f);

	g.doText(GEN_ID, Vector2(400, 124), tm.translate("update available"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
	g.doText(GEN_ID, Vector2(400, 172), "v" + latest, TF_ALIGN_CENTER);
	g.doText(GEN_ID, Vector2(400, 214), tm.translate("installed") + ": v" + BLOBBY3_VERSION,
	         TF_ALIGN_CENTER | TF_SMALL_FONT);

	// the download and the install: progress, no buttons
	if (install == Install::Downloading || install == Install::Installing || install == Install::Restart)
	{
		std::string line = tm.translate("installing...");
		if (install == Install::Downloading)
			line = tm.translate("downloading...");
		else if (install == Install::Restart)
			line = tm.translate("the game restarts...");
		g.doText(GEN_ID, Vector2(400, 290), line, TF_ALIGN_CENTER);

		const float progress = install == Install::Downloading ? UpdateChecker::installProgress() : 1.f;
		const Vector2 b1(230, 345), b2(570, 375);
		g.doOverlay(GEN_ID, b1, b2, Color(0, 0, 0), 0.7f);
		if (progress >= 0.f)
		{
			g.doOverlay(GEN_ID, b1 + Vector2(3, 3), Vector2(b1.x + 3 + (b2.x - b1.x - 6) * progress, b2.y - 3),
			            Color(255, 196, 40), 1.0f);
			g.doText(GEN_ID, Vector2(400, 395), std::to_string(int(progress * 100.f + 0.5f)) + "%",
			         TF_ALIGN_CENTER | TF_SMALL_FONT);
		}
		// Windows: the script replaces the files once the game has quit
		if (install == Install::Restart)
			getInputMgr().setEndBlobby();
		return;
	}

	// the download, or the installer in-app (Android, Windows); elsewhere the release page
	// tests: BV_UPDATE_NOW taps "update" on its own (the whole download and install)
	const char* now = std::getenv("BV_UPDATE_NOW");
	if (install == Install::Idle && now && *now && UpdateChecker::canInstall())
	{
		SDL_setenv("BV_UPDATE_NOW", "", 1);   // not again in the restarted game
		UpdateChecker::startInstall();
		return;
	}
	const bool failed = install == Install::Failed;
	if (failed)
		g.doText(GEN_ID, Vector2(400, 244), tm.translate("update failed"), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
	if (ui::button(g, Vector2(400, 280), tm.translate(failed ? "retry" : "update"), true, 340))
	{
		if (UpdateChecker::canInstall())
			UpdateChecker::startInstall();
		else
		{
			UpdateChecker::dismissPrompt();
			UpdateChecker::openReleasePage();
		}
		return;
	}
	// the release notes from GitHub, then back here
	if (ui::button(g, Vector2(400, 345), tm.translate("changelog"), false, 340))
	{
		switchState(new ChangelogState(true));
		return;
	}
	// until the game starts again; the corner button stays
	if (ui::button(g, Vector2(400, 410), tm.translate("not now"), false, 340) || is_exiting())
	{
		UpdateChecker::dismissPrompt();
		return;
	}
	// no prompt and no corner button for this version (a newer one asks again)
	if (ui::button(g, Vector2(400, 475), tm.translate("skip version"), false, 340))
	{
		UpdateChecker::setSkippedVersion(latest);
		UserConfig config;
		config.loadFile("config.xml");
		config.setString(UpdateChecker::CONFIG_SKIP, latest);
		config.saveFile("config.xml");
		return;
	}
}
const char* MainMenuState::getStateName() const
{
	return "MainMenuState";
}

CreditsState::CreditsState()
{
	mYPosition = 600;
}

void CreditsState::step_impl()
{
	IMGUI& imgui = getIMGUI();
	imgui.doCursor();
	imgui.doImage(GEN_ID, Vector2(400.0, 300.0), "background");
	imgui.doOverlay(GEN_ID, Vector2(0.0, 0.0), Vector2(800.0, 600.0));

	const float xPosition = 50;

	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition), TextManager::CRD_PROGRAMMERS);
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+30), "Daniel Knobe");
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+60), "  (daniel-knobe(at)web.de)", TF_SMALL_FONT);
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+85), "Jonathan Sieber");
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+115), "  (jonathan_sieber(at)yahoo.de)", TF_SMALL_FONT);
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+140), "Erik Schultheis");
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+170), "  (erik-schultheis(at)freenet.de)", TF_SMALL_FONT);

	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+210), TextManager::CRD_GRAPHICS);
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+240), "Silvio Mummert");
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+270), "  (mummertathome(at)t-online.de)", TF_SMALL_FONT);
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+295), "Richard Bertrand");
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+325), "  (ricbertrand(at)hotmail.com)", TF_SMALL_FONT);

	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+365), TextManager::CRD_THX);
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+395), "Daniel Skoraszewsky");
	imgui.doText(GEN_ID, Vector2(xPosition, mYPosition+425), "  (skoraszewsky(at)t-online.de)", TF_SMALL_FONT);

	// this edition
	const float xRight = 440;
	imgui.doText(GEN_ID, Vector2(xRight, mYPosition), TextManager::CRD_BV3);
	imgui.doText(GEN_ID, Vector2(xRight, mYPosition+30), "Danilo Dell'Orco");
	imgui.doText(GEN_ID, Vector2(xRight, mYPosition+60), "  (sixpain)", TF_SMALL_FONT);

	if (mYPosition > 20)
		mYPosition -= 2.5;

	if (imgui.doButton(GEN_ID, Vector2(74.0, 530.0), TextManager::LBL_OK) || is_exiting())
	{
		switchState(new SettingsState(SettingsState::TAB_MORE));
	}

#if SDL_VERSION_ATLEAST(2, 0, 14)
	{
		SDL_version linked;
		SDL_GetVersion(&linked);

		if (SDL_VERSIONNUM(linked.major, linked.minor, linked.patch) >=
			SDL_VERSIONNUM(2, 0, 14))
		{
			if (imgui.doButton(GEN_ID, Vector2(294.0, 530.0), "www.blobbyvolley.de"))
			{
				SDL_OpenURL("https://www.blobbyvolley.de");
			}
		}
	}
#endif
}

const char* CreditsState::getStateName() const
{
	return "CreditsState";
}

