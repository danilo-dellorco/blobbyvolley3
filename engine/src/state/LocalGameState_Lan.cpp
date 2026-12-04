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

namespace
{
	constexpr unsigned LAN_WAIT_SHOW_MS = 400;   // "waiting for ..." after so long without the other's steps
}

LocalGameState* LocalGameState::lan(std::shared_ptr<LanSession> session
#ifdef BLOBBY_CHEATS
                                    , bool botTest
#endif
                                    )
{
	LocalGameState* s = new LocalGameState(-1);
	s->mLan = std::move(session);
	s->mLanSide = s->mLan->localSide();
#ifdef BLOBBY_CHEATS
	s->mLanBotTest = botTest;
#endif
	return s;
}

void LocalGameState::applyLanConfig(UserConfig& config, int& scoreToWin)
{
	const LanSettings& c = mLan->settings();
	config.setBool("left_player_human", true);
	config.setBool("right_player_human", true);
	config.setString("rules", c.rules);
	config.setInteger("gamefps", c.gameFps);
	config.setBool(Abilities::CONFIG_ENABLED, c.abilities);
	config.setBool(Abilities::CONFIG_DRAFT, c.draft);
	config.setInteger(Abilities::CONFIG_COOLDOWN, c.cooldown);
	config.setBool(Serve::CONFIG, c.serveBeta);
	config.setBool(Abilities::CONFIG_TEMPO, c.tempo);
	config.setBool(Serve::CONFIG_HIDE_OPPONENT, c.hideOpponentServe || config.getBool(Serve::CONFIG_HIDE_OPPONENT, false));
	scoreToWin = std::max(1, c.points);
	mSetsToWin = setsToWinOf(c.sets);
	// the host on the left, the guest on the right, each with its own blob
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const LanPlayer& p = side == mLanSide ? mLan->me() : mLan->remote();
		const std::string prefix = side == LEFT_PLAYER ? "left" : "right";
		const Color col(p.color);
		config.setString(prefix + "_player_name", p.name);
		config.setInteger(prefix + "_blobby_color_r", col.r);
		config.setInteger(prefix + "_blobby_color_g", col.g);
		config.setInteger(prefix + "_blobby_color_b", col.b);
		config.setBool(prefix + "_blobby_oscillate", p.oscillate);
		getApp().getRenderManager().setBlobParts(side, p.parts);
	}
}

void LocalGameState::playStep()
{
	getInputMgr().padGameplay();   // a pad plays now, it is no menu pointer
	rememberDrawState();
	mRecorder->record(mMatch->getState());
	mMatch->step();
	afterStep();
	presentGame();   // sounds and blood of this step
	lessonStep();

	// (best of three: a set that does not decide the match starts the next one)
	if (mMatch->winningPlayer() != NO_PLAYER && !nextSet())
	{
		finishMatch();
		mRecorder->record(mMatch->getState());
		mRecorder->finalize( mMatch->getScore(LEFT_PLAYER), mMatch->getScore(RIGHT_PLAYER) );
		// the last point in slow motion, its replay, the winner
		if (mFinalCineOn)
			startFinal();
		else
		{
			mWinner = true;
			mWinStart = std::max(1u, (unsigned)SDL_GetTicks());
		}
	}
	else
		checkEmperorAwakening();
}

void LocalGameState::lanMakeStep()
{
	getInputMgr().padGameplay();
#ifdef BLOBBY_CHEATS
	if (mLanBotDevice)
	{
		// already in mLanSide's own frame: no touch, no mirroring to undo
		PlayerInputAbs input = mLanBotDevice->updateInput();
		mLanLastOwn = LanSession::Step::from(input, mLanPower);
		if (mLan->role() == LanSession::Role::GUEST)
			mLan->sendClientInput(mLanLastOwn, mLanPower);
		mLanPower = 0;
		return;
	}
#endif
	PlayerInputAbs input = mLanDevice->updateInput();
	if (mLanMirror)
	{
		// the device works on the side the player sees; the match has it on the other
		const LanSession::Step seen = LanSession::Step::from(input, 0);
		if (seen.target >= 0)
			getInputMgr().setMouseMarker((int)(RIGHT_PLANE - seen.target));   // drawn in the scene, flipped back
		input.swapSides();
	}
	mLanLastOwn = LanSession::Step::from(input, mLanPower);
	if (mLan->role() == LanSession::Role::GUEST)
		mLan->sendClientInput(mLanLastOwn, mLanPower);
	mLanPower = 0;
}

