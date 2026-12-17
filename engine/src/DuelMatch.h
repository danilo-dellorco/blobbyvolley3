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

#include <string>
#include <vector>
#include <memory>

#include "GameLogic.h"
#include "Abilities.h"
#include "Vector.h"
#include "PlayerInput.h"
#include "PlayerIdentity.h"
#include "BlobbyDebug.h"
#include "MatchEvents.h"
#include "Serve.h"

class InputSource;
struct DuelMatchState;
class PhysicWorld;
class MatchLog;

/*! \class DuelMatch
	\brief class representing a blobby game.
	\details
	This class represents a single game between two players
	It applies the rules itself and provides an interface for querying
	different parameters. For this purpose it is designed as something
	similar to a singleton, but it can be instantiated
	multiple times on a server or be completely unavailable
*/
class DuelMatch : public ObjectCounter<DuelMatch>
{
	public:
		/// rules of this match (field layout, title, ...)
		const IGameLogic* getLogic() const { return mLogic.get(); }

		/// special abilities (disabled unless a local game enables them)
		AbilityState& abilities() { return mAbilities; }
		const AbilityState& abilities() const { return mAbilities; }
		/// a player asks to use the ability; true if it was activated.
		/// \p reason: why a bot wants it (written to the match log)
		bool useAbility(PlayerSide side, int slot = 0, const std::string& reason = "");
		/// the match log fed by every step (nullptr: none); not owned
		void setLog(MatchLog* log) { mLog = log; }
		MatchLog* log() const { return mLog; }
		/// the mid-air wall of a player, if active (x of its centre line, top, bottom)
		bool abilityWall(PlayerSide side, float& x, float& top, float& bottom) const;
		/// remaining hits of a player's wall before breaking
		int abilityWallHp(PlayerSide side) const { return mWallHp[side]; }
		/// ninja ability: the clone of a player, if it is on the field
		bool clone(PlayerSide side, Vector2& position, float& state) const;
		/// size of a blob (giant / shrunk by the opponent), 1 = normal
		float blobSize(PlayerSide side) const;
		/// a giant for the rest of the match (the transformed emperor of the story)
		void setForcedGiant(PlayerSide side, bool giant) { mForcedGiant[side] = giant; }
		bool giant(PlayerSide side) const;
		/// team play: the player calls this ball for itself ("mine"), the mate
		/// (the ninja's shadow, a 2v2 partner) leaves it. Asked by the input
		/// sources before the step, so it is part of the step's input
		void callMine(PlayerSide side, bool mine) const { mMine[side] = mine; }
		bool callsMine(PlayerSide side) const { return mMine[side]; }
		/// team play: the mate received, the player sets, the mate attacks
		void callMateAttacks(PlayerSide side, bool attacks) const { mMateAttacks[side] = attacks; }
		/// jump speed of a blob, 1 = normal (giant; the receiver of an advanced serve)
		float jumpFactor(PlayerSide side) const;
		/// the gravity on a blob, 1 = normal (the super blob: a quicker jump, same height)
		float gravityFactor(PlayerSide side) const;
		/// the blob's walking speed (1 = BLOBBY_SPEED; the super blob runs faster)
		float speedFactor(PlayerSide side) const;
		/// the receiver of an advanced serve, before its first touch (lower jump)
		bool receiveLimited(PlayerSide side) const;
		/// where the receiver's jump limit (RECEIVE_JUMP) starts, forward of
		/// its own back wall (Serve::RECEIVE_JUMP_ZONE of the half-court); for
		/// the HUD marker, regardless of whether the limit is active right now
		float receiveJumpLimitX(PlayerSide side) const;
		/// the side whose hits are weakened by a heavy ball, NO_PLAYER if none
		PlayerSide heavyAgainst() const { return mHeavyAgainst; }
		/// the ninja shadow set the ball on the 2nd touch: the player's next hit is a super smash
		bool superSmashArmed(PlayerSide side) const { return mSuperSmash[side]; }
		/// rising tempo (experimental): a direct smash or a block at the net
		/// raises the level, so do two other direct returns in a row (and each
		/// further one) and an attack of several touches closed by a smash; a set
		/// lowers it at its touches (the 2nd touch -1, the 3rd -2 more; not the
		/// ninja's touches, not a smash). At most one rise every TEMPO_RAISE_GAP
		/// steps, and each level is reached gradually (Abilities::tempoGap): the
		/// first comes at once, the next needs 2 rises worth of progress, the
		/// one after that 4, and so on - the same ramp going down, so a single
		/// slow touch barely dents a level it took a streak to climb to. The
		/// ball flies the same curves, faster (ballTimeScale). Back to 0 with
		/// every point.
		void setTempoEnabled(bool on) { mTempoOn = on; }
		bool tempoEnabled() const { return mTempoOn; }
		int tempo() const { return mTempoOn ? mTempo : 0; }
		/// sets the level directly (checks, abilitytest)
		int tempoProgress() const { return mTempoProgress; }   ///< towards the next level (tests)
		void setTempoLevel(int level) { mTempo = std::max(0, std::min(level, Abilities::TEMPO_MAX)); mTempoProgress = 0; }
		/// the ball's clock: 1 + TEMPO_STEP a tempo level (same flights, faster)
		float ballTimeScale() const;
		/// speed of the next hit of \p side (x the normal hit): < 1 under a heavy ball
		float hitFactor(PlayerSide side) const;
		/// gravity multiplier of the ball now (topspin of a power shot), 1 = normal
		float getBallGravity() const;
		/// guardian orbs of a player: centre of orb \p i, false if it burst / off
		bool orb(PlayerSide side, int i, Vector2& position) const;

