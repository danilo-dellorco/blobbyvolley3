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

void LocalGameState::drawGlows(const FxScene& s)
{
	RenderManager& rm = getApp().getRenderManager();
	const float t = SDL_GetTicks() / 1000.f;
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (mAura[side])
		{
			// the emperor's aura: his dark fire and its embers (drawEmperor)
			const Vector2 at = s.blob[side];
			const float size = s.size[side];
			const float pulse = 0.5f + 0.5f * std::sin(t * 4.f + side);
			rm.drawGlow(at + Vector2(0, 10), (70.f + 8.f * pulse) * size, Color(170, 12, 24), 0.55f);
			for (int i = 0; i < 10; ++i)
			{
				const float phase = std::fmod(t * 0.55f + i * 0.383f + side * 0.2f, 1.f);
				const float x = at.x + std::sin(i * 12.9898f) * 44.f * size + std::sin(t * 2.f + i) * 6.f;
				const float y = at.y + 40.f * size - phase * 150.f * size;
				rm.drawGlow(Vector2(x, y), 6.f + 4.f * (1 - phase), Color(255, 96, 30), (1 - phase) * 0.8f);
			}
			continue;
		}
		if (!mGlow[side])
			continue;
		const PlayerIdentity& p = mMatch->getPlayer(side);
		const Color base = p.getOscillating() ? rm.getOscillationColor() : p.getStaticColor();
		const Color c = Story::glowColor(base);
		const Vector2 blob = s.blob[side];
		const float k = s.size[side];
		rm.drawGlow(blob + Vector2(0, 6), (64.f + 5.f * std::sin(t * 3.f + side)) * k, c, 0.42f);
		// a few sparkles rising
		for (int i = 0; i < 4; ++i)
		{
			const float phase = std::fmod(t * 0.5f + i * 0.25f + side * 0.13f, 1.f);
			const float x = blob.x + std::sin(i * 7.3f + side) * 30.f * k;
			const float y = blob.y + 30.f * k - phase * 110.f * k;
			rm.drawGlow(Vector2(x, y), 5.f + 3.f * (1 - phase), c, (1 - phase) * 0.6f);
		}
	}
}

LocalGameState::FxScene LocalGameState::captureScene() const
{
	FxScene s;
	s.ab = mMatch->abilities();
	s.ball = mMatch->getBallPosition();
	s.ballVel = mMatch->getBallVelocity();
	s.heavy = mMatch->heavyAgainst() != NO_PLAYER;
	s.tempo = mMatch->tempo();
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		s.blob[p] = blobPos(p);
		s.blobVel[p] = mMatch->getBlobVelocity(p);
		s.size[p] = p == RIGHT_PLAYER && awakening() ? emperorScale() : mMatch->blobSize(p);
		s.cloneState[p] = 0.f;
		s.clone[p] = mMatch->clone(p, s.clonePos[p], s.cloneState[p]);
		s.wallX[p] = s.wallTop[p] = s.wallBottom[p] = 0.f;
		s.wall[p] = mMatch->abilityWall(p, s.wallX[p], s.wallTop[p], s.wallBottom[p]);
		s.wallHp[p] = mMatch->abilityWallHp(p);
		s.wallCracks[p] = mMatch->abilities().fx(p).wallCracks;
		for (int i = 0; i < Abilities::ORB_COUNT; ++i)
			s.orb[p][i] = mMatch->orb(p, i, s.orbPos[p][i]);
		s.superSmash[p] = mMatch->superSmashArmed(p);
	}
	return s;
}

LocalGameState::FxScene LocalGameState::lerpScene(const FxScene& a, const FxScene& b, float t)
{
	FxScene s = b;
	// a jump (a new serve) is not smoothed
	auto lerp = [t](const Vector2& p, const Vector2& q) { return (q - p).length() < 60.f ? p + (q - p).scale(t) : q; };
	s.ball = lerp(a.ball, b.ball);
	for (int p = 0; p < MAX_PLAYERS; ++p)
	{
		s.blob[p] = lerp(a.blob[p], b.blob[p]);
		s.size[p] = a.size[p] + (b.size[p] - a.size[p]) * t;
		if (a.clone[p] && b.clone[p])
			s.clonePos[p] = lerp(a.clonePos[p], b.clonePos[p]);
		for (int i = 0; i < Abilities::ORB_COUNT; ++i)
			if (a.orb[p][i] && b.orb[p][i])
				s.orbPos[p][i] = lerp(a.orbPos[p][i], b.orbPos[p][i]);
	}
	return s;
}

void LocalGameState::fireStepFx(const StepFx& fx)
{
	mReplaying = true;
	for (const Burst& b : fx.impacts)
		addImpact(b.pos, b.col, b.size, b.start / 100.f);   // start holds the shake (x100)
	for (const Spill& sp : fx.spills)
		getApp().getRenderManager().getBlood().spillBlood(sp.pos, sp.intensity, sp.side);
	for (const UnderStrike& u : fx.underStrikes)
		addUnderStrike(u.pos, u.feet, u.dir, u.sky);
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		if (fx.squash[p] != 0.f)
			squashBlob(p, fx.squash[p]);
	if (fx.tint)
		mBallTint = std::max(1u, (unsigned)SDL_GetTicks());
	mReplaying = false;
}
Vector2 LocalGameState::blobPos(PlayerSide side) const
{
	return mPoseOverride ? mPose[side] : mMatch->getBlobPosition(side);
}

/* ---------------------------------------------------------------------------
   Impact effects (Settings -> graphics, "impact_fx"): a power hit (power
   shot, ninja super smash) and whatever stops it (a blob, the floor, the
   wall, the shield) flash a burst on the ball, shake the camera a little
   and squash the blob. Only looks: the game is not touched.
   ------------------------------------------------------------------------- */
namespace
{
	const unsigned BURST_MS = 460;
	const unsigned SQUASH_MS = 520;
	const unsigned SHAKE_MS = 380;

	float hash01(unsigned n)
	{
		n = (n << 13) ^ n;
		return ((n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7fffffffu) / float(0x7fffffff);
	}
}

void LocalGameState::addImpact(const Vector2& pos, const Color& col, float size, float shake)
{
	const unsigned now = std::max(1u, (unsigned)SDL_GetTicks());
	Burst b = {pos, col, size, now};
	mBursts.push_back(b);
	if (!mReplaying)
	{
		Burst r = {pos, col, size, (unsigned)std::lround(shake * 100.f)};
		mStepFx.impacts.push_back(r);
	}
	// the stronger of the running shake and the new one
	const float age = mShakeStart ? std::min(1.f, (now - mShakeStart) / float(SHAKE_MS)) : 1.f;
	const float left = mShakeAmp * (1.f - age) * (1.f - age);
	if (shake >= left)
	{
		mShakeAmp = shake;
		mShakeStart = now;
	}
}

void LocalGameState::addUnderStrike(const Vector2& pos, const Vector2& feet, float dir, bool sky)
{
	const unsigned now = std::max(1u, (unsigned)SDL_GetTicks());
	UnderStrike u = {pos, feet, dir, sky, now};
	mUnderStrikes.push_back(u);
	if (!mReplaying)
		mStepFx.underStrikes.push_back(u);
}

void LocalGameState::squashBlob(PlayerSide side, float amount)
{
	if (side != LEFT_PLAYER && side != RIGHT_PLAYER)
		return;
	mSquashAmount[side] = amount;
	mSquashStart[side] = std::max(1u, (unsigned)SDL_GetTicks());
	if (!mReplaying)
		mStepFx.squash[side] = amount;
}

void LocalGameState::impactStep()
{
	if (!mImpactFx)
		return;
	const AbilityState& ab = mMatch->abilities();
	const Vector2 ball = mMatch->getBallPosition();
	const Color FIRE(255, 150, 40), ICE(130, 225, 255), SHIELD(70, 150, 255), DUST(255, 226, 170);

	// a power hit of this step: the ball leaves on fire
	PlayerSide hitter = NO_PLAYER;
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		if (ab.enabled() && ab.fx(p).ballTrail == 50)
			hitter = p;
	if (hitter != NO_PLAYER)
	{
		const bool ninjaSpike = ab.fx(hitter).ninjaSmash == 30;
		addImpact(ball, ninjaSpike ? Color(255, 100, 30) : FIRE, ninjaSpike ? 1.2f : 1.f, ninjaSpike ? 6.5f : 6.f);
		squashBlob(hitter, ninjaSpike ? -0.17f : -0.13f);   // stretched by the swing
		mPowerBall = hitter;
	}

	// an orb burst: a cold flash, a little shake (the ball goes back as a lob)
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		if (ab.enabled() && ab.fx(p).orbHit == 24)
			addImpact(ab.fx(p).orbHitPos, ICE, 0.8f, 2.5f);

	// a normal smash (no power): only a hint, a tiny shake and the ball
	// glowing warm for a moment
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (p == hitter || mHitCooldown[p] != 10 || p == mServeHitSide)
			continue;   // not a new touch of this step (afterStep sets 10); a serve has its own
		const Vector2 v = mMatch->getBallVelocity();
		const float forward = p == LEFT_PLAYER ? v.x : -v.x;
		const bool inAir = mMatch->getBlobPosition(p).y < GROUND_PLANE_HEIGHT - 12.f;
		if (inAir && v.y > -3.f && forward > 4.f)   // the same smash as the tempo's (DuelMatch)
		{
			addImpact(ball, Color(255, 200, 120), 0.35f, 1.6f);
			mBallTint = std::max(1u, (unsigned)SDL_GetTicks());
			mStepFx.tint = true;
		}
	}

