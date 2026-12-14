/*=============================================================================
Blobby Volley 3 - the dark self: its cinematic and its powers in the match
(Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

/* Members of LocalGameState for the secret boss after the ng+ (Story.h: the
   dark self). The match is prepared as usual (init), then this cinematic runs
   before the power picker, on the field itself:

   DARK_INTRO   the dark beach fades in; the hero, and the awakened emperor
                on the other side of the net
   DARK_BOAST   the talk: the emperor gives his warning, the hero boasts
                (we are the real blobby volley now)
   DARK_SURGE   the hero flickers between a blinding glow and black, the dark
                aura tears out of him in bursts, the ground quakes harder and
                harder
   DARK_SCREAM  the hero cries out (the quake goes on under the line)
   DARK_SPLIT   a flash: the darkness leaves the hero as a copy of him, grey
                as ash in its aura, and leaps over the net; the emperor steps
                back into the dark. It takes the hero's rainbow with it: the
                hero plays the match in its own plain colour
   DARK_TALK    the dark self, the hero and the emperor
   DARK_FIGHT   "fight!", then the match (the power picker, the coin toss)

   In the match the dark self has the clone (ninja) and three wild powers
   (DarkSelfPowers); its script plays them (ScriptedInputSource powers). */

#include "LocalGameState.h"

#include <algorithm>
#include <cmath>

#include <SDL.h>

#include "BlobbyApp.h"
#include "DarkAura.h"
#include "DuelMatch.h"
#include "Haptics.h"
#include "IMGUI.h"
#include "InputManager.h"
#include "RenderManager.h"
#include "SoundManager.h"
#include "TextManager.h"
#include "UserConfig.h"

namespace
{
	enum DarkPhase { DARK_NONE, DARK_INTRO, DARK_BOAST, DARK_SURGE, DARK_SCREAM, DARK_SPLIT, DARK_TALK, DARK_FIGHT,
	                 DARK_DONE };
	const unsigned DARK_MS[] = {0, 1400, 0, 4800, 0, 3600, 0, 1500, 0};

	const Color EMPEROR_COLOR(255, 0, 0);   // the ng+ emperor: his own red, a giant

	float smoothstep(float x)
	{
		x = std::max(0.f, std::min(1.f, x));
		return x * x * (3 - 2 * x);
	}

	Color mixColor(const Color& a, const Color& b, float t)
	{
		return Color(int(a.r + (b.r - a.r) * t), int(a.g + (b.g - a.g) * t), int(a.b + (b.b - a.b) * t));
	}

