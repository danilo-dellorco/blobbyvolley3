/*=============================================================================
Blobby Volley 3 - LAN match: host or join (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

/* header include */
#include "LanMatchState.h"

/* includes */
#include <algorithm>
#include <cstdlib>
#include <functional>

#include <SDL.h>

#include "Abilities.h"
#include "FileSystem.h"
#include "IMGUI.h"
#include "QuickChat.h"
#include "InputManager.h"
#include "LocalGameState.h"
#include "MatchHistory.h"
#include "MatchSets.h"
#include "NetworkSearchState.h"
#include "SpeedController.h"
#include "TextManager.h"
#include "UiKit.h"

/* implementation */

namespace
{
	const int POINTS[] = {2, 5, 10, 15, 20, 25, 40, 50};
	constexpr int POINTS_COUNT = sizeof(POINTS) / sizeof(POINTS[0]);
	const int SETS[] = {1, 3, 5};          ///< sets of the match (MatchSets.h)
	constexpr int SETS_COUNT = 3;
	constexpr float FIRST_ROW = 58.f;
	constexpr float ROW_STEP = 50.f;

	template<int N>
	int closest(const int (&values)[N], int value)
	{
		int best = 0;
		for (int i = 1; i < N; ++i)
			if (std::abs(values[i] - value) < std::abs(values[best] - value))
				best = i;
		return best;
	}

	std::string prettyName(std::string file)
	{
		file = file.substr(0, file.rfind('.'));
		std::replace(file.begin(), file.end(), '_', ' ');
		return file;
	}

	/// "192.168.1.5:1235" -> "192.168.1.5" (the usual port is not shown)
	std::string shownAddress(const std::string& address)
	{
		const std::string port = ":" + std::to_string(LanSession::PORT);
		if (address.size() > port.size() && address.compare(address.size() - port.size(), port.size(), port) == 0)
			return address.substr(0, address.size() - port.size());
		return address;
	}
}

LanMatchState::LanMatchState()
{
	// back from a match (or a failed attempt): that session is over
	if (std::shared_ptr<LanSession>& old = LanSession::current())
	{
		old->close();
		old.reset();
	}
	SpeedController::getMainInstance()->setGameSpeed(75);
	mConfig.loadFile("config.xml");
	mSettings = LanSettings::fromConfig(mConfig);

	for (const auto& rule : FileSystem::getSingleton().enumerateFiles("rules", ".lua", true))
		if (LanSettings::rulesAllowed(rule))
			mRules.push_back(rule);
	std::sort(mRules.begin(), mRules.end());
	auto r = std::find(mRules.begin(), mRules.end(), mSettings.rules);
	if (r == mRules.end())
		r = std::find(mRules.begin(), mRules.end(), "default.lua");
	mRule = r == mRules.end() ? 0 : int(r - mRules.begin());
	mPoints = closest(POINTS, mSettings.points);
	mSets = closest(SETS, mSettings.sets);
	mSpeed = ui::speedIndex(mSettings.gameFps);
	mCooldown = closest(Abilities::COOLDOWN_STEPS, mSettings.cooldown);
	mAddress = mConfig.getString("lan_last_address");
	std::string savedIf = mConfig.getString("lan_interface", "");
	LanSession::setSelectedInterface(savedIf);
	refreshInterfaces();
	mFinder.reset(new LanFinder);
#ifdef BLOBBY_CHEATS
	mBotTest = mConfig.getBool("lan_bot_test", false);
#endif
}

LanMatchState::~LanMatchState() = default;

void LanMatchState::saveSettings()
{
	if (!mRules.empty())
		mSettings.rules = mRules.at(mRule);
	mSettings.points = POINTS[mPoints];
	mSettings.sets = SETS[mSets];
	mSettings.gameFps = ui::SPEED_FPS[mSpeed];
	mSettings.cooldown = Abilities::COOLDOWN_STEPS[mCooldown];
	mSettings.saveTo(mConfig);
#ifdef BLOBBY_CHEATS
	mConfig.setBool("lan_bot_test", mBotTest);
#endif
	mConfig.saveFile("config.xml");
}

