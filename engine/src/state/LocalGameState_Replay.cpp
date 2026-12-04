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


#include "LocalGameStateInternal.h"

using namespace LocalGameInternal;

void LocalGameState::countStats()
{
	const AbilityState& ab = mMatch->abilities();
	bool rallyOver = false;
	bool counted[MAX_PLAYERS] = {false, false};   // a contact sends several events
	for (const MatchEvent& e : mMatch->getEvents())
	{
		const bool player = e.side == LEFT_PLAYER || e.side == RIGHT_PLAYER;
		switch (e.event)
		{
			case MatchEvent::BALL_HIT_BLOB:
				// a new touch of this step (afterStep sets the cooldown to 10)
				if (player && mHitCooldown[e.side] == 10 && !counted[e.side])
				{
					counted[e.side] = true;
					++mStats.touches[e.side];
					mRallyTouched[e.side] = true;
					const Vector2 v = mMatch->getBallVelocity();
					const float forward = e.side == LEFT_PLAYER ? v.x : -v.x;
					const bool powered = ab.enabled() && ab.fx(e.side).ballTrail == 50;
					if (powered)
						mRallyPower[e.side] = true;
					if (powered || (v.y > -3.f && forward > 4.f))
						++mStats.smashes[e.side];
				}
				break;
			case MatchEvent::SERVE_LOCK:
				if (player && (e.intensity >= 0.f ? Serve::type(e.intensity) != Serve::NORMAL : Serve::underSky(-1.f - e.intensity)))
				{
					++mStats.perfects[e.side];
					if (e.side == mStatSide)
						++mServeKinds[e.intensity < 0.f ? 2 : Serve::type(e.intensity) == Serve::FLOAT ? 0 : 1];
				}
				break;
			case MatchEvent::SERVICE_FAULT:
				if (player)
					++mStats.faults[e.side];
				break;
			case MatchEvent::PLAYER_ERROR:
				rallyOver = true;
				break;
			default:
				break;
		}
	}

	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const PlayerSide o = p == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		const int score = mMatch->getScore(p);
		if (score > mPrevScore[p])
		{
			++mStats.streak[p];
			mStats.streak[o] = 0;
			mStats.bestStreak[p] = std::max(mStats.bestStreak[p], mStats.streak[p]);
			if (mRallyPower[p])
				++mStats.powerPoints[p];
			if (mRallyTouched[p] && !mRallyTouched[o])
				++mStats.aces[p];
		}
		mPrevScore[p] = score;
	}
	mMaxTempo = std::max(mMaxTempo, mMatch->tempo());
	if (rallyOver)
		for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			mRallyTouched[p] = false;
			mRallyPower[p] = false;
		}
}

