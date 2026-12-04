/*=============================================================================
Blobby Volley 3 - quick chat: emotes and short phrases (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

/* header include */
#include "QuickChat.h"

/* includes */
#include <algorithm>
#include <cmath>
#include <vector>

#include <SDL.h>

#include "IMGUI.h"
#include "IUserConfigReader.h"
#include "InputManager.h"
#include "LanSession.h"
#include "RenderManager.h"
#include "TextManager.h"
#include "UiKit.h"

/* implementation */

namespace
{
	// the order is the protocol's only in that the keys travel, not the index
	const char* const KEYS[QuickChat::COUNT] = {
		"happy", "laugh", "cool", "wow", "sad", "angry", "thumbs", "fire",
		"nice shot!", "oops", "gg", "wow!", "too easy", "not bad", "come on!", "lucky!"};

	enum : int { HAPPY, LAUGH, COOL, WOW, SAD, ANGRY, THUMBS, FIRE,
	             NICE_SHOT, OOPS, GG, WOW_TEXT, TOO_EASY, NOT_BAD, COME_ON, LUCKY };

	constexpr unsigned BUBBLE_MS = 2300;
	constexpr unsigned OWN_GAP_MS = 1200;       ///< between two own messages
	constexpr unsigned BOT_GAP_MS = 6500;       ///< between two of a bot
	constexpr unsigned PICKER_MS = 6000;        ///< the picker closes by itself
	constexpr unsigned STALE_MS = 3500;         ///< an incoming message held back too long (pause)
	constexpr int LONG_RALLY = 6;               ///< net crossings

	// the button beside the pause button (unmirrored), the picker under it
	const Vector2 BUTTON(322, 76);
	constexpr float BUTTON_HALF = 21.f;
	constexpr float PANEL_X0 = 194.f, PANEL_X1 = 606.f, PANEL_Y0 = 112.f, PANEL_Y1 = 256.f;

	const Color DARK(10, 10, 24);

	// the keyboard: 1-8 the emotes, F1-F8 the phrases (QuickChat order)
	const SDL_Keycode CHAT_KEYS[QuickChat::COUNT] = {
		SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8,
		SDLK_F1, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8};
	constexpr SDL_Keycode PICKER_KEY = SDLK_t;

	float popIn(unsigned since)
	{
		const float t = std::min(1.f, since / 160.f);
		return 0.6f + 0.4f * t + 0.12f * std::sin(t * 3.1416f);
	}
}

bool QuickChat::enabled(const IUserConfigReader& config)
{
	return config.getBool(CONFIG, true);
}

bool QuickChat::isEmote(int msg)
{
	return msg >= 0 && msg < EMOTES;
}

const char* QuickChat::key(int msg)
{
	return msg >= 0 && msg < COUNT ? KEYS[msg] : "";
}

int QuickChat::find(const std::string& key)
{
	for (int i = 0; i < COUNT; ++i)
		if (key == KEYS[i])
			return i;
	return -1;
}

std::string QuickChat::image(int msg)
{
	return std::string("gfx/emote_") + key(msg) + ".bmp";
}

float QuickChat::width(IMGUI& g, int msg, float emote, unsigned flags)
{
	if (isEmote(msg))
		return emote;
	return (float)RenderManager::textWidth(g.textMgr().translate(key(msg)), flags);
}

void QuickChat::draw(IMGUI& g, int msg, const Vector2& c, float emote, unsigned flags)
{
	if (isEmote(msg))
		g.doImage(g.getNextId(), c, image(msg), Vector2(emote, emote));
	else if (msg >= 0 && msg < COUNT)
		g.doText(g.getNextId(), c - Vector2(0, (flags & TF_SMALL_FONT) ? 6.f : 12.f), g.textMgr().translate(key(msg)),
		         TF_ALIGN_CENTER | flags);
}

bool QuickChat::chip(IMGUI& g, int msg, const Vector2& p1, const Vector2& p2, unsigned flags)
{
	const bool hover = g.isHovered(p1, p2);
	g.doOverlay(g.getNextId(), p1, p2, Color(0, 0, 0), hover ? 0.75f : 0.55f);
	g.doOverlay(g.getNextId(), Vector2(p1.x, p2.y - 3), p2, ui::ACCENT, 0.9f);
	const float size = std::min(p2.x - p1.x, p2.y - p1.y) - 6.f;
	draw(g, msg, (p1 + p2) * 0.5f - Vector2(0, 1), size, flags | (hover ? TF_HIGHLIGHT : 0));
	return g.doClickArea(g.getNextId(), p1, p2);
}