void LocalGameState::takeSets(const LanSession::Snapshot& snap)
{
	// the host decides the sets; here only the count and the banner of a new one
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		if (snap.sets[side] > mSets[side])
		{
			// its score: the snapshot keeps it on the deciding set, else the score
			// starts again there and the set is the last one seen plus the winning point
			if (snap.state.getScore(side) > mMatch->getScore(side))
				recordSet(snap.state.getScore(LEFT_PLAYER), snap.state.getScore(RIGHT_PLAYER));
			else
				recordSet(mMatch->getScore(LEFT_PLAYER) + (side == LEFT_PLAYER),
				          mMatch->getScore(RIGHT_PLAYER) + (side == RIGHT_PLAYER));
			mSetWinner = side;
			mSetBanner = std::max(1u, (unsigned)SDL_GetTicks());
			// a set that does not decide the match: its break, as on the host
			// (started once this step is shown, lanSteps)
			if (mSetsToWin > 0 && snap.sets[side] < mSetsToWin)
				mLanSetBreakPending = true;
		}
	mSets[LEFT_PLAYER] = snap.sets[LEFT_PLAYER];
	mSets[RIGHT_PLAYER] = snap.sets[RIGHT_PLAYER];
}

void LocalGameState::lanSteps()
{
	const bool isHost = mLan->role() == LanSession::Role::HOST;

	if (isHost)
	{
		// --- HOST: Authoritative Simulation Server ---
		mDrawFractionOverride = -1.f;
		const int ticks = SpeedController::getMainInstance()->takeSteps();
		const int before = mLanStep;
		mLanStatTicks += ticks;

		for (int i = 0; i < ticks && !mWinner && !finalRunning() && !setBreakRunning(); ++i)
		{
			// Sample Host's own input for this tick
			lanMakeStep();

			const LanSession::Step own = mLanLastOwn;
			const LanSession::Step remote = mLan->latestRemoteStep();

			const LanSession::Step& left = mLanSide == LEFT_PLAYER ? own : remote;
			const LanSession::Step& right = mLanSide == LEFT_PLAYER ? remote : own;

			if (left.power && (mLanSide == LEFT_PLAYER || mLan->hasNewRemotePower()))
			{
				lanPower(LEFT_PLAYER, left.power);
				if (mLanSide != LEFT_PLAYER)
					mLan->consumeRemotePower(mLan->latestRemotePowerSeq());
			}
			if (right.power && (mLanSide == RIGHT_PLAYER || mLan->hasNewRemotePower()))
			{
				lanPower(RIGHT_PLAYER, right.power);
				if (mLanSide != RIGHT_PLAYER)
					mLan->consumeRemotePower(mLan->latestRemotePowerSeq());
			}

			// the moves only: the power taps were played just above (lanPower).
			// Left in, DuelMatch::step played them again: the underhand serve
			// switched back at once (and the remote one, kept in the last step
			// received, switched on and off every step)
			LanSession::Step leftMove = left, rightMove = right;
			leftMove.power = rightMove.power = 0;
			mLanInput[LEFT_PLAYER]->set(leftMove.input());
			mLanInput[RIGHT_PLAYER]->set(rightMove.input());

			playStep();

			// Broadcast authoritative state snapshot to the guest
			mLan->sendSnapshot(mLanStep, mMatch->getState(), mMatch->getEvents(), mSets);

			++mLanStep;
		}

		++mLanStatFrames;
		mLanStatPlayed += mLanStep - before;
	}
	else
	{
		// --- GUEST: Authoritative Snapshot Consumer with Monotonic Display-Rate Interpolation ---
		// Sample and send fresh local input command to host every frame
		lanMakeStep();

		Uint64 now = SDL_GetPerformanceCounter();
		Uint64 freq = SDL_GetPerformanceFrequency();
		if (mInterpLastPerf == 0)
			mInterpLastPerf = now;
		float dt = (float)(now - mInterpLastPerf) / (float)freq;
		mInterpLastPerf = now;
		if (dt > 0.1f) dt = 0.1f;
		if (dt < 0.0f) dt = 0.0f;

		SpeedController* speed = SpeedController::getMainInstance();
		float gameFps = speed ? speed->getGameSpeed() : 75.0f;
		if (gameFps <= 0.f) gameFps = 75.0f;

		// Initialize starting snapshot state if needed
		if (!mSnapNextState)
		{
			LanSession::Snapshot firstSnap;
			if (mLan->takeSnapshot(firstSnap))
			{
				takeSets(firstSnap);
				mSnapPrevState.reset(new DuelMatchState(firstSnap.state));
				mSnapNextState.reset(new DuelMatchState(firstSnap.state));
				if (!mDrawPrev)
					mDrawPrev.reset(new DuelMatchState(firstSnap.state));
				*mDrawPrev = firstSnap.state;
				mMatch->setState(firstSnap.state);
				mLanStep = firstSnap.step;
				mInterpAlpha = 1.0f;
				mLanWait = 0;
			}
			else
			{
				mDrawFractionOverride = -1.f;
				if (!mLanWait)
					mLanWait = std::max(1u, (unsigned)SDL_GetTicks());
				return;
			}
		}

		// Buffer pacing: target buffer is 1 snapshot (~13ms headroom against UDP packet jitter)
		// If queue is larger, gently speed up playback to reduce latency.
		// If queue has 0 snapshots, gently slow down playback to bridge UDP jitter.
		const int queued = mLan->snapshotCount();
		float speedPace = 1.0f;
		if (queued > 4)
		{
			// Backlog from burst/WiFi hiccup: fast-forward to latest 3
			while (mLan->snapshotCount() > 3)
			{
				LanSession::Snapshot dropSnap;
				if (mLan->takeSnapshot(dropSnap))
				{
					takeSets(dropSnap);
					*mSnapPrevState = *mSnapNextState;
					*mSnapNextState = dropSnap.state;
					mLanStep = dropSnap.step;
					mMatch->setState(dropSnap.state);
					for (const auto& ev : dropSnap.events)
						mMatch->trigger(ev);
					if (mLanSetBreakPending)
						break;   // the set's end: its break below
				}
				else break;
			}
			speedPace = 1.25f;
			if (mLanSetBreakPending)
			{
				// the set ended in the skipped backlog: its break now (the host waits)
				mLanSetBreakPending = false;
				*mSnapPrevState = *mSnapNextState;
				mInterpAlpha = 1.0f;
				startSetBreak();
				return;
			}
		}
		else if (queued >= 2)
		{
			speedPace = 1.08f;
		}
		else if (queued == 0)
		{
			speedPace = 0.92f;
		}

		// Advance monotonic interpolation alpha
		mInterpAlpha += dt * gameFps * speedPace;

		bool received = false;
		while (mInterpAlpha >= 1.0f)
		{
			LanSession::Snapshot nextSnap;
			if (mLan->takeSnapshot(nextSnap))
			{
				takeSets(nextSnap);
				received = true;
				*mSnapPrevState = *mSnapNextState;
				*mSnapNextState = nextSnap.state;
				mLanStep = nextSnap.step;
				mInterpAlpha -= 1.0f;
				++mLanStatPlayed;

				// Synchronize match logic & physics state with authoritative snapshot
				mMatch->setState(nextSnap.state);

				// Trigger any events that occurred on this step (audio/haptics/effects)
				for (const auto& ev : nextSnap.events)
					mMatch->trigger(ev);
				mMatch->updateEvents();
				afterStep();
				presentGame();

				if (mLanSetBreakPending)
				{
					// the host's set ended here: the same break (the host waits too)
					mLanSetBreakPending = false;
					startSetBreak();
					mInterpAlpha = 1.0f;
					break;
				}
				if (mMatch->winningPlayer() != NO_PLAYER)
				{
					finishMatch();
					if (mFinalCineOn)
						startFinal();
					else
					{
						mWinner = true;
						mWinStart = std::max(1u, (unsigned)SDL_GetTicks());
					}
				}
			}
			else
			{
				// Starvation: no new snapshot available yet.
				// Clamp to 1.0f so we hold smoothly at the newest known state without overshooting or snapping backwards.
				mInterpAlpha = 1.0f;
				break;
			}
		}

		if (mSnapPrevState && mSnapNextState)
		{
			if (!mDrawPrev)
				mDrawPrev.reset(new DuelMatchState(*mSnapPrevState));
			*mDrawPrev = *mSnapPrevState;
			mMatch->setState(*mSnapNextState);
			mDrawFractionOverride = std::max(0.0f, std::min(1.0f, mInterpAlpha));
		}

		if (received || queued > 0)
			mLanWait = 0;
		else if (!mLanWait)
			mLanWait = std::max(1u, (unsigned)SDL_GetTicks());

		++mLanStatFrames;
	}

	if (!mLanStatStart)
		mLanStatStart = std::max(1u, (unsigned)SDL_GetTicks());
	else if (SDL_GetTicks() - mLanStatStart >= 1000)
		lanStatLine();
}

