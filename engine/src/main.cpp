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

/* includes */
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <atomic>
#include <thread>
#include <iostream>

#include <SDL.h>

#include "Global.h"

#ifdef __SWITCH__
	#include <switch.h>
#endif

#if defined(__ANDROID__)
	#include <android/log.h>
	#include <unistd.h>
#endif

#include "RenderManager.h"
#include "SoundManager.h"
#include "LanTrace.h"
#include "InputManager.h"
#include "TextManager.h"
#include "UserConfig.h"
#include "IMGUI.h"
#include "SpeedController.h"
#include "Blood.h"
#include "FileSystem.h"
#include "GraphicStyle.h"
#include "View.h"
#include "Backup.h"
#include "UpdateChecker.h"
#include "state/State.h"
#ifdef BLOBBY_CHEATS
#include "state/LocalGameState.h"
#include "state/LanMatchState.h"
#include "state/BlobEditorState.h"
#include "state/StoryState.h"
#include "Story.h"
#endif

#include <physfs.h>
#include "BlobbyApp.h"

// this global allows the host game thread to be killed
extern std::atomic<bool> gKillHostThread;
extern std::shared_ptr<std::thread> gHostedServerThread;

/* implementation */

#if defined(__ANDROID__)
namespace
{
	// native stdout/stderr are not mirrored to logcat on Android by default
	// (unlike SDL's own SDL_Log, tagged "SDL"): redirect them through a pipe
	// read by a background thread, so std::cerr (LanLog's live LAN/desync
	// diagnostics, the new app lifecycle lines, startup errors, ...) shows up
	// in an adb logcat capture too, not only in lan_log.txt
	void redirectStdioToLogcat()
	{
		int fds[2];
		if (pipe(fds) != 0)
			return;
		dup2(fds[1], STDOUT_FILENO);
		dup2(fds[1], STDERR_FILENO);
		::close(fds[1]);
		const int readFd = fds[0];
		std::thread([readFd]()
		{
			FILE* in = fdopen(readFd, "r");
			if (!in)
				return;
			char line[1024];
			while (fgets(line, sizeof(line), in))
			{
				const std::size_t len = strlen(line);
				if (len && line[len - 1] == '\n')
					line[len - 1] = '\0';
				__android_log_write(ANDROID_LOG_INFO, "blobby", line);
			}
		}).detach();
	}
}
#endif

void deinit()
{
	SDL_Quit();

#if (defined __SWITCH__) && (defined DEBUG)
	socketExit();
#endif
}

void setupPHYSFS()
{
	FileSystem& fs = FileSystem::getSingleton();
	
	// Game should be playable out of the source package on all
	// relevant platforms.

	// List all the subdirectories / zip archives that we want to read from
	std::vector<std::string> subdirs = {"gfx", "sounds", "scripts", "backgrounds", "rules"};

	// set write dir
	std::string writeDir = fs.getPrefDir();
	fs.setWriteDir(writeDir);
	for(const auto& sub_dir : subdirs) {
		fs.probeDir(sub_dir);
	}
	fs.probeDir("replays");

	// set read dir (files in datafolder next to working dir)
	{
		std::string dataDir = "data";
		fs.addToSearchPath(dataDir);
		for(const auto& archive : subdirs) {
			fs.addToSearchPath(fs.join(dataDir, archive + ".zip"));
		}
	}

	// set read dir (data/ next to the application: the desktop packages of
	// tools/build/build_windows.ps1 and build_linux.sh, whatever the working dir)
	#if !(defined __ANDROID__)
	{
		std::string dataDir = fs.join(fs.getBaseDir(), "data");
		fs.addToSearchPath(dataDir);
		for(const auto& archive : subdirs) {
			fs.addToSearchPath(fs.join(dataDir, archive + ".zip"));
		}
	}
	#endif

	// set read dir (files next to application)
	{
		std::string dataDir = fs.getBaseDir();
		fs.addToSearchPath(dataDir);
		for(const auto& archive : subdirs) {
			fs.addToSearchPath(fs.join(dataDir, archive + ".zip"));
		}
	}

	// set read dir (files inside MacOS bundle)
	#if (defined BUILD_MACOS_BUNDLE)
	{
		std::string dataDir = fs.join(fs.getBaseDir(), std::string("Contents") + 
		                                               fs.getDirSeparator() +
		                                               std::string("Resources"));
		fs.addToSearchPath(dataDir);
		for(const auto& archive : subdirs) {
			fs.addToSearchPath(fs.join(dataDir, archive + ".zip"));
		}
	}
	#endif

	// set read dir (unix-like when installed)
	#ifdef BLOBBY_DATA_DIR
		fs.addToSearchPath(BLOBBY_DATA_DIR);
		for(const auto& archive : subdirs) {
			fs.addToSearchPath(fs.join(BLOBBY_DATA_DIR, archive + ".zip"));
		}
	#endif

	// Android: the base dir is the APK, the game data lives in its assets/
	#if (defined __ANDROID__)
	{
		std::string apk = fs.getBaseDir();
		fs.addToSearchPath(apk);
		PHYSFS_setRoot(apk.c_str(), "/assets");
	}
	#endif
}