// ---------------------------------------------------------------------------
//  the match
// ---------------------------------------------------------------------------

void MatchChat::setup(bool enabled, LanSession* lan, PlayerSide lanSide, const bool human[MAX_PLAYERS], bool training)
{
	mOn = enabled;
	mLan = lan;
	mRandom.seed(SDL_GetTicks() * 2654435761u + 17u);
	mMe = NO_PLAYER;
	if (lan)
		mMe = lanSide;
	else if (human[LEFT_PLAYER] != human[RIGHT_PLAYER] && !training)
		mMe = human[LEFT_PLAYER] ? LEFT_PLAYER : RIGHT_PLAYER;   // two humans on one phone: no button
	for (int s = 0; s < MAX_PLAYERS; ++s)
		mBot[s] = !lan && !human[s] && !training;
}

void MatchChat::say(PlayerSide side, int msg)
{
	if (side != LEFT_PLAYER && side != RIGHT_PLAYER)
		return;
	mMsg[side] = msg;
	mMsgStart[side] = std::max(1u, (unsigned)SDL_GetTicks());
}

void MatchChat::react(PlayerSide bot, Event e, float chance, unsigned now, bool force)
{
	if (!mBot[bot] || (!force && (mPending[bot] >= 0 || (mBotLast[bot] && now - mBotLast[bot] < BOT_GAP_MS))))
		return;
	if (std::uniform_real_distribution<float>(0.f, 1.f)(mRandom) >= chance)
		return;
	static const std::vector<int> POOLS[] = {
		{LAUGH, COOL, FIRE, HAPPY, TOO_EASY, COME_ON},                  // SCORED
		{SAD, ANGRY, WOW, OOPS, NICE_SHOT, LUCKY, NOT_BAD},            // CONCEDED
		{WOW, WOW_TEXT, THUMBS, NICE_SHOT},                            // LONG_RALLY
		{FIRE, COOL, COME_ON},                                         // POWER
		{GG, COOL, LAUGH, TOO_EASY, HAPPY},                            // WON
		{GG, SAD, NOT_BAD, THUMBS},                                    // LOST
		{HAPPY, LAUGH, THUMBS, COOL, COME_ON}};                        // REPLY
	const std::vector<int>& pool = POOLS[(int)e];
	mPending[bot] = pool[std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(mRandom)];
	// a moment to think about it
	mPendingAt[bot] = now + std::uniform_int_distribution<unsigned>(e == Event::WON || e == Event::LOST ? 900 : 450, 1300)(mRandom);
	mBotLast[bot] = now;
}

