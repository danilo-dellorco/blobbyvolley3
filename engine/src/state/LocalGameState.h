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

#pragma once

#include <deque>
#include <memory>
#include <vector>
#include <cstdint>

#include "Vector.h"
#include "Color.h"
#include "DuelMatchState.h"
#include "Abilities.h"
#include "BotAbilities.h"
#include "DarkSelf.h"
#include "MatchLog.h"
#include "FrameTape.h"
#include "LanSession.h"

#include "GameState.h"
#include "UserConfig.h"
#include "Story.h"
#include "Tutorial.h"
#include "state/StormFx.h"
#include "state/QuickChat.h"

class ReplayRecorder;
class ScriptedInputSource;
class InputSource;
class IUserConfigReader;
class LanInputSource;

/// config keys of the match effects (Settings -> graphics)
namespace GameFx
{
	constexpr const char* CONFIG_IMPACT = "impact_fx";          ///< bool, default true
	constexpr const char* CONFIG_FINAL = "final_cinematic";     ///< bool, default true
}

/*! \class LocalGameState
	\brief state for singleplayer game
*/
class LocalGameState : public GameState
{
	public:
		/// \p storyMatch >= 0: that match of the story mode (see Story.h)
		explicit LocalGameState(int storyMatch = -1);
		~LocalGameState() override;
		/// a replay of a whole match (a .bvf file: the match history or replays/);
		/// \p historyBase: back to that match of the history afterwards
		static LocalGameState* watch(const std::string& path, const std::string& historyBase = "");
		/// the match of the current wave of the endless mode (Endless.h)
		static LocalGameState* endless();
		/// the dark self, the secret boss after the ng+ (Story::darkSelfMatch),
		/// with its cinematic first (DarkSelfScene.cpp)
		static LocalGameState* darkSelf(bool resume = false);
		/// the emperor's last stand: the player plays the transformed emperor
		/// (five powers) against the dark self that took the hero
		static LocalGameState* lastStand(bool resume = false);
		/// the suspended match of the ng+ \p storyMatch, at its score (Story::Suspended)
		static LocalGameState* resumeStory(int storyMatch);
		/// training rules: TRAIN_FREE (training.lua), TRAIN_SERVE (serve_training.lua: the
		/// player serves again and again), TRAIN_RECEIVE (receive_training.lua: the opponent does)
		enum TrainMode { TRAIN_NONE = 0, TRAIN_FREE, TRAIN_SERVE, TRAIN_RECEIVE };
		/// a training of the Training menu (the player left against a bot);
		/// \p lesson >= 0: that lesson of the tutorial (Tutorial.h)
		static LocalGameState* training(TrainMode mode, int lesson = -1);
		/// a match in the local network on \p session (LanSession): both phones
		/// play it in lockstep, with the settings of the host
		static LocalGameState* lan(std::shared_ptr<LanSession> session
#ifdef BLOBBY_CHEATS
		                          , bool botTest = false
#endif
		                          );

		// implementation of the State Interface
		void step_impl() override;
		void init() override;
		const char* getStateName() const override;
		Music music() const override;   ///< tense music against a story boss

	private:
		std::shared_ptr<InputSource> createInputSource( IUserConfigReader& config, PlayerSide side, const DuelMatch* match );
		/// one game step and what follows it (sounds, effects, the end of the match)
		void playStep();