void LocalGameState::lanStatLine()
{
	const unsigned now = SDL_GetTicks();
	const float sec = mLanStatStart ? std::max(0.001f, (now - mLanStatStart) / 1000.f) : 1.f;
	const bool isHost = mLan->role() == LanSession::Role::HOST;
	LanLog::log(isHost ? "HOST " : "GUEST ", "step ", mLanStep, ": played ",
	            (int)std::lround(mLanStatPlayed / sec), "/s (clock ",
	            (int)std::lround(mLanStatTicks / sec), "), frames ", mLanStatFrames,
	            ", rtt ", mLan->roundTrip(), " peak ", mLan->roundTripPeak(),
	            ", packets in ", mLan->packetsIn(), " out ", mLan->packetsOut(),
	            ", score ", mMatch->getScore(LEFT_PLAYER), ":", mMatch->getScore(RIGHT_PLAYER),
	            mMatch->isPaused() ? ", paused" : "");
	mLanStatStart = now;
	mLanStatFrames = mLanStatWaits = mLanStatPlayed = mLanStatExtra = mLanStatTicks = mLanStatWaitMs = 0;
	if (++mLanSaveCounter >= 5)
	{
		mLanSaveCounter = 0;
		LanLog::save();
	}
}

bool LocalGameState::lanGone()
{
	if (mLan->status() == LanSession::Status::READY || mWinner || finalRunning())
		return false;   // (the winner card says it in its own way)
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	presentGameUI();
	g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.7f);
	ui::title(g, tm.translate("LAN match"));
	const std::string why = mLan->error().empty() ? "the opponent left the match" : mLan->error();
	g.doText(GEN_ID, Vector2(400, 250), tm.translate(why), TF_ALIGN_CENTER | TF_HIGHLIGHT);