	// ... and what stops it
	for (const MatchEvent& e : mMatch->getEvents())
	{
		if (mPowerBall == NO_PLAYER)
			break;
		switch (e.event)
		{
			case MatchEvent::BALL_HIT_BLOB:
				if (e.side != mPowerBall && (e.side == LEFT_PLAYER || e.side == RIGHT_PLAYER))
				{
					// the reception: a cold flash on the contact, the blob squashed
					Vector2 to = mMatch->getBlobPosition(e.side) - ball;
					const float d = to.length();
					const Vector2 contact = d > 1.f && d < 140.f ? ball + to.normalise().scale(BALL_RADIUS) : ball;
					addImpact(contact, ICE, 0.85f, 4.5f);
					squashBlob(e.side, 0.24f);
					mPowerBall = NO_PLAYER;
				}
				break;
			case MatchEvent::BALL_HIT_GROUND:
				addImpact(Vector2(ball.x, GROUND_PLANE_HEIGHT_MAX - 4.f), DUST, 0.95f, 5.f);
				mPowerBall = NO_PLAYER;
				break;
			case MatchEvent::BALL_HIT_NET:
			case MatchEvent::BALL_HIT_NET_TOP:
			case MatchEvent::BALL_HIT_WALL:
				addImpact(ball, Color(255, 255, 255), 0.6f, 3.f);
				mPowerBall = NO_PLAYER;
				break;
			default:
				break;
		}
	}
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (mPowerBall == NO_PLAYER || !ab.enabled())
			break;
		if (ab.fx(p).wallHit == 20 || ab.fx(p).save == 75)
		{
			addImpact(ball, SHIELD, 0.9f, 4.5f);
			mPowerBall = NO_PLAYER;
		}
	}
	if (mMatch->getBallDown())
		mPowerBall = NO_PLAYER;
}

void LocalGameState::applyBlobSquash()
{
	RenderManager& rm = getApp().getRenderManager();
	const unsigned now = SDL_GetTicks();
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		float w = 0.f;
		if (mImpactFx && mSquashStart[side] && mSquashAmount[side] != 0.f)
		{
			const float t = (now - mSquashStart[side]) / float(SQUASH_MS);
			// a damped wobble: squashed, back, a little the other way
			if (t < 1.f)
				w = mSquashAmount[side] * (1.f - t) * (1.f - t) * std::cos(t * 3.f * 3.14159265f);
		}
		// advanced serve: a little squashed holding the ball; the underhand
		// swing bends the knees (deeper and deeper while a skyball is
		// charged) and straightens up into the touch
		if (mImpactFx && mMatch && mMatch->server() == side)
		{
			if (mMatch->serveStriking())
			{
				const float p = mMatch->serveStrikeProgress();
				const bool sky = mMatch->serveStrikeSky();
				const float fwdAt = sky ? 0.86f : 0.80f;
				const float bend = sky ? 0.04f + 0.10f * std::min(1.f, p / fwdAt) : 0.06f * std::min(1.f, p / 0.4f);
				if (p < fwdAt)
					w += bend;
				else
				{
					// up into the touch: from the bend to a little stretch
					const float x = (p - fwdAt) / (1.f - fwdAt);
					w += bend - (bend + (sky ? 0.10f : 0.05f)) * x * x;
				}
			}
			else if (mMatch->servePhase() == Serve::HOLD || mMatch->servePhase() == Serve::LOCK)
				w += 0.03f;
		}
		rm.setBlobSquash(side, 1.f + w, 1.f - 0.85f * w);
	}
}

Vector2 LocalGameState::shakeOffset() const
{
	const unsigned now = SDL_GetTicks();
	if (!mShakeStart || now - mShakeStart >= SHAKE_MS)
		return Vector2(0, 0);
	const float k = 1.f - (now - mShakeStart) / float(SHAKE_MS);
	const float a = mShakeAmp * k * k;
	return Vector2(std::sin(now * 0.093f) * a, std::cos(now * 0.071f) * a * 0.8f);
}

void LocalGameState::drawImpactFx(const Vector2& ballPos)
{
	if (!mImpactFx)
	{
		mBursts.clear();
		return;
	}
	RenderManager& rm = getApp().getRenderManager();
	const unsigned now = SDL_GetTicks();
	// flat sprites in the style of the blobs (gfx/fx_*.bmp, tools/assets/generate.py)
	// a normal smash: a thin warm ring hugs the ball for a moment
	if (mBallTint && now - mBallTint < 320)
	{
		const float k = 1.f - (now - mBallTint) / 320.f;
		rm.drawSprite("gfx/fx_ring.bmp", ballPos, 74.f + 10.f * (1.f - k), 0.f, Color(255, 170, 70), 0.9f * k);
	}
	for (std::size_t i = 0; i < mBursts.size();)
	{
		const Burst& b = mBursts[i];
		const float age = (now - b.start) / float(BURST_MS);
		if (age >= 1.f)
		{
			mBursts.erase(mBursts.begin() + i);
			continue;
		}
		const float k = 1.f - age;
		const float s = b.size;
		const Color light = mix(b.col, Color(255, 255, 255), 0.45f);
		// a ring running out
		rm.drawSprite("gfx/fx_ring.bmp", b.pos, (40.f + 140.f * std::sqrt(age)) * s, 0.f, b.col, k);
		// sparks flying out, pointing where they go
		for (int j = 0; j < 6; ++j)
		{
			const float a = (j + hash01(b.start * 7u + j) * 0.6f) * 2.f * 3.14159265f / 6.f;
			const float d = (24.f + 120.f * age * (0.7f + 0.3f * hash01(b.start + j * 31u))) * s;
			rm.drawSprite("gfx/fx_spark.bmp", b.pos + Vector2(std::cos(a) * d, std::sin(a) * d), 26.f * s * (1.f - 0.4f * age),
			              a * 57.2958f, light, k);
		}
		// the impact star: pops up, then shrinks and fades
		const float pop = age < 0.2f ? 0.55f + 2.25f * age : 1.f - 0.55f * (age - 0.2f) / 0.8f;
		const float star = age < 0.55f ? 1.f : (1.f - age) / 0.45f;
		rm.drawSprite("gfx/fx_star.bmp", b.pos, 72.f * s * pop, hash01(b.start) * 45.f + age * 30.f, light, star);
		++i;
	}
}
void LocalGameState::applyGameCamera()
{
	RenderManager& rm = getApp().getRenderManager();
	if (mWinZoom)
	{
		// the cinematic ends on the winner: closer, the card above, the buttons below
		const PlayerSide w = mMatch->winningPlayer();
		if (w != LEFT_PLAYER && w != RIGHT_PLAYER)
			return;
		const float p = smooth((SDL_GetTicks() - mWinStart) / 1400.f);
		const float zoom = 1.f + 0.8f * p;
		const Vector2 target(blobPos(w).x, 600.f - 300.f / 1.8f);
		rm.applyCamera(Vector2(400, 300) + (target - Vector2(400, 300)).scale(p), zoom);
		return;
	}
	if (!mImpactFx || mWinner)
		return;
	const Vector2 off = shakeOffset();
	const float a = std::max(std::fabs(off.x), std::fabs(off.y));
	if (a < 0.2f)
		return;
	// just enough zoom that the shaken frame never shows its edge
	rm.applyCamera(Vector2(400, 300) + off, 600.f / (600.f - 2.f * (a + 1.f)));
}

/* ---------------------------------------------------------------------------
   The final point (Settings -> graphics, "final_cinematic"): the camera
   closes on the ball, which goes on bouncing in slow motion, then a replay
   of the end of the rally, then the camera on the winner and the score card.
   A tap skips to the card.
   ------------------------------------------------------------------------- */
namespace
{
	const unsigned FINAL_SLOWMO_MS = 2600;
	const unsigned FINAL_WINNER_MS = 1300;
	const float SLOWMO_SPEED = 0.2f;     // game speed of the slow motion
	const int REPLAY_BEFORE = 190;       // steps of the rally before the point
	const int REPLAY_AFTER = 40;         // and after it
	const std::size_t RALLY_MAX = 1200;  // 16 s at normal speed
	const float BAR_H = 54.f;            // letterbox bars
}

LocalGameState::CineFrame LocalGameState::captureFrame() const
{
	CineFrame f;
	f.state = mMatch->getState();
	f.scene = captureScene();
	return f;
}