void LocalGameState::drawStatsPage(float x0, float y0, float x1, float in)
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	RenderManager& rm = getApp().getRenderManager();
	const float colL = x0 + 300.f, colR = x0 + 420.f;   // value columns
	const float cx = (x0 + x1) / 2;

	g.doText(GEN_ID, Vector2(cx, y0 + 14), tm.translate("match statistics"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
	// the players: a box in each one's colour over its column
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const PlayerIdentity& id = mMatch->getPlayer(p);
		const Color c = id.getOscillating() ? rm.getOscillationColor() : id.getStaticColor();
		const float x = p == LEFT_PLAYER ? colL : colR;
		g.doOverlay(GEN_ID, Vector2(x - 54, y0 + 50), Vector2(x + 54, y0 + 78), mix(c, Color(0, 0, 0), 0.45f), in);
		std::string name = id.getName();
		if (name.size() > 9)
			name = name.substr(0, 8) + ".";
		g.doText(GEN_ID, Vector2(x, y0 + 56), name, TF_ALIGN_CENTER | TF_SMALL_FONT);
	}

	struct Row { const char* label; int l, r; bool show; };
	const bool powers = mMatch->abilities().enabled();
	const bool serve = mMatch->serveBeta();
	// the points of every set (multi-set), not only of the last one
	int points[MAX_PLAYERS] = {mMatch->getScore(LEFT_PLAYER), mMatch->getScore(RIGHT_PLAYER)};
	if (!mSetScores.empty())
	{
		points[LEFT_PLAYER] = points[RIGHT_PLAYER] = 0;
		for (const auto& set : mSetScores)
		{
			points[LEFT_PLAYER] += set.first;
			points[RIGHT_PLAYER] += set.second;
		}
	}
	const Row rows[] = {
		{"points", points[LEFT_PLAYER], points[RIGHT_PLAYER], true},
		{"touches", mStats.touches[0], mStats.touches[1], true},
		{"smashes", mStats.smashes[0], mStats.smashes[1], true},
		{"best run of points", mStats.bestStreak[0], mStats.bestStreak[1], true},
		{"aces", mStats.aces[0], mStats.aces[1], true},
		{"powers used", mStats.powers[0], mStats.powers[1], powers},
		{"points with a power", mStats.powerPoints[0], mStats.powerPoints[1], powers},
		{"perfect serves", mStats.perfects[0], mStats.perfects[1], serve},
		{"service faults", mStats.faults[0], mStats.faults[1], serve},
	};
	float y = y0 + 88.f;
	int i = 0;
	for (const Row& r : rows)
	{
		if (!r.show)
			continue;
		if (i++ % 2 == 0)
			g.doOverlay(GEN_ID, Vector2(x0 + 12, y - 3), Vector2(x1 - 12, y + 23), Color(255, 255, 255), 0.06f * in);
		g.doText(GEN_ID, Vector2(x0 + 24, y), tm.translate(r.label), TF_SMALL_FONT);
		// the better value lit up
		g.doText(GEN_ID, Vector2(colL, y), std::to_string(r.l), TF_ALIGN_CENTER | TF_SMALL_FONT | (r.l > r.r ? TF_HIGHLIGHT : TF_NORMAL));
		g.doText(GEN_ID, Vector2(colR, y), std::to_string(r.r), TF_ALIGN_CENTER | TF_SMALL_FONT | (r.r > r.l ? TF_HIGHLIGHT : TF_NORMAL));
		y += 26.f;
	}
	// the match as a whole
	y += 6.f;
	const int rally = std::max(mLongestRally, mRally);
	g.doText(GEN_ID, Vector2(cx, y), tm.translate("longest rally") + ": " + std::to_string(rally) + "   " +
	         tm.translate("match time") + ": " + mMatch->getTimeString(), TF_ALIGN_CENTER | TF_SMALL_FONT);
	if (!mSetScores.empty())
		g.doText(GEN_ID, Vector2(cx, y + 24), tm.translate("set scores") + ": " + setScoresText(mSetScores),
		         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
}

/* The smash spot. A touch sends the ball away from the centre of the head
   (PhysicWorld::handleBlobbyBallCollision: from the upper sphere's centre
   to the ball's), and a power shot / super smash keeps that aim, only
   faster (DuelMatch::fastShot). So the ball goes forward and DOWN only when
   it meets the front of the head at or a little below its middle. While a
   smash is armed that arc glows: a row of sparks along the front of the
   head, from a little above the middle to well below it. */
void LocalGameState::drawSmashSpot()
{
	if (!mImpactFx)
		return;
	RenderManager& rm = getApp().getRenderManager();
	const AbilityState& ab = mMatch->abilities();
	const unsigned now = SDL_GetTicks();
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const bool power = ab.enabled() && ab.active(p, Ability::POWER_SHOT);
		const bool ninja = mMatch->superSmashArmed(p);
		const bool serve = mMatch->server() == p && mMatch->servePhase() == Serve::TOSS && !mMatch->serveHit()
		                   && Serve::type(mMatch->servePower()) == Serve::SPIKE;
		if (!power && !ninja && !serve)
			continue;
		const float size = mMatch->blobSize(p);
		const float dir = p == LEFT_PLAYER ? 1.f : -1.f;
		// the head: the upper sphere (centre BLOBBY_UPPER_SPHERE above the blob, radius BLOBBY_UPPER_RADIUS)
		const Vector2 centre = blobPos(p) - Vector2(0, BLOBBY_UPPER_SPHERE * size);
		const float r = (BLOBBY_UPPER_RADIUS + 4.f) * size;
		const float pulse = 0.5f + 0.5f * std::sin(now * 0.012f);
		const Color col = ninja ? Color(255, 100, 30) : Color(255, 170, 60);
		// a warm glow on the spot, then a row of sparks along the front of the
		// head from 15 degrees above the middle to 40 below
		const float mid = 12.f * 3.14159265f / 180.f;
		rm.drawGlow(centre + Vector2(dir * std::cos(mid), std::sin(mid)).scale(r), (34.f + 8.f * pulse) * size, col, 0.45f + 0.25f * pulse);
		const int N = 7;
		for (int i = 0; i < N; ++i)
		{
			const float a = (-15.f + 55.f * i / (N - 1)) * 3.14159265f / 180.f;   // + = down
			const Vector2 out(dir * std::cos(a), std::sin(a));
			const Vector2 pt = centre + out.scale(r);
			const float deg = std::atan2(out.y, out.x) * 57.2958f;   // pointing outwards
			const float k = 0.65f + 0.35f * std::sin(now * 0.014f + i * 0.8f);
			rm.drawSprite("gfx/fx_spark.bmp", pt, (20.f + 6.f * pulse) * size, deg, col, k);
			rm.drawSprite("gfx/fx_spark.bmp", centre + out.scale(r + 9.f * size), (11.f + 3.f * pulse) * size, deg,
			              Color(255, 240, 200), 0.6f * k);
		}
	}
}

