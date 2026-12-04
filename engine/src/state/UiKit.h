/*=============================================================================
Blobby Volley 2 - touch friendly widgets (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include "Color.h"
#include "Vector.h"

class IMGUI;

/*! \brief Row based, finger sized widgets built on top of IMGUI.

	Every row is ROW_H high and spans the 800 px frame: label on the left,
	value column on the right with big tap targets ("<" value ">").
	All functions are immediate mode like IMGUI: call them every frame and
	they return true in the frame the value changes / the button is tapped.
*/
namespace ui
{
	constexpr float ROW_X0 = 30.f;
	constexpr float ROW_X1 = 770.f;
	constexpr float ROW_H = 50.f;
	constexpr float VALUE_X0 = 420.f;   ///< left edge of the value column
	constexpr float VALUE_X1 = 770.f;
	constexpr float VALUE_CX = (VALUE_X0 + VALUE_X1) / 2;

	const Color ACCENT{255, 198, 46};
	const Color PRIMARY{232, 86, 78};

	/// game speed presets (config "gamefps", 75 = normal speed)
	constexpr int SPEED_FPS[] = {50, 60, 75, 90, 105, 120};
	constexpr int SPEED_COUNT = 6;
	/// index of the preset closest to \p fps
	int speedIndex(int fps);
	/// "100%" for 75 fps
	std::string speedLabel(int index);

	/// frame rates offered for menus and local matches (config "max_fps")
	constexpr int FRAME_RATES[] = {30, 60, 90, 120};
	constexpr int FRAME_RATE_COUNT = 4;

	/// background image + dark veil over the whole (wide) screen
	void screenBackground(IMGUI& g, float veil = 0.55f);

	/// big centred title
	void title(IMGUI& g, const std::string& text, float y = 18.f);

	/// tab bar across the frame; returns the (possibly new) current tab
	int tabBar(IMGUI& g, const std::vector<std::string>& tabs, int current, float y = 10.f);

	/// tab bar of icons (gfx files), all of the same width; returns the
	/// (possibly new) current tab
	int iconTabBar(IMGUI& g, const std::vector<std::string>& icons, int current, float y = 10.f);

	/// "< value >" row. \p index wraps around in [0, count). Disabled rows
	/// are drawn dimmed and ignore input. Returns true if \p index changed.
	bool stepper(IMGUI& g, float y, const std::string& label, const std::string& value,
	             int& index, int count, bool enabled = true);

	/// stepper with a colour swatch (or \p value text if not empty) as value
	bool colorStepper(IMGUI& g, float y, const std::string& label, const Color& swatch,
	                  const std::string& value, int& index, int count);

	/// yes/no row; tapping anywhere on the row flips it
	bool toggle(IMGUI& g, float y, const std::string& label, bool& value);

	/// full width row that acts as a button (label + ">" on the right)
	bool linkRow(IMGUI& g, float y, const std::string& label);

	/// boxed button centred at \p center; returns true when tapped
	bool button(IMGUI& g, const Vector2& center, const std::string& text,
	            bool primary = false, float minWidth = 220.f, bool enabled = true);

	/// compact square button with an icon centered inside: returns true when tapped
	bool iconButton(IMGUI& g, const Vector2& center, const std::string& iconFile,
	                float size = 44.f, bool primary = false, bool enabled = true);

	/// label for a row whose value widget is drawn by the caller
	void rowLabel(IMGUI& g, float y, const std::string& label);

	/// main menu button: a wide dark panel like the rows of the other
	/// screens, its edge in \p accent, the round icon on the left and the
	/// label big beside it (on two lines if it does not fit). True when tapped
	bool menuButton(IMGUI& g, const Vector2& center, const Vector2& halfSize, const std::string& icon,
	                const std::string& label, const Color& accent, bool primary = false);

	/// menu tile: box with a big icon and a label under it; true when tapped
	bool tile(IMGUI& g, const Vector2& center, const Vector2& halfSize, const std::string& icon,
	          const std::string& label, bool primary = false);

	/// a small up/down pair that scrolls a row list a whole row at a time
	/// (\p offset, clamped to [0, maxOffset]): unlike dragging the rows
	/// themselves, its own small tap zone never overlaps a row's "< value >"
	/// one, so it is safe to use even when every row is itself interactive.
	/// Draws nothing and leaves \p offset at 0 when \p maxOffset <= 0 (the
	/// rows already fit). \p at: centre of the "up" button; "down" is beside
	/// it. Returns true in the frame \p offset changes.
	bool scrollButtons(IMGUI& g, const Vector2& at, int& offset, int maxOffset);
}
