/*=============================================================================
Blobby Volley 3 - vibration (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Haptics.h"

#include <SDL.h>

#include "UserConfig.h"

namespace Haptics
{

namespace
{
	bool sLoaded = false;
	bool sEnabled = true, sHits = true, sAbilities = true, sPoints = true, sArrows = false;

	SDL_Haptic* sDevice = nullptr;
	bool sTried = false;

	SDL_Haptic* device()
	{
		if (sTried)
			return sDevice;
		sTried = true;
		if (SDL_InitSubSystem(SDL_INIT_HAPTIC) != 0 || SDL_NumHaptics() < 1)
			return nullptr;
		sDevice = SDL_HapticOpen(0);
		if (sDevice && SDL_HapticRumbleInit(sDevice) != 0)
		{
			SDL_HapticClose(sDevice);
			sDevice = nullptr;
		}
		return sDevice;
	}
}

void reloadSettings()
{
	UserConfig config;
	config.loadFile("config.xml");
	sEnabled = config.getBool(CONFIG_ENABLED, true);
	sHits = config.getBool(CONFIG_HITS, true);
	sAbilities = config.getBool(CONFIG_ABILITIES, true);
	sPoints = config.getBool(CONFIG_POINTS, true);
	sArrows = config.getBool(CONFIG_ARROWS, false);
	sLoaded = true;
}

void vibrate(Event e)
{
	if (!sLoaded)
		reloadSettings();
	if (!sEnabled)
		return;

	float strength = 0.f;
	Uint32 ms = 0;
	switch (e)
	{
		case Event::SET:     if (!sHits) return;      strength = 0.18f; ms = 12; break;
		case Event::SPIKE:   if (!sHits) return;      strength = 0.85f; ms = 40; break;
		case Event::ABILITY: if (!sAbilities) return; strength = 0.6f;  ms = 45; break;
		case Event::POINT:   if (!sPoints) return;    strength = 0.9f;  ms = 90; break;
		case Event::UI:                               strength = 0.3f;  ms = 12; break;
		case Event::ARROW:   if (!sArrows) return;    strength = 0.25f; ms = 10; break;
	}
	if (SDL_Haptic* h = device())
		SDL_HapticRumblePlay(h, strength, ms);
}

}