void LocalGameState::recordRally()
{
	// the one-shot effects of this step go with its frame
	StepFx fx;
	std::swap(fx, mStepFx);
	for (const MatchEvent& e : mMatch->getEvents())
	{
		if (e.event == MatchEvent::RESET_BALL)
			mRallyFrames.clear();   // a new rally from the serve
		else if (e.event == MatchEvent::BALL_HIT_BLOB && (e.side == LEFT_PLAYER || e.side == RIGHT_PLAYER))
		{
			// the contact effect, where GameState::presentGame puts it
			const Vector2 ball = mMatch->getBallPosition();
			Vector2 to = mMatch->getBlobPosition(e.side) - ball;
			Spill sp = {ball + to.normalise().scale(31.5f), e.intensity, (int)e.side};
			fx.spills.push_back(sp);
		}
	}
	CineFrame f = captureFrame();
	// the replay of the whole match (match history)
	if (mTape && !mHistorySaved)
	{
		TapeFrame t;
		std::memset((void*)&t, 0, sizeof(t));
		t.state = f.state;
		t.scene = f.scene;
		t.timeMs = mMatch->getMatchTimeMs();
		t.servePhase = (int)mMatch->servePhase();
		t.servePower = mMatch->servePower();
		t.server = (int)mMatch->server();
		t.tempo = mMatch->tempo();
		mTape->add(&t, packFx(fx));
	}
	if (!mFinalCineOn)
		return;
	f.fx = std::move(fx);
	mRallyFrames.push_back(std::move(f));
	while (mRallyFrames.size() > RALLY_MAX)
		mRallyFrames.pop_front();
}

bool LocalGameState::finalRunning() const
{
	return mFinal > FINAL_NONE && mFinal < FINAL_DONE;
}

void LocalGameState::startFinal()
{
	const unsigned now = std::max(1u, (unsigned)SDL_GetTicks());
	mFinal = FINAL_SLOWMO;
	mFinalStart = mFinalTicks = now;
	mPointFrame = std::max(0, (int)mRallyFrames.size() - 1);
	mSlowAcc = 0.f;
	mSlowFrozen = false;
	mSlowPrev = captureFrame();
	getApp().getSoundManager().setMusicSpeed(0.7f);
}

void LocalGameState::endFinal()
{
	// skipped mid-cinematic: the arena and the two blobs still need to revert
	// right now, or the score card would show over the transformed look
	if (defeatRunning())
		finishEmperorDefeat();
	mFinal = FINAL_DONE;
	mWinner = true;
	// skipped before the winner zoom: it starts now
	if (!mWinZoom)
	{
		mWinZoom = true;
		mWinStart = std::max(1u, (unsigned)SDL_GetTicks());
	}
	mCardStart = std::max(1u, (unsigned)SDL_GetTicks());
	mRallyFrames.clear();
	getApp().getSoundManager().setMusicSpeed(1.0f);
	getInputMgr().suppressTouchUntilRelease();
	getIMGUI().resetSelection();
}

void LocalGameState::stepFinal()
{
	const unsigned now = SDL_GetTicks();
	const float dt = std::min(0.1f, (now - mFinalTicks) / 1000.f);
	mFinalTicks = now;
	const unsigned ms = now - mFinalStart;

	// a tap (or back) skips to the score card; not in the first moment, when
	// the finger that played the last point is still lifting
	IMGUI& g = getIMGUI();
	const bool tap = g.doClickArea(GEN_ID, Vector2(-200, 0), Vector2(1000, 600));
	if (is_exiting() || (tap && (mFinal != FINAL_SLOWMO || ms > 900)))
	{
		endFinal();
		return;
	}

	switch (mFinal)
	{
		case FINAL_SLOWMO:
		{
			// the world goes on, slowly; the game speed controller keeps counting
			const int steps = SpeedController::getMainInstance()->takeSteps();
			mSlowAcc += steps * SLOWMO_SPEED;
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
					// never show the ball jump back for a serve
					mSlowFrozen = true;
					mSlowPrev = before;
					break;
				}
				presentGame();   // the bounce sounds
				mSlowPrev = before;
				afterStep();     // its effects, and its frame for the replay
			}
			if (ms >= FINAL_SLOWMO_MS)
			{
				mFinal = FINAL_REPLAY;
				mFinalStart = now;
				const int last = (int)mRallyFrames.size() - 1;
				mReplayBegin = std::max(0, mPointFrame - REPLAY_BEFORE);
				mReplayEnd = std::max(mReplayBegin, std::min(last, mPointFrame + REPLAY_AFTER));
				mReplayPos = (float)mReplayBegin;
				mCamTicks = 0;
				if (mRallyFrames.size() < 2)
				{
					endFinal();
					break;
				}
				mCamPos = mRallyFrames[mReplayBegin].state.getBallPosition();
				playSound(SND_ABILITY, 0.35f);
			}
			break;
		}
		case FINAL_REPLAY:
		{
			// half speed, much slower around the winning touch
			const float near = std::fabs(mReplayPos - mPointFrame);
			const float speed = 75.f * (near < 28.f ? 0.22f : near < 60.f ? 0.4f : 0.6f);
			const int before = (int)mReplayPos;
			mReplayPos += dt * speed;
			// the touches, bursts and squashes of the steps passed now
			const int last = std::min((int)mReplayPos, std::min(mReplayEnd, (int)mRallyFrames.size() - 1));
			for (int f = before + 1; f <= last; ++f)
				fireStepFx(mRallyFrames[f].fx);
			if (mReplayPos >= mReplayEnd)
			{
				getApp().getSoundManager().setMusicSpeed(1.0f);
				if (mEmperorAwake && !mPlusFinal && mMatch->winningPlayer() == LEFT_PLAYER)
				{
					// he undoes himself before the score card (drawEmperor, CINE_DEFEAT_*)
					mFinal = FINAL_DEFEAT;
					mFinalStart = now;
					mWinStart = std::max(1u, now);   // the hero already hops while it plays
					mDefeatWave = 0;
					mTelegraphSlot = -1;   // no more power warnings: the match is over
					startCinePhase(CINE_DEFEAT_WAVES);
				}
				else
				{
					mFinal = FINAL_WINNER;
					mFinalStart = now;
					mWinZoom = true;
					mWinStart = std::max(1u, now);
					playSound(SND_SAVE, 0.7f);
				}
			}
			break;
		}
		case FINAL_DEFEAT:
			break;   // drawEmperor (CINE_DEFEAT_*) drives it and switches to FINAL_WINNER
		case FINAL_WINNER:
			if (ms >= FINAL_WINNER_MS)
				endFinal();
			break;
		default:
			break;
	}
}

Vector2 LocalGameState::cameraFollow(const Vector2& target, float zoom)
{
	// a smooth follow of the ball
	const unsigned now = SDL_GetTicks();
	const float dt = mCamTicks ? std::min(0.1f, (now - mCamTicks) / 1000.f) : 0.f;
	mCamTicks = now;
	mCamPos = mCamPos + (target - mCamPos).scale(1.f - std::exp(-dt * 5.f));
	// never below the ground: the field stays in the picture
	return Vector2(mCamPos.x, std::min(mCamPos.y, 600.f - 300.f / zoom));
}

