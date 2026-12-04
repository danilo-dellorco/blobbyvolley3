/*=============================================================================
Blobby Volley 2 - touch friendly widgets (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "UiKit.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <unordered_map>

#include <SDL.h>

#include "Global.h"
#include "Haptics.h"
#include "IMGUI.h"
#include "RenderManager.h"
#include "TextManager.h"

namespace ui
{

namespace
{
	constexpr float TEXT_DY = 13.f;    // 24 px font centred in a 50 px row
	constexpr float ARROW_SIZE = 24.f; // gfx/pfeil_*.bmp
	constexpr Uint32 POP_MS = 240;     // length of the bump after a tap

	/* Feedback of the widgets. IMGUI keeps no state per widget, so the
	   animation state lives here, keyed by the widget's tap rectangle (the
	   same widget has the same rectangle every frame). */
	struct Anim
	{
		float hover = 0.f;   // eased 0..1
		float press = 0.f;   // eased 0..1 while held down
		Uint32 seen = 0;     // last frame it was drawn
		Uint32 tapped = 0;   // time of the last tap
	};
	std::unordered_map<long long, Anim> sAnims;

	long long keyOf(const Vector2& p1, const Vector2& p2)
	{
		auto q = [](float v) { return (long long)(std::lround(v) + 2048) & 0xFFFF; };
		return (q(p1.x) << 48) | (q(p1.y) << 32) | (q(p2.x) << 16) | q(p2.y);
	}

	struct Fx
	{
		float hover;   // pointer over it (touch: a finger on it)
		float press;   // held down
		float bump;    // 0 -> 1 -> 0 during POP_MS after a tap
		float flash;   // 1 -> 0 during POP_MS after a tap
	};
	constexpr Fx NO_FX{0.f, 0.f, 0.f, 0.f};

	Fx animate(IMGUI& g, const Vector2& p1, const Vector2& p2)
	{
		const Uint32 now = SDL_GetTicks();
		if (sAnims.size() > 300)
		{
			for (auto it = sAnims.begin(); it != sAnims.end();)
				it = now - it->second.seen > 2000 ? sAnims.erase(it) : std::next(it);
		}
		Anim& a = sAnims[keyOf(p1, p2)];
		// a widget that was not on screen starts at rest
		const float dt = a.seen && now - a.seen < 250 ? (now - a.seen) / 1000.f : 0.f;
		if (dt <= 0.f)
			a.hover = a.press = 0.f;
		a.seen = now;
		const bool over = g.isHovered(p1, p2);
		const bool down = over && g.isPointerDown();
		// on a phone the pointer stays where the last finger was: no hover
		// without a finger on the screen
		const bool lit = BLOBBY_ON_MOBILE ? down : over;
		a.hover += ((lit ? 1.f : 0.f) - a.hover) * std::min(1.f, dt * 14.f);
		a.press += ((down ? 1.f : 0.f) - a.press) * std::min(1.f, dt * 24.f);
		const float t = a.tapped ? std::min(1.f, (now - a.tapped) / (float)POP_MS) : 1.f;
		return {a.hover, a.press, std::sin(3.14159265f * t) * (1.f - t) * 1.6f, 1.f - t};
	}

	/// starts the tap animation of the widget with this tap rectangle
	void markTapped(const Vector2& p1, const Vector2& p2)
	{
		sAnims[keyOf(p1, p2)].tapped = SDL_GetTicks();
	}

	/// IMGUI::doClickArea + a vibration tick and the tap animation
	bool tap(IMGUI& g, const Vector2& p1, const Vector2& p2)
	{
		if (!g.doClickArea(g.getNextId(), p1, p2))
			return false;
		Haptics::vibrate(Haptics::Event::UI);
		markTapped(p1, p2);
		return true;
	}

	/// p1 .. p2 scaled by s around its centre
	void scaleRect(Vector2& p1, Vector2& p2, float s)
	{
		const Vector2 c = (p1 + p2) * 0.5f, h = (p2 - p1) * (0.5f * s);
		p1 = c - h;
		p2 = c + h;
	}

	// tap rectangle of a whole row
	Vector2 rowP1(float y) { return Vector2(ROW_X0, y - 2); }
	Vector2 rowP2(float y) { return Vector2(ROW_X1 + 20, y + ROW_H + 2); }

	/// row panel: lit with an accent bar on hover, a short flash after a tap
	void rowBackground(IMGUI& g, float y, const Fx& fx = NO_FX)
	{
		const Vector2 p1(ROW_X0, y), p2(ROW_X1, y + ROW_H - 4);
		g.doOverlay(g.getNextId(), p1, p2, Color(0, 0, 0), 0.35f + 0.2f * fx.hover);
		if (fx.hover > 0.01f)
			g.doOverlay(g.getNextId(), p1, Vector2(p1.x + 5.f * fx.hover, p2.y), ACCENT, fx.hover);
		if (fx.flash > 0.01f)
			g.doOverlay(g.getNextId(), p1, p2, Color(255, 255, 255), 0.16f * fx.flash);
	}

	/// arrow image: grows on hover, shrinks while pressed, bumps (and nudges
	/// by dx) after a tap
	void animatedArrow(IMGUI& g, const Vector2& c, const char* file, const Fx& fx, float dx = 0.f)
	{
		const float s = 1.f + 0.12f * fx.hover - 0.18f * fx.press + 0.35f * fx.bump;
		g.doImage(g.getNextId(), c + Vector2(dx * std::min(1.f, fx.hover + fx.bump), 0.f), file,
		          Vector2(ARROW_SIZE * s, ARROW_SIZE * s));
	}

	// "<" / ">" tap zones of a stepper; returns -1, 0 or +1
	int arrows(IMGUI& g, float y, bool enabled)
	{
		const float cy = y + (ROW_H - 4) / 2;
		// generous zones: left third goes back, the rest goes forward
		const Vector2 l1(VALUE_X0, y - 2), l2(VALUE_X0 + 90, y + ROW_H + 2);
		const Vector2 r1(VALUE_X0 + 90, y - 2), r2(VALUE_X1 + 20, y + ROW_H + 2);
		const Fx fl = enabled ? animate(g, l1, l2) : NO_FX;
		const Fx fr = enabled ? animate(g, r1, r2) : NO_FX;
		animatedArrow(g, Vector2(VALUE_X0 + 28, cy), "gfx/pfeil_links.bmp", fl, -4.f);
		animatedArrow(g, Vector2(VALUE_X1 - 28, cy), "gfx/pfeil_rechts.bmp", fr, 4.f);
		if (!enabled)
			return 0;
		const int left = tap(g, l1, l2);
		const int right = tap(g, r1, r2);
		return right - left;
	}
}