		/// no power during a serve (classic or advanced): locked from the serve
		/// until the first touch of the receiving side
		bool powersLocked() const { return mPowerLock; }
		/// the first serve of a match (classic: nobody serves yet, the first toucher is the server)
		void lockPowers() { mPowerLock = true; mLockServer = NO_PLAYER; }

		/// advanced serve (experimental, Serve.h): only local matches with a net
		void setServeBeta(bool on) { mServeBeta = on && !mRemote; }
		bool serveBeta() const { return mServeBeta && mField().net; }
		Serve::Phase servePhase() const { return mServe.phase; }
		/// the serving side while a serve is running (HOLD .. ball over the net)
		PlayerSide server() const { return mServe.phase == Serve::NONE ? NO_PLAYER : mServe.server; }
		/// steps since the phase began (HOLD: the gauge's clock)
		int serveStep() const { return mServe.step; }
		int serveChargeStep() const { return mServe.chargeStep; }
		/// HOLD: the gauge now; later: the locked power
		/// the gauge: swinging while jump is held (CHARGE), then the locked toss
		float servePower() const
		{
			if (mServe.phase == Serve::HOLD) return 0.f;
			if (mServe.phase == Serve::CHARGE) return Serve::charge(mServe.chargeStep);
			if (mServe.phase == Serve::LOCK) return mServe.striking ? mServe.strikePower : Serve::charge(mServe.chargeStep);
			return mServe.power;
		}
		/// the arrow of the toss: swinging (HOLD), then fixed (CHARGE); the
		/// underhand stretch while the underhand serve is about to go (LOCK)
		float serveAim() const
		{
			if (mServe.phase == Serve::HOLD) return Serve::aim(mServe.step);
			if (mServe.phase == Serve::CHARGE) return mServe.power;
			if (mServe.phase == Serve::LOCK)
				return mServe.striking ? mServe.strikeAim : -2.f - mServe.power;
			return 0.f;
		}
		bool serveUnderhand() const { return mServe.phase == Serve::LOCK; }
		bool serveStriking() const { return mServe.phase == Serve::LOCK && mServe.striking; }
		bool serveStrikeSky() const { return serveStriking() && Serve::underSky(mServe.strikePower); }
		/// the underhand swing (0 = the release .. 1 = the touch, Serve::swing)
		float serveStrikeProgress() const
		{
			return serveStriking() && mServe.strikeTotal > 0
			     ? std::min(1.f, mServe.strikeStep / float(mServe.strikeTotal)) : 0.f;
		}
		/// true while the server is still moving back behind the serve line after a point
		bool serverRepositioning() const;
		/// the toss of a gauge \p power and an arrow \p aim from \p x (tests, bots)
		static Vector2 tossVelocity(PlayerSide side, float power, float aim, float x);
		/// TOSS: the server played its touch (the ball is on its way over)
		bool serveHit() const { return mServe.hit; }
		/// a number that changes with every new serve
		int serveId() const { return mServe.id; }
		/// the ball in the server's hands for a blob at \p blobX
		static Vector2 holdPosition(PlayerSide side, float blobX);
		/// flight steps of a ball at \p pos, \p vel until it is down (walls bounce)
		static int flightSteps(Vector2 pos, Vector2 vel, float gravity);
		/// the speed factor of the serve touch: velocity \p v of the hit at \p pos (anti ace)
		static float serveFactor(PlayerSide side, float power, const Vector2& pos, const Vector2& v,
		                         const Serve::Hit& hit = Serve::Hit());
		/// the ball's velocity after the serve touch: \p v scaled by the power
		/// (serveFactor), lifted a little for the perfect float, turned down for
		/// the perfect spike
		static Vector2 serveShot(PlayerSide side, float power, const Vector2& pos, const Vector2& v);
		/// ... and \p gravity: the ball gravity of that flight (a spike may get topspin).
		/// \p grounded: the server stands on the ground
		static Vector2 serveShot(PlayerSide side, float power, const Vector2& pos, const Vector2& v, float& gravity,
		                         bool grounded = false, const Serve::Hit& hit = Serve::Hit());
		/// the skyball's flight from \p pos: far above the screen, down almost
		/// straight \p past px past the net
		static Vector2 skyShot(PlayerSide side, const Vector2& pos, float land);
		/// the underhand serve's velocity: the arrow \p aim, the gauge \p power
		static Vector2 underVelocity(PlayerSide side, float power, float aim);
		/// the ball in the hands \p fwd ahead of a blob at \p blobX and \p down below its centre
		static Vector2 underPosition(PlayerSide side, float blobX, float fwd, float down);
		/// TOSS: the server's touch was a skyball
		bool serveSkyball() const { return mServe.sky; }
		/// a skyball coming down, its fall held at Serve::SKY_FALL_MAX (bots predict with it)
		bool skyFalling() const { return mSkyFall; }
		/// training: \p side serves every rally (NO_PLAYER: as the rules say)
		void setFixedServer(PlayerSide side) { mFixedServer = side; }
		PlayerSide fixedServer() const { return mFixedServer; }
		/// serve / receive training: \p steps after the serve touch (classic serve:
		/// after the first touch) the rally stops and the next serve starts, no
		/// point (0: off)
		void setDrill(int steps) { mDrillSteps = std::max(0, steps); }
		int drillSteps() const { return mDrillSteps; }
		/// steps until the drill starts again, -1 if its clock is not running
		int drillLeft() const { return mDrillSteps > 0 && mDrillT >= 0 ? std::max(0, mDrillSteps - mDrillT) : -1; }
		/// the tutorial's ball launcher: every rally starts with the same ball
		/// instead of a serve. It waits at \p pos (FEED_HANG steps, or until the
		/// player presses jump on the ground when \p onJump), then flies off at
		/// \p vel; the next one FEED_AFTER steps after the ball is dead. The
		/// opponent's blob is a ghost: the ball goes through it
		struct Feed
		{
			Feed(Vector2 p = Vector2(), Vector2 v = Vector2(), bool jump = false) : pos(p), vel(v), onJump(jump) {}
			Vector2 pos;
			Vector2 vel;
			bool onJump;
		};
		static constexpr int FEED_HANG = 60;     ///< 0.8 s at the launcher
		static constexpr int FEED_AFTER = 45;    ///< after the ball is dead
		static constexpr int FEED_MAX = 900;     ///< a rally that never ends: the next ball after 12 s
		/// \p side is the player the balls are for
		void setFeed(PlayerSide side, const Feed& feed);
		bool feeding() const { return mFeedOn; }
		/// the ball waits at the launcher
		bool feedWaiting() const { return mFeedOn && mFeedT >= 0; }
		struct SpikeLandingResult
		{
			bool valid = false;
			float landingXPastNet = 0.f;
			int flightSteps = 0;
		};

