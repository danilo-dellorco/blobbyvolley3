/*=============================================================================
Blobby Volley 2 - special abilities (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include "Global.h"
#include "Vector.h"

/*! \brief One special ability per player, chosen before a local match.

	Timing is counted in game steps (75 steps = 1 s at normal speed), so the
	balance does not depend on the frame rate. An ability is either
	- timed  (ninja, jetpack, mini blob, orbs, wall, giant, extra touches): active for
	  `duration` steps, or
	- armed  (power shot, heavy ball, shield): waits up to
	  `duration` steps for its trigger (next touch / next lost point) and is
	  used up.
	After activation the cooldown runs; a match starts with half a cooldown.
	Every active ability ends when a point is scored (endAll).
	The cooldowns are scaled by the `ability_cooldown` setting (percent).
*/
enum class Ability
{
	NONE = -1,
	POWER_SHOT = 0,   ///< offensive: next touch is much faster (kept inside the opponent's court)
	NINJA,            ///< offensive: a clone of the blob for a few seconds, same moves
	JETPACK,          ///< offensive: holding jump makes the blob fly up for a few seconds
	SHRINK,           ///< offensive: the opponent shrinks for a few seconds
	HEAVY_BALL,       ///< offensive: after the next touch the opponent's hits are weak
	ORBS,             ///< defensive: guardian orbs circle the blob and fire back the balls that hit them (was slow motion)
	SHIELD,           ///< defensive: saves one point (floor / own goal)
	WALL,             ///< defensive: a wall in mid-air in the own half sends attacks back
	GIANT,            ///< defensive: the blob grows for a few seconds
	SUPER_BLOB,       ///< defensive: a while much faster, a quicker, slightly higher jump, a little harder hits (the aura)
	COUNT,
	/// legacy, never offered (outside COUNT: no picker, no draw, no bot kit):
	/// two more touches until the point ends. It took the slot SUPER_BLOB has
	/// now; its code is kept and still works when set directly (tests)
	EXTRA_TOUCHES = COUNT,
	LEGACY_END
};

namespace Abilities
{
	struct Info
	{
		const char* id;      ///< config / file name ("power", "jump", ...)
		bool offensive;
		int cooldown;        ///< steps
		int duration;        ///< steps active (timed) or armed (armed abilities)
	};

	const Info& info(Ability a);
	Ability fromId(const std::string& id);   ///< NONE if unknown
	constexpr int count() { return (int)Ability::COUNT; }

