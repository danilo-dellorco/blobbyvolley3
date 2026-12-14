/*=============================================================================
Blobby Volley 3 - the dark aura (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "DarkAura.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "IMGUI.h"
#include "RenderManager.h"

namespace
{
	// tools/assets/auraart.py (the flames, from the drawing art/darkaura_poses.jpg) and darkfx.py (eyes, wind)
	constexpr int FRAMES = 24;
	constexpr int LEVELS = 2;                   // the mauve rim, the pitch-black fill over it
	constexpr float FPS = 12.f;                 // a 2 s loop, frame by frame (a crossfade doubled the edges)
	constexpr float WIDTH = 152.f;              // game px at scale 1
	constexpr float CENTRE_DY = 104.f - 158.f;  // sprite centre - the blob's centre in it (152x208)
	const float BACK_ALPHA[LEVELS] = {1.f, 1.f};
	const float FRONT_ALPHA[LEVELS] = {0.f, 0.08f};
	constexpr int EYE_FRAMES = 8;
	constexpr float EYE_FPS = 10.f;
	constexpr float EYE_SIZE = 32.f;   // drawn size of the 34 px sprite
	// the eye's almond in its sprite (0.55, 0.66 of it), the eyes on the face
	constexpr float EYE_AX = 0.55f * EYE_SIZE, EYE_AY = 0.66f * EYE_SIZE;
	constexpr float EYE_DX = 13.f, EYE_DY = -11.f;

	std::string auraFile(int frame, int level)
	{
		char name[40];
		std::snprintf(name, sizeof name, "gfx/darkaura_%02d_%d.bmp", frame, level);
		return name;
	}

	std::string eyeFile(int frame)
	{
		char name[32];
		std::snprintf(name, sizeof name, "gfx/darkeye_%02d.bmp", frame);
		return name;
	}

	/// the smoke's colour: the blob's, darkened and with its saturation
	/// mostly gone; nearly black, leaning to the blob's hue (the sprites'
	/// greys multiply it once more)
	Color smoke(const Color& blob)
	{
		const float grey = 0.3f * blob.r + 0.59f * blob.g + 0.11f * blob.b;
		// mostly the blob's own hue, kept dark (the sprite's greys darken it
		// again): a black that clearly leans to the blob's colour
		auto channel = [grey](int c) {
			return std::max(0, std::min(255, int(0.22f * c + 0.08f * grey + 3.f)));
		};
		return Color(channel(blob.r), channel(blob.g), channel(blob.b));
	}

	/// the rim of the flames: a dark mauve (#4A3B47 on the sprite's grey) that
	/// takes a little of the blob's colour, darkened (auraart.py: DARK_RIM_HUE)
	Color rimColour(const Color& blob)
	{
		auto ch = [](float base, int c) { return std::max(0, std::min(255, int(0.7f * base + 0.3f * 0.55f * c))); };
		return Color(ch(82.f, blob.r), ch(65.f, blob.g), ch(79.f, blob.b));
	}
	/// their fill: a dark plum smoke, nearly black at its edge (#1F181E on
	/// the sprite's grey, never the key), its currents lighter
	Color fillColour(const Color& blob)
	{
		auto ch = [](float base, int c) { return std::max(0, std::min(255, int(0.85f * base + 0.15f * 0.35f * c))); };
		return Color(ch(66.f, blob.r), ch(51.f, blob.g), ch(64.f, blob.b));
	}

	constexpr float GROUND_DY = 205.f - 158.f;  // where the flame closes under the blob - the blob's centre (sprite px)
	constexpr float SPRITE_DY = 104.f - 205.f;  // the sprite's centre - that ground point

	/// the levels of the flames (tools/assets/auraart.py): the rim, the fill over it.
	/// A weaker aura does not fade, it shrinks onto the blob (the ng++: the dark
	/// goes back into the blob and leaves room for the light, DivineAura); only
	/// the last tenth fades
	template<class Sprite>
	void layers(Sprite sprite, const float* alpha, const Vector2& blob, float k, float t, const Color& colour, float strength)
	{
		if (strength <= 0.01f)
			return;
		const int a = (int)std::floor(t * FPS) % FRAMES;
		const float shrink = 0.5f + 0.5f * std::pow(std::min(1.f, strength), 0.8f);
		const float fade = std::min(1.f, strength / 0.1f);
		const Vector2 centre = blob + Vector2(0, (GROUND_DY + SPRITE_DY * shrink) * k);
		for (int lvl = 0; lvl < LEVELS; ++lvl)
		{
			const float al = alpha[lvl] * fade;
			if (al <= 0.f)
				continue;
			sprite(auraFile(a, lvl), centre, WIDTH * k * shrink, 0.f, lvl == 0 ? rimColour(colour) : fillColour(colour), al);
		}
	}

	/// the eyes of fire in the aura's own colour (the right one mirrored: turned half around)
	template<class Sprite>
	void eyes(Sprite sprite, const Vector2& blob, float k, float t, float strength, const Color& colour, int mask)
	{
		if (strength <= 0.2f)
			return;
		const int frame = (int)(t * EYE_FPS) % EYE_FRAMES;
		const float size = EYE_SIZE * k;
		const Color fire = smoke(colour);   // the eyes burn in the aura's own colour
		// the sprite centre from where its almond sits
		const Vector2 almond(EYE_AX - EYE_SIZE / 2, EYE_AY - EYE_SIZE / 2);
		for (int side : {-1, 1})
		{
			if (!(mask & (side < 0 ? DarkAura::EYE_LEFT : DarkAura::EYE_RIGHT)))
				continue;
			const Vector2 at = blob + Vector2(side * EYE_DX * k, EYE_DY * k);
			const Vector2 off(side < 0 ? -almond.x : almond.x, -almond.y);
			sprite(eyeFile(frame), at + off.scale(k), size, 0.f, fire, std::min(1.f, strength), side > 0);
		}
	}
}

namespace DarkAura
{

void back(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength)
{
	layers([&rm](const std::string& f, const Vector2& p, float w, float an, const Color& c, float a) {
		       rm.drawSprite(f, p, w, an, c, a);
	       },
	       BACK_ALPHA, blob, size, t, colour, strength);
}

void front(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength, int eyeMask)
{
	layers([&rm](const std::string& f, const Vector2& p, float w, float an, const Color& c, float a) {
		       rm.drawSprite(f, p, w, an, c, a);
	       },
	       FRONT_ALPHA, blob, size, t, colour, strength);
	if (strength > 0.2f)
	{
		const Color fire = smoke(colour);   // the eyes burn in the aura's own colour
		for (int side : {-1, 1})
			if (eyeMask & (side < 0 ? EYE_LEFT : EYE_RIGHT))
				rm.drawGlow(blob + Vector2(side * EYE_DX * size, (EYE_DY - 3.f) * size), 16.f * size, fire,
			            0.55f * strength * (0.85f + 0.15f * std::sin(t * 7.f + side)));
	}
	eyes([&rm](const std::string& f, const Vector2& p, float w, float an, const Color& c, float a, bool flip) {
		     rm.drawSprite(flip ? f.substr(0, f.size() - 4) + "r.bmp" : f, p, w, an, c, a);
	     },
	     blob, size, t, strength, colour, eyeMask);
}

void back(IMGUI& g, const Vector2& blob, float size, float t, const Color& colour, float strength)
{
	layers([&g](const std::string& f, const Vector2& p, float w, float an, const Color& c, float a) {
		       g.doSprite(g.getNextId(), p, f, w, an, c, a);
	       },
	       BACK_ALPHA, blob, size, t, colour, strength);
}

void front(IMGUI& g, const Vector2& blob, float size, float t, const Color& colour, float strength, int eyeMask)
{
	layers([&g](const std::string& f, const Vector2& p, float w, float an, const Color& c, float a) {
		       g.doSprite(g.getNextId(), p, f, w, an, c, a);
	       },
	       FRONT_ALPHA, blob, size, t, colour, strength);
	if (strength > 0.2f)
	{
		const Color fire = smoke(colour);   // the eyes burn in the aura's own colour
		for (int side : {-1, 1})
			if (eyeMask & (side < 0 ? EYE_LEFT : EYE_RIGHT))
				g.doGlow(g.getNextId(), blob + Vector2(side * EYE_DX * size, (EYE_DY - 3.f) * size), 16.f * size, fire,
			         0.55f * strength * (0.85f + 0.15f * std::sin(t * 7.f + side)));
	}
	eyes([&g](const std::string& f, const Vector2& p, float w, float an, const Color& c, float a, bool flip) {
		     g.doSprite(g.getNextId(), p, flip ? f.substr(0, f.size() - 4) + "r.bmp" : f, w, an, c, a);
	     },
	     blob, size, t, strength, colour, eyeMask);
}

}