int speedIndex(int fps)
{
	int best = 0;
	for (int i = 1; i < SPEED_COUNT; ++i)
		if (std::abs(SPEED_FPS[i] - fps) < std::abs(SPEED_FPS[best] - fps))
			best = i;
	return best;
}

std::string speedLabel(int index)
{
	return std::to_string(SPEED_FPS[index] * 100 / 75) + "%";
}

void screenBackground(IMGUI& g, float veil)
{
	g.doImage(g.getNextId(), Vector2(400.0, 300.0), "background");
	g.doOverlay(g.getNextId(), Vector2(0.0, 0.0), Vector2(800.0, 600.0), Color(0, 0, 0), veil);
}

void title(IMGUI& g, const std::string& text, float y)
{
	g.doText(g.getNextId(), Vector2(400, y), text, TF_ALIGN_CENTER | TF_HIGHLIGHT);
}

int tabBar(IMGUI& g, const std::vector<std::string>& tabs, int current, float y)
{
	// each tab as wide as its label (a short "..." tab stays narrow), the
	// free space shared out; equal widths if the labels do not fit
	std::vector<float> widths(tabs.size());
	float total = 0.f;
	for (unsigned i = 0; i < tabs.size(); ++i)
	{
		widths[i] = RenderManager::textWidth(tabs[i]) + 40.f;
		total += widths[i];
	}
	const float spare = (800.f - total) / tabs.size();
	for (auto& w : widths)
		w = spare >= 0.f ? w + spare : 800.f / tabs.size();

	int result = current;
	float x = 0.f;
	for (unsigned i = 0; i < tabs.size(); ++i)
	{
		const float x0 = x + 4, x1 = x + widths[i] - 4, cx = (x0 + x1) / 2;
		x += widths[i];
		const bool active = (int)i == current;
		const Vector2 t1(x0, y - 6), t2(x1, y + 52);
		const Fx fx = animate(g, t1, t2);
		if (active)
		{
			g.doOverlay(g.getNextId(), Vector2(x0, y), Vector2(x1, y + 46), Color(0, 0, 0), 0.6f);
			// the underline grows out of the middle after the tap
			const float half = (x1 - x0) / 2 * (1.f - 0.7f * fx.flash);
			g.doOverlay(g.getNextId(), Vector2(cx - half, y + 42), Vector2(cx + half, y + 46), ACCENT, 1.0f);
		}
		else
		{
			g.doOverlay(g.getNextId(), Vector2(x0, y), Vector2(x1, y + 46), Color(0, 0, 0), 0.3f + 0.22f * fx.hover);
			if (fx.hover > 0.01f)
				g.doOverlay(g.getNextId(), Vector2(x0, y + 44), Vector2(x1, y + 46), ACCENT, 0.6f * fx.hover);
		}
		if (fx.flash > 0.01f)
			g.doOverlay(g.getNextId(), Vector2(x0, y), Vector2(x1, y + 46), Color(255, 255, 255), 0.14f * fx.flash);
		// labels that do not fit (five tabs) use the small font
		const bool small = RenderManager::textWidth(tabs[i]) > x1 - x0 - 12;
		g.doText(g.getNextId(), Vector2(cx, y + (small ? 15 : 10)), tabs[i],
		         TF_ALIGN_CENTER | (active ? TF_HIGHLIGHT : TF_NORMAL) | (small ? TF_SMALL_FONT : 0));
		if (tap(g, t1, t2))
			result = i;
	}
	return result;
}