	// effect strengths (used by PhysicWorld / DuelMatch)
	constexpr float POWER_SHOT_MAX = 1.6f;       // max speed multiplier of the power shot
	// the power shot fires only on a real attack: a jump at least this high
	// (px of the blob above the ground; the top of a jump is about 206) ...
	constexpr float POWER_SHOT_MIN_HEIGHT = 70.f;
	// ... the ball met in front of the blob (towards the net, at most this far
	// behind its centre) and above the centre of the blob
	constexpr float POWER_SHOT_BEHIND = 6.f;
	// ... and sent at most this far upwards (radians): a smash, never a lob
	constexpr float POWER_SHOT_MAX_UP = 0.30f;
	// the shield catches the ball this far above the floor (the bottom of the
	// ball; where it is drawn), not on the floor: for the bot scripts a ball
	// on the floor is a dead ball (hyp014 stops playing until the next touch)
	constexpr float SHIELD_HEIGHT = 50.f;
	// ... unless the own blob is this close to it (it plays the ball itself)
	constexpr float SHIELD_BLOB_NEAR = 72.f;
	constexpr float SUPER_SMASH_MAX = 1.35f;     // the player's hit after a ninja set on the 2nd touch
	constexpr int NINJA_BLINK_STEPS = 180;       // the shadow blinks 3 times (slowly) before it vanishes
	constexpr int ORB_COUNT = 7;                 // guardian orbs (heptagon formation, about 51 deg spacing)
	constexpr float ORB_RADIUS = 15.f;           // hit radius of one orb
	constexpr float ORB_ORBIT_X = 112.f;         // the orbit around the blob (an ellipse)
	constexpr float ORB_ORBIT_Y = 86.f;
	constexpr float ORB_ORBIT_DY = -40.f;        // centre of the orbit above the blob centre
	constexpr float ORB_TURN = 0.075f;           // radians per step (almost one turn a second)
	constexpr int NINJA_BLOCK_DELAY = 25;        // steps after the player's smash before the shadow goes to block
	// super blob: much faster on the ground, a quicker jump a little higher
	// (jump speed x SUPER_JUMP, its gravity x SUPER_JUMP^2 / SUPER_HEIGHT: the
	// top SUPER_HEIGHT times a normal blob's, reached and left sooner; never so
	// high that a ball passes between its foot and the net), harder hits.
	// Legs and power; the air belongs to the jetpack
	constexpr float SUPER_SPEED = 1.5f;          // 1.6 could not be controlled
	constexpr float SUPER_JUMP = 1.2f;
	constexpr float SUPER_HEIGHT = 1.08f;        // 269 px (249): its foot 45 px over the net, the ball is 63
	constexpr float SUPER_GRAVITY = SUPER_JUMP * SUPER_JUMP / SUPER_HEIGHT;
	constexpr float SUPER_HIT = 1.06f;   // 1.12 sent it to the back wall and into the net
	constexpr int SUPER_FADE_STEPS = 90;         // the aura flickers out in its last 1.2 s
	constexpr float GIANT_SCALE = 1.45f;         // blob size (hit shape and sprite)
	constexpr float GIANT_JUMP = 1.06f;          // jump speed of a giant blob (about 12 % higher)
	constexpr int GIANT_GLIMPSE_STEPS = 90;      // 3 glimpses of the normal size (1.2 s) before it shrinks back
	constexpr float SHRINK_SCALE = 0.65f;        // opponent size while shrunk
	constexpr int SHRINK_GLIMPSE_STEPS = 90;     // 3 glimpses (1.2 s, period 30 steps) at start and end of shrink
	constexpr int WALL_MAX_HITS = 3;             // breakable wall durability: max 3 hits, breaks on super shot
	constexpr float JETPACK_EXHAUST_W = 46.f;    // half-width of jet flame exhaust defense under the blob
	constexpr float JETPACK_EXHAUST_H = 75.f;    // height of jet flame exhaust defense under the blob
	// speed of the opponent's hits on a heavy ball: the reception is the
	// heaviest; the set and the spike stay a little heavy too (barely enough
	// to feel, so it is not trivial to simply smash it right back). Between
	// 3.1.6 (0.72, 0.82) and the dark self's (0.68, 0.76), which was too much
	constexpr float HEAVY_BALL_FACTORS[] = {0.65f, 0.70f, 0.79f};
	constexpr int HEAVY_BALL_STEPS = sizeof(HEAVY_BALL_FACTORS) / sizeof(HEAVY_BALL_FACTORS[0]);
	constexpr float JETPACK_THRUST = 0.9f;       // upward push per step while jump is held
	constexpr float JETPACK_MAX_UP = 6.f;        // max climbing speed from the thrust
	constexpr float JETPACK_CEILING = 110.f;     // highest blob centre (stays on the screen)
	constexpr int EXTRA_TOUCHES_COUNT = 2;       // touches that do not count (lasts until next score)
	constexpr int NORMAL_TOUCHES = 3;          // touches of the rules before the extra ones count

	// rising tempo (experimental, config "ball_tempo"): direct returns speed the
	// ball up, sets slow it down again (DuelMatch::tempo)
	constexpr int TEMPO_MAX = 5;
	constexpr float TEMPO_STEP = 0.035f;         // the ball's clock: +3.5 % per level (up to +17.5 %)
	constexpr int TEMPO_RAISE_GAP = 15;          // steps between two rises (0.2 s: blocks bouncing at the net count once)
	constexpr int TEMPO_SUPER_RAISE = 2;         // progress units of a super blob's hit (1 for the same hit without it)
	/// progress units required to advance from tempo level n to n+1:
	/// level 0 needs 6 units: tempo 1 is earned by a real exchange of direct
	/// returns and smashes (3 was reached in the first rallies of every match);
	/// higher levels require sustained rallies and direct/powerful returns.
	constexpr int TEMPO_GAPS[] = {6, 9, 12, 16, 24};
	constexpr int tempoGap(int level)
	{
		return (level < 0) ? TEMPO_GAPS[0] : ((level >= TEMPO_MAX) ? TEMPO_GAPS[TEMPO_MAX - 1] : TEMPO_GAPS[level]);
	}
	/// progress units of cooldown required to drop from tempo level n down to n-1:
	/// lower than tempoGap so decreasing is faster than increasing, but high enough
	/// that reaching tempo 2 does not drop within 2 volleys.
	constexpr int TEMPO_FALL_GAPS[] = {0, 2, 5, 7, 10, 14};
	constexpr int tempoFallGap(int level)
	{
		return (level <= 0) ? 0 : ((level >= TEMPO_MAX) ? TEMPO_FALL_GAPS[TEMPO_MAX] : TEMPO_FALL_GAPS[level]);
	}
	// a duel at the net (DuelMatch::NetDuel): both blobs in the air beat the
	// ball back and forth over the net; once over, it raises the tempo at once
	constexpr float TEMPO_DUEL_ZONE = 90.f;      // a net touch: the ball this close to the net
	constexpr float TEMPO_DUEL_AIR = 12.f;       // ... the blob at least this high off the ground
	constexpr int TEMPO_DUEL_GAP = 30;           // steps between two touches of the same duel (0.4 s)
	constexpr int TEMPO_DUEL_LONG = 4;           // touches of a long duel
	constexpr int TEMPO_DUEL_SHORT_RAISE = 1;    // progress units a duel adds (never a whole level at once)
	constexpr int TEMPO_DUEL_LONG_RAISE = 2;     // ... a long one
	constexpr const char* CONFIG_TEMPO = "ball_tempo";