/* ---------------------------------------------------------------------------
   Match history: the log (MatchLog, both formats) and the replay of the
   whole match (FrameTape of TapeFrame: the state and the scene of the powers
   of every step, the one-shot effects as its extra) are written when the
   match ends or is left. watch() plays such a replay: no simulation, the
   recorded moments are drawn like the replay of the final point, so the
   powers are there and nothing can go its own way.
   ------------------------------------------------------------------------- */
void LocalGameState::startLog()
{
	const AbilityState& ab = mMatch->abilities();
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		std::vector<Ability>& powers = mLogSetup.player[side].powers;
		powers.clear();
		for (int slot = 0; slot < ab.slots(side); ++slot)
			powers.push_back(ab.ability(side, slot));
	}
	mLogSetup.setsToWin = mSetsToWin;
	mLog.begin(mLogSetup);
	mMatch->setLog(&mLog);
	mTape.reset(new FrameTape(sizeof(TapeFrame)));
}

void LocalGameState::saveHistory(bool completed)
{
	if (mHistorySaved || mWatch || !mLog.started() || !mMatch)
		return;
	mHistorySaved = true;
	mLog.finish(*mMatch, completed);
	mMatch->setLog(nullptr);
	writeHistory();
}

bool LocalGameState::saveMatchButton(const Vector2& at, float minWidth)
{
	IMGUI& g = getIMGUI();
	const std::string label = g.textMgr().translate(mKeepLog ? "match saved" : "save match");
	if (!ui::button(g, at, label, false, minWidth) || mKeepLog)
		return false;
	mKeepLog = true;
	writeHistory();   // at once when the match is over, else when it ends or is left
	playSound(SND_SAVE, 0.4f);
	return true;
}

void LocalGameState::writeHistory()
{
	if (!mKeepLog || !mHistorySaved || mLogWritten || mWatch)
		return;
	mLogWritten = true;
	try
	{
		const std::string base = mLog.fileBase();
		MatchHistory::write(base + ".jsonl", mLog.technical());
		MatchHistory::write(base + ".txt", mLog.human(getIMGUI().textMgr().getLang()));
		if (mTape && mTape->frames() > 0)
		{
			const std::vector<uint8_t> tapeData = mTape->save(tapeHeader());
			MatchHistory::write(base + ".bvf", tapeData);
			try
			{
				FileWrite rep("replays/" + base + ".bvf");
				rep.write(reinterpret_cast<const char*>(tapeData.data()), tapeData.size());
			}
			catch (...) {}
		}
		MatchHistory::prune();
	}
	catch (const std::exception& e)
	{
		std::cerr << "match history: " << e.what() << std::endl;
	}
}