		// LAN match (lan()): both phones run the whole match; every step needs
		// the input of both players, so the own one is made a few steps ahead
		// (LanSession::delaySteps). The match never blocks on a late remote
		// step: it guesses it (lanApplyStep), bounded to LAN_MAX_AHEAD steps
		// of pure guessing, and corrects itself later (lanReconcile) once the
		// real input arrives. A power tap travels with the input of its step
		std::shared_ptr<LanSession> mLan;
		PlayerSide mLanSide = NO_PLAYER;          ///< the player of this phone
		std::shared_ptr<InputSource> mLanDevice;  ///< its touch / keys
		std::shared_ptr<LanInputSource> mLanInput[MAX_PLAYERS];   ///< what the match reads, step by step
		int mLanStep = 0;                         ///< the next step to play
		uint8_t mLanPower = 0;                    ///< a power tap for the next own step (slot + 1)
		bool mLanPicked = false;                  ///< the own power is chosen and sent
		bool mLanRemotePause = false;             ///< the other player paused
		unsigned mResumeAt = 0;                   ///< LAN: SDL ticks the 3 2 1 after a pause ends (0: none)
		int mResumeShown = 0;                     ///< the second of it on screen (its tick)
		void lanResumeCountdown();                ///< the field and the 3 2 1, then the match on
		// LAN pause: at once only before a serve (the ball in the hands, or
		// dead between rallies); during a rally it is asked, the other player
		// accepts or declines, and it comes by itself before the next serve
		bool mPauseAsked = false;                 ///< asked here, waiting
		bool mRemoteAsksPause = false;            ///< the other player asks
		unsigned mPauseDeclined = 0;              ///< SDL ticks: the other player played on
		bool pauseFree() const;                   ///< a pause needs no consent now
		void requestPause();                      ///< the pause button, back key, pad
		void drawPauseAsk();                      ///< the banners and the accept / decline buttons
		/// this phone plays on the other side than in the match (its network
		/// side): the scene, the HUD and the touches are mirrored
		bool mLanMirror = false;
		PlayerSide mLanScreenSide = NO_PLAYER;    ///< where this player sees itself
		// diagnostics: a log line a second (LanLog)
		unsigned mLanStatStart = 0;
		int mLanStatFrames = 0, mLanStatWaits = 0, mLanStatPlayed = 0, mLanStatExtra = 0, mLanStatTicks = 0;
		int mLanStatWaitMs = 0;                   ///< the longest wait of the second
		/// stat lines since the log was last saved to lan_log.txt: saved every
		/// few seconds during the match (not only at a clean close()), so a
		/// crash loses at most a few seconds of it, not the whole match
		int mLanSaveCounter = 0;
		void lanStatLine();
		/// the trace of a test build (LanTrace): its header (who plays, with what)
		void lanTraceBegin();
		/// host: the match clock and the statistics to the guest; guest: taken from the host
		void lanMatchInfo();
		unsigned mLanInfoSent = 0;
		bool mLanTraceHead = false;   ///< its header written
		unsigned mLanWait = 0;                    ///< waiting for the other phone since (SDL ticks)

		LanSession::Step mLanLastRemote;   ///< the last confirmed remote Step (held if remote packet is late)
		LanSession::Step mLanLastOwn;      ///< the last local step sampled

		// Guest snapshot interpolation
		std::unique_ptr<DuelMatchState> mSnapPrevState;
		std::unique_ptr<DuelMatchState> mSnapNextState;
		float mInterpAlpha = 0.f;
		int mSnapSpan = 1;   ///< steps from the previous snapshot shown to the next (more than 1: lost ones between)
		uint64_t mInterpLastPerf = 0;

		// Live latency display cache (refreshed every 2 seconds to avoid rapid number flickering)
		unsigned mPausePingTimer = 0;
		int mPausePingCached = -1;
		unsigned mLastPickFlush = 0;

		void applyLanConfig(UserConfig& config, int& scoreToWin);   ///< the host's settings, both players
		void lanSteps();                          ///< the step loop of a LAN match (host: authoritative; guest: snapshot consumer)
		void lanMakeStep();                       ///< samples the own input for the next own step
		bool lanGone();                           ///< the other phone left: the message (true: shown)
		void lanStatus();                         ///< waiting over the game
		/// pause / resume, here and on the other phone
		void setPaused(bool paused);
		/// a human of this phone (not the other player of a LAN match)
		bool mine(PlayerSide side) const { return mHuman[side] && (!mLan || side == mLanSide); }
		/// advanced serve: the power button of a human server is the underhand
		/// serve's (green) until the ball leaves the hands
		bool serveButtonShown(PlayerSide side) const;
		void serveButtonInput();             ///< its key, pad button and touch: on / off
		void drawServeButton();
		/// LAN host: a power press of \p side in a step (the serve's button in HOLD)
		void lanPower(PlayerSide side, uint8_t power);
		bool mServeKeyHeld[MAX_PLAYERS] = {false, false};   ///< its key / pad button held in the last frame
		bool mLanSetBreakPending = false;   ///< LAN guest: a snapshot brought a new set, its break after this step
		/// a power tap of a human of this phone: at once, or with the next LAN step
		void tapPower(PlayerSide side, int slot = 0);