LocalGameState::FxScene LocalGameState::drawFrame(const CineFrame& a, const CineFrame& b, float t)
{
	RenderManager& rm = getApp().getRenderManager();
	const FxScene s = lerpScene(a.scene, b.scene, t);
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		rm.setBlobLook(p, s.size[p], 1.f);
		rm.setBlobClone(p, a.scene.clone[p] && s.clone[p], s.clonePos[p], s.cloneState[p]);
	}
	rm.setHeavyBall(s.heavy);
	rm.setSkyballMarker(false);
	rm.setBallOffset(Vector2(0, 0));
	rm.drawGame(interpolateState(a.state, b.state, t));
	// the effects of the powers, as they were then
	drawGlows(s);
	drawAbilityFx(s, false);
	drawImpactFx(s.ball);
	rm.getBlood().step(rm);
	return s;
}
void LocalGameState::drawFinal()
{
	RenderManager& rm = getApp().getRenderManager();
	IMGUI& g = getIMGUI();
	const unsigned now = SDL_GetTicks();
	const float ms = float(now - mFinalStart);
	float bars = 1.f;   // letterbox, 0..1

	if (mFinal == FINAL_SLOWMO)
	{
		const CineFrame cur = mSlowFrozen ? mSlowPrev : captureFrame();
		const float t = mSlowFrozen ? 0.f : std::min(1.f, mSlowAcc);
		const Vector2 ball = drawFrame(mSlowPrev, cur, t).ball;
		const float p = smooth(ms / 1100.f);
		const float zoom = 1.f + 1.f * p;
		Vector2 c = Vector2(400, 300) + (ball - Vector2(400, 300)).scale(p);
		c.y = std::min(c.y, 600.f - 300.f / zoom);
		rm.applyCamera(c + shakeOffset(), zoom);
		bars = smooth(ms / 500.f);
		// the whistle's flash
		if (ms < 260.f)
			g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, 600), Color(255, 255, 255), 0.45f * (1.f - ms / 260.f));
	}
	else if (mFinal == FINAL_REPLAY && !mRallyFrames.empty())
	{
		const int last = (int)mRallyFrames.size() - 1;
		const int i = std::max(0, std::min(last, (int)mReplayPos));
		const int j = std::min(last, i + 1);
		const float t = std::max(0.f, std::min(1.f, mReplayPos - i));
		const Vector2 ball = drawFrame(mRallyFrames[i], mRallyFrames[j], t).ball;
		const float zoom = 1.4f;
		// the impacts of the replay shake it as they did in the match
		rm.applyCamera(cameraFollow(ball, zoom) + shakeOffset(), zoom);
		// a warm film tint
		g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, 600), Color(255, 190, 110), 0.07f);
		// the cut from the slow motion
		if (ms < 220.f)
			g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, 600), Color(0, 0, 0), 1.f - ms / 220.f);
	}
	else if (mFinal == FINAL_DEFEAT)
	{
		// still letterboxed, like the replay before it: the arena and the two
		// blobs undo his transformation (drawEmperor, CINE_DEFEAT_*)
		drawWinnerWorld();
		drawGlows();
		drawImpactFx(mMatch->getBallPosition());
		rm.getBlood().step(rm);
		drawEmperor();
		applyGameCamera();
		mPoseOverride = false;
	}
	else
	{
		// the winner: the camera closes on the winner, the bars leave
		drawWinnerWorld();
		drawGlows();
		drawImpactFx(mMatch->getBallPosition());
		rm.getBlood().step(rm);
		drawEmperor();
		applyGameCamera();
		mPoseOverride = false;
		bars = 1.f - smooth(ms / float(FINAL_WINNER_MS));
	}

	// letterbox bars and the labels in them
	const float h = BAR_H * bars;
	if (h > 0.5f)
	{
		g.doOverlay(GEN_ID, Vector2(-200, 0), Vector2(1000, h), Color(0, 0, 0), 1.f);
		g.doOverlay(GEN_ID, Vector2(-200, 600 - h), Vector2(1000, 600), Color(0, 0, 0), 1.f);
	}
	if (mFinal == FINAL_REPLAY)
	{
		// "replay" with a blinking red dot, like a recording
		if (std::fmod(now / 1000.f, 1.f) < 0.6f)
			g.doOverlay(GEN_ID, Vector2(30, 19), Vector2(46, 35), Color(230, 40, 40), 1.f);
		g.doText(GEN_ID, Vector2(58, 15), g.textMgr().translate("replay"), TF_HIGHLIGHT);
	}
	if (mFinal == FINAL_SLOWMO || mFinal == FINAL_REPLAY)
	{
		// the final score in the lower bar
		const std::string score = std::to_string(mMatch->getScore(LEFT_PLAYER)) + " - " + std::to_string(mMatch->getScore(RIGHT_PLAYER));
		g.doText(GEN_ID, Vector2(400, 600 - h + 15), score, TF_ALIGN_CENTER);
		g.doText(GEN_ID, Vector2(780, 600 - h + 21), g.textMgr().translate("tap to skip"), TF_ALIGN_RIGHT | TF_SMALL_FONT);
	}
}

void LocalGameState::drawWinnerWorld()
{
	RenderManager& rm = getApp().getRenderManager();
	DuelMatchState s = mMatch->getState();
	const PlayerSide w = mMatch->winningPlayer();
	mPoseOverride = false;
	if (w != LEFT_PLAYER && w != RIGHT_PLAYER)
	{
		rm.drawGame(s);
		return;
	}
	const PlayerSide l = w == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	const float since = (SDL_GetTicks() - mWinStart) / 1000.f;
	// the winner hops for joy, both stand on the ground
	const float phase = std::fmod(since * 1.6f, 1.f);
	const float hop = 4.f * phase * (1.f - phase) * 38.f;
	s.worldState.blobPosition[w].y = GROUND_PLANE_HEIGHT - hop;
	s.worldState.blobPosition[l].y = GROUND_PLANE_HEIGHT;
	s.worldState.blobState[w] = hop > 6.f ? 2.f : 0.f;
	s.worldState.blobState[l] = 0.f;
	// the glows and the emperor's aura follow the blobs drawn here
	mPoseOverride = true;
	mPose[w] = s.worldState.blobPosition[w];
	mPose[l] = s.worldState.blobPosition[l];
	// squashed on landing, stretched in the air; the loser a little flat
	const float squash = hop < 6.f ? 0.12f * (1.f - hop / 6.f) : -0.06f;
	rm.setBlobSquash(w, 1.f + squash, 1.f - 0.85f * squash);
	rm.setBlobSquash(l, 1.06f, 0.93f);
	rm.drawGame(s);
}

void LocalGameState::drawConfetti(float since)
{
	IMGUI& g = getIMGUI();
	const Color colors[] = {Color(255, 198, 46), Color(232, 86, 78), Color(90, 200, 255), Color(120, 230, 120),
	                        Color(250, 170, 220), Color(255, 255, 255)};
	const float fade = std::min(1.f, since / 0.6f);
	for (int i = 0; i < 70; ++i)
	{
		const float speed = 70.f + 90.f * hash01(i * 3u + 1u);
		const float x0 = -120.f + 1040.f * hash01(i * 7u + 2u);
		const float y = std::fmod(since * speed + 700.f * hash01(i * 11u + 3u), 700.f) - 50.f;
		const float x = x0 + std::sin(since * (1.5f + hash01(i)) + i) * 26.f;
		// tumbling: the height turns with it
		const float h = 2.f + 8.f * std::fabs(std::cos(since * (3.f + 3.f * hash01(i * 5u)) + i));
		g.doOverlay(GEN_ID, Vector2(x - 4, y - h / 2), Vector2(x + 4, y + h / 2), colors[i % 6], 0.9f * fade);
	}
}