int iconTabBar(IMGUI& g, const std::vector<std::string>& icons, int current, float y)
{
	const float w = 800.f / icons.size();
	int result = current;
	for (unsigned i = 0; i < icons.size(); ++i)
	{
		const float x0 = i * w + 4, x1 = (i + 1) * w - 4, cx = (x0 + x1) / 2;
		const bool active = (int)i == current;
		const Vector2 t1(x0, y - 6), t2(x1, y + 52);
		const Fx fx = animate(g, t1, t2);
		g.doOverlay(g.getNextId(), Vector2(x0, y), Vector2(x1, y + 46), Color(0, 0, 0),
		            active ? 0.6f : 0.3f + 0.22f * fx.hover);
		if (active)
		{
			const float half = (x1 - x0) / 2 * (1.f - 0.7f * fx.flash);
			g.doOverlay(g.getNextId(), Vector2(cx - half, y + 42), Vector2(cx + half, y + 46), ACCENT, 1.0f);
		}
		// the current tab a bit bigger; hover lifts the icon, a tap bumps it
		const float size = (active ? 44.f : 38.f) * (1.f + 0.06f * fx.hover - 0.08f * fx.press + 0.18f * fx.bump);
		g.doImage(g.getNextId(), Vector2(cx, y + 21 - 2.f * fx.hover), icons[i], Vector2(size, size));
		if (tap(g, t1, t2))
			result = i;
	}
	return result;
}

void rowLabel(IMGUI& g, float y, const std::string& label)
{
	rowBackground(g, y);
	g.doText(g.getNextId(), Vector2(ROW_X0 + 16, y + TEXT_DY), label);
}