		// special abilities
		void stepAbilityPicker();     ///< choose the ability before kick-off
		void abilityInput();          ///< keys + bots, every game step
		void drawAbilityHud();        ///< buttons with cooldown, tap to use
		void drawAbilityFx() { drawAbilityFx(captureScene(), true); }   ///< in-game visual effects of the abilities
		void applyBlobLook();         ///< giant / shrunk blobs, every frame
		/// on-screen ability button of a human player: at the bottom, beside the net post
		Vector2 abilityButton(PlayerSide side) const;
		bool mPicking = false;
		bool mHuman[2] = {true, true};
		int mPick[2] = {0, 0};
		/// vs bot: the bot's power chosen in the picker (a small square), -1 = random
		int mBotPick = -1;
		std::vector<int> mDraft[2];   ///< power draft: the abilities offered (empty = all)

		// coin toss before kick-off (after the power picker): a golden coin,
		// blob (heads) or ball (tails); the winner of the toss serves first
		enum class Toss { OFF, CALL, FLIP, RESULT };
		void stepCoinToss();
		void startCoinFlip(int call, int face = -1);   ///< 0 blob, 1 ball (the human's call); LAN: \p face from the caller
		void finishCoinToss();              ///< the winner serves, the match starts
		/// the coin at \p c, \p size px wide, turned by \p angle around its
		/// horizontal axis (0 = the blob face, pi = the ball face)
		void drawCoin(const Vector2& c, float size, float angle);
		Vector2 serveMarker(PlayerSide side) const;   ///< the small ball beside the score
		Toss mToss = Toss::OFF;
		PlayerSide mTossCaller = NO_PLAYER; ///< the human who calls (none: bots only)
		int mTossCall = 0;                  ///< the call: 0 blob, 1 ball
		int mTossFace = 0;                  ///< the face that came up
		PlayerSide mTossWinner = NO_PLAYER; ///< serves first
		unsigned mTossStart = 0;            ///< SDL ticks when the coin left the thumb
		bool mTossLanded = false;           ///< the landing sound played

		/// activate + sound, vibration, statistics; \p reason: a bot's (match log)
		bool useAbility(PlayerSide side, int slot = 0, const std::string& reason = "");
		BotAbilities mBotAbilities;         ///< when the bots use their powers (seeded in the constructor)
		void afterStep();                   ///< sounds, vibration, rally of the last step
		void finishMatch();                 ///< statistics, achievements, story progress
		State* exitState() const;           ///< where "quit" / "ok" lead
		int mStory = -1;                    ///< story match, -1 = normal match
		bool mEndless = false;              ///< a wave of the endless mode (Endless.h)
		Story::Match mEndlessOpponent;      ///< its rival
		/// story, endless or the dark self: the opponent, its powers and the rules are given
		bool fixedOpponent() const { return mStory >= 0 || mEndless || mDarkSelf; }

		// the dark self (DarkSelfScene.cpp): the hero boasts to the emperor,
		// the darkness tears out of him and becomes the opponent; then a match
		// against the own blob in grey with the dark aura, the clone (ninja)
		// and three wild powers (DarkSelfPowers), played by scripts/darkself.lua
		bool mDarkSelf = false;
		Story::Match mDarkOpponent;

		// a long match put aside (Story::Suspended): the ng+ and the dark self,
		// only before one of the player's serves or between two sets
		bool mResume = false;               ///< init(): take up the suspended match
		/// the emperor's last stand (also mDarkSelf: its opponent is the dark self)
		bool mLastStand = false;
		/// the last stand: the emperor's five powers, one touch button each
		Vector2 lastStandButton(int slot) const;
		/// the power a key / the gamepad fires: the first one ready
		int lastStandNextSlot() const;
		bool suspendable() const;           ///< a match that may be suspended at all
		bool suspendNow() const;            ///< ... and the moment is right
		void suspendMatch();                ///< saved, back to the map
		void applyResume();                 ///< init(): the score, the sets, who serves
		DarkSelfPowers mDarkPowers;
		/// the dark aura around a blob: the dark self, and the reward after it (Story::darkAuraOn)
		bool mDarkAura[MAX_PLAYERS] = {false, false};
		/// the ng++: what is left of the dark on the champion (the left blob)
		Story::Darkness mHeroDarkness;
		/// the divine aura (the reward of the ng++, Story::divineAuraOn)
		bool mDivine[MAX_PLAYERS] = {false, false};
		int mDarkPhase = 0;                 ///< cinematic phase (DarkSelfScene.cpp)
		unsigned mDarkStart = 0;            ///< SDL ticks of the phase start
		unsigned mDarkBeat = 0;             ///< the last tremor of the quake (ticks)
		unsigned mDarkLeave = 0;            ///< the emperor walks off the beach since (ticks)
		bool mDarkFlag = false;             ///< one-shot event of a phase done
		void startDarkScene();              ///< from init(): the emperor on the right, the first phase
		bool darkSceneRunning() const;
		void stepDarkScene();               ///< draws the scene and moves it on (before the power picker)
		void startDarkPhase(int phase);
		float darkProgress() const;
		void finishDarkScene();             ///< the dark self takes its place: on to the power picker
		void darkPowersStep();              ///< every frame of the match: the wild powers draw theirs
		const Story::Match& opponent() const;   ///< of a story match or an endless wave