		struct BestSpikeFit
		{
			bool found = false;
			float score = 1e9f;
			Vector2 vel;
			float gravity = 1.f;
			float landingXPastNet = 0.f;
			int flightSteps = 0;
		};

		static SpikeLandingResult simulateSpikeLanding(PlayerSide side, const Vector2& pos, Vector2 v,
		                                               float gravity, const FieldConfig& field);

		static BestSpikeFit solveBestSpike(PlayerSide side, const Vector2& pos, float baseSpeed,
		                                   float baseGravity, float targetX, int minFlightSteps,
		                                   const FieldConfig& field, bool serve = false, bool varied = false);
		/// the spike as in solveBestSpike, then moved: where it lands goes up to
		/// Serve::SPIKE_LAND_SPREAD either way (a hash of the touch, \p a..d), so
		/// a defender standing still where they always land does not get them
		static BestSpikeFit solveVariedSpike(PlayerSide side, const Vector2& pos, float baseSpeed,
		                                     float baseGravity, float targetX, int minFlightSteps,
		                                     const FieldConfig& field, bool serve, float a, float b, float c, float d);

		/// a flight from \p pos at \p v (ball gravity \p gravity) clears the net, lands
		/// in the other half before the wall and lasts at least \p minSteps
		static bool serveLands(PlayerSide side, const Vector2& pos, const Vector2& v, float gravity, int minSteps);
		/// training: every serve's gauge forced to one of the special serves
		/// (FORCE_NONE: as the player locks it). The float and the spike force
		/// the toss's gauge to its end; the skyball makes every press an
		/// underhand serve charged to the top
		/// FORCE_UNDER: every press an underhand serve, its power as the gauge says
		enum ForcedServe { FORCE_NONE = 0, FORCE_FLOAT, FORCE_SPIKE, FORCE_SKYBALL, FORCE_UNDER, FORCE_COUNT };
		void setForcedServe(ForcedServe f) { mForcedServe = f; }
		/// HOLD: the server's power button (no power on the serve) switches the
		/// underhand serve on and off; the next jump fixes the arrow for it
		void toggleServeUnder(PlayerSide side)
		{
			if (mServe.phase == Serve::HOLD && side == mServe.server)
				mServe.under = !mServe.under;
		}
		/// HOLD: the underhand serve is chosen
		bool serveUnderChosen() const { return mServe.phase == Serve::HOLD && mServe.under; }
		/// the ball in the air is an underhand serve (the lob or the skyball), not yet over the net
		bool underhandFlight() const
		{
			return mServe.phase == Serve::TOSS && mServe.hit &&
			       (mServe.under || mForcedServe == FORCE_UNDER || mForcedServe == FORCE_SKYBALL);
		}
		ForcedServe forcedServe() const { return mForcedServe; }
		/// a perfect float in the air (it sways, then breaks and dives)
		bool floatFlying() const { return mFloat.active; }
		/// ... and past its break: dropping dead
		bool floatBroken() const { return mFloat.active && mFloat.broken; }
		/// where the float in the air will come down (its dead included), in
		/// \p steps; false: no float in the air
		bool floatLanding(Vector2& land, int& steps) const;

