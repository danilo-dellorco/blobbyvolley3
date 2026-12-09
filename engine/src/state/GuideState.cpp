/*=============================================================================
Blobby Volley 3 - game guide (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "GuideState.h"

#include <string>
#include <vector>

#include "Abilities.h"
#include "IMGUI.h"
#include "TrainingState.h"
#include "TextManager.h"
#include "UiKit.h"

namespace
{
	using T = TextManager;

	struct Page
	{
		TextManager::STRING title;
		const char* image;                       ///< illustration, nullptr = none
		std::vector<TextManager::STRING> lines;
		int abilityFrom, abilityTo;              ///< powers listed with their icons, -1 = none
	};

	// names / descriptions of the powers, same order as enum Ability
	const TextManager::STRING ABILITY_NAME[] = {
		T::AB_POWER, T::AB_NINJA, T::AB_JUMP, T::AB_SHRINK, T::AB_HEAVY,
		T::AB_ORBS, T::AB_SHIELD, T::AB_WALL, T::AB_GIANT, T::AB_SUPER};
	const TextManager::STRING ABILITY_DESC[] = {
		T::AB_POWER_D, T::AB_NINJA_D, T::AB_JUMP_D, T::AB_SHRINK_D, T::AB_HEAVY_D,
		T::AB_ORBS_D, T::AB_SHIELD_D, T::AB_WALL_D, T::AB_GIANT_D, T::AB_SUPER_D};

	const std::vector<Page>& pages()
	{
		static const std::vector<Page> list = {
			{T::GUIDE_T_RULES, "gfx/guide_rules.bmp",
			 {T::GUIDE_R1, T::GUIDE_R2, T::GUIDE_R3, T::GUIDE_R4, T::GUIDE_R5, T::GUIDE_R6}, -1, -1},
			{T::GUIDE_T_CONTROLS, "gfx/guide_controls.bmp",
			 {T::GUIDE_C1, T::GUIDE_C2, T::GUIDE_C3, T::GUIDE_C4, T::GUIDE_C5, T::GUIDE_C6}, -1, -1},
			{T::GUIDE_T_PHYSICS, "gfx/guide_physics.bmp",
			 {T::GUIDE_P1, T::GUIDE_P2, T::GUIDE_P3, T::GUIDE_P4, T::GUIDE_P5, T::GUIDE_P6}, -1, -1},
			{T::GUIDE_T_ATTACK, nullptr, {}, 0, 4},
			{T::GUIDE_T_DEFENCE, nullptr, {}, 5, 9},
			{T::GUIDE_T_MODES, "gfx/guide_modes.bmp",
			 {T::GUIDE_M1, T::GUIDE_M2, T::GUIDE_M3, T::GUIDE_M4, T::GUIDE_M5, T::GUIDE_M6}, -1, -1},
			{T::GUIDE_T_RULESETS, nullptr,
			 {T::GUIDE_S1, T::GUIDE_S2, T::GUIDE_S3, T::GUIDE_S4, T::GUIDE_S5, T::GUIDE_S6,
			  T::GUIDE_S7, T::GUIDE_S8, T::GUIDE_S9, T::GUIDE_S10, T::GUIDE_S11}, -1, -1},
			{T::GUIDE_T_BOTS, "gfx/guide_bots.bmp",
			 {T::GUIDE_B1, T::GUIDE_B2, T::GUIDE_B3, T::GUIDE_B4, T::GUIDE_B5, T::GUIDE_B6, T::GUIDE_B7, T::GUIDE_B8}, -1, -1},
		};
		return list;
	}
}

void GuideState::step_impl()
{
	IMGUI& g = getIMGUI();
	ui::screenBackground(g, 0.7f);
	const auto& list = pages();
	const Page& p = list.at(mPage);
	const int n = (int)list.size();
	ui::title(g, g.getText(p.title) + "  " + std::to_string(mPage + 1) + "/" + std::to_string(n));

	float y = 76.f;
	if (p.image)
	{
		// illustration (520 x 200) in a frame
		g.doOverlay(GEN_ID, Vector2(136, 70), Vector2(664, 278), Color(10, 10, 24), 0.85f);
		g.doImage(GEN_ID, Vector2(400, 174), p.image, Vector2(520, 200));
		y = 294.f;
	}
	if (p.abilityFrom >= 0)
	{
		// the powers with icon, name and description
		for (int i = p.abilityFrom; i <= p.abilityTo; ++i)
		{
			const Color frame = Abilities::info((Ability)i).offensive ? Color(232, 86, 78) : Color(60, 140, 230);
			g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y - 4), Vector2(ui::ROW_X1, y + 76), Color(10, 10, 24), 0.75f);
			g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y - 4), Vector2(ui::ROW_X0 + 6, y + 76), frame, 1.f);
			g.doImage(GEN_ID, Vector2(ui::ROW_X0 + 50, y + 36), std::string("gfx/ability_") + Abilities::info((Ability)i).id + ".bmp",
			          Vector2(64, 64));
			g.doText(GEN_ID, Vector2(ui::ROW_X0 + 96, y + 8), g.getText(ABILITY_NAME[i]), TF_HIGHLIGHT);
			g.doText(GEN_ID, Vector2(ui::ROW_X0 + 96, y + 44), g.getText(ABILITY_DESC[i]), TF_SMALL_FONT);
			y += 88.f;
		}
	}
	for (auto line : p.lines)
	{
		g.doText(GEN_ID, Vector2(56, y), "- " + g.getText(line), TF_SMALL_FONT);
		y += p.lines.size() > 6 ? 27.f : 32.f;
	}

	// page navigation
	if (mPage > 0 && ui::button(g, Vector2(140, 552), g.getText(T::GUIDE_PREV), false, 200))
		--mPage;
	if (mPage < n - 1 && ui::button(g, Vector2(660, 552), g.getText(T::GUIDE_NEXT), true, 200))
		++mPage;
	if (ui::button(g, Vector2(400, 552), g.getText(T::ST_BACK), false, 220) || is_exiting())
		switchState(new TrainingState());
}

const char* GuideState::getStateName() const
{
	return "GuideState";
}