	float noise(unsigned n)
	{
		n = (n << 13) ^ n;
		return ((n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7fffffffu) / float(0x7fffffff);
	}
}

LocalGameState* LocalGameState::darkSelf(bool resume)
{
	auto* s = new LocalGameState();
	s->mDarkSelf = true;
	s->mResume = resume;
	s->mDarkOpponent = Story::darkSelfMatch();
	s->mDarkPowers = DarkSelfPowers((unsigned)SDL_GetTicks() * 2246822519u | 1u);
	return s;
}

void LocalGameState::startDarkScene()
{
	RenderManager& rm = getApp().getRenderManager();
	// on the right the emperor first: the dark self comes out of the hero
	// (his own size: the ng+ final was a friend's match, no transformation)
	rm.setBlobParts(RIGHT_PLAYER, Story::parts(Story::baseMatches().back().look, RIGHT_PLAYER));
	rm.setBlobLook(RIGHT_PLAYER, 1.f, 1.f);
	// the first beach as the emperor left it: the dark takes it at the split
	rm.setBackground(std::string("backgrounds/") + Story::FINAL_BACKGROUND);
	mDarkAura[RIGHT_PLAYER] = false;   // not yet
	mDarkBeat = 0;
	startDarkPhase(DARK_INTRO);
	getInputMgr().suppressTouchUntilRelease();
}

bool LocalGameState::darkSceneRunning() const
{
	return mDarkSelf && mDarkPhase > DARK_NONE && mDarkPhase < DARK_DONE;
}

void LocalGameState::startDarkPhase(int phase)
{
	mDarkPhase = phase;
	mDarkStart = std::max(1u, (unsigned)SDL_GetTicks());
	mDarkFlag = false;
	// the talks share the dialogue of the emperor's cinematic (cineTalk)
	mCineLine = 0;
	mCineLineStart = mDarkStart;
	mCineLineDone = false;
}

float LocalGameState::darkProgress() const
{
	const unsigned length = DARK_MS[mDarkPhase];
	return length ? std::min(1.f, (SDL_GetTicks() - mDarkStart) / float(length)) : 1.f;
}

void LocalGameState::finishDarkScene()
{
	RenderManager& rm = getApp().getRenderManager();
	mDarkPhase = DARK_DONE;
	// no rainbow against the dark self (also when the scene was skipped or
	// the match resumed): the dark aura swallowed it
	mMatch->getPlayer(LEFT_PLAYER).setOscillating(false);
	// the dark beach (also when the scene was skipped or the match resumed)
	if (rm.setBackground(std::string("backgrounds/") + Story::VOID_BACKGROUND))
		mRulesBackground = true;
	rm.setBlobParts(RIGHT_PLAYER, Story::parts(mDarkOpponent.look, RIGHT_PLAYER));
	rm.setBlobLook(RIGHT_PLAYER, 1.f, 1.f);
	rm.applyCamera(Vector2(400, 300), 1.f);
	mDarkAura[RIGHT_PLAYER] = true;
	mLog.note(*mMatch, "the dark self steps out of the hero: the clone (ninja) and three wild powers");
	getInputMgr().suppressTouchUntilRelease();   // the last tap does not pick a power
}

void LocalGameState::stepDarkScene()
{
	RenderManager& rm = getApp().getRenderManager();
	IMGUI& g = getIMGUI();
	const unsigned now = SDL_GetTicks();
	const float t = now / 1000.f;
	const float p = darkProgress();
	const Vector2 hero = mMatch->getBlobPosition(LEFT_PLAYER);
	const Vector2 right = mMatch->getBlobPosition(RIGHT_PLAYER);
	const PlayerIdentity& heroId = mMatch->getPlayer(LEFT_PLAYER);
	const Color heroColor = heroId.getOscillating() ? rm.getOscillationColor() : heroId.getStaticColor();
	const Color darkColor(mDarkOpponent.look.r, mDarkOpponent.look.g, mDarkOpponent.look.b);
	const Color matter(30, 28, 40);   // the trail of the leap

	// how torn the hero is: nothing before the surge, growing through it,
	// all of it while he cries out, gone once the darkness has left him
	float torment = 0.f;
	if (mDarkPhase == DARK_SURGE)
		torment = 0.25f + 0.75f * p;
	else if (mDarkPhase == DARK_SCREAM)
		torment = 1.f;
	else if (mDarkPhase == DARK_SPLIT)
		torment = std::max(0.f, 1.f - p * 4.f);
	// the flicker: irregular, faster as it grows; dark or blinding
	const unsigned slice = now / (unsigned)(150.f - 95.f * torment);
	const bool darkNow = torment > 0.f && noise(slice) < 0.35f + 0.3f * torment;
	const bool lightNow = torment > 0.f && !darkNow && noise(slice * 7u + 3u) < 0.45f;

	// the colours (the steps of the match are not running: set them for the frame)
	Color heroNow = heroColor;
	if (darkNow)
		heroNow = mixColor(heroColor, Color(8, 6, 12), 0.75f);   // swallowed by the dark
	else if (lightNow)
		heroNow = mixColor(heroColor, Color(255, 255, 255), 0.7f);
	rm.setBlobColor(LEFT_PLAYER, heroNow);
	if (mDarkPhase == DARK_SPLIT && !mDarkFlag)
	{
		// the flash of the split: the darkness tears out of the hero, the
		// shockwave pushes the emperor aside
		mDarkFlag = true;
		// the darkness takes the hero's rainbow with it: against the dark self
		// it is only its own plain colour
		mMatch->getPlayer(LEFT_PLAYER).setOscillating(false);
		// under the flash the beach goes dark
		if (rm.setBackground(std::string("backgrounds/") + Story::VOID_BACKGROUND))
			mRulesBackground = true;
		playSound("sounds/metal.wav", 1.f);
		playSound("sounds/power.wav", 1.f);
		Haptics::vibrate(Haptics::Event::POINT);
		mShakeAmp = 16.f;
		mShakeStart = std::max(1u, now);
	}

	// the emperor stays the right blob of the scene: on his spot, pushed to
	// the side of the court by the split (a hop back), watching from there;
	// once the fight is on he walks off the beach
	const Vector2 aside(right.x + 150.f, right.y);
	Vector2 emperor = right;
	if (mDarkPhase == DARK_SPLIT)
	{
		const float k = smoothstep(p / 0.4f);
		emperor = right + (aside - right).scale(k);
		emperor.y -= std::sin(std::min(1.f, p / 0.4f) * 3.14159f) * 60.f;
	}
	else if (mDarkPhase == DARK_TALK || mDarkPhase == DARK_FIGHT)
	{
		// once he has said his last word he walks off the beach: the hero is
		// alone with it
		const auto& talk = Story::darkSelfTalk();
		int last = -1;
		for (int i = 0; i < (int)talk.size(); ++i)
			if (talk[i].who == Story::EMPEROR)
				last = i;
		if (!mDarkLeave && (mDarkPhase == DARK_FIGHT || mCineLine > last))
			mDarkLeave = std::max(1u, now);
		const float walk = mDarkLeave ? smoothstep((now - mDarkLeave) / 1800.f) : 0.f;
		emperor = aside + Vector2(260.f * walk, 0.f);
		if (walk > 0.f && walk < 1.f)
			emperor.y -= std::fabs(std::sin((now - mDarkLeave) / 1000.f * 9.f)) * 8.f;   // his steps
	}
	rm.setBlobColor(RIGHT_PLAYER, EMPEROR_COLOR);
	rm.setBlobLook(RIGHT_PLAYER, 1.f, 1.f);   // his own size: no transformation in the ng+

	// the dark self: the copy of the hero (drawn with the hero's parts), out of
	// him during the split, on the emperor's old spot from then on
	const bool splitting = mDarkPhase == DARK_SPLIT && p >= 0.08f;
	const bool copyShown = splitting || mDarkPhase > DARK_SPLIT;
	Vector2 copy = right;
	float solid = 1.f;
	if (mDarkPhase == DARK_SPLIT)
	{
		const float k = smoothstep((p - 0.08f) / 0.9f);
		copy = hero + (right - hero).scale(k);
		copy.y -= std::sin(k * 3.14159f) * 230.f;   // the leap
		solid = std::min(1.f, 0.4f + k);            // a ghost first, solid once it is free
		if (p >= 0.97f && !mDarkAura[RIGHT_PLAYER])
		{
			// landed: a heavy blow on the other side
			mDarkAura[RIGHT_PLAYER] = true;
			mShakeAmp = 12.f;
			mShakeStart = std::max(1u, now);
			playSound("sounds/block.wav", 0.9f);
		}
	}

	// the quake: tremors, harder and closer together as the darkness grows
	if (torment > 0.05f && now - mDarkBeat > (unsigned)(520.f - 330.f * torment))
	{
		mDarkBeat = now;
		mShakeAmp = 3.f + 9.f * torment;
		mShakeStart = std::max(1u, now);
		if (noise(now) < 0.6f)
			playSound("sounds/block.wav", 0.25f + 0.35f * torment);
		if (torment > 0.5f)
			Haptics::vibrate(Haptics::Event::SET);
	}

	// the hero's aura, drawn with the field: it tears out of him in bursts
	const float burst = darkNow ? 1.f : 0.25f + 0.35f * torment * (0.5f + 0.5f * std::sin(t * 9.f));
	const float heroAura = torment > 0.f ? burst * torment : 0.f;
	rm.setBlobAura(LEFT_PLAYER, heroAura, heroColor);
	rm.setBlobAura(RIGHT_PLAYER, 0.f, EMPEROR_COLOR);

	// the field (no score, no names: a scene), the emperor where he stands now
	DuelMatchState scene = mMatch->getState();
	scene.worldState.blobPosition[RIGHT_PLAYER] = emperor;
	rm.drawGame(scene);

	// the dark falls on the beach
	float dark = 0.f;
	switch (mDarkPhase)
	{
		case DARK_INTRO: dark = 0.75f * (1.f - smoothstep(p)) + 0.25f; break;
		case DARK_BOAST: dark = 0.25f; break;
		case DARK_SURGE: dark = 0.25f + 0.3f * p; break;
		case DARK_SCREAM: dark = 0.55f; break;
		case DARK_SPLIT: dark = 0.55f - 0.15f * p; break;
		case DARK_TALK: dark = 0.4f; break;
		case DARK_FIGHT: dark = 0.4f * (1.f - smoothstep(p)); break;
		default: break;
	}
	rm.drawOverlay(dark, Vector2(0, 0), Vector2(800, 600), Color(6, 2, 10));


	// the hero: the light fights the darkness
	if (torment > 0.f)
	{
		if (lightNow)
			rm.drawGlow(hero, 60.f + 40.f * torment, Color(255, 250, 230), 0.55f);
		// cracks of light rising from him
		for (int i = 0; i < 6; ++i)
		{
			const float ph = std::fmod(t * 1.4f + i * 0.17f, 1.f);
			const float x = hero.x + std::sin(i * 12.9898f + t) * 40.f;
			rm.drawGlow(Vector2(x, hero.y + 30.f - ph * 160.f), 6.f + 6.f * (1.f - ph), Color(200, 190, 255),
			            (1.f - ph) * 0.6f * torment);
		}
	}
	if (mDarkPhase == DARK_SPLIT)
	{
		const float flash = std::max(0.f, 1.f - p * 5.f);
		if (flash > 0.f)
			rm.drawOverlay(0.85f * flash, Vector2(0, 0), Vector2(800, 600), Color(235, 230, 255));
		// a trail of matter where the copy passed
		const float k = smoothstep((p - 0.08f) / 0.9f);
		for (int i = 1; i <= 4 && splitting && p < 0.97f; ++i)
		{
			const float kk = std::max(0.f, k - i * 0.06f);
			Vector2 q = hero + (right - hero).scale(kk);
			q.y -= std::sin(kk * 3.14159f) * 230.f;
			rm.drawSprite("gfx/fx_puff.bmp", q, 50.f - 7.f * i, t * 90.f + i * 40.f, matter, 0.5f - 0.1f * i);
		}
	}
	if (copyShown)
	{
		// the hero's blob in ash grey, its eyes the ones of black fire (the
		// hero's eyes hidden for this one draw: setBlobAura of the left blob)
		DarkAura::back(rm, copy, 1.f, t, darkColor, solid);
		rm.setBlobAura(LEFT_PLAYER, 1.f, heroColor);
		rm.drawBlobOf(LEFT_PLAYER, copy, DarkAura::darkenBlob(darkColor, solid));
		rm.setBlobAura(LEFT_PLAYER, heroAura, heroColor);
		DarkAura::front(rm, copy, 1.f, t, darkColor, solid);
	}

	// the phases
	switch (mDarkPhase)
	{
		case DARK_INTRO:
			if (p >= 1.f)
				startDarkPhase(DARK_BOAST);
			break;
		case DARK_BOAST:
			if (cineTalk(Story::darkSelfBoast()))
			{
				startDarkPhase(DARK_SURGE);
				playSound("sounds/power.wav", 0.6f);
			}
			break;
		case DARK_SURGE:
		{
			// his cry, as big letters shaking over him
			if (p > 0.35f)
			{
				const Vector2 c(hero.x + std::sin(t * 41.f) * 6.f * torment, hero.y - 130.f + std::cos(t * 37.f) * 4.f);
				g.doText(GEN_ID, c, std::string("a") + std::string(2 + int(6 * p), 'a') + "rgh!", TF_ALIGN_CENTER | TF_HIGHLIGHT);
			}
			if (!mDarkFlag && p > 0.35f)
			{
				mDarkFlag = true;
				playSound("sounds/metal.wav", 0.7f);
			}
			if (p >= 1.f)
				startDarkPhase(DARK_SCREAM);
			break;
		}
		case DARK_SCREAM:
			if (cineTalk(Story::darkSelfScream()))
				startDarkPhase(DARK_SPLIT);
			break;
		case DARK_SPLIT:
			if (p >= 1.f)
				startDarkPhase(DARK_TALK);
			break;
		case DARK_TALK:
			if (cineTalk(Story::darkSelfTalk()))
			{
				startDarkPhase(DARK_FIGHT);
				playSound("sounds/power.wav", 0.8f);
			}
			break;
		case DARK_FIGHT:
		{
			const float a = p < 0.7f ? 1.f : 1.f - (p - 0.7f) / 0.3f;
			const Vector2 c(400, 250);
			rm.drawGlow(c, 120.f, Color(120, 100, 170), 0.4f * a);
			if (a > 0.05f)
				g.doText(GEN_ID, c - Vector2(0, 14), g.textMgr().translate(Story::fightLine()), TF_ALIGN_CENTER | TF_HIGHLIGHT);
			if (p >= 1.f)
				finishDarkScene();
			break;
		}
		default:
			break;
	}

	// skip (after the first talk has started: the scene is long the second time)
	if (darkSceneRunning() && mDarkPhase >= DARK_BOAST &&
	    g.doClickArea(GEN_ID, Vector2(620, 14), Vector2(790, 58)) )
	{
		finishDarkScene();
	}
	if (darkSceneRunning() && mDarkPhase >= DARK_BOAST)
	{
		g.doOverlay(GEN_ID, Vector2(630, 18), Vector2(782, 54), Color(0, 0, 0), 0.5f);
		g.doText(GEN_ID, Vector2(706, 24), g.getText(TextManager::TR_SKIP), TF_ALIGN_CENTER | TF_SMALL_FONT);
	}

	// the quake shakes the whole picture
	const Vector2 off = shakeOffset();
	const float amp = std::max(std::fabs(off.x), std::fabs(off.y));
	if (amp > 0.2f)
		rm.applyCamera(Vector2(400, 300) + off, 600.f / (600.f - 2.f * (amp + 1.f)));
	else
		rm.applyCamera(Vector2(400, 300), 1.f);
}

void LocalGameState::darkPowersStep()
{
	if (!mDarkSelf || !mMatch->abilities().enabled())
		return;
	if (mDarkPowers.step(mMatch->abilities(), RIGHT_PLAYER) > 0)
		playSound("sounds/ability.wav", 0.3f);
}

void LocalGameState::applyDarkAuras()
{
	// RenderManager draws them with the blobs (behind them, and the veil and
	// the eyes over them)
	RenderManager& rm = getApp().getRenderManager();
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		const PlayerIdentity& p = mMatch->getPlayer(side);
		const Color base = p.getOscillating() ? rm.getOscillationColor() : p.getStaticColor();
		// (the ng++ champion: only what is left of it, Story::heroDarkness)
		const bool ppHero = side == LEFT_PLAYER && mStory >= 0 && Story::ngPlusPlus();
		rm.setBlobAura(side, mDarkAura[side] ? (ppHero ? mHeroDarkness.smoke : 1.f) : 0.f, base);
		rm.setBlobAuraEyes(side, ppHero ? (mHeroDarkness.eye[0] ? DarkAura::EYE_LEFT : 0) | (mHeroDarkness.eye[1] ? DarkAura::EYE_RIGHT : 0)
		                                : DarkAura::EYES_BOTH);
		// the super blob's aura: it flares up, then flickers out in the last moments
		float super = 0.f;
		const AbilityState& ab = mMatch->abilities();
		if (ab.enabled() && ab.active(side, Ability::SUPER_BLOB))
		{
			const int left = ab.activeLeft(side, Ability::SUPER_BLOB);
			const int total = Abilities::info(Ability::SUPER_BLOB).duration;
			super = std::min(1.f, (total - left) / 12.f + 0.25f);
			if (left < Abilities::SUPER_FADE_STEPS)
			{
				const int period = Abilities::SUPER_FADE_STEPS / 3;
				super *= left % period < period / 2 ? 0.25f : 0.8f;
			}
		}
		rm.setBlobSuperAura(side, super, base);
		rm.setBlobDivineAura(side, mDivine[side] ? 1.f : ppHero ? Story::heroLight(mHeroDarkness) : 0.f, base);
	}
	// the black wind over the dark beach: from the split on, and all match long
	if (mDarkSelf)
	{
		float wind = 1.f;
		if (darkSceneRunning())
			wind = mDarkPhase < DARK_SPLIT ? 0.f : mDarkPhase == DARK_SPLIT ? smoothstep((darkProgress() - 0.1f) / 0.5f) : 1.f;
		queueDarkWind(wind);
	}
}