		// If remote is true, only physical responses will be calculated
		// but hit events and score events are received from network

		DuelMatch(bool remote, const std::string& rules, int score_to_win = 0);

		void setPlayers(PlayerIdentity left_player, PlayerIdentity right_player);
		void setInputSources(std::shared_ptr<InputSource> left_input, std::shared_ptr<InputSource> right_input );

		~DuelMatch();

		void setRules(const std::string& rulesFile, int score_to_win = 0);

		void reset();

		// This steps through one frame
		void step();

		// these methods allow external input
		// events triggered by the network
		void setScore(int left, int right);
		void addScore(PlayerSide side, int amount = 1);
		void resetBall(PlayerSide side);

		// This reports the index of the winning player and -1 if the
		// game is still running
		PlayerSide winningPlayer() const;

		// These methods report the current game state and a useful for
		// the input manager, which needs information about the blob
		// positions and for lua export, which makes them accessible
		// for scripted input sources

		int getScore(PlayerSide player) const;
		int getScoreToWin() const;
		/// changes the score required for winning, mid-match
		void setScoreToWin(int stw);
		PlayerSide getServingPlayer() const;
		int getTouches(PlayerSide player) const;

		int getHitcount(PlayerSide player) const;

		Vector2 getBallPosition() const;
		Vector2 getBallVelocity() const;
		float getBallRotation() const;
		Vector2 getBlobPosition(PlayerSide player) const;
		Vector2 getBlobVelocity(PlayerSide player) const;
		float getBlobState(PlayerSide player) const;

