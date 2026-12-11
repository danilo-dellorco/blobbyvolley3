/*=============================================================================
Blobby Volley 3 - LAN match: host or join (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <memory>
#include <string>
#include <vector>
#include <map>

#include "State.h"
#include "UserConfig.h"
#include "LanSession.h"

/*! \class LanMatchState
	\brief A match against a player in the same network (LanSession).

	The host chooses the match (rules, points, speed, powers, advanced serve,
	rising tempo, coin toss) and opens it; the other phone finds it in the
	list (or types the address) and joins. Both then play LocalGameState::lan.
	Entering this screen closes the session of a previous match. The old
	server list (DedicatedServer, no powers) is still one tap away.
*/
class LanMatchState : public State
{
public:
	LanMatchState();
	~LanMatchState() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	enum class Page { MAIN, HOST, WAITING, CONNECTING, ADDRESS, HOST_INFO };
	void stepMain();
	void stepHost();
	void stepWaiting();
	void stepConnecting();
	void stepAddress();
	void stepHostInfo();
	void startMatch();
	void join(const std::string& address);
	void saveSettings();
	void refreshInterfaces();

	Page mPage = Page::MAIN;
	UserConfig mConfig;
	LanSettings mSettings;
	std::vector<std::string> mRules;
	int mRule = 0, mPoints = 0, mSpeed = 2, mCooldown = 3, mSets = 0;
	std::vector<LanInterfaceChoice> mInterfaceChoices;
	int mInterfaceIdx = 0;
	unsigned mLastInterfaceRefresh = 0;
	std::unique_ptr<LanFinder> mFinder;
	std::shared_ptr<LanSession> mSession;
	std::string mError;                 ///< the last failure (english, translated when drawn)
	std::string mAddress;               ///< typed by the player
	unsigned mAddressPos = 0;
	std::string mJoining;               ///< the host being joined
	DiscoveredHost mSelectedHost;        ///< host selected for info view
	int mHostScroll = 0;                 ///< stepHost(): rows scrolled past (ui::scrollButtons)
	unsigned mPingDisplayTimer = 0;      ///< rate-limits ping display updates to 2 seconds
	std::map<std::string, int> mDisplayedHostPings;
	int mSelectedHostPingCached = -1;
#ifdef BLOBBY_CHEATS
	/// this phone's own side plays with a medium bot instead of touch, and
	/// advances the picker / coin toss / rematch on its own (config
	/// "lan_bot_test"): unattended host-vs-host or host-vs-guest stress runs
	/// to reproduce a crash or a desync without hand-playing both phones
	bool mBotTest = false;
	bool mAutoDone = false;   ///< test builds: BV_LANAUTO done
#endif
};