void LanMatchState::refreshInterfaces()
{
	std::string currentSelected = mInterfaceChoices.empty() ? mConfig.getString("lan_interface", "")
	                                                        : mInterfaceChoices[mInterfaceIdx].name;
	mInterfaceChoices = LanSession::availableInterfaces();
	mInterfaceIdx = 0;
	for (int i = 0; i < (int)mInterfaceChoices.size(); ++i)
	{
		if (mInterfaceChoices[i].name == currentSelected)
		{
			mInterfaceIdx = i;
			break;
		}
	}
}

void LanMatchState::join(const std::string& address)
{
	mError.clear();
	mJoining = address;
	mSession = LanSession::join(address, LanPlayer::fromConfig(mConfig));
	LanSession::current() = mSession;
	mPage = Page::CONNECTING;
}

void LanMatchState::step_impl()
{
	IMGUI& g = getIMGUI();
	g.doCursor();
	ui::screenBackground(g, 0.55f);
	if (mSession)
		mSession->poll();
#ifdef BLOBBY_CHEATS
	// test builds, no hands: BV_LANAUTO=host opens the match with the saved
	// settings, BV_LANAUTO=<address> joins it; BV_LANBOT=1 lets the bot play
	if (!mAutoDone && mPage == Page::MAIN)
	{
		mAutoDone = true;
		if (const char* bot = std::getenv("BV_LANBOT"))
			mBotTest = bot[0] == '1';
		if (const char* autoLan = std::getenv("BV_LANAUTO"))
		{
			const std::string a = autoLan;
			if (a == "host")
			{
				LanSettings settings = mSettings;
				settings.seed = (uint32_t)SDL_GetTicks() * 2654435761u | 1u;
				mSession = LanSession::host(settings, LanPlayer::fromConfig(mConfig));
				LanSession::current() = mSession;
				mPage = mSession ? Page::WAITING : Page::MAIN;
			}
			else if (!a.empty())
				join(a);
			return;
		}
	}
#endif

	switch (mPage)
	{
	case Page::MAIN: stepMain(); break;
	case Page::HOST: stepHost(); break;
	case Page::WAITING: stepWaiting(); break;
	case Page::CONNECTING: stepConnecting(); break;
	case Page::ADDRESS: stepAddress(); break;
	case Page::HOST_INFO: stepHostInfo(); break;
	}
}

void LanMatchState::stepMain()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("LAN match"));
	mFinder->update();

#ifdef BLOBBY_CHEATS
	// on top of the crowded list below (not a full row: there is no room for
	// one here), applies whichever way this phone ends up playing - hosting,
	// joining a discovered match, or typing an address
	if (ui::button(g, Vector2(660, 24), mBotTest ? tm.translate("bot test: ON") : tm.translate("bot test: OFF"),
	               mBotTest, 190))
	{
		mBotTest = !mBotTest;
		mConfig.setBool("lan_bot_test", mBotTest);
		mConfig.saveFile("config.xml");
	}