bool stepper(IMGUI& g, float y, const std::string& label, const std::string& value,
             int& index, int count, bool enabled)
{
	rowBackground(g, y, enabled && count > 1 ? animate(g, rowP1(y), rowP2(y)) : NO_FX);
	g.doText(g.getNextId(), Vector2(ROW_X0 + 16, y + TEXT_DY), label);

	// shrink long values so they fit between the arrows
	const float room = VALUE_X1 - VALUE_X0 - 120;
	unsigned flags = TF_ALIGN_CENTER | (enabled ? TF_HIGHLIGHT : TF_NORMAL);
	float ty = y + TEXT_DY;
	if (RenderManager::textWidth(value) > room)
	{
		flags |= TF_SMALL_FONT;
		ty += 6;
	}
	g.doText(g.getNextId(), Vector2(VALUE_CX, ty), enabled ? value : std::string("-"), flags);

	const int step = arrows(g, y, enabled && count > 1);
	if (step == 0)
		return false;
	markTapped(rowP1(y), rowP2(y));
	index = ((index + step) % count + count) % count;
	return true;
}

bool colorStepper(IMGUI& g, float y, const std::string& label, const Color& swatch,
                  const std::string& value, int& index, int count)
{
	rowBackground(g, y, count > 1 ? animate(g, rowP1(y), rowP2(y)) : NO_FX);
	g.doText(g.getNextId(), Vector2(ROW_X0 + 16, y + TEXT_DY), label);
	if (value.empty())
	{
		const float cy = y + (ROW_H - 4) / 2;
		g.doOverlay(g.getNextId(), Vector2(VALUE_CX - 52, cy - 14), Vector2(VALUE_CX + 52, cy + 14), Color(20, 20, 30), 1.0f);
		g.doOverlay(g.getNextId(), Vector2(VALUE_CX - 48, cy - 10), Vector2(VALUE_CX + 48, cy + 10), swatch, 1.0f);
	}
	else
	{
		g.doText(g.getNextId(), Vector2(VALUE_CX, y + TEXT_DY), value, TF_ALIGN_CENTER | TF_HIGHLIGHT);
	}
	const int step = arrows(g, y, count > 1);
	if (step == 0)
		return false;
	markTapped(rowP1(y), rowP2(y));
	index = ((index + step) % count + count) % count;
	return true;
}

bool toggle(IMGUI& g, float y, const std::string& label, bool& value)
{
	const Fx fx = animate(g, rowP1(y), rowP2(y));
	rowBackground(g, y, fx);
	g.doText(g.getNextId(), Vector2(ROW_X0 + 16, y + TEXT_DY), label);

	// pill: [ yes | no ] with the active half lit; it dips while pressed and
	// bumps when it flips
	const float cy = y + (ROW_H - 4) / 2;
	const float k = 1.f - 0.05f * fx.press + 0.08f * fx.bump;
	const float x0 = VALUE_CX - 90 * k, xm = VALUE_CX, x1 = VALUE_CX + 90 * k, ph = 18.f * k;
	const std::string& yes = g.getText(TextManager::LBL_YES);
	const std::string& no = g.getText(TextManager::LBL_NO);
	g.doOverlay(g.getNextId(), Vector2(x0, cy - ph), Vector2(x1, cy + ph), Color(0, 0, 0), 0.5f);
	if (value)
		g.doOverlay(g.getNextId(), Vector2(x0, cy - ph), Vector2(xm, cy + ph), Color(60, 170, 90), 0.9f);
	else
		g.doOverlay(g.getNextId(), Vector2(xm, cy - ph), Vector2(x1, cy + ph), Color(150, 60, 60), 0.9f);
	g.doText(g.getNextId(), Vector2((VALUE_CX - 90 + xm) / 2, cy - 12), yes, TF_ALIGN_CENTER | (value ? TF_HIGHLIGHT : TF_NORMAL));
	g.doText(g.getNextId(), Vector2((xm + VALUE_CX + 90) / 2, cy - 12), no, TF_ALIGN_CENTER | (value ? TF_NORMAL : TF_HIGHLIGHT));

	if (tap(g, rowP1(y), rowP2(y)))
	{
		value = !value;
		return true;
	}
	return false;
}