	/// config keys
	constexpr const char* CONFIG_ENABLED = "abilities";
	constexpr const char* CONFIG_COOLDOWN = "ability_cooldown";     ///< percent, default 100
	constexpr const char* CONFIG_DRAFT = "ability_draft";           ///< bool: choose from 3 random powers
	/// values offered for CONFIG_COOLDOWN
	constexpr int COOLDOWN_STEPS[] = {25, 50, 75, 100, 150, 200, 300};
	constexpr int COOLDOWN_STEP_COUNT = sizeof(COOLDOWN_STEPS) / sizeof(COOLDOWN_STEPS[0]);
	std::string configKey(PlayerSide side);   ///< "left_ability" / "right_ability"
}

/*! \brief State of the abilities of both players during a match.

	A player has one ability, a story boss up to MAX_SLOTS of them, each
	with its own cooldown, all usable at the same time. Slot 0 is the
	"main" ability (the one of a human player); the functions without a
	slot argument refer to it, except active(side, a), which looks at
	every slot.
*/
class AbilityState
{
public:
	static constexpr int MAX_SLOTS = 12;   // bosses 5, a stacked mystery power up to 10

	void setEnabled(bool enabled) { mEnabled = enabled; }
	bool enabled() const { return mEnabled; }
	/// multiplier of every cooldown (1 = default); set before setAbility()
	void setCooldownScale(float scale) { mCooldownScale = scale > 0.05f ? scale : 0.05f; }
	/// cooldown of an ability in steps, scaled
	int cooldown(Ability a) const;
	/// with the extra scale of one side (setSideCooldownScale)
	int cooldown(PlayerSide side, Ability a) const;
	/// an extra cooldown multiplier for one side only (the final boss: 1.3)
	void setSideCooldownScale(PlayerSide side, float scale) { mSideScale[side] = scale > 0.05f ? scale : 0.05f; }

	/// choose the (single) ability of a player; resets its timers (half cooldown)
	void setAbility(PlayerSide side, Ability a);
	/// several abilities at once (story bosses); the first cooldowns are
	/// staggered so they do not all fire together at the start
	void setAbilities(PlayerSide side, const std::vector<Ability>& list);
	/// another ability in a slot, keeping its timers (the mystery power)
	void replaceAbility(PlayerSide side, int slot, Ability a);
	/// the slot starts its whole recharge again (a stacked / discarded power)
	void restartCooldown(PlayerSide side, int slot);
	/// a new slot with p a, activated at once (stacked powers fired together)
	bool addAndTrigger(PlayerSide side, Ability a);
	/// keeps only the first p count slots
	void truncateSlots(PlayerSide side, int count);
	/// a slot that is always on (the dark self's ninja): active from now on,
	/// never runs out, survives the end of a point (endAll); setAbilities()
	/// clears it. Not part of the serialized state (its timer is)
	void setPermanent(PlayerSide side, int slot, bool on);
	bool permanent(PlayerSide side, int slot) const
	{
		return slot >= 0 && slot < mCount[side] && mPermanent[side][slot];
	}
	/// abilities of a player (0 if disabled)
	int slots(PlayerSide side) const { return mEnabled ? mCount[side] : 0; }
	Ability ability(PlayerSide side, int slot = 0) const;

