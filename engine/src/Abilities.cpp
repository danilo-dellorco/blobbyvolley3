/*=============================================================================
Blobby Volley 2 - special abilities (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Abilities.h"

#include <algorithm>
#include <utility>

#include "GenericIO.h"
#include "GameConstants.h"

namespace Abilities
{

namespace
{
	constexpr int SEC = 75;   // game steps per second at normal speed

	const Info INFOS[] = {
		// power shot: armed 8 s (5 s often ran out before a real attack came)
		{"power",     true,  32 * SEC, 8 * SEC},
		{"ninja",     true,  40 * SEC, 10 * SEC},
		{"jump",      true,  36 * SEC, 7 * SEC},
		{"shrink",    true,  40 * SEC, 10 * SEC},   // 7 s ran out before it counted
		{"heavy",     true,  36 * SEC, 6 * SEC},
		{"orbs",      false, 44 * SEC, 16 * SEC},
		// shield: armed 11 s (8 s: a preventive shield was mostly wasted)
		{"shield",    false, 56 * SEC, 11 * SEC},
		{"wall",      false, 44 * SEC, 8 * SEC},
		{"giant",     false, 44 * SEC, 13 * SEC},
		// super blob: defensive (legs and power to reach what would fall), 12 s
		{"super",     false, 44 * SEC, 12 * SEC},
		// legacy (Ability::EXTRA_TOUCHES, outside COUNT: never offered)
		{"extra",     false, 44 * SEC, 0},
	};
	static_assert(sizeof(INFOS) / sizeof(INFOS[0]) == (int)Ability::LEGACY_END, "one entry per ability");
	const Info NONE_INFO = {"none", false, 0, 0};
}

const Info& info(Ability a)
{
	if ((int)a < 0 || (int)a >= (int)Ability::LEGACY_END)
		return NONE_INFO;
	return INFOS[(int)a];
}

Ability fromId(const std::string& id)
{
	for (int i = 0; i < count(); ++i)
		if (id == INFOS[i].id)
			return (Ability)i;
	if (id == "slow")
		return Ability::ORBS;   // an older save: the orbs took its place
	if (id == "extra")
		return Ability::SUPER_BLOB;   // an older save: the super blob took its place
	return Ability::NONE;
}

std::string configKey(PlayerSide side)
{
	return side == LEFT_PLAYER ? "left_ability" : "right_ability";
}

}

void AbilityState::setAbility(PlayerSide side, Ability a)
{
	setAbilities(side, {a});
}

void AbilityState::setAbilities(PlayerSide side, const std::vector<Ability>& list)
{
	mCount[side] = 0;
	mExtra[side] = 0;
	for (bool& p : mPermanent[side])
		p = false;
	for (Ability a : list)
	{
		if (a == Ability::NONE || mCount[side] >= MAX_SLOTS)
			continue;
		Slot& s = mSlot[side][mCount[side]];
		s.ability = a;
		s.active = 0;
		// half a cooldown, the following ones 3 s later each
		s.cooldown = cooldown(side, a) / 2 + mCount[side] * 3 * 75;
		++mCount[side];
	}
}

int AbilityState::cooldown(Ability a) const
{
	return (int)(Abilities::info(a).cooldown * mCooldownScale + 0.5f);
}

Ability AbilityState::ability(PlayerSide side, int slot) const
{
	return slot >= 0 && slot < slots(side) ? mSlot[side][slot].ability : Ability::NONE;
}

bool AbilityState::ready(PlayerSide side, int slot) const
{
	return ability(side, slot) != Ability::NONE && mSlot[side][slot].cooldown == 0 && mSlot[side][slot].active == 0;
}

bool AbilityState::slotActive(PlayerSide side, int slot) const
{
	return ability(side, slot) != Ability::NONE && mSlot[side][slot].active > 0;
}

bool AbilityState::active(PlayerSide side) const
{
	for (int i = 0; i < slots(side); ++i)
		if (mSlot[side][i].active > 0)
			return true;
	return false;
}

bool AbilityState::active(PlayerSide side, Ability a) const
{
	for (int i = 0; i < slots(side); ++i)
		if (mSlot[side][i].ability == a && mSlot[side][i].active > 0)
			return true;
	return false;
}

int AbilityState::activeLeft(PlayerSide side, Ability a) const
{
	int left = 0;
	for (int i = 0; i < slots(side); ++i)
		if (mSlot[side][i].ability == a)
			left = std::max(left, mSlot[side][i].active);
	return left;
}

float AbilityState::cooldownLeft(PlayerSide side, int slot) const
{
	if (ability(side, slot) == Ability::NONE)
		return 0.f;
	const int full = cooldown(side, mSlot[side][slot].ability);
	return full > 0 ? std::min(1.f, float(mSlot[side][slot].cooldown) / full) : 0.f;
}

bool AbilityState::trigger(PlayerSide side, int slot)
{
	if (!ready(side, slot))
		return false;
	Slot& s = mSlot[side][slot];
	const auto& inf = Abilities::info(s.ability);
	s.cooldown = cooldown(side, s.ability);
	if (s.ability == Ability::EXTRA_TOUCHES)
	{
		s.active = 1;   // stays active until next score (endAll) or touches consumed
		mExtra[side] = Abilities::EXTRA_TOUCHES_COUNT;
	}
	else
	{
		s.active = inf.duration;
	}
	mFx[side].flash = 22;
	mFx[side].flashOffensive = inf.offensive;
	return true;
}

void AbilityState::consume(PlayerSide side, Ability a)
{
	for (int i = 0; i < mCount[side]; ++i)
		if (mSlot[side][i].ability == a)
			mSlot[side][i].active = 0;
	if (a == Ability::WALL)
		mFx[side].wallCracks = 0;
}

void AbilityState::endAll()
{
	for (int side = 0; side < MAX_PLAYERS; ++side)
	{
		for (int i = 0; i < mCount[side]; ++i)
			if (!mPermanent[side][i])
				mSlot[side][i].active = 0;
		mExtra[side] = 0;
		mFx[side].wallCracks = 0;
	}
}

void AbilityState::useExtraTouch(PlayerSide side)
{
	if (mExtra[side] > 0 && --mExtra[side] == 0)
		consume(side, Ability::EXTRA_TOUCHES);
}

void AbilityState::step(bool ballInPlay)
{
	if (!mEnabled)
		return;
	for (int side = 0; side < MAX_PLAYERS; ++side)
	{
		// effects only animate
		Fx& f = mFx[side];
		if (f.flash > 0) --f.flash;
		if (f.ballTrail > 0) --f.ballTrail;
		if (f.jumpTrail > 0) --f.jumpTrail;
		if (f.save > 0) --f.save;
		if (f.wallHit > 0) --f.wallHit;
		if (f.wallBroken > 0) --f.wallBroken;
		if (f.jetExhaustHit > 0) --f.jetExhaustHit;
		if (f.extraBoost > 0) --f.extraBoost;
		if (f.orbHit > 0) --f.orbHit;
		if (f.ninjaReceive > 0) --f.ninjaReceive;
		if (f.ninjaSet > 0) --f.ninjaSet;
		if (f.ninjaSmash > 0) --f.ninjaSmash;

		// always on: its timer stays full (also between the points)
		for (int i = 0; i < mCount[side]; ++i)
			if (mPermanent[side][i])
				mSlot[side][i].active = std::max(1, Abilities::info(mSlot[side][i].ability).duration);

		// waiting for the serve does not count
		if (!ballInPlay)
			continue;
		for (int i = 0; i < mCount[side]; ++i)
		{
			Slot& s = mSlot[side][i];
			if (mPermanent[side][i])
				continue;
			if (s.active > 0)
			{
				if (s.ability != Ability::EXTRA_TOUCHES)
					--s.active;
			}
			else if (s.cooldown > 0)
				--s.cooldown;   // the cooldown runs once the effect is over
		}
	}
}

void AbilityState::replaceAbility(PlayerSide side, int slot, Ability a)
{
	if (slot < 0 || slot >= mCount[side] || a == Ability::NONE)
		return;
	mSlot[side][slot].ability = a;
}

int AbilityState::cooldown(PlayerSide side, Ability a) const
{
	return (int)(Abilities::info(a).cooldown * mCooldownScale * mSideScale[side] + 0.5f);
}

void AbilityState::restartCooldown(PlayerSide side, int slot)
{
	if (slot < 0 || slot >= mCount[side])
		return;
	mSlot[side][slot].active = 0;
	mSlot[side][slot].cooldown = cooldown(side, mSlot[side][slot].ability);
}

bool AbilityState::addAndTrigger(PlayerSide side, Ability a)
{
	if (!mEnabled || a == Ability::NONE || mCount[side] >= MAX_SLOTS)
		return false;
	Slot& s = mSlot[side][mCount[side]];
	s.ability = a;
	s.active = 0;
	s.cooldown = 0;
	++mCount[side];
	return trigger(side, mCount[side] - 1);
}

void AbilityState::setPermanent(PlayerSide side, int slot, bool on)
{
	if (slot < 0 || slot >= mCount[side])
		return;
	mPermanent[side][slot] = on;
	Slot& s = mSlot[side][slot];
	s.active = on ? std::max(1, Abilities::info(s.ability).duration) : 0;
	s.cooldown = 0;
}

void AbilityState::truncateSlots(PlayerSide side, int count)
{
	if (count >= 0 && count < mCount[side])
		mCount[side] = count;
}

void AbilityState::swapSides()
{
	std::swap(mSideScale[LEFT_PLAYER], mSideScale[RIGHT_PLAYER]);
	std::swap(mSlot[LEFT_PLAYER], mSlot[RIGHT_PLAYER]);
	std::swap(mCount[LEFT_PLAYER], mCount[RIGHT_PLAYER]);
	std::swap(mExtra[LEFT_PLAYER], mExtra[RIGHT_PLAYER]);
	std::swap(mPermanent[LEFT_PLAYER], mPermanent[RIGHT_PLAYER]);
	std::swap(mFx[LEFT_PLAYER], mFx[RIGHT_PLAYER]);
	mFx[LEFT_PLAYER].orbHitPos.x = RIGHT_PLANE - mFx[LEFT_PLAYER].orbHitPos.x;
	mFx[RIGHT_PLAYER].orbHitPos.x = RIGHT_PLANE - mFx[RIGHT_PLAYER].orbHitPos.x;
}

// state serialization (DuelMatch::getState/setState)
template<>
void UserSerializer<AbilityState>::serialize(GenericOut& out, const AbilityState& value)
{
	bool enabled = value.enabled();
	out.boolean(enabled);
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		unsigned int count = (unsigned int)value.rawCount(side);
		out.uint32(count);
		for (unsigned int slot = 0; slot < count; ++slot)
		{
			unsigned char ability = (unsigned char)(int)value.rawAbility(side, (int)slot);
			out.byte(ability);
			unsigned int cooldown = (unsigned int)value.rawCooldown(side, (int)slot);
			out.uint32(cooldown);
			unsigned int active = (unsigned int)value.rawActive(side, (int)slot);
			out.uint32(active);
		}
		unsigned int extra = (unsigned int)value.rawExtra(side);
		out.uint32(extra);

		const AbilityState::Fx& fx = value.fx(side);
		out.uint32((unsigned int)fx.flash);
		bool flashOff = fx.flashOffensive;
		out.boolean(flashOff);
		out.uint32((unsigned int)fx.ballTrail);
		out.uint32((unsigned int)fx.jumpTrail);
		out.uint32((unsigned int)fx.save);
		out.uint32((unsigned int)fx.wallHit);
		out.uint32((unsigned int)fx.wallCracks);
		out.uint32((unsigned int)fx.wallBroken);
		out.uint32((unsigned int)fx.jetExhaustHit);
		out.uint32((unsigned int)fx.extraBoost);
		out.uint32((unsigned int)fx.orbHit);
		float orbX = fx.orbHitPos.x;
		float orbY = fx.orbHitPos.y;
		out.number(orbX);
		out.number(orbY);
		out.uint32((unsigned int)fx.ninjaReceive);
		out.uint32((unsigned int)fx.ninjaSet);
		out.uint32((unsigned int)fx.ninjaSmash);
	}
}

template<>
void UserSerializer<AbilityState>::serialize(GenericIn& in, AbilityState& value)
{
	bool enabled;
	in.boolean(enabled);
	value.setEnabled(enabled);
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		unsigned int count;
		in.uint32(count);
		value.setRawCount(side, (int)count);
		for (unsigned int slot = 0; slot < count; ++slot)
		{
			unsigned char ability;
			in.byte(ability);
			unsigned int cooldown;
			in.uint32(cooldown);
			unsigned int active;
			in.uint32(active);
			// sign-extend through signed char: Ability::NONE is -1
			Ability a = (Ability)(int)(signed char)ability;
			value.setRawSlot(side, (int)slot, a, (int)cooldown, (int)active);
		}
		unsigned int extra;
		in.uint32(extra);
		value.setRawExtra(side, (int)extra);

		AbilityState::Fx& fx = value.fx(side);
		unsigned int flash = 0, ballTrail = 0, jumpTrail = 0, save = 0, wallHit = 0, orbHit = 0;
		unsigned int wallCracks = 0, wallBroken = 0, jetExhaustHit = 0, extraBoost = 0;
		unsigned int ninjaReceive = 0, ninjaSet = 0, ninjaSmash = 0;
		bool flashOff = false;
		float orbX = 0.f, orbY = 0.f;
		in.uint32(flash);
		in.boolean(flashOff);
		in.uint32(ballTrail);
		in.uint32(jumpTrail);
		in.uint32(save);
		in.uint32(wallHit);
		in.uint32(wallCracks);
		in.uint32(wallBroken);
		in.uint32(jetExhaustHit);
		in.uint32(extraBoost);
		in.uint32(orbHit);
		in.number(orbX);
		in.number(orbY);
		in.uint32(ninjaReceive);
		in.uint32(ninjaSet);
		in.uint32(ninjaSmash);
		fx.flash = (int)flash;
		fx.flashOffensive = flashOff;
		fx.ballTrail = (int)ballTrail;
		fx.jumpTrail = (int)jumpTrail;
		fx.save = (int)save;
		fx.wallHit = (int)wallHit;
		fx.wallCracks = (int)wallCracks;
		fx.wallBroken = (int)wallBroken;
		fx.jetExhaustHit = (int)jetExhaustHit;
		fx.extraBoost = (int)extraBoost;
		fx.orbHit = (int)orbHit;
		fx.orbHitPos = Vector2(orbX, orbY);
		fx.ninjaReceive = (int)ninjaReceive;
		fx.ninjaSet = (int)ninjaSet;
		fx.ninjaSmash = (int)ninjaSmash;
	}
}
