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
#include "MatchHud.h"

using namespace LocalGameInternal;

void LocalGameState::checkEmperorAwakening()
{
	// only the story's own final: the ng+ and the ng++ emperor are friends, they do not transform
	if (mStory < 0 || Story::replay() || !Story::isFinal(mStory) || mEmperorAwake || mPlusFinal)
		return;
	const int half = (Story::matches().at(mStory).points + 1) / 2;
	if (mMatch->getScore(LEFT_PLAYER) < half)
		return;
	mEmperorAwake = true;
	mEmperorPowerReveal = 0;
	startCinePhase(CINE_DARKEN);
	playSound("sounds/metal.wav", 0.5f);
	Haptics::vibrate(Haptics::Event::POINT);
}

bool LocalGameState::nextSet()
{
	const PlayerSide w = mMatch->winningPlayer();
	if (mSetsToWin <= 0 || w == NO_PLAYER)
		return false;
	++mSets[w];
	recordSet(mMatch->getScore(LEFT_PLAYER), mMatch->getScore(RIGHT_PLAYER));
	if (mSets[w] >= mSetsToWin)
		return false;   // the match is won
	mLog.note(*mMatch, "set " + std::to_string(mSets[LEFT_PLAYER] + mSets[RIGHT_PLAYER]) + " to the " +
	                   (w == LEFT_PLAYER ? "left" : "right") + " player, " + std::to_string(mMatch->getScore(LEFT_PLAYER)) +
	                   ":" + std::to_string(mMatch->getScore(RIGHT_PLAYER)) + "; the score starts again");
	// the next set from 0:0 (this also takes the winner back, GameLogic)
	mMatch->setScore(0, 0);
	applySetPoints();
	mPrevScore[LEFT_PLAYER] = mPrevScore[RIGHT_PLAYER] = 0;
	mScoreSum = 0;
	mSetWinner = w;
	mSetBanner = std::max(1u, (unsigned)SDL_GetTicks());
	playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
	startSetBreak();
	return true;
}

void LocalGameState::applySetPoints()
{
	if (mSetsToWin <= 0 || !fixedOpponent())
		return;
	const Story::Match& m = opponent();
	const bool deciding = mSets[LEFT_PLAYER] == mSetsToWin - 1 && mSets[RIGHT_PLAYER] == mSetsToWin - 1;
	const int points = deciding && m.decidingPoints > 0 ? m.decidingPoints : m.points;
	if (mMatch->getScoreToWin() != points)
	{
		mMatch->setScoreToWin(points);
		if (deciding)
			mLog.note(*mMatch, "the deciding set: " + std::to_string(points) + " points");
	}
}

namespace
{
	enum SetBreak { SET_BREAK_NONE, SET_BREAK_SLOWMO, SET_BREAK_REPLAY, SET_BREAK_CARD };
	constexpr unsigned SET_SLOWMO_MS = 1350;    // pause / slow-mo at the winning impact
	constexpr float SET_SLOWMO_SPEED = 0.22f;
	constexpr int SET_REPLAY_FRAMES = 175;      // last ~2.3 s of the deciding rally
	constexpr float SET_REPLAY_SPEED = 0.78f;   // slightly slower than live for readability
	constexpr unsigned SET_CARD_MS = 2600;
}

void LocalGameState::startSetBreak()
{
	// a cinematic of the story owns the screen. A LAN match has it too, on
	// both phones (the host stops simulating meanwhile, the guest stops taking
	// its snapshots): the deciding moment is held still instead of played on
	// in slow motion (that would run the match ahead of the other phone), and
	// nothing skips it (both phones take the same time)
	if (mWatch || awakening() || !mFinalCineOn)
		return;
	mSetReplay.clear();
	mSetBreak = SET_BREAK_SLOWMO;
	const unsigned now = std::max(1u, (unsigned)SDL_GetTicks());
	mSetBreakStart = mSetBreakTicks = now;
	mSlowAcc = 0.f;
	mSlowFrozen = mLan != nullptr;
	mSlowPrev = captureFrame();
	mSetBanner = 0;   // the card says it
	getApp().getSoundManager().setMusicSpeed(0.75f);
	getInputMgr().suppressTouchUntilRelease();
}