#endif

	if (ui::button(g, Vector2(400, 96), tm.translate("host a match"), true, 320))
	{
		mPage = Page::HOST;
		g.resetSelection();
		return;
	}

	// the matches found in the network
	g.doText(GEN_ID, Vector2(370, 150), tm.translate("matches in the network"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
	if (ui::iconButton(g, Vector2(635, 150), "gfx/btn_refresh.bmp", 34.f))
	{
		mFinder->clearHosts();
		mFinder->rescan();
		mDisplayedHostPings.clear();
		refreshInterfaces();
	}

	const std::vector<DiscoveredHost>& hosts = mFinder->hosts();
	const unsigned now = SDL_GetTicks();
	if (mPingDisplayTimer == 0 || now - mPingDisplayTimer >= 2000)
	{
		mPingDisplayTimer = now;
		for (const auto& h : hosts)
			mDisplayedHostPings[h.address] = h.pingMs;
	}

	if (mLastInterfaceRefresh == 0 || now - mLastInterfaceRefresh >= 3000)
	{
		mLastInterfaceRefresh = now;
		refreshInterfaces();
	}

	float y = 206.f;
	if (hosts.empty())
	{
		// three dots that come and go while searching
		const int dots = (SDL_GetTicks() / 400) % 4;
		g.doText(GEN_ID, Vector2(400, y - 6), tm.translate("searching") + std::string(dots, '.'), TF_ALIGN_CENTER | TF_SMALL_FONT);
		g.doText(GEN_ID, Vector2(400, y + 26), tm.translate("the other phone: LAN match, host a match"), TF_ALIGN_CENTER | TF_SMALL_FONT);
	}
	for (std::size_t i = 0; i < hosts.size() && i < 3; ++i)
	{
		std::string joinLabel;
		if (!hosts[i].name.empty())
		{
			joinLabel = hosts[i].name;
			int ping = mDisplayedHostPings.count(hosts[i].address) ? mDisplayedHostPings[hosts[i].address] : hosts[i].pingMs;
			if (ping < 0 && hosts[i].pingMs >= 0)
			{
				ping = hosts[i].pingMs;
				mDisplayedHostPings[hosts[i].address] = ping;
			}
			if (ping >= 0)
				joinLabel += " - " + std::to_string(std::max(1, ping)) + "ms";
		}
		else
		{
			joinLabel = shownAddress(hosts[i].address);
		}

		// Fixed width join button containing username and latency
		if (ui::button(g, Vector2(368, y), joinLabel, i == 0, 380.f))
		{
			join(hosts[i].address);
			return;
		}

		// Info button outside the join button showing a circled 'i'
		if (ui::iconButton(g, Vector2(598, y), "gfx/btn_info.bmp", 48.f))
		{
			mSelectedHost = hosts[i];
			mPage = Page::HOST_INFO;
			g.resetSelection();
			return;
		}
		y += 56.f;
	}

	if (!mError.empty())
		g.doText(GEN_ID, Vector2(400, 376), tm.translate(mError), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);

	if (!mInterfaceChoices.empty())
	{
		if (ui::stepper(g, 412.f, tm.translate("interface"), mInterfaceChoices[mInterfaceIdx].label, mInterfaceIdx, (int)mInterfaceChoices.size()))
		{
			LanSession::setSelectedInterface(mInterfaceChoices[mInterfaceIdx].name);
			mConfig.setString("lan_interface", mInterfaceChoices[mInterfaceIdx].name);
			mConfig.saveFile("config.xml");
			mFinder->clearHosts();
			mFinder->rescan();
			mDisplayedHostPings.clear();
		}
	}

#if defined(BLOBBY_CHEATS) || !defined(NDEBUG)
	// the diagnostic log of the LAN matches (connection, round trip, waits)
	if (ui::button(g, Vector2(660, 552), tm.translate("send report"), false, 200))
	{
		LanLog::log("report sent from the LAN screen");
		MatchHistory::share("Blobby Volley 3 LAN report", LanLog::report());
	}
#endif

	if (ui::button(g, Vector2(220, 480), tm.translate("enter address"), false, 300))
	{
		mPage = Page::ADDRESS;
		g.resetSelection();
		return;
	}
	// the old servers (no powers): the classic lobby
	if (ui::button(g, Vector2(580, 480), tm.translate("classic servers"), false, 300))
	{
		switchState(new LANSearchState());
		return;
	}
	if (ui::button(g, Vector2(400, 552), g.getText(TextManager::ST_BACK)) || is_exiting())
		switchState(new MainMenuState());
}

void LanMatchState::stepHost()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("host a match"), 14);

	// the rows below as a list of draw closures: a small up/down control
	// scrolls by hiding rows from the top of the window rather than sliding
	// everything up by a pixel offset, so a row can never end up drawn over
	// the title - only ever in one of the same VISIBLE_ROWS slots the
	// original, non-scrolling layout used (tuned to just fit before the
	// buttons at y=558). A drag gesture over the rows themselves would have
	// doubled as a tap on whatever row it started on (every tap here reacts
	// to the touch landing, not lifting), hence buttons rather than a drag.
	std::vector<std::function<void(float)>> rows;
	if (!mRules.empty())
		rows.push_back([&](float y) { ui::stepper(g, y, g.getText(TextManager::OP_RULES), prettyName(mRules.at(mRule)), mRule, (int)mRules.size()); });
	rows.push_back([&](float y) { ui::stepper(g, y, g.getText(TextManager::NG_POINTS), std::to_string(POINTS[mPoints]), mPoints, POINTS_COUNT); });
	rows.push_back([&](float y) { ui::stepper(g, y, tm.translate("match length"), tm.translate(setsKey(SETS[mSets])), mSets, SETS_COUNT); });
	rows.push_back([&](float y) { ui::stepper(g, y, g.getText(TextManager::OP_SPEED), ui::speedLabel(mSpeed), mSpeed, ui::SPEED_COUNT); });
	rows.push_back([&](float y) { ui::toggle(g, y, g.getText(TextManager::ST_ABILITIES), mSettings.abilities); });
	rows.push_back([&](float y)
	{
		const std::string cooldown = std::to_string(Abilities::COOLDOWN_STEPS[mCooldown]) + "%";
		ui::stepper(g, y, g.getText(TextManager::ST_AB_COOLDOWN), cooldown, mCooldown, Abilities::COOLDOWN_STEP_COUNT, mSettings.abilities);
	});
	rows.push_back([&](float y) { ui::toggle(g, y, g.getText(TextManager::ST_DRAFT), mSettings.draft); });
	rows.push_back([&](float y) { ui::toggle(g, y, tm.translate("advanced serve"), mSettings.serveBeta); });
	rows.push_back([&](float y) { ui::toggle(g, y, tm.translate("hide opponent serve"), mSettings.hideOpponentServe); });
	rows.push_back([&](float y) { ui::toggle(g, y, tm.translate("rising tempo"), mSettings.tempo); });
	rows.push_back([&](float y) { ui::toggle(g, y, tm.translate("coin toss"), mSettings.coinToss); });
	if (!mInterfaceChoices.empty())
	{
		rows.push_back([&](float y)
		{
			if (ui::stepper(g, y, tm.translate("interface"), mInterfaceChoices[mInterfaceIdx].label, mInterfaceIdx, (int)mInterfaceChoices.size()))
			{
				LanSession::setSelectedInterface(mInterfaceChoices[mInterfaceIdx].name);
				mConfig.setString("lan_interface", mInterfaceChoices[mInterfaceIdx].name);
				mConfig.saveFile("config.xml");
				mFinder->clearHosts();
				mFinder->rescan();
				mDisplayedHostPings.clear();
			}
		});
	}