#if defined(BLOBBY_CHEATS) || !defined(NDEBUG)
	if (ui::button(g, Vector2(260, 400), g.textMgr().translate("send report"), false, 240))
		MatchHistory::share("Blobby Volley 3 LAN report", LanLog::report());
	if (ui::button(g, Vector2(540, 400), g.getText(TextManager::LBL_OK), true, 240) || is_exiting())
		switchState(exitState());
#else
	if (ui::button(g, Vector2(400, 400), g.getText(TextManager::LBL_OK), true, 240) || is_exiting())
		switchState(exitState());
#endif
	g.doCursor();
	return true;
}

void LocalGameState::lanStatus()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	if (mLanWait && SDL_GetTicks() - mLanWait > LAN_WAIT_SHOW_MS)
	{
		const Vector2 c(400, 150);
		g.doOverlay(GEN_ID, c - Vector2(170, 20), c + Vector2(170, 20), Color(0, 0, 0), 0.55f);
		g.doText(GEN_ID, c - Vector2(0, 11), tm.translate("waiting for") + " " + mLan->remote().name + "...",
		         TF_ALIGN_CENTER | TF_SMALL_FONT);
	}
}

bool LocalGameState::pauseFree() const
{
	if (!mLan)
		return true;
	// between rallies, or the ball still in the server's hands
	if (!mMatch->getBallActive() || mMatch->getBallDown())
		return true;
	return mMatch->servePhase() == Serve::HOLD;
}

void LocalGameState::requestPause()
{
	if (pauseFree())
	{
		setPaused(true);
		return;
	}
	if (!mPauseAsked)
	{
		mPauseAsked = true;
		mPauseDeclined = 0;
		mLan->sendPauseAsk(true);
	}
}