void LocalGameState::stepSetBreak()
{
	IMGUI& g = getIMGUI();
	RenderManager& rm = getApp().getRenderManager();
	const unsigned now = SDL_GetTicks();
	const float dt = std::min(0.1f, (now - mSetBreakTicks) / 1000.f);
	mSetBreakTicks = now;
	const float since = (now - mSetBreakStart) / 1000.f;
	const float ms = since * 1000.f;
	const bool tap = !mLan && (g.doClickArea(GEN_ID, Vector2(-200, 0), Vector2(1000, 600)) ||
	                           getInputMgr().gamepad().pressed(Gamepad::PAUSE));

	if (mSetBreak == SET_BREAK_SLOWMO)
	{
		const int steps = SpeedController::getMainInstance()->takeSteps();
		mSlowAcc += steps * SET_SLOWMO_SPEED;
		while (mSlowAcc >= 1.f && !mSlowFrozen)
		{
			mSlowAcc -= 1.f;
			const CineFrame before = captureFrame();
			mMatch->step();
			bool reset = false;
			for (const MatchEvent& e : mMatch->getEvents())
				reset = reset || e.event == MatchEvent::RESET_BALL;
			if (reset)
			{
				mSlowFrozen = true;
				mSlowPrev = before;
				break;
			}
			presentGame();
			mSlowPrev = before;
			serveEvents();
			impactStep();
			recordRally();
		}
		const CineFrame cur = mSlowFrozen ? mSlowPrev : captureFrame();
		const float t = mSlowFrozen ? 0.f : std::min(1.f, mSlowAcc);
		const Vector2 ball = drawFrame(mSlowPrev, cur, t).ball;
		const float p = smooth(ms / float(SET_SLOWMO_MS));
		const float zoom = 1.f + 0.55f * p;
		Vector2 c = Vector2(400, 300) + (ball - Vector2(400, 300)).scale(p);
		c.y = std::min(c.y, 600.f - 300.f / zoom);
		rm.applyCamera(c + shakeOffset(), zoom);
		const float barH = 38.f * smooth(ms / 340.f);
		g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, barH), Color(0, 0, 0), 0.92f);
		g.doOverlay(GEN_ID, Vector2(-200, 600.f - barH), Vector2(1000, 600), Color(0, 0, 0), 0.92f);
		if (ms < 240.f)
			g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, 600), Color(255, 255, 255), 0.35f * (1.f - ms / 240.f));

		if (tap && since > 0.55f)
		{
			getApp().getSoundManager().setMusicSpeed(1.0f);
			mSetBreak = SET_BREAK_CARD;
			mSetBreakStart = std::max(1u, now);
			return;
		}
		if (ms >= SET_SLOWMO_MS)
		{
			getApp().getSoundManager().setMusicSpeed(1.0f);
			mSetReplay.clear();
			const int n = (int)mRallyFrames.size();
			for (int i = std::max(0, n - SET_REPLAY_FRAMES); i < n; ++i)
				mSetReplay.push_back(mRallyFrames[i]);
			if (mSetReplay.size() >= 12)
			{
				mSetBreak = SET_BREAK_REPLAY;
				mSetBreakStart = std::max(1u, now);
				mReplayPos = 0.f;
				mCamTicks = 0;
				mCamPos = mSetReplay[0].state.getBallPosition();
				playSound(SND_ABILITY, 0.35f);
			}
			else
			{
				mSetBreak = SET_BREAK_CARD;
				mSetBreakStart = std::max(1u, now);
			}
		}
		return;
	}

	if (mSetBreak == SET_BREAK_REPLAY)
	{
		const int last = (int)mSetReplay.size() - 1;
		// slow down further near the deciding impact at the end of the rally
		const float tail = float(last) - mReplayPos;
		const float speed = 75.f * (tail < 38.f ? 0.38f : SET_REPLAY_SPEED);
		const int before = (int)mReplayPos;
		mReplayPos += dt * speed;
		const int reached = std::min(last, (int)mReplayPos);
		for (int f = before + 1; f <= reached; ++f)
			fireStepFx(mSetReplay[f].fx);
		const int i = std::max(0, std::min(last, (int)mReplayPos));
		const int j = std::min(last, i + 1);
		const float t = std::max(0.f, std::min(1.f, mReplayPos - i));
		const Vector2 ball = drawFrame(mSetReplay[i], mSetReplay[j], t).ball;
		const float zoom = 1.32f;
		rm.applyCamera(cameraFollow(ball, zoom) + shakeOffset(), zoom);
		// warm film tint and quick cut-in fade
		g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, 600), Color(255, 190, 110), 0.06f);
		if (ms < 180.f)
			g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, 600), Color(0, 0, 0), 1.f - ms / 180.f);
		// "replay": a red dot and the word, letterbox bars
		g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, 38), Color(0, 0, 0), 0.92f);
		g.doOverlay(GEN_ID, Vector2(-200, 562), Vector2(1000, 600), Color(0, 0, 0), 0.92f);
		g.doOverlay(GEN_ID, Vector2(18, 48), Vector2(168, 82), Color(0, 0, 0), 0.55f);
		if (std::fmod(since, 0.8f) < 0.5f)
			g.doOverlay(GEN_ID, Vector2(28, 59), Vector2(40, 71), Color(232, 40, 40), 1.f);
		g.doText(GEN_ID, Vector2(50, 54), g.textMgr().translate("replay"), TF_SMALL_FONT | TF_HIGHLIGHT);
		if (mReplayPos >= last || (tap && since > 0.45f))
		{
			mSetBreak = SET_BREAK_CARD;
			mSetBreakStart = std::max(1u, now);
			playSound(SoundManager::CHAT, 0.4f);
		}
		return;
	}

	// the card over the waiting field: who took the set, the score of every set
	presentGameUI();
	drawGlows();
	applyGameCamera();
	const float in = smooth(since / 0.25f);
	const float out = std::min(1.f, ((suspendable() ? SET_CARD_MS + 1800.f : SET_CARD_MS) / 1000.f - since) / 0.3f);
	const float k = std::max(0.f, std::min(in, out));
	const int sets = (int)mSetScores.size();
	// the ng++: the short deciding set comes next (applySetPoints)
	const bool deciding = fixedOpponent() && opponent().decidingPoints > 0 && mSetsToWin > 0 &&
	                      mSets[LEFT_PLAYER] == mSetsToWin - 1 && mSets[RIGHT_PLAYER] == mSetsToWin - 1;
	const float h = 118.f + 30.f * sets + (deciding ? 30.f : 0.f);
	// (with the three buttons under it the card goes up: they fit after the fourth set too)
	const float y0 = 300.f - h / 2 - 30.f * (1.f - in) - (suspendable() ? 60.f : 0.f);
	g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.35f * k);
	g.doOverlay(GEN_ID, Vector2(220, y0), Vector2(580, y0 + h), Color(10, 10, 24), 0.9f * k);
	g.doOverlay(GEN_ID, Vector2(220, y0), Vector2(580, y0 + 5), ui::ACCENT, k);
	if (k > 0.2f)
	{
		const std::string winner = mSetWinner != NO_PLAYER ? mMatch->getPlayer(mSetWinner).getName() : "";
		g.doText(GEN_ID, Vector2(400, y0 + 18), g.textMgr().translate("set") + " " + std::to_string(sets) + ": " + winner,
		         TF_ALIGN_CENTER | TF_HIGHLIGHT);
		// one row per set: the names' colours, the winner of each in gold
		float y = y0 + 62.f;
		for (int i = 0; i < sets; ++i)
		{
			const auto& sc = mSetScores[i];
			const bool leftWon = sc.first > sc.second;
			g.doText(GEN_ID, Vector2(250, y), g.textMgr().translate("set") + " " + std::to_string(i + 1), TF_SMALL_FONT);
			g.doText(GEN_ID, Vector2(470, y - 4), std::to_string(sc.first), TF_ALIGN_RIGHT | (leftWon ? TF_HIGHLIGHT : TF_NORMAL));
			g.doText(GEN_ID, Vector2(490, y - 4), ":", TF_ALIGN_CENTER);
			g.doText(GEN_ID, Vector2(510, y - 4), std::to_string(sc.second), leftWon ? TF_NORMAL : TF_HIGHLIGHT);
			y += 30.f;
		}
		g.doText(GEN_ID, Vector2(400, y + 8), g.textMgr().translate("sets") + " " + std::to_string(mSets[LEFT_PLAYER]) +
		         " : " + std::to_string(mSets[RIGHT_PLAYER]), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		if (deciding)
			g.doText(GEN_ID, Vector2(400, y + 38), g.textMgr().translate("deciding set") + ": " +
			         std::to_string(mMatch->getScoreToWin()) + " " + g.getText(TextManager::TR_POINTS),
			         TF_ALIGN_CENTER | TF_SMALL_FONT);
	}
	// the long matches: put it aside here, between the sets
	// the next set first (the main way on), under it the suspend, then the
	// quit (it leaves as the pause menu's does)
	const bool canSuspend = suspendable();
	bool next = false;
	if (canSuspend && k > 0.5f)
	{
		next = ui::button(g, Vector2(400, y0 + h + 34.f), g.textMgr().translate("play next set"), true, 240);
		if (!next && ui::button(g, Vector2(400, y0 + h + 92.f), g.textMgr().translate("suspend match"), false, 240))
		{
			mSetBreak = SET_BREAK_NONE;
			suspendMatch();
			return;
		}
		if (!next && ui::button(g, Vector2(400, y0 + h + 150.f), g.getText(TextManager::PAUSE_QUIT), false, 240))
		{
			mSetBreak = SET_BREAK_NONE;
			mSetReplay.clear();
			switchState(exitState());
			return;
		}
	}
	const float cardMs = canSuspend ? SET_CARD_MS + 1800.f : SET_CARD_MS;   // time to reach the button
	if (next || since * 1000.f >= cardMs || (tap && since > 0.3f))
	{
		mSetBreak = SET_BREAK_NONE;
		mSetReplay.clear();
		getInputMgr().suppressTouchUntilRelease();   // the tap does not move the blob
	}
}