#if BLOBBY_ON_DESKTOP
/* The defaults in data/ are the phone's: full screen, touch for both blobs.
   On a computer the game starts once in a window, with the keyboard (WASD on
   the left, the arrows on the right); written to the write dir once, then
   the player's own choices (F11 / Alt+Enter, the controls screen) stay. */
void applyDesktopDefaults()
{
	const char* writeDir = PHYSFS_getWriteDir();
	if (!writeDir)
		return;
	UserConfig config;
	config.loadFile("config.xml");
	if (!config.getBool("desktop_defaults", false))
	{
		config.setBool("fullscreen", false);
		config.setBool("desktop_defaults", true);
		config.saveFile("config.xml");
	}
	// no key bindings of the player's own yet: the keyboard for both blobs
	if (std::string(PHYSFS_getRealDir("inputconfig.xml") ? PHYSFS_getRealDir("inputconfig.xml") : "") != writeDir)
	{
		UserConfig input;
		input.loadFile("inputconfig.xml");
		input.setString("left_blobby_device", "keyboard");
		input.setString("right_blobby_device", "keyboard");
		input.saveFile("inputconfig.xml");
	}
}
#endif

int main(int argc, char* argv[])
{
#if defined(__ANDROID__)
	redirectStdioToLogcat();
#endif
#if (defined __SWITCH__) && (defined DEBUG)
	socketInitializeDefault();
	nxlinkStdio();
#endif

	DEBUG_STATUS("started main");

	FileSystem filesys(argv[0]);
	setupPHYSFS();
#if BLOBBY_ON_DESKTOP
	applyDesktopDefaults();
#endif

	DEBUG_STATUS("physfs initialised");

	// Android: SDL would expose the accelerometer as a joystick, and tilting
	// the phone would then be read as continuous menu / blob input.
	SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER);   // pads: Gamepad.h


	DEBUG_STATUS("SDL initialised");

#if !defined(__ANDROID__)
	atexit(SDL_Quit);
	atexit([](){gKillHostThread=true; if(gHostedServerThread) gHostedServerThread->join();});