		// best of three sets (the ng+ of the story, Story::Match::sets): a set
		// goes to the points of the match, then the score starts again
		int mSetsToWin = 0;                 ///< 0 = a single set, as ever
		int mSets[MAX_PLAYERS] = {0, 0};    ///< sets won
		unsigned mSetBanner = 0;            ///< a set ended (SDL ticks): who took it
		PlayerSide mSetWinner = NO_PLAYER;
		/// the final score of every set ended (left, right), the deciding one too
		/// (filled by recordSet: nextSet, and takeSets for the LAN guest)
		std::vector<std::pair<int, int>> mSetScores;
		const std::vector<std::pair<int, int>>& setScores() const { return mSetScores; }
		void recordSet(int left, int right);   ///< a set ended: mSetScores and the match log
		/// the break between two sets (not in LAN matches): a short replay of
		/// the point that won the set, then a card with the score of every set
		/// so far; a tap skips either. The match waits meanwhile
		int mSetBreak = 0;                  ///< SET_BREAK_* (LocalGameState.cpp), 0 = none
		unsigned mSetBreakStart = 0;        ///< SDL ticks of the phase start
		unsigned mSetBreakTicks = 0;        ///< ticks of the last set-break frame
		bool setBreakRunning() const { return mSetBreak != 0; }
		void startSetBreak();
		void stepSetBreak();                ///< draws it and moves it on
		/// a set is won: true if the match goes on with the next one
		bool nextSet();
		/// the points of the set being played: the short deciding set of the
		/// ng++ (Story::Match::decidingPoints) once both sides are one set away
		void applySetPoints();
		void drawSets();                    ///< the sets under the scores, the banner
		/// LAN guest: the sets of the host's snapshot (a new one shows the banner)
		void takeSets(const LanSession::Snapshot& snap);
		/// the final of the ng+: the emperor is a giant from the start, on his own
		/// beach, without powers and without a transformation
		bool mPlusFinal = false;
		/// the jetpack broke (its flame sent a ball back): SDL ticks, 0 = no (drawAbilityFx)
		unsigned mJetBroken[MAX_PLAYERS] = {0, 0};
		void debugAddPoint(PlayerSide side); ///< debug: add +1 point in story mode
#ifdef BLOBBY_CHEATS
		bool mDebugKey1Down = false;
		bool mDebugKey2Down = false;

		/// LAN bot test: this phone's own side plays with a medium bot instead
		/// of touch, and the power pick / coin toss / rematch advance on their
		/// own, so a match runs unattended (to reproduce a crash or a desync
		/// without hand-playing both phones for a long time)
		bool mLanBotTest = false;
		std::shared_ptr<InputSource> mLanBotDevice;
		unsigned mLanBotPickAt = 0;    ///< power picker: when the auto-pick fires (SDL ticks, 0 = not armed yet)
		unsigned mLanBotCallAt = 0;    ///< coin toss: when the auto-call fires
#endif

