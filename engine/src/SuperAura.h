/*=============================================================================
Blobby Volley 3 - the super blob's aura (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "Color.h"
#include "Vector.h"

class RenderManager;

/*! \brief The aura of the super blob (Ability::SUPER_BLOB): flames of light
	in the style of a super saiyan aura that rise straight up and tremble,
	sparks and now and then a crackle of lightning (gfx/superaura_*.bmp from
	tools/assets/superfx.py). Light, so it is drawn additively; faint, and in
	a pale light of the blob's colour, not the colour itself.

	back() behind the blob, front() a thin veil over it. RenderManager draws
	both in drawGame (setBlobSuperAura). \p blob is the blob's centre, \p size
	its scale, \p t the time in seconds, \p colour the blob's colour,
	\p strength 0..1.
*/
namespace SuperAura
{
	void back(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength);
	void front(RenderManager& rm, const Vector2& blob, float size, float t, const Color& colour, float strength);
}