#endif
	srand(SDL_GetTicks());

	// Test Version Startup Warning
	#ifdef TEST_VERSION
	struct tm* ptm;
	time_t time = std::time(0);
	ptm = gmtime ( &time );

	if( ptm->tm_year > (2015-1900) || ptm->tm_mon >= 12 )
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "TEST VERISON OUTDATED",
									(std::string("This is a test version of ") + AppTitle + " which expired on "
									"1.12.2015. Please visit https://blobbyvolley.de for a newer version").c_str(), 0);
		return -1;
	}

	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "TEST VERISON WARNING",
								(std::string("This is a test version of ") + AppTitle + " for testing only.\n"
								"It might be unstable and/or incompatible to the current release. "
								"Use of this version is limited to 1.12.2015.\n"
								"Visit https://blobbyvolley.de for more information or bug reporting.").c_str(), 0);
	#endif

	try
	{
		UserConfig gameConfig;
		gameConfig.loadFile("config.xml");
		UpdateChecker::setAutoCheck(gameConfig.getBool(UpdateChecker::CONFIG_AUTO, true));
		// a beta installed: its channel on (else it would never hear of the next beta)
		UpdateChecker::setBetaChannel(gameConfig.getBool(UpdateChecker::CONFIG_BETA, std::string(BLOBBY3_VERSION).find('-') != std::string::npos));
		UpdateChecker::setSkippedVersion(gameConfig.getString(UpdateChecker::CONFIG_SKIP, ""));
		UpdateChecker::autoCheck();

		// mount the selected graphic style before any texture is loaded
		GraphicStyle::apply(gameConfig.getString(GraphicStyle::CONFIG_KEY, GraphicStyle::DEFAULT_STYLE));
		View::setMode(View::modeFromString(gameConfig.getString(View::CONFIG_KEY, "stretch")));

		SpeedController scontroller(gameConfig.getFloat("gamefps"));
		SpeedController::setMainInstance(&scontroller);
		scontroller.setDrawFPS(gameConfig.getBool("showfps"));

		int running = 1;

		DEBUG_STATUS("starting mainloop");

		BlobbyApp app( std::unique_ptr<State>(new MainMenuState()), gameConfig );
#ifdef BLOBBY_CHEATS
		// test builds: BV_START=darkself starts the dark self's cinematic at once,
		// BV_START=editor the blob editor
		if (const char* start = std::getenv("BV_START"))
		{
			if (std::string(start) == "darkself")
				app.switchToState(std::unique_ptr<State>(LocalGameState::darkSelf()));
			else if (std::string(start) == "darkresume")
				app.switchToState(std::unique_ptr<State>(LocalGameState::darkSelf(true)));
			else if (std::string(start) == "editor")
				app.switchToState(std::unique_ptr<State>(new BlobEditorState()));
			else if (std::string(start) == "darkwin" || std::string(start) == "darklose")
				app.switchToState(std::unique_ptr<State>(new StorySceneState((int)Story::baseMatches().size() - 1,
					std::string(start) == "darkwin" ? StorySceneState::Kind::DARK_WIN : StorySceneState::Kind::DARK_LOSE)));
			else if (std::string(start) == "lastwin" || std::string(start) == "lastlose")
				app.switchToState(std::unique_ptr<State>(new StorySceneState((int)Story::baseMatches().size() - 1,
					std::string(start) == "lastwin" ? StorySceneState::Kind::LAST_WIN : StorySceneState::Kind::LAST_LOSE)));
			else if (std::string(start) == "laststand")
				app.switchToState(std::unique_ptr<State>(LocalGameState::lastStand()));
			else if (std::string(start) == "training")   // the free training (BV_BOTVSBOT: bot vs bot)
				app.switchToState(std::unique_ptr<State>(LocalGameState::training(LocalGameState::TRAIN_FREE)));
			else if (std::string(start) == "servetraining")   // the left side serves again and again (BV_LOCKTARGET 0.99: jump serves)
				app.switchToState(std::unique_ptr<State>(LocalGameState::training(LocalGameState::TRAIN_SERVE)));
			else if (std::string(start) == "match")   // a match vs the bot (its power picker)
				app.switchToState(std::unique_ptr<State>(new LocalGameState()));
			else if (std::string(start) == "lan")   // the LAN screen (BV_LANAUTO: host / an address)
				app.switchToState(std::unique_ptr<State>(new LanMatchState()));
			else if (std::string(start) == "map")   // the story map
				app.switchToState(std::unique_ptr<State>(new StoryState(0)));
			else if (std::string(start).rfind("scene:", 0) == 0)   // scene:<n> the talk before story match n (screenshots)
				app.switchToState(std::unique_ptr<State>(new StorySceneState(std::atoi(start + 6),
					StorySceneState::Kind::PRE)));
			else if (std::string(start) == "emperorpre")
				app.switchToState(std::unique_ptr<State>(new StorySceneState((int)Story::baseMatches().size() - 1,
					StorySceneState::Kind::PRE)));
		}
#endif

		while (running)
		{
			app.getInputManager().updateInput();
			running = app.getInputManager().running();

			// draw calls only between beginFrame and endFrame (RenderManagerSDL)
			app.getRenderManager().beginFrame();
			app.getIMGUI().begin();
			const Uint64 traceStep0 = SDL_GetPerformanceCounter();
			app.step();
			const Uint64 traceStep1 = SDL_GetPerformanceCounter();
			//draw FPS:
			static int lastfps = 0;
			static int lastlag = -1;
			if (scontroller.getDrawFPS())
			{
				// We need to ensure that the title bar is only set
				// when the framerate changed, because setting the
				// title can be quite resource intensive on some
				// windows manager, like for example metacity.
				// we only update lag information if lag changed at least by
				// 5 ms, for the same reason.
				int newfps = scontroller.getFPS();
				if (newfps != lastfps || std::abs(CURRENT_NETWORK_LAG - lastlag) > 4)
				{
					std::stringstream tmp;
					tmp << AppTitle << "  FPS: " << newfps;
					if( CURRENT_NETWORK_LAG != -1)
						tmp << "  LAG: " << CURRENT_NETWORK_LAG;
					app.getRenderManager().setTitle(tmp.str());
					lastlag = CURRENT_NETWORK_LAG;
				}
				lastfps = newfps;
			}
			// Dirty workarround for hiding fps in title
			if (!scontroller.getDrawFPS() && (lastfps != -1))
			{
				std::stringstream tmp;
				tmp << AppTitle;
				app.getRenderManager().setTitle(tmp.str());

				lastfps = -1;
			}

			if (!scontroller.doFramedrop())
			{
				app.getIMGUI().end(app.getRenderManager());
				app.getRenderManager().getBlood().step(app.getRenderManager());
				app.getRenderManager().refresh();
			}
			app.getRenderManager().endFrame();
			if (LanTrace::active())
			{
				// a LAN match in a test build: how long the step and the render took
				const Uint64 traceEnd = SDL_GetPerformanceCounter();
				const double us = 1e6 / (double)SDL_GetPerformanceFrequency();
				LanTrace::frameTimes((long long)((traceStep1 - traceStep0) * us), (long long)((traceEnd - traceStep1) * us),
				                     scontroller.doFramedrop());
			}
			scontroller.update();
		}
	}
	catch (std::exception& e)
	{
		std::cerr << e.what() << std::endl;
		gKillHostThread = true;
		if (gHostedServerThread && gHostedServerThread->joinable())
			gHostedServerThread->join();
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Error", (std::string("An error occurred, blobby will close: ") + e.what()).c_str(), nullptr);
#if defined(__ANDROID__)
		return EXIT_FAILURE;
#else
		SDL_Quit();
#if (defined __SWITCH__) && (defined DEBUG)
		socketExit();
#endif
		exit (EXIT_FAILURE);
#endif
	}
	gKillHostThread = true;
	if (gHostedServerThread && gHostedServerThread->joinable())
		gHostedServerThread->join();
#if defined(__ANDROID__)
	// after an import: the process must not outlive the activity, or the next
	// start finds the old settings cached in this library's statics
	if (Backup::exitRequested())
		std::thread([]()
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(1500));
			_exit(EXIT_SUCCESS);
		}).detach();
	// Let SDLMain.run() return cleanly so SDLActivity.finish() and onDestroy() -> nativeQuit() run without stalling.
	return EXIT_SUCCESS;
#else
	deinit();
	return EXIT_SUCCESS;
#endif
}