		// the final of the story: at half the points the emperor transforms in
		// a cinematic (phases, tap to read the talks), then plays a giant with
		// five powers; the hero gets the mystery power; lightning on the beach
		void checkEmperorAwakening();       ///< after every step
		bool awakening() const;             ///< the cinematic is running
		/// a win against him only (stepFinal/drawFinal, FINAL_DEFEAT): the
		/// second cinematic, undoing the first one, after the point's replay
		bool defeatRunning() const;
		void drawEmperor();                 ///< aura, embers, storm, the cinematic
		void startCinePhase(int phase);
		float cineProgress() const;         ///< 0..1 of a timed phase
		float emperorScale() const;         ///< his size while he grows
		void applyFinalColors();            ///< emperor / hero colours, every frame
		void awakenHero();                  ///< rainbow (or pure light) hero
		void finishCinematic();             ///< powers, giant, back to the match
		/// the arena, his look/size and the hero's colour, all back to how they
		/// were: the one-shot of CINE_DEFEAT_REVERT, and endFinal()'s skip path
		void revertEmperor();
		void finishEmperorDefeat();          ///< revertEmperor(), then mEmperorAwake off
		void drawCineDialogue(int who, const std::string& english);
		bool cineTalk(const std::vector<Story::Line>& lines);   ///< true when read
		void updateMysteryPower();          ///< "?" while recharging, random when ready
		void updateInterference();          ///< ng++: the same, dark, without the stack
		bool mEmperorAwake = false;
		bool mHeroTransformed = false;
		bool mHeroRainbow = false;
		bool mHeroWhite = false;
		Color mHeroOriginalColor;            ///< cached by awakenHero(), restored by revertEmperor()
		/// the emperor's five powers, shown one at a time above his head while
		/// he transforms (cosmetic only; finishCinematic grants them for real)
		int mEmperorPowerReveal = 0;
		int mDefeatWave = 0;                 ///< CINE_DEFEAT_WAVES: healing waves fired so far (0..3)
		std::string mHeroName;
		int mCine = 0;                      ///< cinematic phase (LocalGameState.cpp)
		unsigned mCineStart = 0;            ///< SDL ticks of the phase start
		int mCineLine = 0;                  ///< line of a talk
		unsigned mCineLineStart = 0;
		bool mCineLineDone = false;         ///< the typewriter finished the line
		bool mCineFlag = false;             ///< one-shot event of a phase done
		bool mInterference = false;         ///< ng++: the dark interference draws the hero's power
		bool mInterferenceDrawn = false;    ///< its power is shown (ready), a dark "?" while it recharges
		bool mMystery = false;              ///< the hero's power is the mystery "?"
		bool mMysteryRevealed = false;
		std::vector<Ability> mStack;        ///< mystery powers stacked, fired with the next
		unsigned mDiscardFx = 0;            ///< when a duplicate was thrown away (ticks)
		Ability mDiscarded = Ability::NONE;
		bool canStack() const;              ///< a revealed mystery power to stack
		void stackPower();                  ///< onto the stack, the "?" recharges
		Vector2 stackButton() const;
		StormFx mStorm;

		// the glowing blobs (Settings -> blob, unlocked by the story)
		void drawGlows() { drawGlows(captureScene()); }
		bool mGlow[MAX_PLAYERS] = {false, false};
		/// the emperor's aura instead (the reward of the ng+, Story::auraOn)
		bool mAura[MAX_PLAYERS] = {false, false};

		/// the right bot (the final changes its skill when the emperor transforms)
		std::shared_ptr<ScriptedInputSource> mRightBot;
		/// the emperor warns before a power: the slot, and since when (SDL ticks)
		int mTelegraphSlot = -1;
		unsigned mTelegraphStart = 0;
		bool mTraining = false;             ///< training rules: no score, quick cooldowns
		TrainMode mTrainMode = TRAIN_NONE;
		TrainMode mTrainSetup = TRAIN_NONE;   ///< training(): the mode chosen in the Training menu
		int mLesson = -1;                     ///< training(): the tutorial's lesson
		std::unique_ptr<Tutorial::Coach> mCoach;   ///< it watches the lesson's task
		unsigned mLessonDone = 0;             ///< SDL ticks when the lesson was learned (0: not yet)
		bool mTutorialReward = false;         ///< this lesson completed the whole tutorial: the graduate's cap
		float mLessonCardBottom = 166.f;      ///< the lesson's card ends here (its hint wraps): the training buttons under it
		void lessonStep();                    ///< after a game step: the task, learned?
		void drawLesson();                    ///< the task on top, the mark, the learned card
		int mDrillIdx = 0;                ///< index in DRILL_SECONDS: the next serve after so long
		void applyDrill();                ///< the drill's server and its time
		PlayerSide mStatSide = NO_PLAYER;   ///< the human in a match against a bot
		int mRally = 0, mLongestRally = 0, mMaxDeficit = 0, mPowersUsed = 0;
		int mBotSkill = 0, mMaxTempo = 0;   ///< achievements: the bot's skill, the top tempo level
		int mServeKinds[3] = {0, 0, 0};     ///< achievements: perfect floats, spikes, skyballs of the human
		unsigned mPowersMask = 0;
		int mBallSide = 0;                  ///< -1 / 1: half of the ball (net crossings)
		int mHitCooldown[2] = {0, 0};       ///< throttles hit sounds and vibrations
		std::vector<int> mNewAchievements;
		bool mFinished = false;

