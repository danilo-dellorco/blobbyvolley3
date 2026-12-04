/*=============================================================================
Blobby Volley 3 - quick chat: emotes and short phrases (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <random>
#include <string>

#include "Global.h"
#include "Vector.h"

class IMGUI;
class InputManager;
class IUserConfigReader;
class LanSession;

/*! \brief The quick messages: 8 emotes (gfx/emote_*.bmp, the font has no
	emoji) and 8 short phrases. A message travels as its key (the emote's name
	or the english phrase), so each phone shows it in its own language.
	Settings -> network "chat and emotes" (config "quick_chat") turns the LAN
	lobby chat, the in-match button, the bots' reactions and the incoming
	messages off.
*/
namespace QuickChat
{
	constexpr const char* CONFIG = "quick_chat";   ///< bool, default true
	bool enabled(const IUserConfigReader& config);

	constexpr int EMOTES = 8;
	constexpr int COUNT = 16;                      ///< emotes first, then the phrases
	bool isEmote(int msg);
	const char* key(int msg);                      ///< what travels (english phrase / emote name)
	int find(const std::string& key);              ///< -1: unknown (a newer peer)
	std::string image(int msg);                    ///< gfx file of an emote
	/// width of the message drawn with draw(); \p emote: size of an emote image
	float width(IMGUI& g, int msg, float emote, unsigned flags);
	/// an emote image (\p emote px) or the translated phrase, centred at \p c
	void draw(IMGUI& g, int msg, const Vector2& c, float emote, unsigned flags);
	/// a tappable chip with the message: true when tapped
	bool chip(IMGUI& g, int msg, const Vector2& p1, const Vector2& p2, unsigned flags);
}

/*! \brief The quick chat of a match (LocalGameState): a small button beside
	the pause button opens a picker (keyboard: T; 1-8 send the emotes and
	F1-F8 the phrases at once, the picker open or not); the message pops up as a speech bubble
	over the sender's blob for a couple of seconds. LAN: sent to the other
	phone (LanSession::sendChat, outside the steps: the simulation is not
	touched). Bots answer now and then to what happens (a point, a long rally,
	a power, the end of the match) with a cooldown. Only looks: nothing here
	changes the match.
*/
class MatchChat
{
public:
	/// \p lan: a LAN match (its \p lanSide is this phone's); \p human: who
	/// plays on this phone (the others are bots); \p training: no button
	/// (the training buttons are under the picker) and quiet bots
	void setup(bool enabled, LanSession* lan, PlayerSide lanSide, const bool human[MAX_PLAYERS], bool training);

	/// what the match looks like this frame
	struct Frame
	{
		int score[MAX_PLAYERS] = {0, 0};
		int rally = 0;                      ///< net crossings of the rally
		int powers[MAX_PLAYERS] = {0, 0};   ///< powers used so far
		PlayerSide winner = NO_PLAYER;
		bool quiet = false;                 ///< a cinematic: nothing said or shown
		bool hud = false;                   ///< the game HUD is up: the button may be shown
		Vector2 head[MAX_PLAYERS];          ///< over the blobs (drawing coordinates)
	};
	/// every frame, in the scene's (possibly mirrored) gui: reactions,
	/// incoming messages, the bubbles, the button and the picker
	void step(IMGUI& g, InputManager& input, const Frame& f);

private:
	enum class Event { SCORED, CONCEDED, LONG_RALLY, POWER, WON, LOST, REPLY };
	void say(PlayerSide side, int msg);
	void react(PlayerSide bot, Event e, float chance, unsigned now, bool force = false);
	/// \p beside: next to the blob, not over it (the winner screen)
	void drawBubble(IMGUI& g, PlayerSide side, const Vector2& head, bool beside, unsigned now) const;
	void drawPicker(IMGUI& g, InputManager& input, unsigned now);
	/// the keyboard: T, 1-8, F1-F8 (on the press, not while held)
	int keyInput(InputManager& input, unsigned now);
	/// the own message: the bubble, the LAN, a bot's answer (rate limited)
	void send(int msg, unsigned now);

	bool mOn = false;
	LanSession* mLan = nullptr;
	PlayerSide mMe = NO_PLAYER;          ///< who sends from this phone (none: no button)
	bool mBot[MAX_PLAYERS] = {false, false};
	bool mOpen = false;                  ///< the picker
	unsigned mOpenSince = 0;
	unsigned mLastOwn = 0;               ///< the own last message (rate limit)
	bool mKeyHeld[QuickChat::COUNT + 1] = {};   ///< the chat keys down last frame (the last: T)
	int mMsg[MAX_PLAYERS] = {-1, -1};    ///< the bubble shown over each blob
	unsigned mMsgStart[MAX_PLAYERS] = {0, 0};
	int mPending[MAX_PLAYERS] = {-1, -1};   ///< a bot thinks about it ...
	unsigned mPendingAt[MAX_PLAYERS] = {0, 0};   ///< ... and says it then
	unsigned mBotLast[MAX_PLAYERS] = {0, 0};
	bool mStarted = false;               ///< the first frame sets the baseline
	Frame mPrev;
	int mRallyPeak = 0;                  ///< the longest rally seen since the last point
	bool mEnded = false;                 ///< the end of the match was answered
	std::mt19937 mRandom;                ///< not the match's random numbers
};
