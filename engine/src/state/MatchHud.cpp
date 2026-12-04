/*=============================================================================
Blobby Volley 3 - the in-game HUD of the Blobby 3 options (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "MatchHud.h"

#include <algorithm>
#include <cmath>

#include <SDL.h>

#include "DuelMatch.h"
#include "IMGUI.h"
#include "RenderManager.h"
#include "Serve.h"
#include "TextManager.h"

#define GEN_ID imgui.getNextId()

namespace
{
	const Color SERVE_FLOAT(0, 220, 255), SERVE_SPIKE(255, 70, 40);
	const Color SERVE_LOW(255, 214, 60), SERVE_HIGH(255, 140, 40);

	Color blend(const Color& a, const Color& b, float t)
	{
		return Color(int(a.r + (b.r - a.r) * t), int(a.g + (b.g - a.g) * t), int(a.b + (b.b - a.b) * t));
	}
}

namespace MatchHud
{

std::string abilityIcon(Ability a)
{
	return std::string("gfx/ability_") + Abilities::info(a).id + ".bmp";
}

void powerButton(IMGUI& imgui, const Vector2& c, float half, Ability a, bool ready, bool active, float cooldownLeft)
{
	const Color frame = active ? Color(255, 198, 46) : (ready ? Color(255, 255, 255) : Color(60, 60, 80));
	const float border = ready && !active ? 3 + 2 * (0.5f + 0.5f * std::sin(SDL_GetTicks() / 160.f)) : 3;
	imgui.doOverlay(GEN_ID, c - Vector2(half + border, half + border), c + Vector2(half + border, half + border),
	                frame, ready || active ? 0.95f : 0.6f);
	imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), Color(10, 10, 24), 0.85f);
	imgui.doImage(GEN_ID, c, abilityIcon(a), Vector2(2 * half, 2 * half));
	// cooldown: a dark curtain shrinking from the top
	if (!ready && !active && cooldownLeft > 0)
		imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, -half + 2 * half * cooldownLeft), Color(0, 0, 0), 0.65f);
}

void serveUnderButton(IMGUI& imgui, RenderManager& rm, const Vector2& c, PlayerSide side, bool on, bool hold)
{
	const float half = BUTTON_HALF;
	const Color GREEN(90, 220, 120), DARK(14, 46, 26);
	const float pulse = on ? 0.5f + 0.5f * std::sin(SDL_GetTicks() / 140.f) : 0.f;
	const float border = 3.f + 2.f * pulse;
	if (on)
		rm.drawGlow(c, half * 1.8f, GREEN, 0.35f + 0.25f * pulse);
	imgui.doOverlay(GEN_ID, c - Vector2(half + border, half + border), c + Vector2(half + border, half + border),
	                on ? GREEN : Color(60, 120, 80), hold || on ? 0.95f : 0.5f);
	imgui.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), on ? Color(30, 110, 55) : DARK, 0.9f);
	// the icon: the arc from low behind up to the ball, the ball at its top
	const float dir = side == LEFT_PLAYER ? 1.f : -1.f;
	const Color ink = on ? Color(255, 255, 255) : Color(170, 235, 185);
	for (int i = 0; i <= 7; ++i)
	{
		const float t = i / 7.f;
		const float x = -22.f + 34.f * t;
		const float y = 22.f - 44.f * (1.f - (1.f - t) * (1.f - t));
		imgui.doOverlay(GEN_ID, c + Vector2(dir * x - 2.5f, y - 2.5f), c + Vector2(dir * x + 2.5f, y + 2.5f), ink, 0.9f);
	}
	const Vector2 ball = c + Vector2(dir * 16.f, -18.f);
	rm.drawGlow(ball, 20.f, ink, 0.7f);
	imgui.doOverlay(GEN_ID, ball - Vector2(8, 8), ball + Vector2(8, 8), ink, 1.f);
	// the hand under the start of the arc: a short bar
	imgui.doOverlay(GEN_ID, c + Vector2(dir * -22.f - 9.f, 26.f), c + Vector2(dir * -22.f + 9.f, 30.f), ink, 0.9f);
}

void serveGauge(IMGUI& imgui, const DuelMatch& match, const Vector2& c, bool serverOnLeft, float alpha)
{
	const Serve::Phase phase = match.servePhase();
	const float fwd = serverOnLeft ? 1.f : -1.f;   // towards the net on the screen
	const float aim = phase == Serve::TOSS ? 0.f : match.serveAim();
	const bool under = phase == Serve::LOCK || match.serveUnderChosen();
	const Color GREEN(90, 220, 120);
	auto dot = [&](const Vector2& p, float r, const Color& col, float a) {
		imgui.doOverlay(GEN_ID, p - Vector2(r, r), p + Vector2(r, r), col, a);
	};
	auto at = [&](float angle, float radius) {   // angle from straight up, + towards the net
		return c + Vector2(fwd * std::sin(angle) * radius, -std::cos(angle) * radius);
	};
	const float ARC = Serve::ARROW_ARC;   // the arrow's swing: +-ARC radians (aim -1 .. 1)
	if (phase == Serve::HOLD)
	{
		// the track of the arrow: dots
		for (int i = 0; i <= 24; ++i)
		{
			const float a = -1.f + 2.f * i / 24.f;
			dot(at(a * ARC, 58.f), 2.f, Color(255, 255, 255), 0.45f * alpha);
		}
	}
	// the arrow: white while it swings, green once fixed (or the underhand serve)
	{
		const float ang = aim * ARC;
		const Color col = phase == Serve::HOLD && !under ? Color(255, 255, 255) : GREEN;
		for (int i = 0; i < 9; ++i)
			dot(at(ang, 36.f + i * 4.f), 3.f, col, alpha);
		// its head: two short strokes back from the tip
		for (float side : {-1.f, 1.f})
			for (int i = 1; i <= 4; ++i)
			{
				const Vector2 tip = at(ang, 70.f);
				const float back = ang + side * 0.45f;
				dot(tip - Vector2(fwd * std::sin(back), -std::cos(back)) * (i * 4.f), 3.f, col, alpha);
			}
	}
	// the gauge: an arc around the ball, the float at its start, the spike at
	// its end; for the underhand serve green, the skyball (sky blue) at its end
	if (phase == Serve::CHARGE || phase == Serve::LOCK)
	{
		const bool low = phase == Serve::LOCK;
		const Color SKY(205, 235, 255), DEEP(40, 120, 70);
		const float p = match.servePower();
		const float R = 84.f, A0 = -1.35f, A1 = 1.35f;
		const int N = 34;
		for (int i = 0; i < N; ++i)
		{
			const float t = (i + 0.5f) / N;
			const bool top = t > 1.f - Serve::PERFECT * 2.f;
			const Color col = low ? (top ? SKY : blend(DEEP, GREEN, t))
			                : t < Serve::PERFECT * 2.f ? SERVE_FLOAT : top ? SERVE_SPIKE : blend(SERVE_LOW, SERVE_HIGH, t);
			const Vector2 q = at(A0 + (A1 - A0) * t, R);
			dot(q, 7.f, Color(10, 10, 24), 0.55f * alpha);
			dot(q, 5.f, col, (t <= p ? 0.95f : 0.35f) * alpha);
		}
		// the needle
		const float an = A0 + (A1 - A0) * p;
		for (int i = 0; i < 6; ++i)
			dot(at(an, R - 14.f + i * 6.f), 3.f, Color(255, 255, 255), alpha);
	}
}

void tempoPips(IMGUI& imgui, const DuelMatch& match)
{
	if (!match.tempoEnabled())
		return;
	for (int i = 0; i < Abilities::TEMPO_MAX; ++i)
	{
		const Vector2 pip(470.f + i * 13.f, 36.f);
		const bool lit = i < match.tempo();
		const Color col = lit ? blend(Color(255, 214, 60), Color(232, 70, 50), i / float(Abilities::TEMPO_MAX - 1)) : Color(0, 0, 0);
		imgui.doOverlay(GEN_ID, pip - Vector2(5, 6), pip + Vector2(5, 6), col, lit ? 0.95f : 0.4f);
	}
}

void setPips(IMGUI& imgui, int setsToWin, int leftSets, int rightSets)
{
	if (setsToWin <= 0)
		return;
	for (PlayerSide side : {LEFT_PLAYER, RIGHT_PLAYER})
		for (int i = 0; i < setsToWin; ++i)
		{
			const float x = side == LEFT_PLAYER ? 30.f + i * 18.f : 770.f - i * 18.f;
			const bool won = i < (side == LEFT_PLAYER ? leftSets : rightSets);
			imgui.doOverlay(GEN_ID, Vector2(x - 6, 58), Vector2(x + 6, 70), won ? Color(255, 198, 46) : Color(0, 0, 0), won ? 0.95f : 0.45f);
		}
}

void setBanner(IMGUI& imgui, unsigned since, int set, const std::string& winner)
{
	const unsigned now = SDL_GetTicks();
	if (!since || now - since >= 2400)
		return;
	const float in = std::min(1.f, (now - since) / 200.f) * std::min(1.f, (2400 - (now - since)) / 400.f);
	imgui.doOverlay(GEN_ID, Vector2(0, 176), Vector2(800, 236), Color(8, 8, 20), 0.8f * in);
	if (in > 0.3f)
		imgui.doText(GEN_ID, Vector2(400, 192), imgui.textMgr().translate("set") + " " + std::to_string(set) + ": " + winner,
		             TF_ALIGN_CENTER | TF_HIGHLIGHT);
}

}