#ifdef BLOBBY_CHEATS
	rows.push_back([&](float y) { ui::toggle(g, y, tm.translate("bot test (medium bot plays for me)"), mBotTest); });
#endif

	constexpr int VISIBLE_ROWS = 9;
	const int total = (int)rows.size();
	const int maxOffset = std::max(0, total - VISIBLE_ROWS);
	ui::scrollButtons(g, Vector2(730, 20), mHostScroll, maxOffset);
	mHostScroll = std::max(0, std::min(mHostScroll, maxOffset));
	float y = FIRST_ROW;
	for (int i = mHostScroll; i < total && i < mHostScroll + VISIBLE_ROWS; ++i)
	{
		rows[i](y);
		y += ROW_STEP;
	}

	if (ui::button(g, Vector2(220, 558), g.getText(TextManager::ST_BACK)) || is_exiting())
	{
		saveSettings();
		mPage = Page::MAIN;
		g.resetSelection();
		return;
	}
	if (ui::button(g, Vector2(580, 558), tm.translate("open the match"), true, 260))
	{
		saveSettings();
		LanSettings settings = mSettings;
		settings.seed = (uint32_t)SDL_GetTicks() * 2654435761u | 1u;
		mSession = LanSession::host(settings, LanPlayer::fromConfig(mConfig));
		LanSession::current() = mSession;
		if (!mSession)
		{
			mError = "cannot open the match (is another one open?)";
			mPage = Page::MAIN;
			return;
		}
		mError.clear();
		mPage = Page::WAITING;
		g.resetSelection();
	}
}