void MatchChat::step(IMGUI& g, InputManager& input, const Frame& f)
{
	const unsigned now = std::max(1u, (unsigned)SDL_GetTicks());

	// the other phone's messages (also read with the chat off: dropped)
	if (mLan)
	{
		LanSession::ChatLine line;
		while (mLan->takeChat(line))
		{
			const int msg = QuickChat::find(line.text);
			if (mOn && !f.quiet && line.kind == LanSession::Chat::QUICK && msg >= 0 && now - line.ticks < STALE_MS)
				say(mLan->remoteSide(), msg);
		}
	}
	if (!mOn)
		return;

	// the bots: what happened since the last frame
	if (!mStarted)
	{
		mStarted = true;
		mPrev = f;
	}
	mRallyPeak = std::max(mRallyPeak, f.rally);
	if (f.quiet)
	{
		// a cinematic: nobody talks, and what happened in it is not answered
		for (int s = 0; s < MAX_PLAYERS; ++s)
			mMsg[s] = mPending[s] = -1;
		mOpen = false;
		mPrev = f;
		return;
	}
	for (PlayerSide bot : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		if (!mBot[bot])
			continue;
		const PlayerSide other = bot == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
		if (f.winner != NO_PLAYER)
		{
			if (!mEnded)
				react(bot, f.winner == bot ? Event::WON : Event::LOST, 0.7f, now, true);
			continue;
		}
		if (f.score[bot] > mPrev.score[bot] || f.score[other] > mPrev.score[other])
		{
			const bool scored = f.score[bot] > mPrev.score[bot];
			if (mRallyPeak >= LONG_RALLY)
				react(bot, Event::LONG_RALLY, 0.45f, now);
			react(bot, scored ? Event::SCORED : Event::CONCEDED, scored ? 0.32f : 0.27f, now);
		}
		else if (f.powers[bot] > mPrev.powers[bot])
			react(bot, Event::POWER, 0.2f, now);
	}
	if (f.winner != NO_PLAYER)
		mEnded = true;
	if (f.score[LEFT_PLAYER] != mPrev.score[LEFT_PLAYER] || f.score[RIGHT_PLAYER] != mPrev.score[RIGHT_PLAYER])
		mRallyPeak = 0;
	mPrev = f;
	for (int s = 0; s < MAX_PLAYERS; ++s)
		if (mPending[s] >= 0 && (int)(now - mPendingAt[s]) >= 0)
		{
			say((PlayerSide)s, mPending[s]);
			mPending[s] = -1;
		}

	// the bubbles, in the scene's coordinates (mirrored with it)
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		if (mMsg[side] >= 0)
		{
			if (now - mMsgStart[side] < BUBBLE_MS)
				drawBubble(g, side, f.head[side], f.winner != NO_PLAYER, now);
			else
				mMsg[side] = -1;
		}

	// the button and the picker: never mirrored
	if (mMe == NO_PLAYER || !f.hud || f.winner != NO_PLAYER)
	{
		mOpen = false;
		return;
	}
	const int key = keyInput(input, now);
	if (key >= 0)
		send(key, now);
	const bool mirror = g.mirror();
	g.setMirror(false);
	drawPicker(g, input, now);
	g.setMirror(mirror);
}

int MatchChat::keyInput(InputManager& input, unsigned now)
{
	int chosen = -1;
	for (int i = 0; i <= QuickChat::COUNT; ++i)
	{
		const bool down = input.isKeyPressed(i < QuickChat::COUNT ? CHAT_KEYS[i] : PICKER_KEY);
		if (down && !mKeyHeld[i])
		{
			if (i == QuickChat::COUNT)
			{
				mOpen = !mOpen;
				mOpenSince = now;
			}
			else
				chosen = i;
		}
		mKeyHeld[i] = down;
	}
	return chosen;
}

void MatchChat::send(int msg, unsigned now)
{
	if (mLastOwn && now - mLastOwn < OWN_GAP_MS)
		return;
	mOpen = false;
	mLastOwn = now;
	say(mMe, msg);
	if (mLan)
		mLan->sendChat(LanSession::Chat::QUICK, QuickChat::key(msg));
	// a bot may answer
	const PlayerSide other = mMe == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	react(other, Event::REPLY, 0.4f, now);
}

void MatchChat::drawBubble(IMGUI& g, PlayerSide side, const Vector2& head, bool beside, unsigned now) const
{
	if (head.x < 0.f || head.x > 800.f)
		return;   // out of the picture (the camera on the winner)
	const int msg = mMsg[side];
	const unsigned since = now - mMsgStart[side];
	const float k = popIn(since);
	const float fade = since > BUBBLE_MS - 300 ? (BUBBLE_MS - since) / 300.f : 1.f;
	const bool emote = QuickChat::isEmote(msg);
	const float w = (emote ? 44.f : QuickChat::width(g, msg, 0, TF_NORMAL) + 24.f) * (emote ? k : 1.f);
	const float h = (emote ? 52.f : 38.f) * (emote ? k : 1.f);
	Vector2 c;
	if (beside)
	{
		// the winner screen: the score card is over the heads, so beside the blob
		const float dir = head.x > 560.f ? -1.f : 1.f;
		c = Vector2(head.x + dir * (78.f + w / 2), head.y + 70.f);
		const float tx = c.x - dir * (w / 2 + 2);
		g.doOverlay(g.getNextId(), Vector2(std::min(tx, tx - dir * 7), c.y - 6), Vector2(std::max(tx, tx - dir * 7), c.y + 6), ui::ACCENT, 0.9f * fade);
		g.doOverlay(g.getNextId(), Vector2(std::min(tx - dir * 7, tx - dir * 12), c.y - 3), Vector2(std::max(tx - dir * 7, tx - dir * 12), c.y + 3), ui::ACCENT, 0.9f * fade);
	}
	else
	{
		// over the head, inside the frame and under the score
		const float x = std::max(14.f + w / 2, std::min(786.f - w / 2, head.x));
		const float bottom = std::max(100.f + h, head.y);
		c = Vector2(x, bottom - h / 2);
		// the tail: two small steps down towards the blob
		const float tx = std::max(x - w / 2 + 8, std::min(x + w / 2 - 8, head.x));
		g.doOverlay(g.getNextId(), Vector2(tx - 6, bottom + 2), Vector2(tx + 6, bottom + 7), ui::ACCENT, 0.9f * fade);
		g.doOverlay(g.getNextId(), Vector2(tx - 3, bottom + 7), Vector2(tx + 3, bottom + 12), ui::ACCENT, 0.9f * fade);
	}
	g.doOverlay(g.getNextId(), c - Vector2(w / 2 + 2, h / 2 + 2), c + Vector2(w / 2 + 2, h / 2 + 2), ui::ACCENT, 0.9f * fade);
	g.doOverlay(g.getNextId(), c - Vector2(w / 2, h / 2), c + Vector2(w / 2, h / 2), DARK, 0.88f * fade);
	if (fade > 0.25f)
		QuickChat::draw(g, msg, c, 40.f * k, emote ? TF_NORMAL : TF_HIGHLIGHT);
}