std::string LocalGameState::tapeHeader() const
{
	std::ostringstream o;
	o << "app=" << BLOBBY3_VERSION << "\nrules=" << mLogSetup.rules << "\npoints=" << mMatch->getScoreToWin()
	  << "\nfps=" << mLogSetup.gameFps << "\nabilities=" << (mMatch->abilities().enabled() ? 1 : 0)
	  << "\ntitle=" << mLog.title() << "\ndate=" << mLog.setup().date;
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const char* k = side == LEFT_PLAYER ? "left" : "right";
		const Color c = mMatch->getPlayer(side).getStaticColor();
		o << "\nname_" << k << "=" << mMatch->getPlayer(side).getName() << "\ncolor_" << k << "=" << c.toInt();
	}
	if (fixedOpponent())
		o << "\narena=" << opponent().arena;
	o << "\n";
	return o.str();
}

std::string LocalGameState::packFx(const StepFx& fx)
{
	if (fx.impacts.empty() && fx.spills.empty() && fx.underStrikes.empty() && fx.squash[0] == 0.f && fx.squash[1] == 0.f && !fx.tint)
		return "";
	std::string out;
	auto put = [&out](const void* p, std::size_t n) { out.append(static_cast<const char*>(p), n); };
	uint16_t n = (uint16_t)std::min<std::size_t>(fx.impacts.size(), 200);
	put(&n, 2);
	for (uint16_t i = 0; i < n; ++i)
		put(&fx.impacts[i], sizeof(Burst));
	n = (uint16_t)std::min<std::size_t>(fx.spills.size(), 200);
	put(&n, 2);
	for (uint16_t i = 0; i < n; ++i)
		put(&fx.spills[i], sizeof(Spill));
	put(fx.squash, sizeof(fx.squash));
	const uint8_t tint = fx.tint ? 1 : 0;
	put(&tint, 1);
	n = (uint16_t)std::min<std::size_t>(fx.underStrikes.size(), 50);
	put(&n, 2);
	for (uint16_t i = 0; i < n; ++i)
		put(&fx.underStrikes[i], sizeof(UnderStrike));
	return out;
}

LocalGameState::StepFx LocalGameState::unpackFx(const std::string& data)
{
	StepFx fx;
	std::size_t at = 0;
	auto get = [&](void* p, std::size_t n) {
		if (at + n > data.size())
			return false;
		std::memcpy(p, data.data() + at, n);
		at += n;
		return true;
	};
	uint16_t n = 0;
	if (!get(&n, 2))
		return fx;
	for (uint16_t i = 0; i < n; ++i)
	{
		Burst b;
		if (!get(&b, sizeof(b)))
			return fx;
		fx.impacts.push_back(b);
	}
	if (!get(&n, 2))
		return fx;
	for (uint16_t i = 0; i < n; ++i)
	{
		Spill sp;
		if (!get(&sp, sizeof(sp)))
			return fx;
		fx.spills.push_back(sp);
	}
	get(fx.squash, sizeof(fx.squash));
	uint8_t tint = 0;
	if (get(&tint, 1))
		fx.tint = tint != 0;
	if (get(&n, 2))
	{
		for (uint16_t i = 0; i < n; ++i)
		{
			UnderStrike u;
			if (!get(&u, sizeof(u)))
				return fx;
			fx.underStrikes.push_back(u);
		}
	}
	return fx;
}

LocalGameState* LocalGameState::watch(const std::string& path, const std::string& historyBase)
{
	LocalGameState* s = new LocalGameState(-1);
	s->mWatch = true;
	s->mWatchPath = path;
	s->mWatchBack = historyBase;
	return s;
}

State* LocalGameState::watchExit() const
{
	if (!mWatchBack.empty())
		return new MatchHistoryState(mWatchBack);
	return new MatchHistoryState();
}

const LocalGameState::TapeFrame& LocalGameState::watchFrame(int i) const
{
	return *reinterpret_cast<const TapeFrame*>(mWatchData.frame(i));
}

