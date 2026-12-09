/*=============================================================================
Blobby Volley 3 - match log (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "MatchLog.h"

#include <cmath>
#include <cstdio>
#include <ctime>
#include <sstream>

#include "DuelMatch.h"
#include "DuelMatchState.h"
#include "GameConstants.h"
#include "MatchSets.h"
#include "PhysicWorld.h"
#include "Serve.h"

namespace
{
	constexpr int TRACE_EVERY = 3;      ///< steps between two samples of the trace
	constexpr int TRACE_SAMPLES = 50;   ///< 150 steps = 2 s before the point

	std::string num(float v, int decimals = 1)
	{
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
		std::string s = buf;
		if (s == "-0.0" || s == "-0")
			s = s.substr(1);
		return s;
	}

	std::string jstr(const std::string& s)
	{
		std::string out = "\"";
		for (char c : s)
		{
			switch (c)
			{
				case '"': out += "\\\""; break;
				case '\\': out += "\\\\"; break;
				case '\n': out += "\\n"; break;
				case '\r': break;
				case '\t': out += "\\t"; break;
				default:
					if ((unsigned char)c < 0x20)
						continue;
					out += c;
			}
		}
		return out + "\"";
	}

	std::string jvec(const Vector2& v)
	{
		return "[" + num(v.x) + "," + num(v.y) + "]";
	}

	const char* sideKey(PlayerSide side)
	{
		return side == LEFT_PLAYER ? "L" : side == RIGHT_PLAYER ? "R" : "-";
	}

	int inputBits(const PlayerInput& in)
	{
		return (in.left ? 1 : 0) | (in.right ? 2 : 0) | (in.up ? 4 : 0);
	}

	/// names of the powers in the human log (the game font has no accents)
	std::string powerName(Ability a, bool it)
	{
		static const char* EN[] = {"power shot", "ninja", "jetpack", "mini blob", "heavy ball",
		                           "guardian orbs", "shield", "super wall", "giant", "super blob", "extra touches"};
		static const char* IT[] = {"schiacciata potente", "ninja", "jetpack", "mini blob", "palla pesante",
		                           "sfere guardiane", "scudo", "super muro", "gigante", "super blob", "tocchi extra"};
		const int i = (int)a;
		if (i < 0 || i >= (int)Ability::LEGACY_END)
			return it ? "nessuno" : "none";
		return it ? IT[i] : EN[i];
	}

	const char* serveType(float power)
	{
		if (power < 0.f)
			return "underhand";   // (DuelMatch: the underhand serve's lock)
		switch (Serve::type(power))
		{
			case Serve::FLOAT: return "float";
			case Serve::SPIKE: return "spike";
			default: return "normal";
		}
	}

	/// a free text (bot reasons, notes) in Italian, word by word where we know it
	std::string itWords(const std::string& s)
	{
		static const std::pair<const char*, const char*> W[] = {
			{"ball near", "palla vicina"}, {"attack coming", "attacco in arrivo"},
			{"opponent attacks", "l'avversario attacca"}, {"ball falling in own half", "palla che cade nel proprio campo"},
			{"preventive", "preventivo"}, {"emergency", "emergenza"}, {"ball high in own half", "palla alta nel proprio campo"},
			{"third touch", "terzo tocco"}, {"opponent at the ball", "avversario sulla palla"},
			{"jump high", "salto alto"}, {"on the ground", "a terra"}, {"played backwards", "giocata all'indietro"},
			{"ball behind", "palla dietro"}, {"too low", "troppo bassa"}, {"no flight over the net", "nessuna traiettoria oltre la rete"},
		};
		std::string out = s;
		for (const auto& w : W)
		{
			const std::string from = w.first;
			for (std::size_t p = out.find(from); p != std::string::npos; p = out.find(from, p + 1))
				out.replace(p, from.size(), w.second);
		}
		return out;
	}
}

void MatchLog::begin(const Setup& setup)
{
	*this = MatchLog();
	mSetup = setup;
	if (mSetup.date == 0)
		mSetup.date = (long long)std::time(nullptr);
	mStarted = true;
}

std::string MatchLog::sideName(PlayerSide side)
{
	return side == LEFT_PLAYER ? "left" : side == RIGHT_PLAYER ? "right" : "-";
}

std::string MatchLog::who(PlayerSide side) const
{
	if (side != LEFT_PLAYER && side != RIGHT_PLAYER)
		return "-";
	const std::string& n = mSetup.player[side].name;
	return n.empty() ? sideName(side) : n;
}

std::string MatchLog::clock(int step)
{
	const int s = step / 75;
	char buf[16];
	std::snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
	return buf;
}

std::string MatchLog::touchKind(const DuelMatch& m, PlayerSide side, int touches, bool clone) const
{
	if (mPoweredTouch)
		return "power";
	const Vector2 v = m.getBallVelocity();
	const Vector2 ball = m.getBallPosition();
	const float forward = side == LEFT_PLAYER ? v.x : -v.x;
	const Vector2 blob = m.getBlobPosition(side);
	const bool air = blob.y < GROUND_PLANE_HEIGHT - 12.f;
	if (forward < -2.f && std::fabs(v.x) > 2.f)
		return "back";
	if (touches == 1 && air && std::fabs(ball.x - NET_POSITION_X) < 80.f)
		return "block";
	if (v.y > -3.f && forward > 4.f)
		return "smash";
	if (v.y < -6.f && std::fabs(v.x) < 5.f)
		return touches == 1 ? "dig" : "set";
	(void)clone;
	return touches == 1 ? "reception" : "pass";
}

void MatchLog::add(const DuelMatch& m, Entry e)
{
	e.t = mStep;
	e.tempo = m.tempo();
	e.scoreL = m.getScore(LEFT_PLAYER);
	e.scoreR = m.getScore(RIGHT_PLAYER);
	if (e.kind != Kind::POINT && e.kind != Kind::NOTE)
	{
		e.ball = m.getBallPosition();
		e.vel = m.getBallVelocity();
	}
	mEntries.push_back(std::move(e));
}

void MatchLog::stepEnd(const DuelMatch& m, const std::vector<MatchEvent>& events, PlayerSide errorSide)
{
	if (!mStarted || mFinished)
		return;
	++mStep;

	// trace: the last moments before a point
	if (mStep % TRACE_EVERY == 0)
	{
		const DuelMatchState st = m.getState();
		Sample s;
		s.t = mStep;
		s.bx = st.worldState.ballPosition.x;
		s.by = st.worldState.ballPosition.y;
		s.bvx = st.worldState.ballVelocity.x;
		s.bvy = st.worldState.ballVelocity.y;
		s.lx = st.worldState.blobPosition[LEFT_PLAYER].x;
		s.ly = st.worldState.blobPosition[LEFT_PLAYER].y;
		s.rx = st.worldState.blobPosition[RIGHT_PLAYER].x;
		s.ry = st.worldState.blobPosition[RIGHT_PLAYER].y;
		s.inL = inputBits(st.playerInput[LEFT_PLAYER]);
		s.inR = inputBits(st.playerInput[RIGHT_PLAYER]);
		mRing.push_back(s);
		if ((int)mRing.size() > TRACE_SAMPLES)
			mRing.erase(mRing.begin());
	}

	// the first serve of the match comes before the log (no RESET_BALL)
	if (mRally == 0)
	{
		bool reset = false;
		for (const MatchEvent& ev : events)
			reset = reset || ev.event == MatchEvent::RESET_BALL;
		if (!reset)
		{
			Entry e;
			e.kind = Kind::SERVE;
			e.side = m.getServingPlayer();
			mRallyStart = mStep - 1;
			e.n = mRally = 1;
			add(m, e);
		}
	}

	bool groundHit = false, fault = false, blobHit = false;
	PlayerSide groundSide = NO_PLAYER;
	// the server's touch of an advanced serve is the serve line, not a touch
	bool serveTouch[MAX_PLAYERS] = {false, false};
	for (const MatchEvent& ev : events)
		if (ev.event == MatchEvent::SERVE_HIT && (ev.side == LEFT_PLAYER || ev.side == RIGHT_PLAYER))
			serveTouch[ev.side] = true;
	for (const MatchEvent& ev : events)
	{
		Entry e;
		e.side = ev.side;
		switch (ev.event)
		{
			case MatchEvent::RESET_BALL:
				e.kind = Kind::SERVE;
				e.side = m.getServingPlayer();
				mRallyStart = mStep;
				mRallyTouches = 0;
				mLastToucher = NO_PLAYER;
				++mRally;
				e.n = mRally;
				add(m, e);
				break;
			case MatchEvent::SERVE_LOCK:
				e.kind = Kind::LOCK;
				e.value = ev.intensity;
				e.what = serveType(ev.intensity);
				add(m, e);
				break;
			case MatchEvent::SERVE_TOSS:
				e.kind = Kind::TOSS;
				e.value = ev.intensity;
				add(m, e);
				break;
			case MatchEvent::SERVE_HIT:
				e.kind = Kind::SERVE_HIT;
				e.value = ev.intensity;
				e.what = serveType(ev.intensity);
				e.blob = m.getBlobPosition(ev.side);
				e.air = e.blob.y < GROUND_PLANE_HEIGHT - 1.f;
				add(m, e);
				break;
			case MatchEvent::SERVE_SKYBALL:
				if (!mEntries.empty() && mEntries.back().kind == Kind::SERVE_HIT)
					mEntries.back().what = "skyball";
				break;
			case MatchEvent::SERVICE_FAULT:
				fault = true;
				e.kind = Kind::FAULT;
				e.value = ev.intensity;
				++mFaults[ev.side];
				add(m, e);
				break;
			case MatchEvent::BALL_HIT_NET:
			case MatchEvent::BALL_HIT_NET_TOP:
				// one line per contact with the net, not one per step of it
				if (mEntries.empty() || mEntries.back().kind != Kind::NET || mStep - mEntries.back().t > 8)
				{
					e.kind = Kind::NET;
					e.what = ev.event == MatchEvent::BALL_HIT_NET_TOP ? "top" : "side";
					add(m, e);
				}
				break;
			case MatchEvent::BALL_HIT_WALL:
				if (mEntries.empty() || mEntries.back().kind != Kind::WALL || mStep - mEntries.back().t > 8)
				{
					e.kind = Kind::WALL;
					add(m, e);
				}
				break;
			case MatchEvent::BALL_HIT_GROUND:
				groundHit = true;
				groundSide = ev.side;
				break;
			case MatchEvent::BALL_HIT_BLOB:
			{
				blobHit = true;
				const PlayerSide s = ev.side;
				if (s != LEFT_PLAYER && s != RIGHT_PLAYER)
					break;
				// a touch that loses the rally (the fourth) leaves the count at 0
				const int touches = errorSide == s && m.getTouches(s) == 0 ? mPrevTouches[s] + 1 : m.getTouches(s);
				// a contact lasts a few steps: one line per touch
				const bool newTouch = touches != mPrevTouches[s] || mStep - mLastTouchStep[s] > 10 || mLastToucher != s;
				mLastTouchStep[s] = mStep;
				if (!newTouch || serveTouch[s])
				{
					if (serveTouch[s])
						mLastToucher = s;
					break;
				}
				const bool clone = m.getWorld().lastTouchByClone(s);
				e.kind = Kind::TOUCH;
				e.n = touches;
				e.clone = clone;
				e.blob = clone ? m.getWorld().getClonePosition(s) : m.getBlobPosition(s);
				e.value = GROUND_PLANE_HEIGHT - e.blob.y;
				e.air = e.value > 12.f;
				e.what = touchKind(m, s, touches, clone);
				mLastToucher = s;
				++mRallyTouches;
				++mTouches[s];
				add(m, e);
				break;
			}
			default:
				break;
		}
	}
	mPoweredTouch = false;
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		mPrevTouches[p] = m.getTouches(p);

	// powers that ended by themselves (time out, a point)
	const AbilityState& ab = m.abilities();
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		unsigned now = 0;
		for (int a = 0; a < Abilities::count(); ++a)
			if (ab.enabled() && ab.active(p, (Ability)a))
				now |= 1u << a;
		const unsigned ended = mActive[p] & ~now & ~mUsedUp[p];
		for (int a = 0; a < Abilities::count(); ++a)
			if (ended & (1u << a))
			{
				Entry e;
				e.kind = Kind::POWER_END;
				e.side = p;
				e.ability = (Ability)a;
				e.what = errorSide != NO_PLAYER ? "point" : m.getBallDown() ? "ball dead" : "time";
				add(m, e);
			}
		mActive[p] = now;
		mUsedUp[p] = 0;
	}

	if (errorSide == LEFT_PLAYER || errorSide == RIGHT_PLAYER)
	{
		Entry e;
		e.kind = Kind::POINT;
		e.side = errorSide;   // the side that lost the rally
		e.ball = m.getBallPosition();
		e.vel = m.getBallVelocity();
		if (fault)
			e.what = "service fault";
		else if (groundHit)
		{
			e.what = "ball down";
			e.detail = sideName(groundSide);
		}
		else if (blobHit)
			e.what = "too many touches";
		else
			e.what = "rule";
		e.n = mStep - mRallyStart;
		e.value = (float)mRallyTouches;
		e.trace = mRing;
		mLongestRally = std::max(mLongestRally, mRallyTouches);
		add(m, e);
		mEntries.back().ball = m.getBallPosition();
		mRing.clear();
	}
	mScore[LEFT_PLAYER] = m.getScore(LEFT_PLAYER);
	mScore[RIGHT_PLAYER] = m.getScore(RIGHT_PLAYER);
}

void MatchLog::powerUse(const DuelMatch& m, PlayerSide side, Ability a, const std::string& reason)
{
	if (!mStarted || mFinished)
		return;
	Entry e;
	e.kind = Kind::POWER;
	e.side = side;
	e.ability = a;
	e.what = reason;
	e.blob = m.getBlobPosition(side);
	++mPowersUsed[side];
	add(m, e);
	mActive[side] |= 1u << (int)a;
}

void MatchLog::powerFx(const DuelMatch& m, PlayerSide side, Ability a, const std::string& what, const std::string& detail)
{
	if (!mStarted || mFinished)
		return;
	Entry e;
	e.kind = Kind::POWER_FX;
	e.side = side;
	e.ability = a;
	e.what = what;
	e.detail = detail;
	e.blob = m.getBlobPosition(side);
	e.value = GROUND_PLANE_HEIGHT - e.blob.y;
	if (what == "fired" || what == "super smash")
		mPoweredTouch = true;
	if (a != Ability::NONE && what != "kept")
		mUsedUp[side] |= 1u << (int)a;
	add(m, e);
}

void MatchLog::note(const DuelMatch& m, const std::string& text)
{
	if (!mStarted || mFinished)
		return;
	Entry e;
	e.kind = Kind::NOTE;
	e.what = text;
	add(m, e);
}

void MatchLog::setEnd(int left, int right)
{
	if (!mStarted || mFinished)
		return;
	mSetScores.emplace_back(left, right);
}

std::vector<std::pair<int, int>> MatchLog::sets() const
{
	if (mSetup.setsToWin <= 0 && mSetScores.empty())
		return {};
	std::vector<std::pair<int, int>> out = mSetScores;
	// left in the middle of a set: it is there too
	if (mFinished && !mCompleted && mScore[LEFT_PLAYER] + mScore[RIGHT_PLAYER] > 0)
		out.emplace_back(mScore[LEFT_PLAYER], mScore[RIGHT_PLAYER]);
	return out;
}

void MatchLog::finish(const DuelMatch& m, bool completed)
{
	if (!mStarted || mFinished)
		return;
	mScore[LEFT_PLAYER] = m.getScore(LEFT_PLAYER);
	mScore[RIGHT_PLAYER] = m.getScore(RIGHT_PLAYER);
	mFinished = true;
	mCompleted = completed;
}

std::string MatchLog::fileBase() const
{
	const std::time_t t = (std::time_t)mSetup.date;
	std::tm tm{};
#ifdef _WIN32
	localtime_s(&tm, &t);
#else
	localtime_r(&t, &tm);
#endif
	char buf[40];
	std::strftime(buf, sizeof(buf), "match_%Y%m%d_%H%M%S", &tm);
	return buf;
}

std::string MatchLog::title() const
{
	if (mSetup.setsToWin > 0 || !mSetScores.empty())
	{
		// a multi-set match: the sets won (the scores of the sets: sets())
		int won[MAX_PLAYERS] = {0, 0};
		for (const auto& s : mSetScores)
			++won[s.first > s.second ? LEFT_PLAYER : RIGHT_PLAYER];
		return who(LEFT_PLAYER) + " " + std::to_string(won[LEFT_PLAYER]) + " : " + std::to_string(won[RIGHT_PLAYER]) + " " +
		       who(RIGHT_PLAYER);
	}
	return who(LEFT_PLAYER) + " " + std::to_string(mScore[LEFT_PLAYER]) + " : " +
	       std::to_string(mScore[RIGHT_PLAYER]) + " " + who(RIGHT_PLAYER);
}

std::string MatchLog::technical() const
{
	std::ostringstream o;
	// header
	o << "{\"type\":\"match\",\"format\":\"bv3-matchlog\",\"v\":1,\"app\":" << jstr(BLOBBY3_VERSION)
	  << ",\"date\":" << mSetup.date << ",\"mode\":" << jstr(mSetup.mode)
	  << ",\"rules\":" << jstr(mSetup.rules) << ",\"points\":" << mSetup.points
	  << ",\"sets_to_win\":" << mSetup.setsToWin
	  << ",\"fps\":" << mSetup.gameFps << ",\"abilities\":" << (mSetup.abilities ? "true" : "false")
	  << ",\"cooldown\":" << mSetup.cooldown << ",\"serve_beta\":" << (mSetup.serveBeta ? "true" : "false")
	  << ",\"tempo\":" << (mSetup.tempo ? "true" : "false") << ",\"story\":" << mSetup.story;
	if (!mSetup.storyName.empty())
		o << ",\"story_name\":" << jstr(mSetup.storyName);
	if (mSetup.seed)
		o << ",\"seed\":" << mSetup.seed;
	o << ",\"players\":[";
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const Player& pl = mSetup.player[p];
		o << (p == RIGHT_PLAYER ? "," : "") << "{\"side\":\"" << sideKey(p) << "\",\"name\":" << jstr(pl.name)
		  << ",\"bot\":" << (pl.bot ? "true" : "false");
		if (pl.bot)
			o << ",\"script\":" << jstr(pl.script) << ",\"skill\":" << pl.skill << ",\"strength\":" << pl.strength;
		o << ",\"powers\":[";
		for (std::size_t i = 0; i < pl.powers.size(); ++i)
			o << (i ? "," : "") << jstr(Abilities::info(pl.powers[i]).id);
		o << "]}";
	}
	o << "],\"units\":{\"t\":\"game steps, 75 per second\",\"x\":\"0..800, net at 400\",\"y\":\"down, ground at 500\"}}\n";

	for (const Entry& e : mEntries)
	{
		o << "{\"t\":" << e.t << ",\"ev\":";
		switch (e.kind)
		{
			case Kind::SERVE: o << "\"serve\",\"rally\":" << e.n; break;
			case Kind::LOCK: o << "\"serve_lock\",\"power\":" << num(e.value, 3) << ",\"type\":" << jstr(e.what); break;
			case Kind::TOSS: o << "\"serve_toss\""; break;
			case Kind::SERVE_HIT:
				o << "\"serve_hit\",\"power\":" << num(e.value, 3) << ",\"type\":" << jstr(e.what)
				  << ",\"jump\":" << (e.air ? "true" : "false") << ",\"blob\":" << jvec(e.blob);
				break;
			case Kind::FAULT: o << "\"service_fault\",\"power\":" << num(e.value, 3); break;
			case Kind::TOUCH:
				o << "\"touch\",\"n\":" << e.n << ",\"by\":" << (e.clone ? "\"clone\"" : "\"blob\"")
				  << ",\"kind\":" << jstr(e.what) << ",\"blob\":" << jvec(e.blob) << ",\"height\":" << num(e.value);
				break;
			case Kind::NET: o << "\"net\",\"part\":" << jstr(e.what); break;
			case Kind::WALL: o << "\"wall\""; break;
			case Kind::POWER:
				o << "\"power_use\",\"power\":" << jstr(Abilities::info(e.ability).id) << ",\"blob\":" << jvec(e.blob);
				if (!e.what.empty())
					o << ",\"reason\":" << jstr(e.what);
				break;
			case Kind::POWER_FX:
				o << "\"power_fx\",\"power\":" << jstr(Abilities::info(e.ability).id) << ",\"what\":" << jstr(e.what)
				  << ",\"blob\":" << jvec(e.blob) << ",\"height\":" << num(e.value);
				if (!e.detail.empty())
					o << ",\"detail\":" << jstr(e.detail);
				break;
			case Kind::POWER_END:
				o << "\"power_end\",\"power\":" << jstr(Abilities::info(e.ability).id) << ",\"why\":" << jstr(e.what);
				break;
			case Kind::POINT:
				o << "\"point\",\"lost_by\":\"" << sideKey(e.side) << "\",\"reason\":" << jstr(e.what);
				if (!e.detail.empty())
					o << ",\"half\":" << jstr(e.detail);
				o << ",\"rally_steps\":" << e.n << ",\"rally_touches\":" << (int)e.value;
				break;
			case Kind::NOTE: o << "\"note\",\"text\":" << jstr(e.what); break;
		}
		if (e.side != NO_PLAYER && e.kind != Kind::POINT)
			o << ",\"side\":\"" << sideKey(e.side) << "\"";
		if (e.kind != Kind::NOTE)
			o << ",\"ball\":" << jvec(e.ball) << ",\"vel\":" << jvec(e.vel);
		if (e.tempo)
			o << ",\"tempo\":" << e.tempo;
		o << ",\"score\":[" << e.scoreL << "," << e.scoreR << "]";
		if (!e.trace.empty())
		{
			o << ",\"trace_cols\":[\"t\",\"bx\",\"by\",\"bvx\",\"bvy\",\"lx\",\"ly\",\"rx\",\"ry\",\"inL\",\"inR\"],\"trace\":[";
			for (std::size_t i = 0; i < e.trace.size(); ++i)
			{
				const Sample& s = e.trace[i];
				o << (i ? "," : "") << "[" << s.t << "," << num(s.bx) << "," << num(s.by) << "," << num(s.bvx, 2) << ","
				  << num(s.bvy, 2) << "," << num(s.lx) << "," << num(s.ly) << "," << num(s.rx) << "," << num(s.ry) << ","
				  << s.inL << "," << s.inR << "]";
			}
			o << "]";
		}
		o << "}\n";
	}

	o << "{\"type\":\"end\",\"title\":" << jstr(title()) << ",\"completed\":" << (mCompleted ? "true" : "false") << ",\"steps\":" << mStep
	  << ",\"score\":[" << mScore[LEFT_PLAYER] << "," << mScore[RIGHT_PLAYER] << "],\"winner\":\""
	  << (mScore[LEFT_PLAYER] > mScore[RIGHT_PLAYER] ? "L" : mScore[RIGHT_PLAYER] > mScore[LEFT_PLAYER] ? "R" : "-")
	  << "\",\"rallies\":" << mRally << ",\"longest_rally\":" << mLongestRally
	  << ",\"touches\":[" << mTouches[0] << "," << mTouches[1] << "],\"powers\":[" << mPowersUsed[0] << ","
	  << mPowersUsed[1] << "],\"faults\":[" << mFaults[0] << "," << mFaults[1] << "]";
	// multi-set: the score of each set (old logs have none)
	const std::vector<std::pair<int, int>> played = sets();
	if (!played.empty())
	{
		o << ",\"set_scores\":[";
		for (std::size_t i = 0; i < played.size(); ++i)
			o << (i ? "," : "") << "[" << played[i].first << "," << played[i].second << "]";
		o << "]";
	}
	o << "}\n";
	return o.str();
}

std::string MatchLog::human(const std::string& lang) const
{
	const bool it = lang == "it";
	auto T = [it](const char* en, const char* itx) { return std::string(it ? itx : en); };
	std::ostringstream o;

	char date[40];
	{
		const std::time_t t = (std::time_t)mSetup.date;
		std::tm tm{};
#ifdef _WIN32
		localtime_s(&tm, &t);
#else
		localtime_r(&t, &tm);
#endif
		std::strftime(date, sizeof(date), "%d/%m/%Y %H:%M", &tm);
	}
	o << title() << "\n";
	const std::string setLine = setScoresText(sets());
	if (!setLine.empty())
		o << T("set scores: ", "punteggi dei set: ") << setLine << "\n";
	o << date << " - " << T("rules ", "regole ") << mSetup.rules << ", " << T("to ", "a ") << mSetup.points;
	if (mSetup.story >= 0)
		o << " - " << T("story: ", "storia: ") << mSetup.storyName;
	o << "\n";
	if (mSetup.abilities)
		o << T("powers on, cooldown ", "poteri attivi, ricarica ") << mSetup.cooldown << "%";
	else
		o << T("no powers", "senza poteri");
	if (mSetup.serveBeta)
		o << T(", advanced serve", ", battuta avanzata");
	if (mSetup.tempo)
		o << T(", rising tempo", ", tempo crescente");
	o << "\n";
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const Player& pl = mSetup.player[p];
		o << (p == LEFT_PLAYER ? T("left: ", "sinistra: ") : T("right: ", "destra: ")) << who(p);
		if (pl.bot)
			o << " (bot " << pl.script << ", skill " << pl.skill << ")";
		else
			o << T(" (human)", " (umano)");
		if (!pl.powers.empty() && mSetup.abilities)
		{
			o << " - ";
			for (std::size_t i = 0; i < pl.powers.size(); ++i)
				o << (i ? ", " : "") << powerName(pl.powers[i], it);
		}
		o << "\n";
	}

	for (const Entry& e : mEntries)
	{
		const std::string w = who(e.side);
		const std::string at = clock(e.t) + "  ";
		switch (e.kind)
		{
			case Kind::SERVE:
				o << "\n" << T("rally ", "scambio ") << e.n << " (" << e.scoreL << " : " << e.scoreR << ") - ";
				if (e.side == LEFT_PLAYER || e.side == RIGHT_PLAYER)
					o << w << T(" serves", " batte") << "\n";
				else
					o << T("first serve", "prima battuta") << "\n";
				break;
			case Kind::LOCK:
				if (e.what == "underhand")
				{
					o << at << w << T(": underhand serve", ": battuta dal basso") << "\n";
					break;
				}
				o << at << w << T(": serve power ", ": potenza battuta ") << (int)std::lround(e.value * 100) << "%";
				if (e.what != "normal")
					o << " (" << (e.what == "float" ? T("perfect float", "float perfetta") : T("perfect spike", "spike perfetta")) << ")";
				o << "\n";
				break;
			case Kind::TOSS:
				break;
			case Kind::SERVE_HIT:
				o << at << w << (e.air ? T(" serves jumping", " batte in salto") : T(" serves from the ground", " batte da terra"));
				if (e.what == "skyball")
					o << T(" - skyball!", " - skyball!");
				o << T(", ball speed ", ", velocita palla ") << num(e.vel.length()) << "\n";
				break;
			case Kind::FAULT:
				o << at << w << T(": service fault", ": fallo di battuta") << "\n";
				break;
			case Kind::TOUCH:
			{
				static const char* KINDS[][3] = {
					{"power", "POWER HIT", "COLPO POTENTE"}, {"back", "touch backwards", "tocco all'indietro"},
					{"block", "block at the net", "muro a rete"}, {"smash", "smash", "schiacciata"},
					{"dig", "dig", "bagher"}, {"set", "set", "alzata"}, {"reception", "reception", "ricezione"},
					{"pass", "pass", "passaggio"}};
				std::string kind = e.what;
				for (const auto& k : KINDS)
					if (e.what == k[0])
						kind = it ? k[2] : k[1];
				o << at << w << (e.clone ? T(" (shadow)", " (ombra)") : "") << T(": touch ", ": tocco ") << e.n << ", " << kind;
				if (e.air)
					o << T(", in the air (", ", in aria (") << (int)e.value << " px)";
				o << T(", ball x ", ", palla x ") << (int)e.ball.x << "\n";
				break;
			}
			case Kind::NET:
				o << at << T("the ball hits the net", "la palla tocca la rete") << (e.what == "top" ? T(" (top)", " (nastro)") : "") << "\n";
				break;
			case Kind::WALL:
				o << at << T("the ball bounces off the ", "la palla rimbalza sul muro ")
				  << (e.side == LEFT_PLAYER ? T("left wall", "sinistro") : T("right wall", "destro")) << "\n";
				break;
			case Kind::POWER:
				o << at << w << T(" uses ", " usa ") << powerName(e.ability, it);
				if (!e.what.empty())
					o << " (" << (it ? itWords(e.what) : e.what) << ")";
				o << "\n";
				break;
			case Kind::POWER_FX:
			{
				o << at << w << ", " << powerName(e.ability, it) << ": ";
				if (e.what == "fired")
					o << T("fired, ball speed ", "parte, velocita palla ") << num(e.vel.length()) << T(", height ", ", altezza ") << (int)e.value << " px";
				else if (e.what == "kept")
					o << T("not this touch, still armed", "non su questo tocco, resta pronta");
				else if (e.what == "saved")
					o << T("point saved!", "punto salvato!");
				else if (e.what == "burst")
					o << T("an orb burst and sent the ball back", "una sfera e' esplosa e ha rimandato la palla");
				else if (e.what == "blocked")
					o << T("the wall sent the ball back", "il muro ha rimandato la palla");
				else if (e.what == "heavy")
					o << T("the ball is heavy for the opponent", "la palla e' pesante per l'avversario");
				else if (e.what == "super smash")
					o << T("SUPER SMASH, ball speed ", "SUPER SCHIACCIATA, velocita palla ") << num(e.vel.length());
				else if (e.what == "ninja set")
					o << T("the shadow sets: super smash ready", "l'ombra alza: super schiacciata pronta");
				else
					o << e.what;
				if (!e.detail.empty())
					o << " (" << (it ? itWords(e.detail) : e.detail) << ")";
				o << "\n";
				break;
			}
			case Kind::POWER_END:
				if (e.what == "time")
					o << at << w << ", " << powerName(e.ability, it) << T(": over", ": finito") << "\n";
				break;
			case Kind::POINT:
			{
				const PlayerSide winner = e.side == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
				o << at;
				if (e.what == "ball down")
					o << T("ball down in the ", "palla a terra nel campo ")
					  << (e.detail == "left" ? T("left half", "sinistro") : T("right half", "destro"))
					  << T(" at x ", " a x ") << (int)e.ball.x;
				else if (e.what == "service fault")
					o << T("service fault", "fallo di battuta");
				else if (e.what == "too many touches")
					o << who(e.side) << T(" touched the ball too many times", " ha toccato la palla troppe volte");
				else
					o << e.what;
				o << ": " << T("rally to ", "scambio a ") << who(winner) << " - " << e.scoreL << " : " << e.scoreR
				  << " (" << (int)e.value << T(" touches, ", " tocchi, ") << num(e.n / 75.f) << " s)\n";
				break;
			}
			case Kind::NOTE:
				o << at << (it ? itWords(e.what) : e.what) << "\n";
				break;
		}
	}
	o << "\n" << (mCompleted ? T("final: ", "finale: ") : T("left before the end: ", "lasciata prima della fine: ")) << title() << "\n";
	if (!setLine.empty())
		o << T("set scores: ", "punteggi dei set: ") << setLine << "\n";
	o << T("powers used ", "poteri usati ") << mPowersUsed[0] << " - " << mPowersUsed[1]
	  << T(", touches ", ", tocchi ") << mTouches[0] << " - " << mTouches[1]
	  << T(", longest rally ", ", scambio piu lungo ") << mLongestRally << T(" touches", " tocchi") << "\n";
	return o.str();
}