void LocalGameState::recordSet(int left, int right)
{
	mSetScores.emplace_back(left, right);
	mLog.setEnd(left, right);
}

void LocalGameState::drawSets()
{
	if (mSetsToWin <= 0)
		return;
	IMGUI& g = getIMGUI();
	// a pip for every set to win, under the scores
	MatchHud::setPips(g, mSetsToWin, mSets[LEFT_PLAYER], mSets[RIGHT_PLAYER]);
	// who took the set that just ended
	if (mSetWinner != NO_PLAYER)
		MatchHud::setBanner(g, mSetBanner, mSets[LEFT_PLAYER] + mSets[RIGHT_PLAYER], mMatch->getPlayer(mSetWinner).getName());
}

bool LocalGameState::awakening() const
{
	return mCine > CINE_NONE && mCine < CINE_DONE;
}

bool LocalGameState::defeatRunning() const
{
	return mCine > CINE_DONE && mCine < CINE_DEFEAT_DONE;
}

void LocalGameState::startCinePhase(int phase)
{
	mCine = phase;
	mCineStart = std::max(1u, (unsigned)SDL_GetTicks());
	mCineLine = 0;
	mCineLineStart = mCineStart;
	mCineLineDone = false;
}

float LocalGameState::cineProgress() const
{
	const unsigned length = CINE_MS[mCine];
	return length ? std::min(1.f, (SDL_GetTicks() - mCineStart) / float(length)) : 1.f;
}