void LocalGameState::initWatch()
{
	mHuman[LEFT_PLAYER] = mHuman[RIGHT_PLAYER] = false;
	mFinalCineOn = false;
	auto config = IUserConfigReader::createUserConfigReader("config.xml");
	mImpactFx = config->getBool(GameFx::CONFIG_IMPACT, true);

	// a file of the history ("history:<base>") or of replays/
	std::vector<uint8_t> bytes;
	const std::string prefix = "history:";
	if (mWatchPath.compare(0, prefix.size(), prefix) == 0)
	{
		std::string data;
		if (MatchHistory::read(mWatchPath.substr(prefix.size()) + ".bvf", data))
			bytes.assign(data.begin(), data.end());
	}
	else
	{
		try
		{
			FileRead file(mWatchPath);
			const std::vector<char> raw = file.readRawBytes(file.length());
			bytes.assign(raw.begin(), raw.end());
		}
		catch (const std::exception&)
		{
		}
	}
	if (bytes.empty())
		mWatchError = "the replay cannot be read";
	else
		FrameTape::load(bytes, sizeof(TapeFrame), mWatchData, mWatchError);

	const std::string& h = mWatchData.header;
	std::string rules = FrameTape::headerValue(h, "rules", "default.lua");
	if (!FileSystem::getSingleton().exists("rules/" + rules))
		rules = "default.lua";
	const int points = std::atoi(FrameTape::headerValue(h, "points", "15").c_str());
	mMatch.reset(new DuelMatch(false, rules, points > 0 ? points : 15));
	mMatch->abilities().setEnabled(FrameTape::headerValue(h, "abilities") == "1");
	auto player = [&h](const std::string& k) {
		PlayerIdentity p(FrameTape::headerValue(h, "name_" + k, k));
		p.setStaticColor(Color((unsigned)std::strtoul(FrameTape::headerValue(h, "color_" + k, "0").c_str(), nullptr, 10)));
		return p;
	};
	mMatch->setPlayers(player("left"), player("right"));
	mWatchFps = std::max(10, std::atoi(FrameTape::headerValue(h, "fps", "75").c_str()));
	applyRulesBackground();
	const std::string arena = FrameTape::headerValue(h, "arena");
	if (!arena.empty() && getApp().getRenderManager().setBackground("backgrounds/" + arena))
		mRulesBackground = true;

	// rallies and points, for the buttons and the marks on the bar
	mWatchStarts.assign(1, 0);
	for (int i = 1; i < mWatchData.count(); ++i)
	{
		const TapeFrame& a = watchFrame(i - 1);
		const TapeFrame& b = watchFrame(i);
		if (b.state.logicState.isBallValid && !a.state.logicState.isBallValid)
			mWatchStarts.push_back(i);
		if (b.state.logicState.leftScore + b.state.logicState.rightScore != a.state.logicState.leftScore + a.state.logicState.rightScore)
			mWatchPoints.push_back(i);
	}
	mWatchPos = 0.f;
	mWatchTicks = 0;
	playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
}