		const PhysicWorld& getWorld() const{ return *mPhysicWorld; };

		// Timing
		const std::string& getTimeString() const;
		void setMatchTimeMs(int milliseconds);
		int getMatchTimeMs() const;

		bool getBallDown() const;
		bool getBallActive() const;
		bool canStartRound(PlayerSide servingPlayer) const;

		void pause();
		void unpause();

		bool isPaused() const{ return mPaused; }

		// This functions returns true if the player launched
		// and is jumping at the moment
		bool getBlobJump(PlayerSide player) const;

		/// Set a new state using a saved DuelMatchState
		void setState(const DuelMatchState& state);
		/// trigger an external event
		void trigger( const MatchEvent& event );

		/// gets the current state
		DuelMatchState getState() const;

		//Input stuff for recording and playing replays
		std::shared_ptr<InputSource> getInputSource(PlayerSide player) const;

		PlayerIdentity getPlayer(PlayerSide player) const;
		PlayerIdentity& getPlayer(PlayerSide player);

		void setServingPlayer(PlayerSide side);

		const std::vector<MatchEvent>& getEvents() const { return mLastEvents; }
		// this function will move all events into mLastEvents, so they will be returned by get events.
		// use this if no match step is performed, but external events have to be processed.
		void updateEvents();

	private:

		std::unique_ptr<PhysicWorld> mPhysicWorld;

		std::shared_ptr<InputSource> mInputSources[MAX_PLAYERS];
		PlayerInput mTransformedInput[MAX_PLAYERS];

		PlayerIdentity mPlayers[MAX_PLAYERS];

		GameLogicPtr mLogic;