float LocalGameState::emperorScale() const
{
	if (mCine <= CINE_DARKEN)
		return mMatch->blobSize(RIGHT_PLAYER);
	if (mCine == CINE_TRANSFORM)
		return 1.f + (Abilities::GIANT_SCALE - 1.f) * smooth(cineProgress());
	return Abilities::GIANT_SCALE;
}

void LocalGameState::applyFinalColors()
{
	if (!mEmperorAwake)
		return;
	RenderManager& rm = getApp().getRenderManager();
	// past this point the defeat cinematic (CINE_DEFEAT_*) owns his colour: it
	// sets his true one back once, and nothing here should keep overwriting it
	if (mCine < CINE_DEFEAT_WAVES)
	{
		Color emperor = EMPEROR_AWAKE_RED;
		if (mCine <= CINE_DARKEN)
			emperor = EMPEROR_RED;
		else if (mCine == CINE_TRANSFORM)
			emperor = mix(EMPEROR_RED, EMPEROR_AWAKE_RED, smooth(cineProgress()));
		rm.setBlobColor(RIGHT_PLAYER, emperor);
	}
	// the hero's new colours also move while the match waits
	if (mHeroTransformed)
		rm.setBlobColor(LEFT_PLAYER, mHeroWhite ? Color(255, 255, 255) : rm.getOscillationColor());
}

void LocalGameState::awakenHero()
{
	if (mHeroTransformed)
		return;
	mHeroTransformed = true;
	PlayerIdentity& hero = mMatch->getPlayer(LEFT_PLAYER);
	mHeroOriginalColor = hero.getStaticColor();   // back on a win (revertEmperor)
	if (hero.getOscillating())
	{
		// already a rainbow: the hero turns to pure light
		hero.setOscillating(false);
		hero.setStaticColor(Color(255, 255, 255));
		mHeroWhite = true;
	}
	else
	{
		hero.setOscillating(true);
		mHeroRainbow = true;
	}
	playSound("sounds/power.wav", 1.0f);
	playSound("sounds/save.wav", 0.9f);
	Haptics::vibrate(Haptics::Event::POINT);
}

void LocalGameState::finishCinematic()
{
	mCine = CINE_DONE;
	mLog.note(*mMatch, "the emperor awakens: a giant with five powers, the hero gets the mystery power");
	mMatch->setForcedGiant(RIGHT_PLAYER, true);
	// the evolved emperor plays with five powers; the hero gets the mystery
	// power (a new random one after every recharge)
	AbilityState& ab = mMatch->abilities();
	ab.setEnabled(true);
	ab.setCooldownScale(1.0f);
	// his powers recharge slower (set before setAbilities: it uses the scale)
	ab.setSideCooldownScale(RIGHT_PLAYER, Story::EMPEROR_COOLDOWN_SCALE);
	ab.setAbilities(RIGHT_PLAYER, EMPEROR_POWERS);
	// mighty, at full final boss skill (97)
	if (mRightBot)
		mRightBot->setSkill(Story::EMPEROR_AWAKENED_SKILL);
	mMystery = true;
	mMysteryRevealed = false;
	ab.setAbilities(LEFT_PLAYER, {(Ability)(std::rand() % Abilities::count())});
	getApp().getSoundManager().setMusicSpeed(1.28f);
	getInputMgr().suppressTouchUntilRelease();   // the last tap does not move the blob
}

void LocalGameState::revertEmperor()
{
	// the arena, his look and size, the hero's colour: all back to how they
	// were before he ever transformed. Idempotent (mRulesBackground/
	// mHeroTransformed guard each half) - the natural end of CINE_DEFEAT_REVERT
	// calls this once the flash has covered the cut; a skip mid-cinematic
	// (endFinal) calls it early, to force the same result at once
	RenderManager& rm = getApp().getRenderManager();
	if (mRulesBackground)
	{
		rm.setBackground(std::string("backgrounds/") + Story::FINAL_BACKGROUND);
		mRulesBackground = false;
	}
	const Story::Match& m = Story::matches().at(mStory);
	rm.setBlobParts(RIGHT_PLAYER, Story::parts(m.look, RIGHT_PLAYER));
	rm.setBlobColor(RIGHT_PLAYER, Color(m.look.r, m.look.g, m.look.b));
	mMatch->setForcedGiant(RIGHT_PLAYER, false);
	mTelegraphSlot = -1;
	if (mHeroTransformed)
	{
		PlayerIdentity& hero = mMatch->getPlayer(LEFT_PLAYER);
		hero.setOscillating(false);
		hero.setStaticColor(mHeroOriginalColor);
		rm.setBlobColor(LEFT_PLAYER, mHeroOriginalColor);
		mHeroTransformed = mHeroRainbow = mHeroWhite = false;
	}
}

void LocalGameState::finishEmperorDefeat()
{
	revertEmperor();
	mCine = CINE_DEFEAT_DONE;
	// only now: applyFinalColors()/drawEmperor() both return at once on this,
	// and revertEmperor() already set the colours they would otherwise fight over
	mEmperorAwake = false;
}

