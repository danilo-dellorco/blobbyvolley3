/*=============================================================================
Blobby Volley 3 - the divine aura (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "Color.h"
#include "Vector.h"

class RenderManager;
class IMGUI;

/*! \brief The reward of the ng++ (Story::divineAuraOn): the opposite of the
	dark aura the champion burnt away. White and cold, a trace of the blob's
	hue; slow veils of light that rise and fray (gfx/divineaura_*.bmp from
	tools/assets/divinefx.py), a few motes of light drifting up, a silver
	glint in the eyes. Calm, where the super blob's light (SuperAura) is
	warm, spiky and crackling.

	As DarkAura: back() behind the blob (a faint shadow so it holds on light
	sand, the halo as a tint, the light added), front() over it (a thin veil
	of the light, the motes, the glint). In a match RenderManager draws both
	(setBlobDivineAura); the scenes and the blob editor call them around
	their own blob. \p blob is its centre, \p size its scale, \p t the time in
	seconds, \p colour the blob's colour, \p strength 0..1.
*/
namespace DivineAura
{
	void back(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength);
	void front(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength);
	void back(IMGUI& g, const Vector2& blob, float size, float t, const Color& colour, float strength);
	void front(IMGUI& g, const Vector2& blob, float size, float t, const Color& colour, float strength);
}
