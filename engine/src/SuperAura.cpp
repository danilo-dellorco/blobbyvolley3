/*=============================================================================
Blobby Volley 3 - the super blob's aura (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "SuperAura.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "RenderManager.h"

namespace
{
	// tools/assets/superfx.py: the sprites and how they are drawn
	constexpr int FRAMES = 16;
	constexpr int LEVELS = 2;                   // the body of the flames, the highlights
	constexpr float FPS = 16.f;                 // a 1 s loop: the flames tremble fast
	constexpr float WIDTH = 152.f;              // game px at scale 1
	constexpr float CENTRE_DY = 92.f - 121.f;   // sprite centre - the blob's centre in it
	const float BACK_ALPHA[LEVELS] = {0.75f, 0.30f};   // body (tint), rim and sparks (light)
	const float FRONT_ALPHA[LEVELS] = {0.08f, 0.f};

	std::string auraFile(int frame, int level)
	{
		char name[40];
		std::snprintf(name, sizeof name, "gfx/superaura_%02d_%d.bmp", frame, level);
		return name;
	}

	/// a colour from hue (degrees), saturation and value (0..1)
	Color fromHsv(float h, float sat, float val)
	{
		h = std::fmod(h + 360.f, 360.f) / 60.f;
		const int sector = (int)h;
		const float f = h - sector;
		const float p = val * (1.f - sat), q = val * (1.f - sat * f), u = val * (1.f - sat * (1.f - f));
		float r, g, b;
		switch (sector)
		{
			case 0: r = val; g = u; b = p; break;
			case 1: r = q; g = val; b = p; break;
			case 2: r = p; g = val; b = u; break;
			case 3: r = p; g = q; b = val; break;
			case 4: r = u; g = p; b = val; break;
			default: r = val; g = p; b = q; break;
		}
		return Color((int)std::lround(r * 255.f), (int)std::lround(g * 255.f), (int)std::lround(b * 255.f));
	}

	/// the aura's colours: a saturated light near the blob's hue, turned
	/// about 25 degrees (its own colour, not the blob's); a grey blob gets a
	/// golden one. The body is drawn as a tint (its colour stays on a light
	/// background); the highlights, the same hue paler, as added light
	void palette(const Color& blob, Color& main, Color& pale)
	{
		const float r = blob.r / 255.f, g = blob.g / 255.f, b = blob.b / 255.f;
		const float top = std::max(r, std::max(g, b)), low = std::min(r, std::min(g, b));
		const float chroma = top - low;
		float hue = 45.f;   // gold
		if (top > 0.f && chroma / top > 0.15f)
		{
			if (top == r)
				hue = 60.f * std::fmod((g - b) / chroma + 6.f, 6.f);
			else if (top == g)
				hue = 60.f * ((b - r) / chroma + 2.f);
			else
				hue = 60.f * ((r - g) / chroma + 4.f);
			hue += 25.f;
		}
		main = fromHsv(hue, 0.85f, 1.f);
		pale = fromHsv(hue, 0.6f, 1.f);
	}

	void layers(RenderManager& rm, const float* alpha, const Vector2& blob, float k, float t, const Color& colour,
	            float strength)
	{
		if (strength <= 0.01f)
			return;
		const int frame = (int)std::floor(t * FPS) % FRAMES;
		const Vector2 centre = blob + Vector2(0, CENTRE_DY * k);
		Color main, pale;
		palette(colour, main, pale);
		const Color tint[LEVELS] = {main, pale};
		for (int lvl = 0; lvl < LEVELS; ++lvl)
		{
			const float al = alpha[lvl] * strength;
			// the body a coloured glow (its colour on any background), the
			// rim, sparks and bolts added as light
			if (al > 0.f && lvl == 0)
				rm.drawSpriteTint(auraFile(frame, lvl), centre, WIDTH * k, 0.f, tint[lvl], al);
			else if (al > 0.f)
				rm.drawSpriteAdd(auraFile(frame, lvl), centre, WIDTH * k, 0.f, tint[lvl], al);
		}
	}
}

namespace SuperAura
{

void back(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength)
{
	layers(rm, BACK_ALPHA, blob, size, t, colour, strength);
}

void front(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength)
{
	layers(rm, FRONT_ALPHA, blob, size, t, colour, strength);
}

}
