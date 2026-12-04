/*=============================================================================
Blobby Volley 3 - on-screen arrows of the touch arrow keys (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "TouchArrows.h"

#include <algorithm>

#include <SDL.h>

#include "Haptics.h"
#include "IMGUI.h"
#include "InputManager.h"
#include "UserConfig.h"

namespace TouchArrows
{

namespace
{
	bool sVisible = true;
	bool sLoaded = false;
	unsigned sZones[MAX_PLAYERS] = {0, 0};
	unsigned sSeen[MAX_PLAYERS] = {0, 0};   ///< SDL ticks of the last update: 0 = no arrow keys there

	const Color GLYPH(255, 255, 255);
	const Color LIT(255, 198, 46);

	/// the head of an arrow pointing to \p dir (-1 left, 1 right, 0 up): a
	/// triangle of thin overlay strips, from the tip to the base
	void head(IMGUI& g, const Vector2& c, float size, int dir, const Color& col, float alpha)
	{
		const int N = 10;
		const float step = size / N;
		for (int i = 0; i < N; ++i)
		{
			const float half = size * 0.5f * (i + 1) / N;
			const float a = -size / 2 + i * step;
			if (dir == 0)
				g.doOverlay(g.getNextId(), Vector2(c.x - half, c.y + a), Vector2(c.x + half, c.y + a + step), col, alpha);
			else
			{
				const float x = c.x - dir * a;   // the tip on the side it points to
				g.doOverlay(g.getNextId(), Vector2(std::min(x, x - dir * step), c.y - half),
				            Vector2(std::max(x, x - dir * step), c.y + half), col, alpha);
			}
		}
	}

	/// one arrow in the middle of its zone (\p windowX), near the bottom
	void arrow(IMGUI& g, float windowX, int dir, bool lit)
	{
		const Vector2 c(InputManager::frameFromWindow(windowX, 0.f).x, 600.f - 62.f);
		const float box = 38.f, size = 34.f;
		g.doOverlay(g.getNextId(), c - Vector2(box, box), c + Vector2(box, box), lit ? LIT : Color(0, 0, 0), lit ? 0.35f : 0.2f);
		const Color col = lit ? LIT : GLYPH;
		const float alpha = lit ? 0.9f : 0.4f;
		// the head, and the shaft behind it
		const Vector2 h = dir == 0 ? c - Vector2(0, size * 0.2f) : c + Vector2(dir * size * 0.2f, 0);
		head(g, h, size, dir, col, alpha);
		const float t = size * 0.14f, l = size * 0.45f;
		if (dir == 0)
			g.doOverlay(g.getNextId(), Vector2(c.x - t, h.y + size / 2), Vector2(c.x + t, h.y + size / 2 + l), col, alpha);
		else
		{
			const float x0 = h.x - dir * size / 2, x1 = x0 - dir * l;
			g.doOverlay(g.getNextId(), Vector2(std::min(x0, x1), c.y - t), Vector2(std::max(x0, x1), c.y + t), col, alpha);
		}
	}
}

void reloadSettings()
{
	UserConfig config;
	config.loadFile("config.xml");
	sVisible = config.getBool(CONFIG_VISIBLE, true);
	sLoaded = true;
}

void pressed(PlayerSide side, unsigned zones)
{
	if (side != LEFT_PLAYER && side != RIGHT_PLAYER)
		return;
	// a tick for a zone that was not pressed before
	if (zones & ~sZones[side])
		Haptics::vibrate(Haptics::Event::ARROW);
	sZones[side] = zones;
	sSeen[side] = std::max(1u, (unsigned)SDL_GetTicks());
}

void draw(IMGUI& g)
{
	if (!sLoaded)
		reloadSettings();
	if (!sVisible)
		return;
	const unsigned now = SDL_GetTicks();
	const bool wasMirror = g.mirror();
	g.setMirror(false);   // the zones are on the screen; the scene may be mirrored (LAN)
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
	{
		// only while a touch device of this side reads the arrow keys
		if (!sSeen[side] || now - sSeen[side] > 300)
			continue;
		const unsigned z = sZones[side];
		const bool left = side == LEFT_PLAYER;
		arrow(g, left ? LEFT_TO / 2 : 1.f - (LEFT_TO + OWN_TO) / 2, -1, z & LEFT);
		arrow(g, left ? (LEFT_TO + OWN_TO) / 2 : 1.f - LEFT_TO / 2, 1, z & RIGHT);
		arrow(g, left ? (JUMP_FROM + 1.f) / 2 : (1.f - JUMP_FROM) / 2, 0, z & JUMP);
	}
	g.setMirror(wasMirror);
}

}