bool linkRow(IMGUI& g, float y, const std::string& label)
{
	const Fx fx = animate(g, rowP1(y), rowP2(y));
	rowBackground(g, y, fx);
	g.doText(g.getNextId(), Vector2(ROW_X0 + 16 + 4.f * fx.hover, y + TEXT_DY), label);
	animatedArrow(g, Vector2(VALUE_X1 - 28, y + (ROW_H - 4) / 2), "gfx/pfeil_rechts.bmp", fx, 6.f);
	return tap(g, rowP1(y), rowP2(y));
}

bool button(IMGUI& g, const Vector2& center, const std::string& text, bool primary, float minWidth, bool enabled)
{
	const float w = std::max(minWidth, (float)RenderManager::textWidth(text) + 48.f);
	const Vector2 b1(center.x - w / 2, center.y - 26), b2(center.x + w / 2, center.y + 26);
	if (!enabled)
	{
		g.doOverlay(g.getNextId(), b1, b2, Color(0, 0, 0), 0.45f);
		g.doOverlay(g.getNextId(), Vector2(b1.x, b2.y - 3), b2, Color(60, 60, 70), 0.7f);
		g.doText(g.getNextId(), Vector2(center.x, center.y - 12), text, TF_ALIGN_CENTER);
		g.doOverlay(g.getNextId(), b1, b2, Color(20, 20, 25), 0.45f);
		return false;
	}
	const Vector2 t1 = b1 - Vector2(6, 6), t2 = b2 + Vector2(6, 6);
	const Fx fx = animate(g, t1, t2);
	// grows a little on hover, sinks while pressed, bumps after the tap
	Vector2 p1 = b1, p2 = b2;
	scaleRect(p1, p2, 1.f + 0.04f * fx.hover - 0.06f * fx.press + 0.06f * fx.bump);
	if (primary)
	{
		g.doOverlay(g.getNextId(), p1, p2, Color(20, 16, 40), 0.9f);
		g.doOverlay(g.getNextId(), p1 + Vector2(3, 3), p2 - Vector2(3, 3), PRIMARY, 0.9f + 0.1f * fx.hover);
	}
	else
	{
		g.doOverlay(g.getNextId(), p1, p2, Color(0, 0, 0), 0.6f + 0.15f * fx.hover);
		g.doOverlay(g.getNextId(), Vector2(p1.x, p2.y - 4 - 2.f * fx.hover), p2, ACCENT, 1.0f);
	}
	if (fx.flash > 0.01f)
		g.doOverlay(g.getNextId(), p1, p2, Color(255, 255, 255), 0.25f * fx.flash);
	g.doText(g.getNextId(), Vector2(center.x, center.y - 12), text,
	         TF_ALIGN_CENTER | (primary || fx.hover > 0.5f ? TF_HIGHLIGHT : TF_NORMAL));
	return tap(g, t1, t2);
}