void LanMatchState::stepWaiting()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("LAN match"));
	if (mSession && mSession->status() == LanSession::Status::READY)
	{
		startMatch();
		return;
	}
	const int dots = (SDL_GetTicks() / 400) % 4;
	g.doText(GEN_ID, Vector2(400, 180), tm.translate("waiting for a player") + std::string(dots, '.'), TF_ALIGN_CENTER | TF_HIGHLIGHT);
	g.doText(GEN_ID, Vector2(400, 240), tm.translate("on the other phone: LAN match, then join"), TF_ALIGN_CENTER | TF_SMALL_FONT);
	if (mSession)
	{
		const std::string ip = mSession->localAddress();
		if (!ip.empty())
			g.doText(GEN_ID, Vector2(400, 290), g.getText(TextManager::NET_YOUR_IP) + " " + ip, TF_ALIGN_CENTER | TF_SMALL_FONT);
	}
	// what the guest will play with
	std::string what = std::to_string(mSettings.points) + " " + tm.translate("points") + ", " + tm.translate(setsKey(mSettings.sets));
	if (mSettings.abilities)
		what += ", " + g.getText(TextManager::ST_ABILITIES);
	if (mSettings.serveBeta)
		what += ", " + tm.translate("advanced serve");
	g.doText(GEN_ID, Vector2(400, 350), what, TF_ALIGN_CENTER | TF_SMALL_FONT);

	if (ui::button(g, Vector2(400, 552), g.getText(TextManager::LBL_CANCEL)) || is_exiting())
	{
		if (mSession)
			mSession->close();
		mSession.reset();
		LanSession::current().reset();
		mPage = Page::HOST;
		g.resetSelection();
	}
}

void LanMatchState::stepConnecting()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("LAN match"));
	if (mSession && mSession->status() == LanSession::Status::READY)
	{
		mConfig.setString("lan_last_address", shownAddress(mJoining));
		mConfig.saveFile("config.xml");
		startMatch();
		return;
	}
	if (!mSession || mSession->status() == LanSession::Status::CLOSED)
	{
		mError = mSession ? mSession->error() : "cannot reach the host";
		LanLog::log("join failed: ", mError);
		if (mSession)
			mSession->close();
		mSession.reset();
		LanSession::current().reset();
		mPage = Page::MAIN;
		return;
	}
	const int dots = (SDL_GetTicks() / 400) % 4;
	g.doText(GEN_ID, Vector2(400, 220), tm.translate("connecting to") + " " + shownAddress(mJoining) + std::string(dots, '.'),
	         TF_ALIGN_CENTER | TF_HIGHLIGHT);
	if (ui::button(g, Vector2(400, 552), g.getText(TextManager::LBL_CANCEL)) || is_exiting())
	{
		mSession->close();
		mSession.reset();
		LanSession::current().reset();
		mPage = Page::MAIN;
		g.resetSelection();
	}
}

void LanMatchState::stepAddress()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("enter address"));
	g.doText(GEN_ID, Vector2(400, 150), tm.translate("the address shown on the phone that hosts the match"), TF_ALIGN_CENTER | TF_SMALL_FONT);
	g.doOverlay(GEN_ID, Vector2(180, 200), Vector2(620, 250), Color(0, 0, 0), 0.6f);
	g.doEditbox(GEN_ID, Vector2(200, 210), 21, mAddress, mAddressPos, TF_NORMAL, true);
#ifdef BLOBBY_CHEATS
	if (ui::toggle(g, 320, tm.translate("bot test (medium bot plays for me)"), mBotTest))
	{
		mConfig.setBool("lan_bot_test", mBotTest);
		mConfig.saveFile("config.xml");
	}
#endif
	if (ui::button(g, Vector2(220, 480), g.getText(TextManager::LBL_CANCEL)) || is_exiting())
	{
		mPage = Page::MAIN;
		g.resetSelection();
		return;
	}
	if (ui::button(g, Vector2(580, 480), tm.translate("join"), true) && !mAddress.empty())
	{
		g.resetSelection();
		join(mAddress);
	}
}