		// pause menu with quick settings
		void stepPauseMenu();
		void reloadInputDevices();
		UserConfig mPauseConfig;
		bool mPauseLoaded = false;
		int mPauseVolume = 10;
		bool mPauseMute = false, mPauseVibration = true, mPauseShadow = true;
		bool mPauseMusic = true;
		int mPauseTouchType = 0;
		bool mPauseArrows = true;           ///< arrow keys: the arrows shown (TouchArrows)
		int mPauseTouchPreset = 0;
		float mPauseTouchMinX = 0.06f;
		float mPauseTouchMaxX = 0.38f;

		bool mWinner;

		// impact effects (config "impact_fx"): a power hit and the touch that
		// takes it (or the floor / wall it hits) shake the camera a little,
		// flash a burst on the ball and squash the blob
		void impactStep();                  ///< after every game step: impacts of that step
		void drawImpactFx(const Vector2& ball);   ///< bursts and sparks (game world); \p ball: where the ball is drawn
		void addImpact(const Vector2& pos, const Color& col, float size, float shake);
		void addUnderStrike(const Vector2& pos, const Vector2& feet, float dir, bool sky);
		void squashBlob(PlayerSide side, float amount);   ///< > 0 squashed, < 0 stretched
		void applyBlobSquash();             ///< every frame
		Vector2 shakeOffset() const;        ///< camera offset of the shake now
		struct Burst { Vector2 pos; Color col; float size; unsigned start; };
		struct UnderStrike { Vector2 pos; Vector2 feet; float dir; bool sky; unsigned start; };
		std::vector<Burst> mBursts;
		std::vector<UnderStrike> mUnderStrikes;
		bool mImpactFx = true;

		// advanced serve (experimental, Serve.h): the gauge over the server, the
		// badges, the effects of the hold, the toss and the touch
		void serveEvents();                 ///< after every step: the serve events of that step
		void skyFlightStep();                   ///< the skyball in the air: the arrow blinks (mSkyFlight)
		void drawSkyComet(const Vector2& ball);  ///< the skyball rising: a blue comet
		bool mSkyFlight = false;                ///< a skyball in the air, not yet back in the picture
		bool mSkyHigh = false;                  ///< ... it was above the screen
		int mSkyServeId = 0;
		int mSkySteps = 0;
		void drawServeFx(const Vector2& ball);   ///< game world: ring of the held ball, trail of the toss
		/// the perfect float: two pale decoys well above and below the ball and
		/// a pale ball ahead swaying across the line it seems to go (floatFxStep
		/// after every step, queueFloatFx before drawGame: they go behind the ball)
		void floatFxStep();
		void queueFloatFx();
		struct FloatFx
		{
			std::vector<Vector2> trail;   ///< the ball at the last steps, newest last
			bool on = false;              ///< a float in the air (or fading out)
			int brokeSince = -1;          ///< steps since the break (-1: not yet)
			int endSince = -1;            ///< steps since it ended (-1: still in the air)
			int steps = 0;
			Vector2 start, startVel;      ///< the ball at its first step: the plain line from there
			float phase = 0.f, phase2 = 0.f;   ///< the sway of the ball ahead (from the serve id)
		};
		FloatFx mFloatFx;
		/// a smash is armed (power shot, the ninja's super smash, a perfect spike
		/// serve): the part of the head that sends the ball down glows
		void drawSmashSpot();
		void drawServeHud();                ///< the gauge, the lock badge, the fault
		std::string mServeBadge;
		Color mServeBadgeCol;
		unsigned mServeBadgeStart = 0;
		unsigned mGaugeFade = 0;            ///< the toss: the gauge fades out since (ticks)
		unsigned mServeFault = 0;           ///< a service fault since (ticks)
		PlayerSide mFaultSide = NO_PLAYER;
		PlayerSide mServeHitSide = NO_PLAYER;   ///< the serve touch of this step (not a normal smash)
		int mUnderServeId = 0;                  ///< serveId() of the active underhand lock (distinguishes underarm SERVE_HIT)
		int mServesSeen = 0;                ///< serves of a human: the hint shows for the first ones
		int mCountdownShown = 0;            ///< second of the serve countdown on screen (0: none)
		bool mHideOpponentServe = false;
		PlayerSide mPowerBall = NO_PLAYER;  ///< whose power hit is flying
		int mScoreSum = 0;                  ///< both scores after the last step
		unsigned mSideOut = 0;              ///< a rally won without a point (ticks)
		unsigned mBallTint = 0;             ///< a normal smash: the ball glows warm since (ticks)
		float mShakeAmp = 0.f;              ///< px at mShakeStart
		unsigned mShakeStart = 0;
		float mSquashAmount[MAX_PLAYERS] = {0.f, 0.f};
		unsigned mSquashStart[MAX_PLAYERS] = {0, 0};

