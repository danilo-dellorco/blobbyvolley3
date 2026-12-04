/*=============================================================================
Blobby Volley 3 - lightning on the emperor's dark beach (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <vector>

#include "Vector.h"

class RenderManager;
class IMGUI;

/*! \brief Lightning bolts striking the field now and then: only graphics
	(the match is not touched). Call step() and draw() every frame. */
class StormFx
{
public:
	/// \p now SDL ticks; \p active false lets the running bolts fade out
	void step(unsigned now, bool active);
	/// p gui: draw through the gui queue (screens whose background is a gui
	/// image, such as the story scenes); none: right away (the match)
	void draw(RenderManager& rm, unsigned now, IMGUI* gui = nullptr) const;
	/// a bolt at once (the cinematic)
	void strike(unsigned now, float x = -1.f);

private:
	struct Bolt
	{
		unsigned start;
		std::vector<Vector2> points;      ///< the main zigzag, top to ground
		std::vector<Vector2> branch;      ///< a short side branch
	};
	std::vector<Bolt> mBolts;
	unsigned mNext = 0;                   ///< ticks of the next strike
};