bool iconButton(IMGUI& g, const Vector2& center, const std::string& iconFile, float size, bool primary, bool enabled)
{
	const float half = size / 2.f;
	const Vector2 b1(center.x - half, center.y - half), b2(center.x + half, center.y + half);
	if (!enabled)
	{
		g.doOverlay(g.getNextId(), b1, b2, Color(0, 0, 0), 0.45f);
		g.doOverlay(g.getNextId(), Vector2(b1.x, b2.y - 3), b2, Color(60, 60, 70), 0.7f);
		const float iconS = size - 12.f;
		g.doImage(g.getNextId(), center, iconFile, Vector2(iconS, iconS));
		g.doOverlay(g.getNextId(), b1, b2, Color(20, 20, 25), 0.45f);
		return false;
	}
	const Vector2 t1 = b1 - Vector2(6, 6), t2 = b2 + Vector2(6, 6);
	const Fx fx = animate(g, t1, t2);
	Vector2 p1 = b1, p2 = b2;
	scaleRect(p1, p2, 1.f + 0.04f * fx.hover - 0.06f * fx.press + 0.06f * fx.bump);
	if (primary)
	{
		g.doOverlay(g.getNextId(), p1, p2, Color(20, 16, 40), 0.9f);
		g.doOverlay(g.getNextId(), p1 + Vector2(3, 3), p2 - Vector2(3, 3), PRIMARY, 0.9f + 0.1f * fx.hover);
	}
	else
	{
		g.doOverlay(g.getNextId(), p1, p2, Color(0, 0, 0), 0.6f + 0.15f * fx.hover);
		g.doOverlay(g.getNextId(), Vector2(p1.x, p2.y - 4 - 2.f * fx.hover), p2, ACCENT, 1.0f);
	}
	if (fx.flash > 0.01f)
		g.doOverlay(g.getNextId(), p1, p2, Color(255, 255, 255), 0.25f * fx.flash);

	const float iconS = (size - 12.f) * (1.f + 0.06f * fx.hover + 0.1f * fx.bump);
	g.doImage(g.getNextId(), center, iconFile, Vector2(iconS, iconS));
	return tap(g, t1, t2);
}

bool scrollButtons(IMGUI& g, const Vector2& at, int& offset, int maxOffset)
{
	if (maxOffset <= 0)
	{
		offset = 0;
		return false;
	}
	offset = std::max(0, std::min(offset, maxOffset));
	const float half = 17.f;
	bool changed = false;
	const Vector2 centres[2] = {at, at + Vector2(2.f * half + 6.f, 0.f)};
	const char* const icons[2] = {"gfx/pfeil_oben.bmp", "gfx/pfeil_unten.bmp"};
	const int delta[2] = {-1, 1};
	const bool enabled[2] = {offset > 0, offset < maxOffset};
	for (int i = 0; i < 2; ++i)
	{
		const Vector2 p1 = centres[i] - Vector2(half, half), p2 = centres[i] + Vector2(half, half);
		const Fx fx = enabled[i] ? animate(g, p1, p2) : NO_FX;
		g.doOverlay(g.getNextId(), p1, p2, Color(0, 0, 0), (enabled[i] ? 0.45f : 0.2f) + 0.15f * fx.hover);
		animatedArrow(g, centres[i], icons[i], fx);
		if (enabled[i] && tap(g, p1, p2))
		{
			offset += delta[i];
			changed = true;
		}
	}
	return changed;
}