		AbilityState mAbilities;
		int mWallHp[MAX_PLAYERS] = {Abilities::WALL_MAX_HITS, Abilities::WALL_MAX_HITS};
		bool jetpackExhaustStep(PlayerSide side);
		PlayerSide mHeavyAgainst = NO_PLAYER;   ///< heavy ball: whose hits are weak
		bool mForcedGiant[MAX_PLAYERS] = {false, false};
		bool mHeavyCrossed = false;             ///< heavy ball reached the opponent's half
		PlayerSide mBallHalf = NO_PLAYER;        ///< half the ball was in (touches back on crossing)
		void applyAbilities();
		bool mSuperSmash[MAX_PLAYERS] = {false, false};   ///< ninja set on the 2nd touch: the next hit is faster
		bool mFirstTouchByPlayer[MAX_PLAYERS] = {false, false}; ///< ninja sequence: 1st touch was player
		bool mTempoOn = false;
		int mTempo = 0;
		int mTempoProgress = 0;   ///< progress within the gap to the next level, both ways (Abilities::tempoGap)
		bool mTempoSkip = true;   ///< the serve's flight over the net does not count
		bool mTempoChain = false; ///< the last ball over the net was a direct return
		bool mTempoSmash[MAX_PLAYERS] = {false, false};   ///< the side's last touch was a smash
		bool mTempoBlock[MAX_PLAYERS] = {false, false};   ///< ... a block (a first touch at the net)
		int mStepCount = 0;
		int mTempoRaiseStep = -1000;  ///< step of the last rise
		void raiseTempo(int amount = 1);
		/// moves mTempoProgress by \p amount (+up, -down) through the
		/// exponential gaps (Abilities::tempoGap), crossing as many level
		/// boundaries as it takes; resets progress whenever mTempo itself is
		/// reset elsewhere (every point, a drill reset, ...)
		void addTempoProgress(int amount);
		/// a duel at the net: both blobs in the air, the ball beaten back and forth
		/// over the net in a moment. The touches of a duel neither slow the rally
		/// nor raise it one by one (they come too quickly for TEMPO_RAISE_GAP);
		/// when it is over it adds TEMPO_DUEL_SHORT_RAISE or, from TEMPO_DUEL_LONG
		/// touches on, TEMPO_DUEL_LONG_RAISE units of tempo progress
		struct NetDuel
		{
			int touches = 0;        ///< net touches in the air so far
			int sides = 0;          ///< bit per side that played one
			PlayerSide last = NO_PLAYER;
			int lastStep = -1000;
			int raised = 0;         ///< levels already raised since it began
		};
		NetDuel mDuel;
		/// a touch of \p side: true if it belongs to a net duel
		bool duelTouch(PlayerSide side, const Vector2& ball);
		void duelOver();            ///< the duel is over: its rise
		void duelStep();            ///< end of a step: a duel with no net touch for a while is over
		void tempoCrossed(PlayerSide sender);
		void tempoTouched(int touches);
		/// a real attack: a jump at least POWER_SHOT_MIN_HEIGHT high, the ball
		/// met in front of the blob and at or above its centre. Anything else
		/// is a mishit (ground touch, low hop, ball behind or under the body)
		/// that must not get the power shot's / super smash's boost: that
		/// flight would be a strange lob or an unreadable rocket, not a smash
		bool realAttack(PlayerSide side, const char** why = nullptr) const;
		/// false if not applicable (the ability stays armed), \p why says why
		bool powerShot(PlayerSide side, const char** why = nullptr);
		/// the ninja shadow's set of the second touch: high, down where the player smashes it
		void shadowSet(PlayerSide side);
		/// the player's hit after the ninja's set: a fast shot like the power
		/// shot (up to SUPER_SMASH_MAX). Unlike the power shot this is a
		/// one-shot finisher: a mishit (see realAttack) is not boosted and the
		/// attempt is spent, so a low hit plays out like a normal weak touch
		/// (often straight into the net)
		bool superSmash(PlayerSide side, const char** why = nullptr);
		/// a ball that burst an orb goes back over the net as a soft lob
		void orbReturn(PlayerSide side);
		/// the shield: a ball coming down in the own half, low, the blob not at
		/// it: saved before it touches the floor. True if it saved
		bool shieldStep();
		void shieldSave(PlayerSide side);
		/// fast shot from the current ball position using target-driven best-fit solver
		bool fastShot(PlayerSide side, Vector2 vel, float baseMax = Abilities::POWER_SHOT_MAX,
		              float startAngle = 0.f, float steepest = 0.f);
		const FieldConfig& mField() const;