void LocalGameState::drawPauseAsk()
{
	IMGUI& g = getIMGUI();
	const unsigned now = SDL_GetTicks();
	if (mPauseAsked)
	{
		// asked here: it comes before the next serve, or when the other accepts
		const Vector2 c(400, 140);
		g.doOverlay(GEN_ID, c - Vector2(230, 26), c + Vector2(230, 26), Color(10, 10, 24), 0.8f);
		g.doText(GEN_ID, c - Vector2(0, 20), g.textMgr().translate("pause asked"), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		g.doText(GEN_ID, c + Vector2(0, 2), g.textMgr().translate("before the next serve, or when the other player accepts"),
		         TF_ALIGN_CENTER | TF_SMALL_FONT);
		if (g.doClickArea(GEN_ID, c - Vector2(230, 26), c + Vector2(230, 26)))
		{
			mPauseAsked = false;   // a tap on it withdraws it
			mLan->sendPauseAsk(false);
		}
	}
	else if (mPauseDeclined && now - mPauseDeclined < 2200)
	{
		const Vector2 c(400, 140);
		g.doOverlay(GEN_ID, c - Vector2(200, 16), c + Vector2(200, 16), Color(10, 10, 24), 0.75f);
		g.doText(GEN_ID, c - Vector2(0, 7), mLan->remote().name + " " + g.textMgr().translate("plays on: pause at the next serve"),
		         TF_ALIGN_CENTER | TF_SMALL_FONT);
	}
	if (mRemoteAsksPause)
	{
		// the other player asks: accept (both stop now) or play on
		const Vector2 c(400, 150);
		g.doOverlay(GEN_ID, c - Vector2(250, 48), c + Vector2(250, 48), Color(10, 10, 24), 0.85f);
		g.doOverlay(GEN_ID, c - Vector2(250, 48), Vector2(c.x + 250, c.y - 45), ui::ACCENT, 1.f);
		g.doText(GEN_ID, c - Vector2(0, 40), mLan->remote().name + " " + g.textMgr().translate("asks for a pause"),
		         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		if (ui::button(g, c + Vector2(-115, 16), g.textMgr().translate("accept"), true, 200))
		{
			setPaused(true);
			getInputMgr().suppressTouchUntilRelease();
			return;
		}
		if (ui::button(g, c + Vector2(115, 16), g.textMgr().translate("play on"), false, 200))
		{
			mRemoteAsksPause = false;
			mLan->sendPauseAsk(false);
			getInputMgr().suppressTouchUntilRelease();
		}
	}
}

void LocalGameState::setPaused(bool paused)
{
	mPauseAsked = mRemoteAsksPause = false;
	if (paused && !mMatch->isPaused())
		mMatch->pause();
	else if (!paused && mMatch->isPaused())
		mMatch->unpause();
	if (mLan)
	{
		mLan->sendPause(paused);
		mLanRemotePause = false;
	}
}

void LocalGameState::lanPower(PlayerSide side, uint8_t power)
{
	// the advanced serve: the server's power button switches the underhand serve
	if (mMatch->servePhase() == Serve::HOLD && mMatch->server() == side)
		mMatch->toggleServeUnder(side);
	else
		useAbility(side, power - 1);
}

void LocalGameState::tapPower(PlayerSide side, int slot)
{
	if (!mLan)
	{
		useAbility(side, slot);
		return;
	}
	// with the next own step: it fires in the same step on both phones
	if (side == mLanSide)
		mLanPower = (uint8_t)(slot + 1);
}

/* ---------------------------------------------------------------------------
   Quick chat (QuickChat.h): the bubbles over the blobs, the button with its
   picker, the bots' reactions, the LAN messages. Only looks: the match is not
   touched. Not in the cinematics; replays never get here (stepWatch).
   ------------------------------------------------------------------------- */
void LocalGameState::stepQuickChat()
{
	MatchChat::Frame f;
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		f.score[side] = mMatch->getScore(side);
		f.powers[side] = mStats.powers[side];
		// over the head (blobs grow around the feet)
		const Vector2 p = blobPos(side);
		Vector2 head(p.x, p.y + BLOBBY_HEIGHT / 2 - BLOBBY_HEIGHT * mMatch->blobSize(side) - 8.f);
		if (mWinZoom)
		{
			// the camera closes on the winner (applyGameCamera): the gui is not zoomed
			const PlayerSide w = mMatch->winningPlayer();
			const float k = smooth((SDL_GetTicks() - mWinStart) / 1400.f);
			const float zoom = 1.f + 0.8f * k;
			const Vector2 target(w == LEFT_PLAYER || w == RIGHT_PLAYER ? blobPos(w).x : 400.f, 600.f - 300.f / 1.8f);
			const Vector2 centre = Vector2(400, 300) + (target - Vector2(400, 300)).scale(k);
			head = Vector2(400, 300) + (head - centre).scale(zoom);
		}
		f.head[side] = head;
	}
	f.rally = mRally;
	f.winner = mWinner ? mMatch->winningPlayer() : NO_PLAYER;
	f.quiet = awakening() || defeatRunning() || finalRunning();
	f.hud = !mMatch->isPaused() && !mWinner && !mSaveReplay && mErrorMessage.empty() && !awakening();
	mChat.step(getIMGUI(), getInputMgr(), f);
}

/* ---------------------------------------------------------------------------
   The tutorial (Tutorial.h): the Coach counts the task after every step; done,
   the lesson is learned (saved at once) and a card offers the next one.
   ------------------------------------------------------------------------- */
