/*=============================================================================
Blobby Volley 3 - the divine aura (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "DivineAura.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

#include "IMGUI.h"
#include "RenderManager.h"

namespace
{
	// tools/assets/divinefx.py: the sprites and how they are drawn
	constexpr int FRAMES = 24;
	constexpr float FPS = 8.f;                  // a 3 s breath
	constexpr float WIDTH = 152.f;              // game px at scale 1
	constexpr float CENTRE_DY = 92.f - 121.f;   // sprite centre - the blob's centre in it
	constexpr float SHADOW_ALPHA = 0.12f, HALO_ALPHA = 0.45f, LIGHT_ALPHA = 0.5f, FRONT_ALPHA = 0.1f;
	constexpr int MOTES = 7;
	constexpr float EYE_DX = 13.f, EYE_DY = -14.f;   // the eyes on the face (DarkAura.cpp)

	std::string auraFile(int frame, int level)
	{
		char name[40];
		std::snprintf(name, sizeof name, "gfx/divineaura_%02d_%d.bmp", frame, level);
		return name;
	}

	/// white, a trace of the blob's hue, a cold edge (divinefx.py: divine_colour)
	Color colour(const Color& blob)
	{
		auto ch = [](float white, int c, float cold) {
			return std::max(0, std::min(255, int(0.82f * white + 0.18f * c + cold)));
		};
		return Color(ch(236.f, blob.r, 0.f), ch(244.f, blob.g, 6.f), ch(255.f, blob.b, 14.f));
	}

	/// how a sprite is drawn: as RenderManager::drawSprite, drawSpriteTint or drawSpriteAdd
	enum Blend { NORMAL, TINT, ADD };
	using Sprite = std::function<void(const std::string&, const Vector2&, float, const Color&, float, int)>;
	using Glow = std::function<void(const Vector2&, float, const Color&, float)>;

	void backLayers(const Sprite& sprite, const Glow&, const Vector2& blob, float k, float t, const Color& blobColour, float strength)
	{
		if (strength <= 0.01f)
			return;
		const int frame = (int)std::floor(t * FPS) % FRAMES;
		const Vector2 centre = blob + Vector2(0, CENTRE_DY * k);
		const Color c = colour(blobColour);
		sprite(auraFile(frame, 0), centre, WIDTH * k * 1.04f, Color(20, 22, 34), SHADOW_ALPHA * strength, NORMAL);
		sprite(auraFile(frame, 0), centre, WIDTH * k, c, HALO_ALPHA * strength, TINT);
		sprite(auraFile(frame, 1), centre, WIDTH * k, c, LIGHT_ALPHA * strength, ADD);
	}

	void frontLayers(const Sprite& sprite, const Glow& glow, const Vector2& blob, float k, float t, const Color& blobColour, float strength)
	{
		if (strength <= 0.01f)
			return;
		const int frame = (int)std::floor(t * FPS) % FRAMES;
		const Vector2 centre = blob + Vector2(0, CENTRE_DY * k);
		const Color c = colour(blobColour);
		sprite(auraFile(frame, 1), centre, WIDTH * k, c, FRONT_ALPHA * strength, ADD);
		// motes of light drifting up, like dust in the sun
		for (int i = 0; i < MOTES; ++i)
		{
			const float ph = std::fmod(t * 0.22f + i / float(MOTES), 1.f);
			const float x = std::sin(i * 2.39f) * 34.f + std::sin(t * 0.8f + i) * 5.f;
			const Vector2 p = blob + Vector2(x, 30.f - ph * 120.f).scale(k);
			const float fade = std::sin(ph * 3.14159f);
			glow(p, (3.f + 2.f * fade) * k, Color(240, 248, 255), 0.55f * fade * strength);
		}
		// a calm silver glint in the eyes
		for (int side : {-1, 1})
			glow(blob + Vector2(side * EYE_DX, EYE_DY).scale(k), 9.f * k, Color(225, 238, 255),
			     0.28f * strength * (0.9f + 0.1f * std::sin(t * 1.3f + side)));
	}
}

namespace DivineAura
{

namespace
{
	Sprite rmSprite(RenderManager& rm)
	{
		return [&rm](const std::string& f, const Vector2& p, float w, const Color& c, float a, int blend) {
			if (blend == ADD)
				rm.drawSpriteAdd(f, p, w, 0.f, c, a);
			else if (blend == TINT)
				rm.drawSpriteTint(f, p, w, 0.f, c, a);
			else
				rm.drawSprite(f, p, w, 0.f, c, a);
		};
	}

	Glow rmGlow(RenderManager& rm)
	{
		return [&rm](const Vector2& p, float r, const Color& c, float a) { rm.drawGlow(p, r, c, a); };
	}

	Sprite guiSprite(IMGUI& g)
	{
		return [&g](const std::string& f, const Vector2& p, float w, const Color& c, float a, int blend) {
			g.doSprite(g.getNextId(), p, f, w, 0.f, c, a, blend == ADD ? IMGUI::SPRITE_ADD : blend == TINT ? IMGUI::SPRITE_TINT : IMGUI::SPRITE_NORMAL);
		};
	}

	Glow guiGlow(IMGUI& g)
	{
		return [&g](const Vector2& p, float r, const Color& c, float a) { g.doGlow(g.getNextId(), p, r, c, a); };
	}
}

void back(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength)
{
	backLayers(rmSprite(rm), rmGlow(rm), blob, size, t, colour, strength);
}

void front(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength)
{
	frontLayers(rmSprite(rm), rmGlow(rm), blob, size, t, colour, strength);
}

void back(IMGUI& g, const Vector2& blob, float size, float t, const Color& colour, float strength)
{
	backLayers(guiSprite(g), guiGlow(g), blob, size, t, colour, strength);
}

void front(IMGUI& g, const Vector2& blob, float size, float t, const Color& colour, float strength)
{
	frontLayers(guiSprite(g), guiGlow(g), blob, size, t, colour, strength);
}

}