	bool ready(PlayerSide side, int slot = 0) const;
	bool active(PlayerSide side) const;              ///< any ability running or armed
	bool active(PlayerSide side, Ability a) const;   ///< that specific one is active
	int activeLeft(PlayerSide side, Ability a) const;   ///< steps left of that one (0 = off)
	bool slotActive(PlayerSide side, int slot) const;
	float cooldownLeft(PlayerSide side, int slot = 0) const;   ///< 1 = just used, 0 = ready

	/// try to use an ability; false if disabled / cooling down
	bool trigger(PlayerSide side, int slot = 0);
	/// an armed ability did its job
	void consume(PlayerSide side, Ability a);
	/// a point was scored: every running / armed ability ends (cooldowns go on)
	void endAll();
	/// extra touches left (EXTRA_TOUCHES ability)
	int extraTouches(PlayerSide side) const { return active(side, Ability::EXTRA_TOUCHES) ? mExtra[side] : 0; }
	/// use one extra touch; the ability ends with the last one
	void useExtraTouch(PlayerSide side);

	/// advance one game step; timers only run while the ball is in play
	void step(bool ballInPlay);

	// --- visual effect timers (steps left), see LocalGameState::drawAbilityFx
	struct Fx
	{
		int flash = 0;       ///< just activated
		bool flashOffensive = false;   ///< colour of the flash
		int ballTrail = 0;   ///< a power shot was just hit
		int jumpTrail = 0;   ///< a super jump just took off
		int save = 0;        ///< the shield just saved a point
		int wallHit = 0;     ///< the wall just sent the ball back
		int wallCracks = 0;  ///< cracks on the wall (0: none, 1: first crack, 2: heavy cracks)
		int wallBroken = 0;  ///< shatter burst animation when wall breaks
		int jetExhaustHit = 0; ///< jet flame deflected ball under the blob
		int extraBoost = 0;  ///< extra touches counter-attack fired
		int orbHit = 0;      ///< an orb just fired the ball back
		Vector2 orbHitPos;   ///< where
		int ninjaReceive = 0; ///< ninja 1st touch (reception)
		int ninjaSet = 0;     ///< ninja 2nd touch (clone set)
		int ninjaSmash = 0;   ///< ninja 3rd touch (smash)
	};
	Fx& fx(PlayerSide side) { return mFx[side]; }
	const Fx& fx(PlayerSide side) const { return mFx[side]; }

	// --- raw slot data for state serialization (DuelMatch::getState/setState).
	// The accessors above (cooldownLeft, slotActive, ...) are derived/display
	// values; these give the exact per-slot data needed for a lossless
	// round-trip. Fx (purely cosmetic one-shot timers) is deliberately not
	// included: it does not affect any later step.
	int rawCount(PlayerSide side) const { return mCount[side]; }
	void setRawCount(PlayerSide side, int count) { mCount[side] = count; }
	Ability rawAbility(PlayerSide side, int slot) const { return mSlot[side][slot].ability; }
	int rawCooldown(PlayerSide side, int slot) const { return mSlot[side][slot].cooldown; }
	int rawActive(PlayerSide side, int slot) const { return mSlot[side][slot].active; }
	void setRawSlot(PlayerSide side, int slot, Ability ability, int cooldown, int active)
	{
		Slot& s = mSlot[side][slot];
		s.ability = ability;
		s.cooldown = cooldown;
		s.active = active;
	}
	int rawExtra(PlayerSide side) const { return mExtra[side]; }
	void setRawExtra(PlayerSide side, int extra) { mExtra[side] = extra; }

	/// swaps left/right data (a mirrored client's perspective)
	void swapSides();

private:
	struct Slot
	{
		Ability ability = Ability::NONE;
		int cooldown = 0;
		int active = 0;
	};
	bool mEnabled = false;
	float mCooldownScale = 1.f;
	float mSideScale[MAX_PLAYERS] = {1.f, 1.f};
	Slot mSlot[MAX_PLAYERS][MAX_SLOTS];
	int mCount[MAX_PLAYERS] = {0, 0};
	int mExtra[MAX_PLAYERS] = {0, 0};
	bool mPermanent[MAX_PLAYERS][MAX_SLOTS] = {};
	Fx mFx[MAX_PLAYERS];
};