void MatchChat::drawPicker(IMGUI& g, InputManager& input, unsigned now)
{
	// the button: a small speech bubble
	const Vector2 half(BUTTON_HALF, BUTTON_HALF - 2);
	g.doOverlay(g.getNextId(), BUTTON - half, BUTTON + half, Color(0, 0, 0), mOpen ? 0.7f : 0.45f);
	g.doOverlay(g.getNextId(), BUTTON - Vector2(12, 10), BUTTON + Vector2(12, 5), mOpen ? ui::ACCENT : Color(235, 235, 245), 0.95f);
	g.doOverlay(g.getNextId(), BUTTON + Vector2(-8, 5), BUTTON + Vector2(-2, 11), mOpen ? ui::ACCENT : Color(235, 235, 245), 0.95f);
	for (int i = -1; i <= 1; ++i)
		g.doOverlay(g.getNextId(), BUTTON + Vector2(i * 6.f - 2, -4), BUTTON + Vector2(i * 6.f + 2, 0), DARK, 0.95f);
	// a finger coming down on it does not move the blob
	const Vector2 touch(BUTTON_HALF + 12, BUTTON_HALF + 10);
	input.addTouchBlocker(BUTTON - touch, BUTTON + touch);
	if (g.doClickArea(g.getNextId(), BUTTON - touch, BUTTON + touch))
	{
		mOpen = !mOpen;
		mOpenSince = now;
	}
	if (mOpen && now - mOpenSince > PICKER_MS)
		mOpen = false;
	if (!mOpen)
		return;

	const Vector2 p1(PANEL_X0, PANEL_Y0), p2(PANEL_X1, PANEL_Y1);
	input.addTouchBlocker(p1, p2);
	g.doOverlay(g.getNextId(), p1 - Vector2(2, 2), p2 + Vector2(2, 2), ui::ACCENT, 0.85f);
	g.doOverlay(g.getNextId(), p1, p2, DARK, 0.85f);
	int chosen = -1;
	// the emotes in a row, the phrases in two rows of four
	for (int i = 0; i < QuickChat::EMOTES; ++i)
	{
		const Vector2 c(PANEL_X0 + 31.f + i * 50.f, PANEL_Y0 + 30.f);
		if (QuickChat::chip(g, i, c - Vector2(23, 23), c + Vector2(23, 23), TF_NORMAL))
			chosen = i;
	}
	for (int i = QuickChat::EMOTES; i < QuickChat::COUNT; ++i)
	{
		const int k = i - QuickChat::EMOTES;
		const Vector2 c(PANEL_X0 + 55.f + (k % 4) * 100.f, PANEL_Y0 + 82.f + (k / 4) * 38.f);
		if (QuickChat::chip(g, i, c - Vector2(48, 16), c + Vector2(48, 16), TF_SMALL_FONT))
			chosen = i;
	}
#if BLOBBY_ON_DESKTOP
	// the keys, under the panel
	g.doText(g.getNextId(), Vector2(400, PANEL_Y1 + 8), g.textMgr().translate("t: open  1-8: emotes  f1-f8: phrases"),
	         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
#endif
	if (chosen >= 0)
		send(chosen, now);
}
