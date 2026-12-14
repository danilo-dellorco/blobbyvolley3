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
	dark aura the champion burnt away. The same flame in light, soft and see
	through, without an outline: light blue, a white core, a trace of the blob's hue
	(gfx/divineaura_*.bmp from tools/assets/auraart.py, drawn as 4 key
	poses), a few motes of light drifting up, a silver glint in the eyes.

	As DarkAura: back() behind the blob (the flame), front() over it (the
	motes, the glint). In a match RenderManager draws both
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