void LocalGameState::updateMysteryPower()
{
	if (!mMystery)
		return;
	AbilityState& ab = mMatch->abilities();
	const bool ready = ab.ready(LEFT_PLAYER, 0);
	if (ready && !mMysteryRevealed)
	{
		// recharged: the "?" becomes a random power, a different one each time
		const Ability last = ab.ability(LEFT_PLAYER, 0);
		Ability next = last;
		for (int tries = 0; tries < 8 && next == last; ++tries)
			next = (Ability)(std::rand() % Abilities::count());
		if (std::find(mStack.begin(), mStack.end(), next) != mStack.end())
		{
			// already in the stack: this one is discarded, the "?" recharges again
			ab.replaceAbility(LEFT_PLAYER, 0, next);
			ab.restartCooldown(LEFT_PLAYER, 0);
			mDiscardFx = std::max(1u, (unsigned)SDL_GetTicks());
			mDiscarded = next;
			playSound(SND_BLOCK, 0.6f);
		}
		else
		{
			ab.replaceAbility(LEFT_PLAYER, 0, next);
			mMysteryRevealed = true;
			playSound(SND_ABILITY, 0.35f);
		}
	}
	else if (!ready && !ab.slotActive(LEFT_PLAYER, 0))
		mMysteryRevealed = false;   // used and spent: a "?" again while it recharges

	// the stacked powers fired with the last one live in extra slots: gone once
	// they are all over
	if (ab.slots(LEFT_PLAYER) > 1)
	{
		bool running = false;
		for (int i = 1; i < ab.slots(LEFT_PLAYER); ++i)
			running = running || ab.slotActive(LEFT_PLAYER, i);
		if (!running)
			ab.truncateSlots(LEFT_PLAYER, 1);
	}
}

void LocalGameState::updateInterference()
{
	if (!mInterference)
		return;
	AbilityState& ab = mMatch->abilities();
	if (ab.slots(LEFT_PLAYER) < 1)
		return;
	const bool ready = ab.ready(LEFT_PLAYER, 0);
	if (ready && !mInterferenceDrawn)
	{
		// recharged: the dark draws the power, never the one just used
		const Ability last = ab.ability(LEFT_PLAYER, 0);
		Ability next = last;
		for (int tries = 0; tries < 8 && next == last; ++tries)
			next = (Ability)(std::rand() % Abilities::count());
		ab.replaceAbility(LEFT_PLAYER, 0, next);
		mInterferenceDrawn = true;
		playSound(SND_ABILITY, 0.35f);
	}
	else if (!ready && !ab.slotActive(LEFT_PLAYER, 0))
		mInterferenceDrawn = false;   // used and spent: a dark "?" again while it recharges
}

bool LocalGameState::canStack() const
{
	const AbilityState& ab = mMatch->abilities();
	return mMystery && mMysteryRevealed && ab.ready(LEFT_PLAYER, 0) && !awakening();
}

void LocalGameState::stackPower()
{
	if (!canStack())
		return;
	// the revealed power goes on the stack; the "?" recharges for the next
	AbilityState& ab = mMatch->abilities();
	mStack.push_back(ab.ability(LEFT_PLAYER, 0));
	ab.restartCooldown(LEFT_PLAYER, 0);
	mMysteryRevealed = false;
	playSound(SND_SAVE, 0.5f);
	Haptics::vibrate(Haptics::Event::ABILITY);
}

Vector2 LocalGameState::stackButton() const
{
	// right of the ability button (on the left the finger moves the blob)
	return abilityButton(LEFT_PLAYER) + Vector2(100, 8);
}

void LocalGameState::drawCineDialogue(int who, const std::string& english)
{
	IMGUI& g = getIMGUI();
	const std::string text = g.textMgr().translate(english);
	std::string name;
	Color bar;
	switch (who)
	{
		case Story::HERO: name = mHeroName; bar = Color(255, 198, 46); break;
		case Story::PINA: name = g.textMgr().translate(Story::pinaName()); bar = Color(250, 170, 200); break;
		case Story::EMPEROR: name = g.textMgr().translate("the emperor"); bar = Color(190, 20, 34); break;
		default:
			name = g.textMgr().translate(opponent().name);
			bar = mDarkSelf ? Color(120, 110, 150) : Color(190, 20, 34);
			break;
	}
	// the box at the bottom, the name in its own tag above it (well apart)
	unsigned flags = TF_NORMAL;
	auto lines = wrapText(text, flags, 690.f);
	if (lines.size() > 3)
	{
		flags = TF_SMALL_FONT;
		lines = wrapText(text, flags, 690.f);
	}
	const float lineH = flags == TF_SMALL_FONT ? 20.f : 32.f;
	// (the dark self's scene: at the top, the blobs stand on the ground below)
	const float y0 = darkSceneRunning() ? 110.f : 410.f;
	g.doOverlay(GEN_ID, Vector2(30, y0), Vector2(770, y0 + 180.f), Color(8, 6, 14), 0.9f);
	g.doOverlay(GEN_ID, Vector2(30, y0), Vector2(770, y0 + 4), bar, 1.f);
	const float w = RenderManager::textWidth(name) + 32.f;
	const bool right = who != Story::HERO;
	const float x0 = right ? 770.f - w - 24.f : 54.f;
	g.doOverlay(GEN_ID, Vector2(x0, y0 - 44), Vector2(x0 + w, y0 - 6), bar, 0.95f);
	g.doText(GEN_ID, Vector2(x0 + 16, y0 - 38), name, TF_HIGHLIGHT);

	// typewriter
	const int shown = mCineLineDone ? 1 << 20 : int((SDL_GetTicks() - mCineLineStart) / 1000.f * TYPE_CPS);
	if (shown >= TextManager::getUTF8Length(text))
		mCineLineDone = true;
	int left = shown;
	float y = y0 + 24.f;
	for (const auto& l : lines)
	{
		if (left <= 0)
			break;
		const int len = TextManager::getUTF8Length(l);
		g.doText(GEN_ID, Vector2(58, y), left >= len ? l : utf8Prefix(l, left), flags);
		left -= len + 1;
		y += lineH;
	}
	if (mCineLineDone && std::fmod(SDL_GetTicks() / 1000.f, 1.f) < 0.6f)
		g.doOverlay(GEN_ID, Vector2(744, y0 + 156.f), Vector2(756, y0 + 168.f), bar, 1.f);
}

