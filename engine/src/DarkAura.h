/*=============================================================================
Blobby Volley 3 - the dark aura (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <algorithm>

#include "Color.h"
#include "Vector.h"

class RenderManager;
class IMGUI;

/*! \brief The aura of the dark self (Story::darkSelfMatch) and of the own
	blob once it is beaten (Story::darkAuraOn): dark smoke that wraps the
	blob and rises into fluid tentacles swaying slowly, and demonic eyes of
	fire in the blob's own hue on its face (gfx/darkaura_*.bmp,
	gfx/darkeye_*.bmp from tools/assets/darkfx.py).

	Two parts: back() behind the blob (the smoke), front() over it (a thin
	veil of the same smoke and the eyes). In a match RenderManager draws
	both in drawGame (setBlobAura); the scenes and the blob editor call them
	around their own blob.

	\p blob is the blob's centre, \p size its scale (giant, shrink), \p t the
	time in seconds, \p colour the blob's colour (a trace of its hue in the
	smoke), \p strength 0..1.
*/
namespace DarkAura
{
	// the blob itself under a full-strength aura (tools/assets/darkfx.py:
	// AURA_BLOB_DARKEN): darkened a little, so the aura reads as wrapping it
	// rather than just sitting behind it (RenderManagerSDL, the blob editor,
	// the story cinematics)
	constexpr float BLOB_DARKEN = 0.72f;

	/// the eyes of fire (front's \p eyes): the one on the screen's left, the right one
	constexpr int EYE_LEFT = 1, EYE_RIGHT = 2, EYES_BOTH = EYE_LEFT | EYE_RIGHT;

	void back(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength);
	void front(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength,
	           int eyes = EYES_BOTH);
	void back(IMGUI& g, const Vector2& blob, float size, float t, const Color& colour, float strength);
	void front(IMGUI& g, const Vector2& blob, float size, float t, const Color& colour, float strength,
	           int eyes = EYES_BOTH);

	/// \p blob darkened towards BLOB_DARKEN by \p strength (0..1)
	inline Color darkenBlob(const Color& blob, float strength)
	{
		const float k = 1.f - (1.f - BLOB_DARKEN) * std::max(0.f, std::min(1.f, strength));
		return Color(int(blob.r * k), int(blob.g * k), int(blob.b * k));
	}
}