void LocalGameState::stepWatch()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	const int count = mWatchData.count();
	if (!mWatchError.empty() || count == 0)
	{
		ui::screenBackground(g);
		ui::title(g, tm.translate("replay"));
		g.doText(GEN_ID, Vector2(400, 260), tm.translate(mWatchError.empty() ? "empty replay" : mWatchError), TF_ALIGN_CENTER | TF_SMALL_FONT);
		if (ui::button(g, Vector2(400, 400), g.getText(TextManager::LBL_OK), true) || is_exiting())
			switchState(watchExit());
		return;
	}

	const unsigned now = SDL_GetTicks();
	const float dt = mWatchTicks ? std::min(0.1f, (now - mWatchTicks) / 1000.f) : 0.f;
	mWatchTicks = now;
	const int before = (int)mWatchPos;
	if (!mWatchPaused)
	{
		mWatchPos += dt * mWatchFps * mWatchSpeed;
		if (mWatchPos >= count - 1)
		{
			mWatchPos = float(count - 1);
			mWatchPaused = true;
		}
	}
	// the touches, bursts and squashes of the steps passed now (not after a jump)
	const int cur = std::max(0, std::min(count - 1, (int)mWatchPos));
	if (cur > before && cur - before < 30)
		for (int f = before + 1; f <= cur; ++f)
			if (!mWatchData.extras[f].empty())
				fireStepFx(unpackFx(mWatchData.extras[f]));

	// the recorded moment: the HUD reads the match, the world is drawn from the frames
	const int j = std::min(count - 1, cur + 1);
	const float t = std::max(0.f, std::min(1.f, mWatchPos - cur));
	const TapeFrame& a = watchFrame(cur);
	const TapeFrame& b = watchFrame(j);
	mMatch->setState(a.state);
	mMatch->abilities() = a.scene.ab;
	mMatch->setMatchTimeMs(a.timeMs);
	presentGame();   // the blob colours (no step: no events)
	applyBlobSquash();
	CineFrame ca, cb;
	ca.state = a.state;
	ca.scene = a.scene;
	cb.state = b.state;
	cb.scene = b.scene;
	drawFrame(ca, cb, t);
	presentHud();
	drawAbilityHud();
	applyGameCamera();

	// the controls: the bar (tap to go there, marks at the points), the buttons
	const float x0 = 40.f, x1 = 760.f, by = 522.f;
	g.doOverlay(GEN_ID, Vector2(-200, 508), Vector2(1000, 600), Color(8, 8, 16), 0.95f);
	g.doOverlay(GEN_ID, Vector2(x0, by), Vector2(x1, by + 10), Color(255, 255, 255), 0.18f);
	const float k = count > 1 ? mWatchPos / float(count - 1) : 1.f;
	g.doOverlay(GEN_ID, Vector2(x0, by), Vector2(x0 + (x1 - x0) * k, by + 10), ui::ACCENT, 0.95f);
	for (int p : mWatchPoints)
	{
		const float x = x0 + (x1 - x0) * p / float(std::max(1, count - 1));
		g.doOverlay(GEN_ID, Vector2(x - 1, by - 5), Vector2(x + 1, by + 15), Color(255, 255, 255), 0.8f);
	}
	if (g.doClickArea(GEN_ID, Vector2(x0 - 12, by - 16), Vector2(x1 + 12, by + 26)))
	{
		const float x = getInputMgr().position().x;
		mWatchPos = std::max(0.f, std::min(1.f, (x - x0) / (x1 - x0))) * (count - 1);
	}

	const float y = 568.f;
	auto jump = [this](int frame) {
		mWatchPos = (float)frame;
		mWatchTicks = SDL_GetTicks();
	};
	if (ui::button(g, Vector2(88, y), tm.translate("prev"), false, 140))
	{
		int to = 0;
		for (int s : mWatchStarts)
			if (s < (int)mWatchPos - 40)
				to = s;
		jump(to);
	}
	if (ui::button(g, Vector2(240, y), tm.translate(mWatchPaused ? "play" : "pause"), true, 140))
	{
		if (mWatchPaused && mWatchPos >= count - 1)
			jump(0);
		mWatchPaused = !mWatchPaused;
	}
	static const float SPEEDS[] = {0.25f, 0.5f, 1.f, 2.f, 4.f};
	int si = 2;
	for (int i = 0; i < 5; ++i)
		if (std::fabs(SPEEDS[i] - mWatchSpeed) < 0.01f)
			si = i;
	char label[32];
	std::snprintf(label, sizeof(label), mWatchSpeed < 1.f ? "%.2fx" : "%.0fx", mWatchSpeed);
	if (ui::button(g, Vector2(375, y), label, false, 100))
		mWatchSpeed = SPEEDS[(si + 1) % 5];
	if (ui::button(g, Vector2(512, y), tm.translate("next"), false, 140))
	{
		for (int s : mWatchStarts)
			if (s > (int)mWatchPos + 1)
			{
				jump(s);
				break;
			}
	}
	if (ui::button(g, Vector2(712, y), g.getText(TextManager::ST_BACK), false, 140) || is_exiting())
	{
		switchState(watchExit());
		return;
	}
	g.doCursor();
}

/* ---------------------------------------------------------------------------
   LAN match (LanSession): both phones run this whole state, in lockstep.
   The own input of every step is made a few steps ahead (as many as half
   the round trip needs, LanSession::delaySteps). A step never blocks on the
   other phone's input: if it is not here yet, it is guessed (lanApplyStep) -
   bounded to LAN_MAX_AHEAD steps of pure guessing - and a checkpoint is kept
   so that if the real input later turns out different, lanReconcile() rolls
   back and replays with it. Since the simulation has no randomness and no
   clock (DetMath keeps sin / cos the same on every phone), replaying the
   same steps with the same inputs always reproduces the same result. A
   power tap goes with the input of a step and fires before it, on both
   phones. The power pick and the coin toss are messages of their own,
   before step 0; pause only stops the steps, so it can come at any moment.
   The host sends a checksum every HASH_EVERY steps once that step is no
   longer based on a guess (lanMaybeHash), the guest compares it with its own.
   ------------------------------------------------------------------------- */