		/// what the ability effects are drawn from: the live match, or a moment
		/// recorded for the replay of the final point
		struct FxScene
		{
			AbilityState ab;
			Vector2 ball, ballVel;
			Vector2 blob[MAX_PLAYERS], blobVel[MAX_PLAYERS];
			float size[MAX_PLAYERS];
			bool clone[MAX_PLAYERS];
			Vector2 clonePos[MAX_PLAYERS];
			float cloneState[MAX_PLAYERS];
			bool wall[MAX_PLAYERS];
			float wallX[MAX_PLAYERS], wallTop[MAX_PLAYERS], wallBottom[MAX_PLAYERS];
			int wallHp[MAX_PLAYERS];
			int wallCracks[MAX_PLAYERS];
			bool orb[MAX_PLAYERS][Abilities::ORB_COUNT];
			Vector2 orbPos[MAX_PLAYERS][Abilities::ORB_COUNT];
			bool superSmash[MAX_PLAYERS];
			bool heavy;
			int tempo;                   ///< rising tempo level (experimental)
		};
		FxScene captureScene() const;
		/// positions between two recorded moments (the rest from \p b)
		static FxScene lerpScene(const FxScene& a, const FxScene& b, float t);
		void drawAbilityFx(const FxScene& s, bool labels);   ///< \p labels: texts over the blobs (not in the zoomed replay)
		void drawGlows(const FxScene& s);
		void applyDarkAuras();              ///< the dark auras for the renderer, every frame (DarkSelfScene.cpp)
		void queueDarkWind(float strength); ///< the black wind of the dark beach (RenderManager::addUnderlay)
		// one-shot effects of a step, kept with the replay's frames
		struct Spill { Vector2 pos; float intensity; int side; };
		struct StepFx
		{
			std::vector<Burst> impacts;   ///< addImpact (start unused)
			std::vector<Spill> spills;    ///< contact effects of the touches
			std::vector<UnderStrike> underStrikes;   ///< underarm / skyball launch bursts
			float squash[MAX_PLAYERS] = {0.f, 0.f};
			bool tint = false;            ///< a normal smash
		};
		StepFx mStepFx;                   ///< collected during the current step
		bool mReplaying = false;          ///< effects fired by the replay are not collected
		void fireStepFx(const StepFx& fx);   ///< the replay passes a recorded step

		// the final point (config "final_cinematic"): slow motion zoomed on the
		// ball, a replay of the rally's end, a zoom on the winner and the score card
		struct CineFrame
		{
			DuelMatchState state;
			FxScene scene;
			StepFx fx;
		};
		CineFrame captureFrame() const;
		void recordRally();                 ///< after every game step (from the serve on)
		void startFinal();                  ///< the winning point was scored
		bool finalRunning() const;
		void stepFinal();                   ///< phases, slow steps, skip
		void drawFinal();                   ///< world + camera + overlays of the cinematic
		/// a recorded moment: the field, then its ability effects; the scene drawn
		FxScene drawFrame(const CineFrame& a, const CineFrame& b, float t);
		void endFinal();                    ///< to the winner screen
		void drawWinnerCard();              ///< score card, buttons (the winner screen)
		void drawConfetti(float since);
		Vector2 cameraFollow(const Vector2& target, float zoom);   ///< smoothed camera centre
		bool mFinalCineOn = true;
		int mFinal = 0;                     ///< phase (LocalGameState.cpp, FINAL_*)
		unsigned mFinalStart = 0;           ///< SDL ticks of the phase start
		void drawWinnerWorld();             ///< the frozen field, the winner hopping
		Vector2 blobPos(PlayerSide side) const;   ///< where the blob is drawn (glows, aura)
		bool mPoseOverride = false;         ///< drawWinnerWorld moved the blobs
		Vector2 mPose[MAX_PLAYERS];
		void applyGameCamera();             ///< shake in play, the zoom on the winner
		unsigned mWinStart = 0;             ///< SDL ticks when the winner screen began
		bool mWinZoom = false;              ///< the cinematic ends zoomed on the winner
		unsigned mCardStart = 0;            ///< SDL ticks when the score card appeared (0: with mWinStart)