bool LocalGameState::cineTalk(const std::vector<Story::Line>& lines)
{
	// true when every line has been read (tap: complete the line, then next)
	if (mCineLine >= (int)lines.size())
		return true;
	drawCineDialogue(lines[mCineLine].who, lines[mCineLine].text);
	bool tap = getIMGUI().doClickArea(GEN_ID, Vector2(0, 0), Vector2(800, 600));
#ifdef BLOBBY_CHEATS
	// test builds: BV_AUTOTAP reads the talks on its own (screenshots)
	static const bool autoTap = std::getenv("BV_AUTOTAP") != nullptr;
	if (autoTap && SDL_GetTicks() - mCineLineStart > 900)
	{
		mCineLineDone = true;
		tap = true;
	}
#endif
	if (tap)
	{
		if (!mCineLineDone)
			mCineLineDone = true;
		else
		{
			++mCineLine;
			mCineLineStart = SDL_GetTicks();
			mCineLineDone = false;
			playSound(SoundManager::CHAT, 0.25f);
		}
	}
	return mCineLine >= (int)lines.size();
}

void LocalGameState::drawEmperor()
{
	RenderManager& rm = getApp().getRenderManager();
	const unsigned now = SDL_GetTicks();
	// lightning on the dark beach, also on the winner screen
	mStorm.step(now, mEmperorAwake && mCine >= CINE_EMPEROR_TALK);
	if (!mEmperorAwake)
		return;
	IMGUI& g = getIMGUI();

	const float t = now / 1000.f;
	const float pulse = 0.5f + 0.5f * std::sin(t * 4.f);
	const Vector2 blob = blobPos(RIGHT_PLAYER);
	const Vector2 hero = blobPos(LEFT_PLAYER);
	const float k = awakening() ? emperorScale() : mMatch->blobSize(RIGHT_PLAYER);
	// false again from CINE_DEFEAT_REVERT on: revertEmperor() fires right at
	// its start, so the fire aura/eyes below stop with it, not a phase late
	const bool transformed = (mCine > CINE_TRANSFORM && mCine <= CINE_DEFEAT_WAVES) ||
	                          (mCine == CINE_TRANSFORM && cineProgress() >= 0.5f);

	// the dark, behind everything of the cinematic
	if (awakening())
	{
		float dark = 0.5f;
		if (mCine == CINE_DARKEN)
			dark = 0.55f * smooth(cineProgress());
		else if (mCine == CINE_RESUME)
			dark = 0.5f * (1.f - smooth(cineProgress()));
		rm.drawOverlay(dark, Vector2(0, 0), Vector2(800, 600), Color(8, 0, 6));
	}
	mStorm.draw(rm, now);

	// the emperor's aura: a faint red while it rises, then the full dark fire
	const float aura = mCine == CINE_DARKEN ? smooth(cineProgress()) * 0.5f
	                 : mCine == CINE_TRANSFORM ? 0.5f + 0.5f * smooth(cineProgress()) : 1.f;
	const float tremble = mCine == CINE_DARKEN || mCine == CINE_TRANSFORM ? std::sin(t * 37.f) * 4.f : 0.f;
	rm.drawGlow(blob + Vector2(tremble, 10), (70 + 8 * pulse) * k, Color(170, 12, 24), 0.55f * aura);
	if (transformed)
	{
		for (int i = 0; i < 12; ++i)
		{
			const float phase = std::fmod(t * 0.55f + i * 0.383f, 1.f);
			const float x = blob.x + std::sin(i * 12.9898f) * 48.f * k + std::sin(t * 2.f + i) * 6.f;
			const float y = blob.y + 40.f * k - phase * 170.f;
			rm.drawGlow(Vector2(x, y), 7.f + 4.f * (1 - phase), Color(255, 96, 30), (1 - phase) * 0.85f);
		}
		const float eyeY = blob.y + 44.5f - 89.f * k;
		for (float side : {-1.f, 1.f})
			rm.drawGlow(Vector2(blob.x + side * 15.f * k, eyeY), 13.f + 3.f * pulse, Color(255, 40, 30), 0.7f);
	}

	// the hero's light
	if (mHeroTransformed)
	{
		const Color c = mHeroWhite ? Color(255, 255, 255) : rm.getOscillationColor();
		rm.drawGlow(hero, 70 + 8 * pulse, c, 0.6f);
		for (int i = 0; i < 6; ++i)
		{
			const float phase = std::fmod(t * 0.6f + i * 0.45f, 1.f);
			const float x = hero.x + std::sin(i * 9.7f) * 38.f + std::cos(t * 2.5f + i) * 5.f;
			const float y = hero.y + 30.f - phase * 150.f;
			rm.drawGlow(Vector2(x, y), 6.f + 4.f * (1 - phase), mHeroWhite ? Color(255, 255, 255) : Color(255, 230, 120),
			            (1 - phase) * 0.8f);
		}
	}

	// the warning before one of his powers: a growing glow in the power's
	// colour and its icon above his head
	if (mTelegraphSlot >= 0 && !awakening())
	{
		const Ability a = mMatch->abilities().ability(RIGHT_PLAYER, mTelegraphSlot);
		const float w = std::min(1.f, (now - mTelegraphStart) / float(Story::EMPEROR_TELEGRAPH_MS));
		const Color c = Abilities::info(a).offensive ? Color(255, 110, 40) : Color(70, 150, 255);
		rm.drawGlow(blob, (55.f + 55.f * w + 6.f * std::sin(t * 30.f)) * k, c, 0.35f + 0.5f * w);
		const float top = blob.y + 44.5f - 89.f * k - 30.f;
		g.doImage(GEN_ID, Vector2(blob.x, top), abilityIcon((int)a), Vector2(30.f + 14.f * w, 30.f + 14.f * w));
	}

	if (!awakening() && !defeatRunning())
		return;
	// his five powers, revealed above his head one at a time (CINE_TRANSFORM);
	// stay up through the talks and the fight, gone once he starts undoing
	// himself (CINE_DEFEAT_*) - same for the HUD elements the rule change
	// turned on, alongside them so both read as part of the same reveal
	if (mEmperorPowerReveal > 0 && !defeatRunning())
	{
		const float top = blob.y + 44.5f - 89.f * k - 44.f;
		const int n = (int)EMPEROR_POWERS.size();
		for (int i = 0; i < mEmperorPowerReveal; ++i)
		{
			const Vector2 p2(blob.x + (i - (n - 1) / 2.f) * 32.f, top);
			const bool fresh = i == mEmperorPowerReveal - 1 && mCine == CINE_TRANSFORM;
			if (fresh)
				rm.drawGlow(p2, 22.f, Color(255, 96, 30), 0.6f);
			g.doImage(GEN_ID, p2, abilityIcon((int)EMPEROR_POWERS[i]), Vector2(26, 26));
		}
	}
	if (mMatch->tempoEnabled() && !defeatRunning())
	{
		for (int i = 0; i < Abilities::TEMPO_MAX; ++i)
		{
			const Vector2 pip(470.f + i * 13.f, 36.f);
			const bool lit = i < mMatch->tempo();
			const Color col = lit ? blend(Color(255, 214, 60), Color(232, 70, 50), i / float(Abilities::TEMPO_MAX - 1)) : Color(0, 0, 0);
			g.doOverlay(GEN_ID, pip - Vector2(5, 6), pip + Vector2(5, 6), col, lit ? 0.95f : 0.4f);
		}
	}
	const float p = cineProgress();
	switch (mCine)
	{
		case CINE_DARKEN:
			// the dark falls slowly, a first bolt near him
			if (!mCineFlag && p > 0.45f)
			{
				mCineFlag = true;
				mStorm.strike(now, blob.x - 60.f);
				playSound("sounds/block.wav", 0.6f);
			}
			if (p >= 1.f)
			{
				startCinePhase(CINE_TRANSFORM);
				mCineFlag = false;
				playSound("sounds/power.wav", 0.8f);
			}
			break;
		case CINE_TRANSFORM:
		{
			// he grows and darkens (applyBlobLook, applyFinalColors); halfway, under
			// a red flash and two bolts, his face and the beach turn
			if (!mCineFlag && p >= 0.5f)
			{
				mCineFlag = true;
				rm.setBlobParts(RIGHT_PLAYER, Story::parts(Story::awakenedEmperorLook(), RIGHT_PLAYER));
				if (rm.setBackground(std::string("backgrounds/") + Story::AWAKENED_BACKGROUND))
					mRulesBackground = true;
				mStorm.strike(now, blob.x + 40.f);
				mStorm.strike(now, 200.f + std::rand() % 400);
				playSound("sounds/metal.wav", 1.f);
				playSound("sounds/power.wav", 1.f);
				Haptics::vibrate(Haptics::Event::POINT);
				// the rules change right here, with the flash: advanced serve and
				// rising tempo come back on (forced off for his classic first
				// half, LocalGameState::init), and the target score rises - he
				// announces that himself once he can talk again (CINE_EMPEROR_TALK)
				mMatch->setServeBeta(true);
				mMatch->setTempoEnabled(true);
				mMatch->setScoreToWin(Story::EMPEROR_AWAKENED_SCORE_TO_WIN);
			}
			const float flash = std::max(0.f, 1.f - std::fabs(p - 0.5f) * 7.f);
			if (flash > 0.f)
				rm.drawOverlay(0.85f * flash, Vector2(0, 0), Vector2(800, 600), Color(210, 16, 30));
			rm.drawGlow(blob, (50 + 220 * smooth(p)) * k * 0.6f, Color(200, 20, 30), 0.5f * (1.f - p * 0.6f));
			// his five powers, one at a time, evenly spaced over the second half
			if (p >= 0.5f)
			{
				const int want = std::min((int)EMPEROR_POWERS.size(), int((p - 0.5f) / 0.1f) + 1);
				if (want > mEmperorPowerReveal)
				{
					mEmperorPowerReveal = want;
					playSound(SND_ABILITY, 0.35f);
					Haptics::vibrate(Haptics::Event::ABILITY);
				}
			}
			if (p >= 1.f)
			{
				startCinePhase(CINE_EMPEROR_TALK);
				mCineFlag = false;
			}
			break;
		}
		case CINE_EMPEROR_TALK:
			if (cineTalk(Story::emperorAwakeningLines()))
				startCinePhase(CINE_HERO_GATHER);
			break;
		case CINE_HERO_GATHER:
		{
			// light gathers slowly on the hero, from far away
			for (int i = 0; i < 14; ++i)
			{
				const float a = i * 0.4488f + t * 0.8f;
				const float r = 190.f * (1.f - smooth(std::fmod(p * 1.6f + i * 0.07f, 1.f)));
				rm.drawGlow(hero + Vector2(std::cos(a) * r, std::sin(a) * r * 0.7f), 7.f, Color(255, 236, 160), 0.8f * p);
			}
			rm.drawGlow(hero, 30.f + 60.f * smooth(p), Color(255, 230, 140), 0.75f * smooth(p));
			if (p >= 1.f)
			{
				startCinePhase(CINE_HERO_FLASH);
				awakenHero();
			}
			break;
		}
		case CINE_HERO_FLASH:
		{
			// a white flash and a slow shockwave
			const float flash = std::max(0.f, 1.f - p * 2.5f);
			if (flash > 0.f)
				rm.drawOverlay(0.8f * flash, Vector2(0, 0), Vector2(800, 600), Color(255, 248, 225));
			rm.drawGlow(hero, 50.f + 320.f * smooth(p), Color(255, 235, 140), 0.8f * (1.f - p));
			rm.drawGlow(hero, 30.f + 160.f * smooth(p), Color(255, 255, 255), 0.9f * (1.f - p));
			if (p >= 1.f)
				startCinePhase(CINE_HERO_TALK);
			break;
		}
		case CINE_HERO_TALK:
			if (cineTalk(Story::heroAwakeningLines()))
				startCinePhase(CINE_RESUME);
			break;
		case CINE_RESUME:
		{
			// "fight!" and the dark lifts
			const float a = p < 0.7f ? 1.f : 1.f - (p - 0.7f) / 0.3f;
			const Vector2 c(400, 250);
			rm.drawGlow(c, 120.f, Color(200, 30, 40), 0.4f * a);
			if (a > 0.05f)
				g.doText(GEN_ID, c - Vector2(0, 14), g.textMgr().translate(Story::fightLine()), TF_ALIGN_CENTER | TF_HIGHLIGHT);
			if (p >= 1.f)
				finishCinematic();
			break;
		}
		case CINE_DEFEAT_WAVES:
		{
			// three waves of light, one after another, sweep out from the hero
			// and over the arena - building up to the cut in CINE_DEFEAT_REVERT
			const int want = std::min(3, int(p / (1.f / 3.f)) + 1);
			if (want > mDefeatWave)
			{
				mDefeatWave = want;
				playSound("sounds/save.wav", 0.55f);
				Haptics::vibrate(Haptics::Event::ABILITY);
			}
			for (int i = 0; i < mDefeatWave; ++i)
			{
				const float wp = std::min(1.f, (p - i / 3.f) / (1.f / 3.f));
				rm.drawGlow(hero, 40.f + 760.f * smooth(wp), rm.getOscillationColor(), 0.32f * (1.f - wp));
			}
			if (p >= 1.f)
			{
				startCinePhase(CINE_DEFEAT_REVERT);
				mCineFlag = false;
			}
			break;
		}
		case CINE_DEFEAT_REVERT:
		{
			// the cut, masked by a bright flash (the same trick as his own
			// transformation, run backwards): the arena, his look and size,
			// the hero's colour, all back to normal in one frame
			if (!mCineFlag)
			{
				mCineFlag = true;
				revertEmperor();
				playSound("sounds/metal.wav", 0.6f);
				playSound("sounds/power.wav", 0.7f);
				Haptics::vibrate(Haptics::Event::POINT);
			}
			const float flash = std::max(0.f, 1.f - p * 5.f);
			if (flash > 0.f)
				rm.drawOverlay(0.85f * flash, Vector2(0, 0), Vector2(800, 600), Color(255, 248, 225));
			if (p >= 1.f)
			{
				finishEmperorDefeat();
				mFinal = FINAL_WINNER;
				mFinalStart = now;
				mWinZoom = true;
				mWinStart = std::max(1u, now);
				playSound(SND_SAVE, 0.7f);
			}
			break;
		}
		default:
			break;
	}
}