void LanMatchState::stepHostInfo()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();

	// Keep updating finder so latency and server status update cleanly
	mFinder->update();

	for (const auto& h : mFinder->hosts())
	{
		if (h.address == mSelectedHost.address)
		{
			if (h.pingMs >= 0)
				mSelectedHost.pingMs = h.pingMs;
			mSelectedHost.lastSeen = h.lastSeen;
			if (!h.name.empty()) mSelectedHost.name = h.name;
			if (h.points > 0) mSelectedHost.points = h.points;
			if (h.gameFps > 0) mSelectedHost.gameFps = h.gameFps;
			mSelectedHost.abilities = h.abilities;
			mSelectedHost.serveBeta = h.serveBeta;
			mSelectedHost.tempo = h.tempo;
			if (!h.rules.empty()) mSelectedHost.rules = h.rules;
			break;
		}
	}

	const std::string titleText = mSelectedHost.name.empty() ? tm.translate("server info") : mSelectedHost.name;
	ui::title(g, titleText, 20);

	// Card frame in center
	const Vector2 c1(140, 68), c2(660, 484);
	g.doOverlay(GEN_ID, c1, c2, Color(0, 0, 0), 0.65f);
	g.doOverlay(GEN_ID, Vector2(c1.x, c2.y - 4), c2, ui::ACCENT, 1.0f);

	float y = 92.f;
	const float step = 41.f;

	auto drawRow = [&](const std::string& label, const std::string& val)
	{
		g.doText(GEN_ID, Vector2(170, y), label, TF_NORMAL | TF_HIGHLIGHT);
		g.doText(GEN_ID, Vector2(630, y), val, TF_ALIGN_RIGHT | TF_NORMAL);
		y += step;
	};

	drawRow(tm.translate("host"), mSelectedHost.name.empty() ? shownAddress(mSelectedHost.address) : mSelectedHost.name);
	drawRow(tm.translate("address"), shownAddress(mSelectedHost.address));

	const unsigned now = SDL_GetTicks();
	if (mPingDisplayTimer == 0 || now - mPingDisplayTimer >= 2000 || mSelectedHostPingCached < 0)
	{
		mSelectedHostPingCached = mSelectedHost.pingMs;
		mPingDisplayTimer = now;
	}
	std::string pingStr = mSelectedHostPingCached >= 0 ? (std::to_string(std::max(1, mSelectedHostPingCached)) + " ms") : "-";
	drawRow(tm.translate("latency"), pingStr);

	std::string rulesStr = mSelectedHost.rules.empty() ? "Standard" : prettyName(mSelectedHost.rules);
	drawRow(g.getText(TextManager::OP_RULES), rulesStr);

	drawRow(g.getText(TextManager::NG_POINTS), std::to_string(mSelectedHost.points > 0 ? mSelectedHost.points : 15));

	const int fps = mSelectedHost.gameFps > 0 ? mSelectedHost.gameFps : 75;
	drawRow(g.getText(TextManager::OP_SPEED), ui::speedLabel(ui::speedIndex(fps)) + " (" + std::to_string(fps) + " fps)");

	drawRow(g.getText(TextManager::ST_ABILITIES), mSelectedHost.abilities ? g.getText(TextManager::LBL_YES) : g.getText(TextManager::LBL_NO));

	drawRow(tm.translate("advanced serve"), mSelectedHost.serveBeta ? g.getText(TextManager::LBL_YES) : g.getText(TextManager::LBL_NO));

	drawRow(tm.translate("rising tempo"), mSelectedHost.tempo ? g.getText(TextManager::LBL_YES) : g.getText(TextManager::LBL_NO));

	// Bottom action buttons
	if (ui::button(g, Vector2(260, 540), g.getText(TextManager::ST_BACK)) || is_exiting())
	{
		mPage = Page::MAIN;
		g.resetSelection();
		return;
	}

	if (ui::button(g, Vector2(540, 540), tm.translate("join"), true, 240))
	{
		join(mSelectedHost.address);
		return;
	}
}

void LanMatchState::startMatch()
{
	if (mSession)
		mSession->sendChat(LanSession::Chat::READY, "");
	switchState(LocalGameState::lan(mSession
#ifdef BLOBBY_CHEATS
	                                , mBotTest
#endif
	                                ));
}

const char* LanMatchState::getStateName() const
{
	return "LanMatchState";
}