void LocalGameState::drawWinnerCard()
{
	IMGUI& g = getIMGUI();
	const PlayerSide w = mMatch->winningPlayer();
	if (w != LEFT_PLAYER && w != RIGHT_PLAYER)
		return;
	const unsigned now = SDL_GetTicks();
	const float since = (now - mWinStart) / 1000.f;
	// a human won: confetti (behind the card)
	if (mine(w))
		drawConfetti(since);

	// the card slides down from the top
	const float sinceCard = (now - (mCardStart ? mCardStart : mWinStart)) / 1000.f;
	const float in = smooth(sinceCard / 0.45f);
	const float dy = -40.f * (1.f - in);
	const float x0 = 140.f, x1 = 660.f;
	const float y0 = 22.f + dy;
	const int n = (int)mNewAchievements.size();
	// the bottom row of the card: the switch between the result and the statistics
	// (multi-set: the result has a line more for the score of each set)
	const float setsH = mSetScores.empty() ? 0.f : 24.f;
	const float y1 = (mShowStats ? y0 + 372.f : y0 + 190.f + setsH + 24.f * n) + 64.f;
	g.doOverlay(GEN_ID, Vector2(x0, y0), Vector2(x1, y1), Color(10, 10, 24), (mShowStats ? 0.9f : 0.82f) * in);
	g.doOverlay(GEN_ID, Vector2(x0, y0), Vector2(x1, y0 + 5), ui::ACCENT, in);

	if (mShowStats && in > 0.05f)
		drawStatsPage(x0, y0, x1, in);
	else if (in > 0.05f)
	{
		// trophy, winner, "has won the game!"
		g.doGlow(GEN_ID, Vector2(x0 + 56, y0 + 92), 58.f + 6.f * std::sin(since * 3.f), ui::ACCENT, 0.45f * in);
		g.doImage(GEN_ID, Vector2(x0 + 56, y0 + 92), "gfx/pokal.bmp", Vector2(46, 90));
		const float cx = (x0 + 112 + x1) / 2;
		g.doText(GEN_ID, Vector2(cx, y0 + 20), mMatch->getPlayer(w).getName(), TF_ALIGN_CENTER | TF_HIGHLIGHT);
		g.doText(GEN_ID, Vector2(cx, y0 + 54), TextManager::GAME_WIN, TF_ALIGN_CENTER | TF_SMALL_FONT);

		// the score: a box in each player's colour, the winner's framed in gold
		RenderManager& rm = getApp().getRenderManager();
		for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
		{
			const PlayerIdentity& id = mMatch->getPlayer(p);
			const Color c = id.getOscillating() ? rm.getOscillationColor() : id.getStaticColor();
			const Vector2 b(cx + (p == LEFT_PLAYER ? -62.f : 62.f), y0 + 116);
			if (p == w)
				g.doOverlay(GEN_ID, b - Vector2(43, 31), b + Vector2(43, 31), ui::ACCENT, in);
			g.doOverlay(GEN_ID, b - Vector2(40, 28), b + Vector2(40, 28), mix(c, Color(0, 0, 0), 0.45f), in);
			g.doText(GEN_ID, b - Vector2(0, 13), std::to_string(mMatch->getScore(p)), TF_ALIGN_CENTER | (p == w ? TF_HIGHLIGHT : TF_NORMAL));
		}
		g.doText(GEN_ID, Vector2(cx, y0 + 103), ":", TF_ALIGN_CENTER);
		// (best of three: the card shows the last set, the sets beside the time)
		std::string timeLine = mMatch->getTimeString();
		if (mSetsToWin > 0)
			timeLine += "   -   " + g.textMgr().translate("sets") + " " + std::to_string(mSets[LEFT_PLAYER]) + " : " +
			            std::to_string(mSets[RIGHT_PLAYER]);
		g.doText(GEN_ID, Vector2(cx, y0 + 158), timeLine, TF_ALIGN_CENTER | TF_SMALL_FONT);
		if (!mSetScores.empty())
			g.doText(GEN_ID, Vector2(cx, y0 + 182), g.textMgr().translate("set scores") + ": " + setScoresText(mSetScores),
			         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);

		// achievements unlocked by this match
		float ay = y0 + 190.f + setsH;
		for (int i : mNewAchievements)
		{
			g.doText(GEN_ID, Vector2(400, ay), g.getText(TextManager::ACH_UNLOCKED) + " " +
			         g.textMgr().translate(Stats::achievements()[i].name), TF_ALIGN_CENTER | TF_HIGHLIGHT | TF_SMALL_FONT);
			ay += 24.f;
		}
	}

	// buttons under the field, once the card is in
	if (sinceCard < 0.3f)
		return;
	// two rows: what next, then what to keep (replay, match log)
	const float by = 492.f, sy = 552.f;
	// the statistics of the match: a second page of the card, switched in its bottom row
	if (ui::button(g, Vector2(400, y1 - 34), g.textMgr().translate(mShowStats ? "result" : "statistics")))
		mShowStats = !mShowStats;
	if (mStory >= 0)
	{
		// story: on to the scene after the match (the lost one offers a retry)
		if (ui::button(g, Vector2(400, by), g.getText(TextManager::LBL_CONTINUE), true) || is_exiting())
		{
			const bool won = w == LEFT_PLAYER;
			switchState(new StorySceneState(mStory, won ? StorySceneState::Kind::WIN : StorySceneState::Kind::LOSE,
			                                    mEmperorAwake && !mPlusFinal));
			return;
		}
	}
	else if (mDarkSelf)
	{
		// the dark self: its last words (and the reward), or a retry
		if (ui::button(g, Vector2(400, by), g.getText(TextManager::LBL_CONTINUE), true) || is_exiting())
		{
			const bool won = w == LEFT_PLAYER;
			switchState(new StorySceneState((int)Story::baseMatches().size() - 1,
			                                mLastStand ? (won ? StorySceneState::Kind::LAST_WIN : StorySceneState::Kind::LAST_LOSE)
			                                           : (won ? StorySceneState::Kind::DARK_WIN : StorySceneState::Kind::DARK_LOSE)));
			return;
		}
	}
	else if (mEndless)
	{
		// endless: on to the next wave, or to the end of the run
		if (ui::button(g, Vector2(400, by), g.getText(TextManager::LBL_CONTINUE), true) || is_exiting())
		{
			switchState(new EndlessState());
			return;
		}
	}
	else
	{
		if (ui::button(g, Vector2(260, by), g.getText(TextManager::LBL_OK), true, 240) || is_exiting())
		{
			switchState(exitState());
			return;
		}
		if (mLan)
		{
			// a rematch when both want it (LanSession: the next match starts on both phones)
			const TextManager& tm = g.textMgr();
#ifdef BLOBBY_CHEATS
			// bot test: keep the stress run going on its own, match after match
			if (mLanBotTest && mLan->status() == LanSession::Status::READY && !mLan->rematchWanted())
				mLan->requestRematch();
#endif
			if (mLan->status() != LanSession::Status::READY)
				g.doText(GEN_ID, Vector2(540, by - 12), tm.translate("the opponent left the match"), TF_ALIGN_CENTER | TF_SMALL_FONT);
			else if (mLan->rematchWanted())
				g.doText(GEN_ID, Vector2(540, by - 12), tm.translate("waiting for") + " " + mLan->remote().name + "...",
				         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
			else if (ui::button(g, Vector2(540, by), tm.translate(mLan->remoteWantsRematch() ? "accept rematch" : "rematch"),
			                    mLan->remoteWantsRematch(), 240))
				mLan->requestRematch();
		}
		else if (ui::button(g, Vector2(540, by), g.getText(TextManager::GAME_TRY_AGAIN), false, 240))
		{
			switchState(mTrainSetup != TRAIN_NONE ? LocalGameState::training(mTrainSetup, mLesson) : new LocalGameState(mStory));
			return;
		}
	}
	saveMatchButton(Vector2(400, sy), 260);
}

/* ---------------------------------------------------------------------------
   Advanced serve (experimental, Serve.h): the gauge over the server, a badge
   when it is locked and the effects of the hold, the toss and the touch, made
   of the same flat sprites and bursts as the impact effects (impact_fx).
   ------------------------------------------------------------------------- */
namespace
{
	const Color SERVE_FLOAT(0, 220, 255), SERVE_SPIKE(255, 70, 40);
	const Color SERVE_LOW(255, 214, 60), SERVE_HIGH(255, 140, 40);

	/// colour of the gauge at \p power: cyan float, amber .. orange, red spike
	Color serveColor(float power)
	{
		switch (Serve::type(power))
		{
		case Serve::FLOAT: return SERVE_FLOAT;
		case Serve::SPIKE: return SERVE_SPIKE;
		default: return blend(SERVE_LOW, SERVE_HIGH, power);
		}
	}
}

void LocalGameState::serveEvents()
{
	const unsigned now = std::max(1u, (unsigned)SDL_GetTicks());
	const Color FIRE(255, 150, 40), ICE(130, 225, 255), DUST(255, 226, 170);
	const Vector2 ball = mMatch->getBallPosition();
	for (const MatchEvent& e : mMatch->getEvents())
	{
		if (e.side != LEFT_PLAYER && e.side != RIGHT_PLAYER)
			continue;
		const float p = e.intensity;
		const Serve::Type type = Serve::type(p);
		switch (e.event)
		{
			case MatchEvent::SERVE_LOCK:
			{
				IMGUI& imgui = getIMGUI();
				const bool under = e.intensity < 0.f;
				if (under)
				{
					const float up = -1.f - e.intensity;
					const bool sky = Serve::underSky(up);
					mUnderServeId = mMatch->serveId();
					mServeBadge = imgui.textMgr().translate(sky ? "skyball!" : "underhand");
					mServeBadgeCol = sky ? Color(205, 235, 255) : Color(90, 220, 120);
					mServeBadgeStart = now;
					playSound(SND_BLOCK, sky ? 0.55f : 0.35f);
					if (mine(e.side))
					{
						++mServesSeen;
						Haptics::vibrate(Haptics::Event::SET);
					}
					break;
				}
				if (type == Serve::FLOAT)
					mServeBadge = imgui.textMgr().translate("perfect float!");
				else if (type == Serve::SPIKE)
					mServeBadge = imgui.textMgr().translate("max power!");   // spike or skyball: the touch decides
				else
					mServeBadge = imgui.textMgr().translate("toss") + " " + std::to_string((int)std::lround(p * 100.f)) + "%";
				mServeBadgeCol = serveColor(p);
				mServeBadgeStart = now;
				const bool perfect = type != Serve::NORMAL;
				playSound(perfect ? SND_ABILITY : SND_BLOCK, perfect ? 0.6f : 0.3f);
				if (mine(e.side))
				{
					++mServesSeen;
					Haptics::vibrate(Haptics::Event::SET);
				}
				if (perfect && mImpactFx)
					addImpact(ball, mServeBadgeCol, 0.5f, 0.f);   // light only
				break;
			}
			case MatchEvent::SERVE_TOSS:
				mGaugeFade = now;
				if (mMatch->serveId() == mUnderServeId)
					break;   // underarm / skyball play their own strike sounds & effects
				playSound(SND_SAVE, 0.25f);
				if (mImpactFx)
				{
					// the blob pushes the ball up: stretched, a ring of dust at its feet
					squashBlob(e.side, -0.18f);
					addImpact(Vector2(mMatch->getBlobPosition(e.side).x, GROUND_PLANE_HEIGHT_MAX - 4.f), DUST, 0.45f, 0.f);
				}
				break;
			case MatchEvent::SERVE_HIT:
				mServeHitSide = e.side;
				if (mMatch->serveSkyball())
					break;   // its own effects (SERVE_SKYBALL)
				if (mMatch->serveId() == mUnderServeId)
				{
					// underarm serve played from below: a soft knock, a small
					// green puff under the ball, no shake
					playSound(SND_BLOCK, 0.45f);
					if (mine(e.side))
						Haptics::vibrate(Haptics::Event::SET);
					if (!mImpactFx)
						break;
					const float dir = e.side == LEFT_PLAYER ? 1.f : -1.f;
					const Vector2 strike = ball + Vector2(0.f, 14.f);
					const Vector2 feet(mMatch->getBlobPosition(e.side).x, GROUND_PLANE_HEIGHT_MAX - 4.f);
					addImpact(strike, Color(110, 235, 145), 0.45f, 0.f);
					addUnderStrike(strike, feet, dir, false);
					break;
				}
				if (type == Serve::SPIKE)
				{
					// the max power met in the jump: the perfect spike
					playSound(SND_POWER, 0.55f);
					mServeBadge = getIMGUI().textMgr().translate("perfect spike!");
					mServeBadgeCol = serveColor(p);
					mServeBadgeStart = now;
				}
				if (!mImpactFx)
					break;
				if (type == Serve::FLOAT)
				{
					addImpact(ball, ICE, 0.7f, 0.f);
					squashBlob(e.side, 0.10f);
				}
				else if (type == Serve::SPIKE)
				{
					addImpact(ball, FIRE, 1.3f, 3.f);
					squashBlob(e.side, 0.28f);
					mBallTint = now;   // the warm ring of a smash
					mStepFx.tint = true;
				}
				else
				{
					addImpact(ball, blend(DUST, FIRE, p), 0.7f + 0.5f * p, 2.f * p);
					squashBlob(e.side, 0.10f + 0.15f * p);
				}
				break;
			case MatchEvent::SERVE_SKYBALL:
			{
				// the arrow over the ball blinks until it is back in the picture
				mSkyFlight = true;
				mSkyHigh = false;
				mSkyServeId = mMatch->serveId();
				mSkySteps = 0;
				// the skyball: the charged underhand blow, the ball straight up
				const Color SKY(165, 228, 255);
				mServeBadge = getIMGUI().textMgr().translate("skyball!");
				mServeBadgeCol = SKY;
				mServeBadgeStart = now;
				playSound(SND_POWER, 0.6f);
				if (mine(e.side))
					Haptics::vibrate(Haptics::Event::SPIKE);
				if (!mImpactFx)
					break;
				const float dir = e.side == LEFT_PLAYER ? 1.f : -1.f;
				const Vector2 strike = ball + Vector2(0.f, 14.f);
				const Vector2 feet(mMatch->getBlobPosition(e.side).x, GROUND_PLANE_HEIGHT_MAX - 4.f);
				addImpact(strike, SKY, 0.9f, 1.2f);   // a firm knock, a light shake
				addImpact(feet, DUST, 0.6f, 0.f);
				addUnderStrike(strike, feet, dir, true);
				break;
			}
			case MatchEvent::SERVICE_FAULT:
				mServeFault = now;
				mFaultSide = e.side;
				playSound(SoundManager::WHISTLE, 0.8f);
				break;
			default:
				break;
		}
	}
}

/* The skyball in the air: the arrow over the ball above the screen blinks
   (RenderManager::setSkyballMarker) from the touch until the ball is back in
   the picture, a new serve or a long time at the latest. */
void LocalGameState::skyFlightStep()
{
	if (!mSkyFlight)
		return;
	const float y = mMatch->getBallPosition().y;
	if (y < -40.f)
		mSkyHigh = true;
	// (10 s: a safety net, the flight lasts about three)
	if ((mSkyHigh && y > 0.f) || mMatch->serveId() != mSkyServeId || ++mSkySteps > 75 * 10)
		mSkyFlight = false;
}

/* The perfect float (tuned in doc/dev/vfx/float_vfx.html: afterimages,
   the classic ones, and the "finta"): three pale copies of the ball on its
   path, far apart (one every FLOAT_GHOST_GAP steps), and a pale ball ahead
   on the plain line the eye expects, swaying above and below it, a little
   unsteady, and going on along that line after the break while the real one
   drops dead. The effect grows towards the net, gets stronger at the break,
   then fades. */
namespace
{
	const int FLOAT_GHOSTS = 3;           // copies behind ...
	const int FLOAT_GHOST_GAP = 10;       // ... one every this many steps
	const float FLOAT_GHOST_ALPHA = 0.9f;
	const float FLOAT_PALE = 0.3f;        // 0 = the ball's colours, 1 = all pale
	const int FLOAT_LEAD_STEPS = 7;       // the ball ahead: where the plain line is this many steps on
	const float FLOAT_LEAD_ALPHA = 0.8f;
	const float FLOAT_LEAD_SPREAD = 48.f; // px it sways above / below that line
	const float FLOAT_LEAD_HALF = 30.f;   // steps from above to below
	const float FLOAT_LEAD_BEND = 0.85f;  // a slower sine bends the sway (0 = regular)
	const float FLOAT_LEAD_JITTER = 5.5f; // px
	const float FLOAT_FADE_IN = 140.f;    // px after the touch to full strength

	float smooth01(float x)
	{
		x = std::max(0.f, std::min(1.f, x));
		return x * x * (3.f - 2.f * x);
	}
}

void LocalGameState::floatFxStep()
{
	FloatFx& f = mFloatFx;
	if (mMatch->floatFlying())
	{
		if (!f.on || f.endSince >= 0)
			f = FloatFx();   // a new float
		f.on = true;
	}
	else if (!f.on)
		return;
	else if (++f.endSince > 12)
	{
		f = FloatFx();      // touched (or down) and faded out
		return;
	}
	// the break counts on after the touch too (the copies keep fading)
	if (f.brokeSince >= 0 || mMatch->floatBroken())
		++f.brokeSince;
	++f.steps;
	if (f.steps == 1)
	{
		f.start = mMatch->getBallPosition();
		f.startVel = mMatch->getBallVelocity();
		const unsigned id = (unsigned)mMatch->serveId();
		f.phase = 6.283f * hash01(id * 7919u + 13u);
		f.phase2 = 6.283f * hash01(id * 104729u + 7u);
	}
	f.trail.push_back(mMatch->getBallPosition());
	const std::size_t keep = FLOAT_GHOSTS * FLOAT_GHOST_GAP + 1;
	if (f.trail.size() > keep)
		f.trail.erase(f.trail.begin(), f.trail.begin() + (f.trail.size() - keep));
}

void LocalGameState::queueFloatFx()
{
	const FloatFx& f = mFloatFx;
	if (!mImpactFx || !f.on || f.trail.empty())
		return;
	// the strength: growing towards the net, a little more just after the
	// break, then fading
	const Vector2 ball = f.trail.back();
	float k = std::max(0.f, std::min(1.f, std::fabs(ball.x - f.start.x) / FLOAT_FADE_IN + 0.15f));
	if (f.brokeSince >= 0)
		k = f.brokeSince < 8 ? 1.25f : std::max(0.f, 1.25f - (f.brokeSince - 8) / 22.f);
	if (f.endSince >= 0)
		k *= std::max(0.f, 1.f - f.endSince / 12.f);
	k = std::min(1.25f, k);
	if (k <= 0.f)
		return;
	RenderManager& rm = getApp().getRenderManager();
	const Color pale(255 - (int)std::lround(29 * FLOAT_PALE), 255 - (int)std::lround(17 * FLOAT_PALE), 255);
	auto ghost = [&](const Vector2& at, float a)
	{
		if (a > 0.004f)
			rm.addBallGhost(at, pale, a * (1.f - 0.5f * FLOAT_PALE), a * FLOAT_PALE * 0.8f);
	};
	const float boost = f.brokeSince >= 0 ? 1.3f : 1.f;
	const float st = (float)f.steps;
	// the copies: on the path, the older the fainter
	const int n = (int)f.trail.size() - 1;
	for (int i = FLOAT_GHOSTS; i >= 1; --i)
	{
		const int idx = n - i * FLOAT_GHOST_GAP;
		if (idx < 0)
			continue;
		const float t = i / float(FLOAT_GHOSTS + 1);
		ghost(f.trail[idx], FLOAT_GHOST_ALPHA * k * boost * (1.f - t));
	}
	// ahead: the plain line from the first step (no hang, no dead: after the
	// break it goes on deep), swaying across it
	if (f.endSince < 0)
	{
		// (after the break it fades with the rest, k)
		const float a = FLOAT_LEAD_ALPHA * std::min(1.f, k);
		const float s = st - 1.f + FLOAT_LEAD_STEPS;   // steps since the first one
		const float g = BALL_GRAVITATION * Serve::FLOAT_BASE_GRAVITY;
		Vector2 at = f.start + f.startVel * s + Vector2(0.f, 0.5f * g * s * s);
		const float w = 3.14159265f / FLOAT_LEAD_HALF;
		const float sway = (1.f - FLOAT_LEAD_BEND) * std::sin(st * w + f.phase) + FLOAT_LEAD_BEND * std::sin(st * w * 0.47f + f.phase2);
		at.y = std::min(GROUND_PLANE_HEIGHT_MAX - BALL_RADIUS, at.y + sway * FLOAT_LEAD_SPREAD * smooth01(st / 18.f));
		at.x += FLOAT_LEAD_JITTER * (0.6f * std::sin(st * 0.21f + 0.7f) + 0.4f * std::sin(st * 0.37f + 2.f));
		at.y += FLOAT_LEAD_JITTER * (0.6f * std::sin(st * 0.17f + 1.f) + 0.4f * std::sin(st * 0.31f + 4.f));
		ghost(at, a);
	}
}

/* The skyball leaving: a short airy trail behind the rising ball (a ball
   hit hard from below, not a rocket), fading as it climbs out of the picture. */
void LocalGameState::drawSkyComet(const Vector2& ball)
{
	const Vector2 v = mMatch->getBallVelocity();
	const float speed = v.length();
	if (!mSkyFlight || mSkyHigh || v.y >= 0.f || speed < 1.f || ball.y < -60.f)
		return;
	RenderManager& rm = getApp().getRenderManager();
	const float k = std::min(1.f, -v.y / 14.f) * std::min(1.f, std::max(0.f, ball.y) / 250.f + 0.3f);
	const Vector2 back = v.scale(-1.f / speed);
	const Color AIR(225, 242, 255);
	for (int i = 1; i <= 4; ++i)
	{
		const float t = i / 4.f;
		const Vector2 at = ball + back.scale(10.f + 16.f * i);
		rm.drawSprite("gfx/fx_puff.bmp", at, 40.f * (1.f - 0.45f * t), 0.f, AIR, 0.35f * k * (1.f - t));
	}
}

void LocalGameState::drawServeFx(const Vector2& ball)
{
	if (!mMatch->serveBeta())
		return;
	// where the receiver's jump starts being limited (receiveJumpLimitX): a
	// thin, low mark on the floor, only while the limit is actually in force,
	// so a (dis)advantage never surprises - not gated by mImpactFx, it's
	// gameplay information, not a cosmetic effect
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (!mMatch->receiveLimited(side))
			continue;
		RenderManager& rm = getApp().getRenderManager();
		const float x = mMatch->receiveJumpLimitX(side);
		rm.drawOverlay(0.16f, Vector2(x - 5.f, 486.f), Vector2(x + 5.f, 500.f), Color(235, 240, 245));
		rm.drawOverlay(0.5f, Vector2(x - 1.f, 486.f), Vector2(x + 1.f, 500.f), Color(235, 240, 245));
	}
	if (!mImpactFx)
	{
		mUnderStrikes.clear();
		return;
	}
	drawSkyComet(ball);
	RenderManager& rm = getApp().getRenderManager();
	const unsigned now = SDL_GetTicks();

	// underarm & skyball launch VFX (recorded in StepFx so replays show them too)
	for (std::size_t i = 0; i < mUnderStrikes.size();)
	{
		const UnderStrike& u = mUnderStrikes[i];
		const float dur = u.sky ? 420.f : 300.f;
		const float age = (now - u.start) / dur;
		if (age >= 1.f)
		{
			mUnderStrikes.erase(mUnderStrikes.begin() + i);
			continue;
		}
		const float k = 1.f - age;
		const float ease = std::sqrt(age);
		const Color col = u.sky ? Color(145, 222, 255) : Color(110, 235, 145);
		const Color core = u.sky ? Color(240, 252, 255) : Color(235, 255, 195);
		// a soft flash where the hands met the ball
		rm.drawGlow(u.pos, (u.sky ? 70.f : 40.f) * (0.5f + 0.5f * k), col, (u.sky ? 0.7f : 0.4f) * k);
		// one ring opening under it
		rm.drawSprite("gfx/fx_ring.bmp", u.pos, (u.sky ? 40.f + 90.f * ease : 30.f + 50.f * ease), 0.f, col, 0.75f * k);
		// a few sparks off the touch, forward and up (the way the hands went)
		const int sparks = u.sky ? 5 : 3;
		for (int s = 0; s < sparks; ++s)
		{
			const float f = (s / float(sparks - 1)) - 0.5f;   // -0.5 .. 0.5
			const float ang = -1.5708f + u.dir * (u.sky ? 0.15f : 0.45f) + f * 0.9f;
			const float dist = (10.f + (u.sky ? 70.f : 40.f) * ease) * (1.f - 0.2f * std::fabs(f));
			const Vector2 spPos = u.pos + Vector2(std::cos(ang) * dist, std::sin(ang) * dist);
			rm.drawSprite("gfx/fx_spark.bmp", spPos, (u.sky ? 24.f : 16.f) * (1.f - 0.4f * age),
			              ang * 57.2958f, s % 2 == 0 ? core : col, 0.85f * k);
		}
		++i;
	}

	const PlayerSide server = mMatch->server();
	if (server == NO_PLAYER)
		return;
	const Serve::Phase phase = mMatch->servePhase();
	const Color col = serveColor(mMatch->servePower());
	// the serve line on the sand until the touch: white while the server is
	// on the ground (it stays behind it), gold while it flies over it
	if (!mMatch->serveHit() && phase != Serve::NONE)
	{
		const float zx = server == LEFT_PLAYER ? Serve::ZONE_NET : RIGHT_PLANE - Serve::ZONE_NET;
		const bool flying = phase == Serve::TOSS && mMatch->getBlobPosition(server).y < GROUND_PLANE_HEIGHT - 0.5f;
		const Color lc = flying ? Color(255, 214, 60) : Color(255, 255, 255);
		rm.drawOverlay(0.55f, Vector2(zx - 2.f, 470.f), Vector2(zx + 2.f, 502.f), lc);
		for (int k = -2; k <= 2; ++k)   // a short dashed mark along the sand
			rm.drawOverlay(0.4f, Vector2(zx + 9.f * k - 3.f, 499.f), Vector2(zx + 9.f * k + 3.f, 503.f), lc);
	}
	if (mMatch->serveStriking())
	{
		// the swing (Serve::swing): nothing loud. The skyball gathers its
		// charge: a cold glow round the ball that grows while the blob bends,
		// then a ring that closes on the ball as the hands come forward
		const bool sky = mMatch->serveStrikeSky();
		const float p = mMatch->serveStrikeProgress();
		if (sky)
		{
			const Color scol(155, 225, 255);
			const float charge = std::min(1.f, p / 0.86f);
			const float breath = 0.85f + 0.15f * std::sin(now * 0.010f);
			rm.drawGlow(ball, 40.f + 30.f * charge, scol, (0.15f + 0.45f * charge) * breath);
			if (p > 0.6f)
			{
				const float r = std::min(1.f, (p - 0.6f) / 0.4f);
				rm.drawSprite("gfx/fx_ring.bmp", ball, 120.f - 55.f * r, 0.f, scol, 0.25f + 0.45f * r);
			}
		}
	}
	else if (phase == Serve::HOLD || phase == Serve::LOCK)
	{
		// a thin ring pulses round the ball in the hands, in the colour of the gauge
		const float pulse = 0.5f + 0.5f * std::sin(now * 0.012f);
		rm.drawSprite("gfx/fx_ring.bmp", ball, 72.f + 8.f * pulse, 0.f, col, phase == Serve::LOCK ? 0.85f : 0.35f + 0.25f * pulse);
	}
	else if (phase == Serve::TOSS && !mMatch->serveHit())
	{
		// the toss: a light trail under the rising ball, gone at the top (the
		// top must stay clear to time the touch)
		const float rise = mMatch->getBallVelocity().y / Serve::TOSS_VY;
		if (rise > 0.f)
			for (int k = 1; k <= 3; ++k)
				rm.drawSprite("gfx/fx_spark.bmp", ball + Vector2(0, 22.f + 16.f * k), 24.f - 4.f * k, 90.f,
				              col, rise * (1.f - 0.25f * k));
	}
}