		/// statistics of this match for both sides, shown on the winner card
		/// (second page). Counted in the live steps only (not in the replays)
		struct MatchStats
		{
			int touches[MAX_PLAYERS] = {0, 0};
			int smashes[MAX_PLAYERS] = {0, 0};        ///< flat or down towards the other side, or a power shot
			int powers[MAX_PLAYERS] = {0, 0};         ///< abilities used
			int powerPoints[MAX_PLAYERS] = {0, 0};    ///< points won with a power running or a powered last hit
			int streak[MAX_PLAYERS] = {0, 0};
			int bestStreak[MAX_PLAYERS] = {0, 0};     ///< points in a row
			int aces[MAX_PLAYERS] = {0, 0};           ///< points the opponent never touched
			int faults[MAX_PLAYERS] = {0, 0};         ///< service faults (advanced serve)
			int perfects[MAX_PLAYERS] = {0, 0};       ///< perfect float / spike locked (advanced serve)
		};
		MatchStats mStats;
		bool mRallyPower[MAX_PLAYERS] = {false, false};      ///< used a power in this rally
		bool mRallyTouched[MAX_PLAYERS] = {false, false};   ///< touched the ball in this rally
		int mPrevScore[MAX_PLAYERS] = {0, 0};
		bool mShowStats = false;            ///< the winner card shows the statistics page
		void countStats();                  ///< after every step
		void drawStatsPage(float x0, float y0, float x1, float in);
		unsigned mFinalTicks = 0;           ///< ticks of the last cinematic frame
		std::deque<CineFrame> mRallyFrames;
		std::deque<CineFrame> mSetReplay;   ///< the end of the rally that won a set (startSetBreak)
		int mPointFrame = 0;                ///< frame of the winning point in mRallyFrames
		float mReplayPos = 0.f;             ///< frame position of the replay
		int mReplayBegin = 0, mReplayEnd = 0;
		float mSlowAcc = 0.f;               ///< slow motion: fraction of the next step
		bool mSlowFrozen = false;           ///< the world stopped (new serve)
		Vector2 mCamPos{400.f, 300.f};
		unsigned mCamTicks = 0;
		CineFrame mSlowPrev;                ///< interpolation of the slow motion

		std::unique_ptr<ReplayRecorder> mRecorder;

		// match log and the replay of the whole match (MatchLog, FrameTape,
		// MatchHistory): kept only when asked ("save match log", pause menu or
		// end of the match); written at the end, or when the match is left
		MatchLog mLog;
		MatchLog::Setup mLogSetup;          ///< filled in init(), the powers when the match starts
		std::unique_ptr<FrameTape> mTape;
		bool mHistorySaved = false;         ///< the log is closed (the match ended or was left)
		bool mKeepLog = false;              ///< "save match" was pressed
		bool mLogWritten = false;           ///< the log is in the history
		std::string mLogNote;               ///< a note for the log at the next step
		void startLog();                    ///< the first step of the match
		void saveHistory(bool completed);   ///< closes the log; into the history if asked (once)
		void writeHistory();                ///< log + replay into the history, if asked and closed (once)
		bool saveMatchButton(const Vector2& at, float minWidth);   ///< "save match" (true when tapped)
		/// one moment of the replay: everything drawn, plain data (memcpy)
		struct TapeFrame
		{
			DuelMatchState state;
			FxScene scene;
			int timeMs;
			int servePhase;
			float servePower;
			int server;
			int tempo;
		};
		static std::string packFx(const StepFx& fx);
		static StepFx unpackFx(const std::string& data);
		std::string tapeHeader() const;

		// watching a replay (watch())
		bool mWatch = false;
		std::string mWatchPath, mWatchBack;
		FrameTape::Decoded mWatchData;
		std::string mWatchError;
		float mWatchPos = 0.f;
		float mWatchSpeed = 1.f;
		bool mWatchPaused = false;
		unsigned mWatchTicks = 0;
		int mWatchFps = 75;                 ///< game steps a second of the recorded match
		std::vector<int> mWatchStarts;      ///< frames where a rally starts (the serve)
		std::vector<int> mWatchPoints;      ///< frames where the score changed
		void initWatch();
		void stepWatch();
		const TapeFrame& watchFrame(int i) const;
		State* watchExit() const;

		// quick chat (QuickChat.h): emotes / phrases over the blobs, the bots' reactions
		MatchChat mChat;
		void stepQuickChat();               ///< every frame of the match, in the scene's gui
};

