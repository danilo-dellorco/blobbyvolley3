/*=============================================================================
Blobby Volley 3 - the dark self, the secret boss after the ng+ (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "DarkSelf.h"

Ability DarkSelfPowers::draw(Ability avoidA, Ability avoidB, Ability avoidC)
{
	std::uniform_int_distribution<int> any(0, Abilities::count() - 1);
	Ability a = Ability::NONE;
	for (int tries = 0; tries < 32; ++tries)
	{
		a = (Ability)any(mRandom);
		if (a != Ability::NINJA && a != avoidA && a != avoidB && a != avoidC)
			return a;
	}
	return a == Ability::NINJA ? Ability::POWER_SHOT : a;
}

void DarkSelfPowers::setup(AbilityState& ab, PlayerSide side)
{
	const Ability first = draw(Ability::NONE, Ability::NONE);
	const Ability second = draw(first, Ability::NONE);
	const Ability third = draw(first, second);
	ab.setAbilities(side, {Ability::NINJA, first, second, third});
	// the clone is always in its kit, but timed like any other power now:
	// permanently active made it unbeatable
	for (bool& d : mDrawn)
		d = true;   // the first ones are known from the start (the versus card shows "?")
}

int DarkSelfPowers::step(AbilityState& ab, PlayerSide side)
{
	int drew = 0;
	for (int i = 0; i < WILD_COUNT; ++i)
	{
		const int slot = WILD_FIRST + i;
		if (slot >= ab.slots(side))
			break;
		const bool ready = ab.ready(side, slot);
		if (ready && !mDrawn[i])
		{
			// avoid the slot's own power and every other wild slot's current one
			Ability others[2] = {Ability::NONE, Ability::NONE};
			int oi = 0;
			for (int j = 0; j < WILD_COUNT; ++j)
				if (j != i)
					others[oi++] = ab.ability(side, WILD_FIRST + j);
			const Ability next = draw(ab.ability(side, slot), others[0], others[1]);
			ab.replaceAbility(side, slot, next);
			mDrawn[i] = true;
			++drew;
		}
		else if (!ready && !ab.slotActive(side, slot))
			mDrawn[i] = false;   // used and spent: the next one is drawn once it is back
	}
	return drew;
}

bool DarkSelfPowers::drawn(int slot) const
{
	const int i = slot - WILD_FIRST;
	return i < 0 || i >= WILD_COUNT || mDrawn[i];
}