/* Black wind: gusts of dark smoke (gfx/darkwind.bmp) blowing across the
   beach from the right, now and then, at every height of the court; drawn
   over the background, behind the net, the ball and the blobs */
void LocalGameState::queueDarkWind(float strength)
{
	if (strength <= 0.01f)
		return;
	RenderManager& rm = getApp().getRenderManager();
	const float t = SDL_GetTicks() / 1000.f;
	for (int i = 0; i < 13; ++i)
	{
		const float period = 2.2f + 2.2f * noise(i * 31u + 7u);
		const float phase = std::fmod(t / period + noise(i * 17u + 3u), 1.f);
		if (phase > 0.75f)
			continue;   // between two gusts
		const float k = phase / 0.75f;
		const float x = 1120.f - k * 1560.f;
		const float y = 120.f + 430.f * noise(i * 7u + 11u) + 14.f * std::sin(t * 1.3f + i);
		const float width = 340.f + 300.f * noise(i * 13u + 5u);
		const float angle = -5.f + 10.f * std::sin(t * 0.7f + i * 1.9f);
		const float alpha = 0.85f * std::sin(k * 3.14159f) * strength;
		rm.addUnderlay("gfx/darkwind.bmp", Vector2(x, y), width, angle, Color(8, 6, 12), alpha);
	}
}
