set(APP_NAME "Blobby Volley 3")
set(APP_AUTHOR "")

set(CMAKE_CXX_STANDARD 11)

if (WIN32)
	# windows.h (RakNet, SDL) must not define min() / max() over std::min / std::max
	add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if (MSVC)
	add_compile_options(/utf-8)
	# the same code builds warning-clean with clang -Wall (Android): these MSVC
	# warnings are the implicit int / float / double / size_t conversions
	# (C4244 C4267 C4305), the upstream "-1u" (C4146) and unused catch
	# variables (C4101); C4996 is the CRT's "use the _s functions" advice
	add_compile_options(/wd4244 /wd4267 /wd4305 /wd4146 /wd4101)
	add_compile_definitions(_CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
	# When building for MSVC with CMake,
	# the compiler warning flags (like /W3) are added by default.
else()
	add_compile_options(-Wall)
endif()

include_directories(.)

set(common_SRC
	base64.cpp base64.h
	BlobbyDebug.cpp BlobbyDebug.h
	Clock.cpp Clock.h
	DuelMatch.cpp DuelMatch.h
	FileRead.cpp FileRead.h
	FileSystem.cpp FileSystem.h
	FileWrite.cpp FileWrite.h
	File.cpp File.h
	GameLogic.cpp GameLogic.h
	GenericIO.cpp GenericIO.h
	Global.h
	Color.cpp Color.h
	NetworkMessage.cpp NetworkMessage.h
	PhysicWorld.cpp PhysicWorld.h
	SpeedController.cpp SpeedController.h
	UserConfig.cpp UserConfig.h
	PhysicState.cpp PhysicState.h
	DuelMatchState.cpp DuelMatchState.h
	GameLogicState.cpp GameLogicState.h
	RallyState.cpp RallyState.h
	FlowState.cpp FlowState.h
	InputSource.cpp InputSource.h
	PlayerInput.h PlayerInput.cpp
	IScriptableComponent.cpp IScriptableComponent.h
	PlayerIdentity.cpp PlayerIdentity.h
	server/DedicatedServer.cpp server/DedicatedServer.h
	server/NetworkPlayer.cpp server/NetworkPlayer.h
	server/NetworkGame.cpp server/NetworkGame.h
	server/MatchMaker.cpp server/MatchMaker.h
	replays/ReplayRecorder.cpp replays/ReplayRecorder.h
	replays/ReplaySavePoint.cpp replays/ReplaySavePoint.h
	MatchLog.cpp MatchLog.h
	BotAbilities.cpp BotAbilities.h
	FrameTape.cpp FrameTape.h
	Abilities.cpp Abilities.h
	MatchSettings.cpp MatchSettings.h
	)

set (blobby_SRC ${common_SRC} ${inputdevice_SRC}
	Blood.cpp Blood.h
	TextManager.cpp TextManager.h
	IMGUI.cpp IMGUI.h
	InputDevice.h
	InputManager.cpp InputManager.h
	LocalInputSource.cpp LocalInputSource.h
	RenderManager.cpp RenderManager.h
	RenderManagerGL2D.cpp RenderManagerGL2D.h
	RenderManagerSDL.cpp RenderManagerSDL.h
	RenderManagerNull.cpp RenderManagerNull.h
	ScriptedInputSource.cpp ScriptedInputSource.h
	SoundManager.cpp SoundManager.h
	UpdateChecker.cpp UpdateChecker.h
	Vector.h
	replays/ReplayPlayer.cpp replays/ReplayPlayer.h
	replays/ReplayLoader.cpp
	state/State.cpp state/State.h
	state/GameState.cpp state/GameState.h
	state/LocalGameState.cpp state/LocalGameState.h state/LocalGameStateInternal.h
	state/LocalGameState_Story.cpp
	state/LocalGameState_Vfx.cpp
	state/LocalGameState_Replay.cpp
	state/LocalGameState_Lan.cpp
	state/NetworkState.cpp state/NetworkState.h
	state/OptionsState.cpp state/OptionsState.h
	state/SettingsState.cpp state/SettingsState.h
	state/TouchCalibrationState.cpp state/TouchCalibrationState.h
	state/GamepadState.cpp state/GamepadState.h
	state/NewGameState.cpp state/NewGameState.h
	state/StoryState.cpp state/StoryState.h
	state/EndlessState.cpp state/EndlessState.h
	state/TrainingState.cpp state/TrainingState.h
	state/ChangelogState.cpp state/ChangelogState.h
	state/StormFx.cpp state/StormFx.h
	state/QuickChat.cpp state/QuickChat.h
	state/StatsState.cpp state/StatsState.h
	state/GuideState.cpp state/GuideState.h
	state/UiKit.cpp state/UiKit.h
	state/MatchHud.cpp state/MatchHud.h
	state/BlobEditorState.cpp state/BlobEditorState.h
	state/NetworkSearchState.cpp state/NetworkSearchState.h
	state/ReplayState.cpp state/ReplayState.h
	state/ReplaySelectionState.cpp state/ReplaySelectionState.h
	state/MatchHistoryState.cpp state/MatchHistoryState.h
	MatchHistory.cpp MatchHistory.h
	PlatformFiles.cpp PlatformFiles.h
	Zip.cpp Zip.h
	Backup.cpp Backup.h
	state/BackupState.cpp state/BackupState.h
	state/LobbyStates.cpp state/LobbyStates.h
	state/LanMatchState.cpp state/LanMatchState.h
	LanSession.cpp LanSession.h
	LanTrace.cpp LanTrace.h
	DetMath.h
	input_device/JoystickInput.cpp
	input_device/JoystickPool.cpp input_device/JoystickPool.h
	input_device/KeyboardInput.cpp
	input_device/MouseInput.cpp
	input_device/TouchInput.cpp
	input_device/PadInput.cpp
	Gamepad.h Gamepad.cpp
	BlobbyApp.h BlobbyApp.cpp
	GraphicStyle.h GraphicStyle.cpp
	View.h View.cpp
	BlobParts.h BlobParts.cpp
	Haptics.h Haptics.cpp
	TouchArrows.h TouchArrows.cpp
	Stats.h Stats.cpp
	Story.h Story.cpp
	Endless.h Endless.cpp
	Tutorial.h Tutorial.cpp
	DarkSelf.h DarkSelf.cpp
	DarkAura.h DarkAura.cpp
	DivineAura.h DivineAura.cpp
	SuperAura.h SuperAura.cpp
	state/DarkSelfScene.cpp
	)

set (blobby-server_SRC ${common_SRC}
	server/servermain.cpp
	)

find_package(Boost REQUIRED)
if (NOT ANDROID)
	find_package(OpenGL)
endif ()
add_subdirectory(raknet)
add_subdirectory(blobnet)

if (SWITCH)
	find_library(NX nx)
endif (SWITCH)

if (OPENGL_FOUND)
	include_directories(${OPENGL_INCLUDE_DIR})
	add_definitions(-DHAVE_LIBGL)
endif (OPENGL_FOUND)

# test cheats (story: +1 point buttons and keys, unlock the whole story);
# off in releases, on in the test app (tools/build/build_android.ps1 --debug)
option(BLOBBY_CHEATS "Enable the test cheats" OFF)
set(BLOBBY3_VERSION_NAME "" CACHE STRING "version shown in the app (from VERSION)")
if (BLOBBY3_VERSION_NAME)
	add_definitions(-DBLOBBY3_VERSION_NAME="${BLOBBY3_VERSION_NAME}")
endif()
if (BLOBBY_CHEATS)
	add_definitions(-DBLOBBY_CHEATS)
endif()

if (UNIX AND (NOT ANDROID))
	add_definitions("-DBLOBBY_DATA_DIR=\"${CMAKE_INSTALL_PREFIX}/share/blobby\"")
endif()

set(BLOBBY_COMMON_LIBS lua::lua blobnet::blobnet tinyxml2::tinyxml2 PhysFS::PhysFS SDL2::SDL2main SDL2::SDL2 Boost::boost)
# zlib (FrameTape: the replays of whole matches); the NDK has it
find_package(ZLIB)
if (ZLIB_FOUND)
	set(BLOBBY_COMMON_LIBS ${BLOBBY_COMMON_LIBS} ZLIB::ZLIB)
else ()
	set(BLOBBY_COMMON_LIBS ${BLOBBY_COMMON_LIBS} z)
endif ()

# other additional dependencies
if (NOT WIN32)
	find_package(Threads REQUIRED)
	set(BLOBBY_COMMON_LIBS ${BLOBBY_COMMON_LIBS} Threads::Threads)
endif ()

if (SWITCH)
	add_executable(blobby.elf main.cpp ${blobby_SRC})
	target_link_libraries(blobby.elf ${DEVKITPRO}/portlibs/switch/lib/libEGL.a ${DEVKITPRO}/portlibs/switch/lib/libdrm_nouveau.a ${DEVKITPRO}/portlibs/switch/lib/libglapi.a ${DEVKITPRO}/libnx/lib/libnx.a)
	add_custom_command(
		OUTPUT blobby.nro
		COMMAND ${DEVKITPRO}/tools/bin/elf2nro blobby.elf blobby.nro --icon=${CMAKE_SOURCE_DIR}/data/Icon.jpg --nacp=blobby.nacp
		DEPENDS blobby.elf blobby.nacp)
	add_custom_command(
		OUTPUT blobby.nacp
		COMMAND ${DEVKITPRO}/tools/bin/nacptool --create "${APP_NAME}" "${APP_AUTHOR}" "${PROJECT_VERSION}" VERBATIM blobby.nacp
	)
	add_custom_target(blobby ALL DEPENDS blobby.nro)
else ()
	if (ANDROID)
		add_library(blobby SHARED main.cpp ${blobby_SRC})
	elseif (WIN32)
	    add_executable(blobby WIN32 main.cpp ${blobby_SRC})
	else ()
		add_executable(blobby main.cpp ${blobby_SRC})
	endif ()
endif ()

target_link_libraries(blobby ${BLOBBY_COMMON_LIBS} ${OPENGL_LIBRARIES})
if (ANDROID)
	# __android_log_write (main.cpp: stdout/stderr redirected to logcat)
	target_link_libraries(blobby log)
elseif (WIN32)
	target_link_libraries(blobby winhttp)
endif ()


if (UNIX AND (NOT ANDROID) OR WIN32)
	add_executable(blobby-server ${blobby-server_SRC})
	target_link_libraries(blobby-server ${BLOBBY_COMMON_LIBS})
endif ()
# headless checks of the special abilities (also on Android: run with adb shell)
add_executable(blobby-abilitytest EXCLUDE_FROM_ALL abilitytest.cpp ${blobby_SRC})
target_link_libraries(blobby-abilitytest ${BLOBBY_COMMON_LIBS} ${OPENGL_LIBRARIES})
if (ANDROID)
	# adb shell: the libraries next to the binary (also under the arm64 translation of an x86 emulator)
	set_target_properties(blobby-abilitytest PROPERTIES LINK_FLAGS "-Wl,-rpath,/data/local/tmp/bv")
	target_link_libraries(blobby-abilitytest log)   # (LanLog writes to logcat too)
endif ()

# headless bot vs bot matches with the match log (tools/bench): on Android
# (the emulator) push it like blobby-abilitytest
add_executable(blobby-matchbench EXCLUDE_FROM_ALL matchbench.cpp ${blobby_SRC})
target_link_libraries(blobby-matchbench ${BLOBBY_COMMON_LIBS} ${OPENGL_LIBRARIES})
if (WIN32)
	# UpdateChecker (part of blobby_SRC) uses WinHTTP
	target_link_libraries(blobby-abilitytest winhttp)
	target_link_libraries(blobby-matchbench winhttp)
endif ()
if (ANDROID)
	set_target_properties(blobby-matchbench PROPERTIES LINK_FLAGS "-Wl,-rpath,/data/local/tmp/bv")
endif ()

if (UNIX AND (NOT ANDROID))
	add_executable(blobby-runtest EXCLUDE_FROM_ALL runtest.cpp ${blobby_SRC})
	target_link_libraries(blobby-runtest ${BLOBBY_COMMON_LIBS} ${OPENGL_LIBRARIES})

	add_executable(botbench EXCLUDE_FROM_ALL botbench.cpp ${blobby_SRC})
	target_link_libraries(botbench ${BLOBBY_COMMON_LIBS} ${OPENGL_LIBRARIES})
endif ()

if (MSYS)
	set_target_properties(blobby PROPERTIES LINK_FLAGS "-mwindows") # disable the console window
	set_target_properties(blobby-server PROPERTIES LINK_FLAGS "-mconsole") # enable the console window
endif()

if (WIN32)
	install(TARGETS blobby blobby-server DESTINATION .)
elseif (ANDROID)
	install(TARGETS blobby DESTINATION bin)
elseif (SWITCH)
	install(FILES ${CMAKE_CURRENT_BINARY_DIR}/blobby.nro DESTINATION .)
elseif (UNIX AND NOT APPLE)
	install(TARGETS blobby blobby-server DESTINATION bin)
endif ()

if (MSVC)
	# set application icon
	target_sources(blobby PRIVATE ../win/res.rc)
	target_sources(blobby-server PRIVATE ../win/res.rc)
endif(MSVC)

# Header Checks
# Create a test target, consisting of one cpp file for each header, where the cpp file does nothing but
# include its header. If this compiles, then all our headers are self-contained.

# gather up the header files
file(GLOB_RECURSE HEADERS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} *.h)

# create a new target for this test. We use a static library (instead of an executable), because then
# we don't have to worry about things actually linking.
add_library(test-compile-headers STATIC EXCLUDE_FROM_ALL)

foreach(HEADER ${HEADERS})
	# construct a new file name based on the headers name
	string(MAKE_C_IDENTIFIER "${HEADER}" HEADER_TEST_FILE)
	set(TEST_COMPILE_FILE "${CMAKE_CURRENT_BINARY_DIR}/test_compile/${HEADER_TEST_FILE}.cpp")

	# create the test file and add to the target sources
	configure_file(test_compile.cpp.in ${TEST_COMPILE_FILE} @ONLY)
	target_sources(test-compile-headers PUBLIC ${TEST_COMPILE_FILE})
endforeach()

target_link_libraries(test-compile-headers PRIVATE ${BLOBBY_COMMON_LIBS})