bool menuButton(IMGUI& g, const Vector2& center, const Vector2& halfSize, const std::string& icon,
                const std::string& label, const Color& accent, bool primary)
{
	const Vector2 t1 = center - halfSize, t2 = center + halfSize;
	const Fx fx = animate(g, t1, t2);
	// grows a little on hover, sinks while pressed, bumps after the tap
	Vector2 p1 = t1, p2 = t2;
	scaleRect(p1, p2, 1.f + 0.03f * fx.hover - 0.05f * fx.press + 0.05f * fx.bump);
	const float s = (p2.y - p1.y) / (2.f * halfSize.y);
	// the panel: a shadow, the dark body, the coloured edge, the yellow foot
	g.doOverlay(g.getNextId(), p1 + Vector2(4, 5), p2 + Vector2(4, 5), Color(0, 0, 0), 0.35f);
	g.doOverlay(g.getNextId(), p1, p2, Color(10, 10, 24), primary ? 0.9f : 0.8f);
	g.doOverlay(g.getNextId(), p1, Vector2(p1.x + 7.f * s, p2.y), accent, 1.f);
	g.doOverlay(g.getNextId(), Vector2(p1.x + 7.f * s, p2.y - (primary ? 5.f : 3.f) - 2.f * fx.hover), p2, ACCENT,
	            primary ? 1.f : 0.75f);
	const float light = 0.07f * fx.hover + 0.22f * fx.flash;
	if (light > 0.005f)
		g.doOverlay(g.getNextId(), p1, p2, Color(255, 255, 255), light);
	// the icon on the left
	const float h = p2.y - p1.y;
	const float iconSize = std::min(64.f, h - 10.f) * (1.f + 0.06f * fx.hover + 0.1f * fx.bump);
	const float iconX = p1.x + 14.f * s + iconSize / 2.f;
	g.doImage(g.getNextId(), Vector2(iconX, (p1.y + p2.y) / 2.f - 2.f * fx.hover), icon, Vector2(iconSize, iconSize));
	// the label centred in the rest: one line, two lines, or the small font
	const float x0 = iconX + iconSize / 2.f + 8.f, x1 = p2.x - 12.f;
	const float cx = (x0 + x1) / 2.f, room = x1 - x0, cy = (p1.y + p2.y) / 2.f;
	const unsigned flags = TF_ALIGN_CENTER | TF_HIGHLIGHT;
	if (RenderManager::textWidth(label) <= room)
		g.doText(g.getNextId(), Vector2(cx, cy - 12.f), label, flags);
	else
	{
		// split at the space nearest the middle
		std::size_t best = std::string::npos;
		for (std::size_t i = label.find(' '); i != std::string::npos; i = label.find(' ', i + 1))
			if (best == std::string::npos || std::abs((int)i - (int)label.size() / 2) < std::abs((int)best - (int)label.size() / 2))
				best = i;
		const std::string a = best == std::string::npos ? label : label.substr(0, best);
		const std::string b = best == std::string::npos ? "" : label.substr(best + 1);
		if (!b.empty() && RenderManager::textWidth(a) <= room && RenderManager::textWidth(b) <= room && h >= 56.f)
		{
			g.doText(g.getNextId(), Vector2(cx, cy - 25.f), a, flags);
			g.doText(g.getNextId(), Vector2(cx, cy + 1.f), b, flags);
		}
		else
			g.doText(g.getNextId(), Vector2(cx, cy - 6.f), label, flags | TF_SMALL_FONT);
	}
	return tap(g, t1, t2);
}

bool tile(IMGUI& g, const Vector2& center, const Vector2& halfSize, const std::string& icon,
          const std::string& label, bool primary)
{
	const Vector2 t1 = center - halfSize, t2 = center + halfSize;
	const Fx fx = animate(g, t1, t2);
	// the panel grows a little on hover, sinks while pressed and bumps after
	// the tap; the icon lifts on hover
	const float s = 1.f + 0.035f * fx.hover - 0.05f * fx.press + 0.05f * fx.bump;
	const Vector2 half = halfSize * s, p1 = center - half, p2 = center + half;
	// rounded panel with shadow and rim (gfx/menu_tile*.bmp, made for 224 x 136)
	g.doImage(g.getNextId(), center, "gfx/menu_tile.bmp", half * 2.f);
	const float light = 0.08f * fx.hover + 0.22f * fx.flash;
	if (light > 0.005f)
		g.doOverlay(g.getNextId(), p1 + Vector2(8, 8) * s, p2 - Vector2(10, 12) * s, Color(255, 255, 255), light);
	// icon at the top, label at the bottom (small font if it does not fit)
	const float iconSize = std::min(78.f, 2 * halfSize.y - 50.f) * (1.f + 0.06f * fx.hover + 0.1f * fx.bump);
	g.doImage(g.getNextId(), Vector2(center.x, p1.y + 10 * s + iconSize / 2 - 3.f * fx.hover), icon,
	          Vector2(iconSize, iconSize));
	const bool small = RenderManager::textWidth(label) > 2 * halfSize.x - 24;
	g.doText(g.getNextId(), Vector2(center.x, p2.y - (small ? 34 : 40) * s), label,
	         TF_ALIGN_CENTER | (small ? TF_SMALL_FONT : 0) | TF_HIGHLIGHT);
	return tap(g, t1, t2);
}

}
