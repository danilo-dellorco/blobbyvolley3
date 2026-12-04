/*=============================================================================
Blobby Volley 3 - lightning on the emperor's dark beach (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "StormFx.h"

#include <algorithm>
#include <cstdlib>

#include "Color.h"
#include "IMGUI.h"
#include "RenderManager.h"

namespace
{
	constexpr unsigned LIFE = 340;      // ms a bolt is visible
	constexpr float GROUND = 470.f;

	float rnd(float a, float b)
	{
		return a + (b - a) * (std::rand() / float(RAND_MAX));
	}
}

void StormFx::strike(unsigned now, float x)
{
	Bolt b;
	b.start = now;
	if (x < 0.f)
		x = rnd(50.f, 750.f);
	float y = -10.f;
	b.points.push_back(Vector2(x, y));
	while (y < GROUND)
	{
		y = std::min(GROUND, y + rnd(30.f, 60.f));
		x += rnd(-26.f, 26.f);
		b.points.push_back(Vector2(x, y));
	}
	// a side branch from a point in the upper half
	const std::size_t from = 1 + std::rand() % std::max<std::size_t>(1, b.points.size() / 2);
	Vector2 p = b.points[std::min(from, b.points.size() - 1)];
	const float dir = std::rand() % 2 ? 1.f : -1.f;
	b.branch.push_back(p);
	for (int i = 0; i < 3; ++i)
	{
		p = p + Vector2(dir * rnd(14.f, 30.f), rnd(22.f, 40.f));
		b.branch.push_back(p);
	}
	mBolts.push_back(b);
}

void StormFx::step(unsigned now, bool active)
{
	mBolts.erase(std::remove_if(mBolts.begin(), mBolts.end(),
	                            [now](const Bolt& b) { return now - b.start > LIFE; }), mBolts.end());
	if (!active)
	{
		mNext = 0;
		return;
	}
	if (mNext == 0)
		mNext = now + 900 + std::rand() % 1500;
	if (now >= mNext)
	{
		strike(now);
		// sometimes a second one right after
		mNext = now + (std::rand() % 4 == 0 ? 160 : 1300 + std::rand() % 2600);
	}
}

void StormFx::draw(RenderManager& rm, unsigned now, IMGUI* gui) const
{
	auto glow = [&](const Vector2& p, float r, const Color& c, float a)
	{
		if (gui)
			gui->doGlow(gui->getNextId(), p, r, c, a);
		else
			rm.drawGlow(p, r, c, a);
	};
	auto overlay = [&](float a, const Color& c)
	{
		if (gui)
			gui->doOverlay(gui->getNextId(), Vector2(0, 0), Vector2(800, 600), c, a);
		else
			rm.drawOverlay(a, Vector2(0, 0), Vector2(800, 600), c);
	};
	for (const Bolt& b : mBolts)
	{
		const unsigned age = now - b.start;
		// a bright flash of the sky, then a flickering fade
		if (age < 120)
			overlay(0.22f * (1.f - age / 120.f), Color(230, 200, 255));
		const float flicker = (age / 45) % 2 ? 0.65f : 1.f;
		const float a = (1.f - age / float(LIFE)) * flicker;
		auto line = [&](const std::vector<Vector2>& pts, float width)
		{
			for (std::size_t i = 1; i < pts.size(); ++i)
			{
				const Vector2 p0 = pts[i - 1], p1 = pts[i];
				const float len = (p1 - p0).length();
				const int n = std::max(1, int(len / 7.f));
				for (int k = 0; k <= n; ++k)
				{
					const Vector2 p = p0 + (p1 - p0).scale(k / float(n));
					glow(p, 14.f * width, Color(170, 70, 255), 0.45f * a);
					glow(p, 5.f * width, Color(255, 240, 255), 0.95f * a);
				}
			}
		};
		line(b.points, 1.f);
		line(b.branch, 0.6f);
		// where it hits the sand
		glow(b.points.back(), 40.f, Color(200, 120, 255), 0.6f * a);
	}
}