		// advanced serve
		struct ServeState
		{
			Serve::Phase phase = Serve::NONE;
			PlayerSide server = NO_PLAYER;
			int step = 0;
			int chargeStep = 0;
			int id = 0;
			float power = 0.5f;        ///< the locked gauge (CHARGE: the fixed arrow; LOCK: -1, the underhand serve)
			bool hit = false;          ///< TOSS: the one touch was played
			bool sky = false;          ///< ... and it was a skyball
			bool upBefore = true;      ///< jump held in the last step (lock on a new press)
			bool jumpBlocked = false;  ///< the press that locked does not jump: released first
			bool leapt = false;        ///< TOSS: the server left the ground (it may cross the serve line)
			bool striking = false;     ///< LOCK: the swing from the release to the underhand touch
			int strikeStep = 0;        ///< steps of the swing so far
			int strikeTotal = 0;       ///< steps of the whole swing
			float strikePower = 0.5f;  ///< locked power while striking
			float strikeAim = 0.9f;    ///< locked aim while striking
			bool under = false;        ///< HOLD: the underhand serve chosen (the power button)
		};
		mutable bool mMine[MAX_PLAYERS] = {false, false};   ///< callMine
		mutable bool mMateAttacks[MAX_PLAYERS] = {false, false};   ///< callMateAttacks
		bool mServeBeta = false;
		bool mPowerLock = false;                 ///< see powersLocked()
		PlayerSide mLockServer = NO_PLAYER;      ///< the serving side (NO_PLAYER: whoever touches first)
		ServeState mServe;
		void beginServe(PlayerSide side);
		void serveInput();             ///< before the physics: the arrow, the gauge, the toss, the server's input
		void toss(PlayerSide side, float aim);   ///< the toss of the locked gauge, leaning with \p aim
		void underhandShot(PlayerSide side, float power, float aim);   ///< the underhand serve let go: the lob (or the skyball) from the hands
		void serveHold();              ///< after the physics: the ball in the hands
		void serveTouched(PlayerSide side, int before, int after);
		void serveAfter();             ///< end of the step: over the net / ball dead
		void endServe() { mServe.phase = Serve::NONE; mServe.hit = false; mServe.sky = false; }
		PlayerSide mFixedServer = NO_PLAYER;     ///< setFixedServer
		ForcedServe mForcedServe = FORCE_NONE;   ///< setForcedServe
		int mDrillSteps = 0;                     ///< setDrill
		int mDrillT = -1;                        ///< steps since the serve touch (-1: not yet)
		bool mDrillRunning = false;              ///< the game was running in the last step (classic serve)
		void drillStep();                        ///< end of a step: time up, the next serve
		bool mFeedOn = false;                    ///< setFeed
		PlayerSide mFeedSide = LEFT_PLAYER;
		Feed mFeed;
		int mFeedT = -1;                         ///< steps the ball waits at the launcher, -1: in flight
		int mFeedIdle = 0;                       ///< steps of the ball in flight
		int mFeedDead = -1;                      ///< steps since the ball is dead, -1: alive
		bool mFeedUp = true;                     ///< jump held in the last step (onJump: a new press)
		void startFeed();                        ///< the ball at the launcher, waiting
		void feedInput();                        ///< before the physics: the launch
		void feedAfter();                        ///< end of a step: the next ball
		/// the perfect float's flight: sway, then the break past the net
		struct FloatFlight
		{
			bool active = false;
			bool broken = false;
			float dir = 1.f;
			float pace = 0.f;      ///< |vx| at the touch
			float breakAt = 90.f;  ///< px past the net
			int t = 0;
			int breakT = 0;        ///< steps since the break began
		};
		FloatFlight mFloat;
		void floatStep();
		static void floatAdvance(FloatFlight& f, const Vector2& pos, Vector2& v, float& gravity);
		/// a skyball too long: off the opponent's back wall (high above the screen)
		/// it comes back down into the server's half (a fault, serveFlightCheck)
		PlayerSide mSkyLong = NO_PLAYER;   ///< the server of a skyball too long, still in the air
		void skyLongStep();
		/// a skyball in the air until anything touches it: its fall is held (Serve::SKY_FALL_MAX)
		bool mSkyFall = false;
		void skyFallStep();
		/// a serve over the net that nobody has touched yet: if it comes back
		/// into the server's half (off the back wall), it was out: a service fault
		PlayerSide mServeFlight = NO_PLAYER;
		void serveFlightCheck();

		bool mPaused;

		// accumulation of physic events since last event processing
		std::vector<MatchEvent> mEvents;
		std::vector<MatchEvent> mLastEvents;	// events that were generated in the last processed frame

		bool mRemote;
		MatchLog* mLog = nullptr;
		int mPowerKeptStep[MAX_PLAYERS] = {-100, -100};   ///< the power shot stayed armed (log once per touch)
};