/* The underhand serve's button, where the power button is: green, a ball
   and the arc it flies from the hands; lit and pulsing while the underhand
   serve is chosen. */
void LocalGameState::drawServeButton()
{
	IMGUI& imgui = getIMGUI();
	RenderManager& rm = getApp().getRenderManager();
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (!serveButtonShown(side))
			continue;
		const bool on = mMatch->serveUnderChosen() || mMatch->servePhase() == Serve::LOCK;
		const bool hold = mMatch->servePhase() == Serve::HOLD;
		const Vector2 c = abilityButton(side);   // (drawn mirrored with the scene, like the power button)
		MatchHud::serveUnderButton(imgui, rm, c, side, on, hold);
		// mouse (desktop): a click toggles it too
		const Vector2 touch(BUTTON_TOUCH, BUTTON_TOUCH);
		if (hold && imgui.doClickArea(GEN_ID, c - touch, c + touch) && BLOBBY_ON_DESKTOP)
		{
			playSound(SND_BLOCK, mMatch->serveUnderChosen() ? 0.25f : 0.45f);
			if (mLan)
				tapPower(side, 0);
			else
				mMatch->toggleServeUnder(side);
		}
	}
}

void LocalGameState::drawServeHud()
{
	IMGUI& imgui = getIMGUI();
	const unsigned now = SDL_GetTicks();
	const PlayerSide server = mMatch->server();
	const Serve::Phase phase = mMatch->servePhase();

	// the receiver's lower jump: a faint dashed line over the human blob at the
	// highest its head can reach now; gone with its first touch
	for (PlayerSide p : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (!mine(p) || !mMatch->receiveLimited(p))
			continue;
		const float f = mMatch->jumpFactor(p);
		// jump height goes with the square of the speed, over the gravity
		const float rise = BLOBBY_MAX_JUMP_HEIGHT * f * f / mMatch->gravityFactor(p);
		const float y = GROUND_PLANE_HEIGHT - rise - BLOBBY_HEIGHT / 2.f - 6.f;
		const float x = blobPos(p).x;
		const float a = 0.55f + 0.15f * std::sin(now * 0.006f);
		const Color c(200, 230, 255);
		// a dark edge under it so it reads on a light sky too
		for (int k = -3; k <= 2; ++k)
		{
			const float x0 = x + k * 16.f + 2.f, x1 = x0 + 11.f;
			imgui.doOverlay(GEN_ID, Vector2(x0 - 1.f, y - 1.f), Vector2(x1 + 1.f, y + 5.f), Color(10, 10, 24), 0.4f * a);
			imgui.doOverlay(GEN_ID, Vector2(x0, y), Vector2(x1, y + 4.f), c, a);
		}
		// a small arrow down in the middle: the ceiling
		imgui.doOverlay(GEN_ID, Vector2(x - 5.f, y + 6.f), Vector2(x + 5.f, y + 9.f), c, a);
		imgui.doOverlay(GEN_ID, Vector2(x - 3.f, y + 9.f), Vector2(x + 3.f, y + 12.f), c, a);
		imgui.doOverlay(GEN_ID, Vector2(x - 1.5f, y + 12.f), Vector2(x + 1.5f, y + 15.f), c, a);
	}

	// around the ball in the server's hands: the arrow of the toss swinging
	// from behind to ahead (HOLD), then fixed while the gauge swings around
	// the ball (CHARGE: jump held); the last stretch ahead of the arrow, in
	// green, is the underhand serve
	float alpha = 0.f;
	if (mMatch->serverRepositioning())
		alpha = 0.f;
	else if (mMatch->serveStriking())
		alpha = std::max(0.f, 1.f - 5.f * mMatch->serveStrikeProgress());   // gone early in the swing
	else if (phase == Serve::HOLD || phase == Serve::CHARGE || phase == Serve::LOCK)
		alpha = 1.f;
	else if (phase == Serve::TOSS && mGaugeFade && now - mGaugeFade < 150)
		alpha = 1.f - (now - mGaugeFade) / 150.f;
	const bool wasMirror = imgui.mirror();
	if (alpha > 0.f && server != NO_PLAYER && (!mHideOpponentServe || mine(server)))
	{
		imgui.setMirror(false);   // drawn on the screen as it is, over the blob it belongs to
		const bool serverOnLeft = (server == LEFT_PLAYER) != mLanMirror;
		Vector2 c = mMatch->getBallPosition();
		if (mLanMirror)
			c.x = 800.f - c.x;
		const bool under = phase == Serve::LOCK || mMatch->serveUnderChosen();
		MatchHud::serveGauge(imgui, *mMatch, c, serverOnLeft, alpha);
		// the words, the first serves of a player; the underhand serve always
		const float ty = c.y - 128.f;
		const int left = Serve::AUTO_LOCK - mMatch->serveStep();
		if (under && (phase == Serve::LOCK || phase == Serve::HOLD))
			imgui.doText(GEN_ID, Vector2(c.x, ty), imgui.textMgr().translate("underhand"), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		else if (mine(server) && mServesSeen < 3 && phase == Serve::HOLD && left > Serve::COUNTDOWN)
		{
			imgui.doText(GEN_ID, Vector2(c.x, ty), imgui.textMgr().translate("hold jump: the arrow"), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
			imgui.doText(GEN_ID, Vector2(c.x, ty + 22.f), imgui.textMgr().translate("green button: underhand"), TF_ALIGN_CENTER | TF_SMALL_FONT);
		}
		else if (mine(server) && mServesSeen < 3 && phase == Serve::CHARGE && left > Serve::COUNTDOWN)
			imgui.doText(GEN_ID, Vector2(c.x, ty), imgui.textMgr().translate("let go: the toss"), TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		// the last 3 s to serve: a countdown over the ball (with a tick each second)
		if ((phase == Serve::HOLD || phase == Serve::CHARGE || phase == Serve::LOCK) && mine(server) && left <= Serve::COUNTDOWN && left > 0)
		{
			const int secs = (left + 74) / 75;
			const float frac = (left % 75) / 75.f;   // 1 at the start of the second .. 0
			if (secs != mCountdownShown)
			{
				mCountdownShown = secs;
				playSound(SND_BLOCK, 0.35f);
			}
			const float pop = 1.f + 0.25f * frac * frac;
			const Vector2 cc(c.x, ty - 20.f);
			imgui.doOverlay(GEN_ID, cc - Vector2(24 * pop, 22 * pop), cc + Vector2(24 * pop, 22 * pop), Color(10, 10, 24), 0.8f);
			imgui.doOverlay(GEN_ID, cc + Vector2(-24 * pop, 19 * pop), cc + Vector2(24 * pop, 22 * pop), secs == 1 ? Color(232, 86, 78) : ui::ACCENT, 1.f);
			imgui.doText(GEN_ID, cc - Vector2(0, 14), std::to_string(secs), TF_ALIGN_CENTER | TF_HIGHLIGHT);
		}
		else
			mCountdownShown = 0;
		imgui.setMirror(wasMirror);
	}

	// the badge of the lock: pops up high over the gauge and is gone before
	// the toss tops out (the ball must stay clear to time the touch)
	if (mServeBadgeStart && now - mServeBadgeStart < 600 && server != NO_PLAYER && (!mHideOpponentServe || mine(server)))
	{
		imgui.setMirror(false);
		const bool serverOnLeft = (server == LEFT_PLAYER) != mLanMirror;
		const float t = (now - mServeBadgeStart) / 600.f;
		const float cx = serverOnLeft ? 200.f : 600.f;
		const float y = 92.f - 6.f * std::min(1.f, t * 5.f);
		const float k = t < 0.75f ? 1.f : (1.f - t) / 0.25f;
		imgui.doOverlay(GEN_ID, Vector2(cx - 110, y - 4), Vector2(cx + 110, y + 26), Color(0, 0, 0), 0.55f * k);
		imgui.doOverlay(GEN_ID, Vector2(cx - 110, y + 23), Vector2(cx + 110, y + 26), mServeBadgeCol, k);
		imgui.doText(GEN_ID, Vector2(cx, y), mServeBadge, TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		imgui.setMirror(wasMirror);
	}

	// a service fault: a small system error over the server's half, in the
	// game's own panels. It pops in with a short glitch, stays a moment, fades
	if (mServeFault && now - mServeFault < 1500 && mFaultSide != NO_PLAYER)
	{
		imgui.setMirror(false);
		const bool faultOnLeft = (mFaultSide == LEFT_PLAYER) != mLanMirror;
		const float t = (now - mServeFault) / 1000.f;
		const float in = std::min(1.f, t / 0.08f) * std::min(1.f, (1.5f - t) / 0.3f);
		const float cx = faultOnLeft ? 200.f : 600.f;
		// the first 0.18 s the window jumps sideways and blinks, like a broken frame
		const bool glitch = t < 0.18f;
		const unsigned frame = now / 40;
		const float jitter = glitch ? ((frame * 37u) % 9 - 4.f) * 2.f : 0.f;
		if (!(glitch && frame % 3 == 0))
		{
			const float x0 = cx - 110 + jitter, x1 = cx + 110 + jitter, y0 = 120, y1 = 172;
			imgui.doOverlay(GEN_ID, Vector2(x0, y0), Vector2(x1, y1), Color(10, 10, 24), 0.85f * in);
			// title bar: thin, in the accent colour, with a small red dot
			imgui.doOverlay(GEN_ID, Vector2(x0, y0), Vector2(x1, y0 + 4), ui::ACCENT, in);
			imgui.doOverlay(GEN_ID, Vector2(x0 + 8, y0 + 12), Vector2(x0 + 16, y0 + 20), Color(232, 86, 78), in);
			imgui.doText(GEN_ID, Vector2(x0 + 24, y0 + 8), "error", TF_SMALL_FONT);
			imgui.doText(GEN_ID, Vector2(cx + jitter, y0 + 28), imgui.textMgr().translate("service fault"),
			             TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		}
		if (glitch)
		{
			// two thin torn lines across the half
			const float hx0 = cx - 200, hx1 = cx + 200;
			const float ya = 110.f + (frame * 53u) % 80, yb = 150.f + (frame * 29u) % 60;
			imgui.doOverlay(GEN_ID, Vector2(hx0, ya), Vector2(hx1, ya + 2), ui::ACCENT, 0.5f);
			imgui.doOverlay(GEN_ID, Vector2(hx0, yb), Vector2(hx1, yb + 3), Color(0, 0, 0), 0.6f);
		}
		imgui.setMirror(wasMirror);
	}
}

/* ---------------------------------------------------------------------------
   Match statistics (the second page of the winner card): touches, smashes,
   powers, points won in a rally with a power or with a power shot, the best
   run of points, aces (points the opponent never touched), and with the
   advanced serve the perfect locks and the service faults.
   ------------------------------------------------------------------------- */
