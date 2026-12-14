/*=============================================================================
Blobby Volley 2 - blob editor (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "BlobEditorState.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <SDL.h>

#include "BlobParts.h"
#include "BlobbyApp.h"
#include "IMGUI.h"
#include "RenderManager.h"
#include "SettingsState.h"
#include "TextManager.h"
#include "UiKit.h"
#include "Story.h"
#include "DarkAura.h"
#include "DivineAura.h"
#include "Tutorial.h"

namespace
{
	// never pure black: black is the transparency key
	const Color COLOR_PRESETS[] = {
		Color(40, 90, 255),   // blue
		Color(235, 40, 40),   // red
		Color(40, 200, 80),   // green
		Color(255, 210, 0),   // yellow
		Color(255, 130, 20),  // orange
		Color(150, 60, 230),  // purple
		Color(255, 90, 180),  // pink
		Color(0, 200, 230),   // cyan
		Color(240, 240, 240), // white
		Color(120, 120, 130), // grey
	};

	const char* SIDE_PREFIX[2] = {"left", "right"};

	const TextManager::STRING CATEGORY_LABEL[] = {
		TextManager::BE_EYES, TextManager::BE_NOSE, TextManager::BE_MOUTH, TextManager::BE_EXTRA, TextManager::BE_HAT};

	// display names of the built-in parts (unknown names are shown as they are)
	const std::map<std::string, std::map<std::string, std::string>> PART_NAMES = {
		{"it", {{"round", "tondi"}, {"big", "grandi"}, {"happy", "felici"}, {"angry", "arrabbiati"},
		        {"sleepy", "assonnati"}, {"wink", "occhiolino"}, {"dizzy", "storditi"},
		        {"dot", "puntino"}, {"clown", "clown"}, {"pig", "maialino"},
		        {"smile", "sorriso"}, {"grin", "sorrisone"}, {"surprised", "sorpreso"}, {"flat", "serio"},
		        {"tongue", "linguaccia"}, {"fangs", "vampiro"},
		        {"glasses", "occhiali"}, {"sunglasses", "occhiali da sole"}, {"moustache", "baffi"},
		        {"blush", "guance rosse"}, {"bowtie", "papillon"},
		        {"cap", "cappellino"}, {"beanie", "berretto"}, {"party", "festa"}, {"crown", "corona"},
		        {"tophat", "cilindro"}, {"headband", "fascia"}, {"graduate", "tocco"}}},
		{"de", {{"round", "rund"}, {"big", "gross"}, {"happy", "froh"}, {"angry", "wutend"},
		        {"sleepy", "mude"}, {"wink", "zwinkern"}, {"dizzy", "schwindlig"},
		        {"dot", "punkt"}, {"clown", "clown"}, {"pig", "schwein"},
		        {"smile", "lacheln"}, {"grin", "grinsen"}, {"surprised", "uberrascht"}, {"flat", "ernst"},
		        {"tongue", "zunge"}, {"fangs", "vampir"},
		        {"glasses", "brille"}, {"sunglasses", "sonnenbrille"}, {"moustache", "schnurrbart"},
		        {"blush", "rote wangen"}, {"bowtie", "fliege"},
		        {"cap", "kappe"}, {"beanie", "mutze"}, {"party", "partyhut"}, {"crown", "krone"},
		        {"tophat", "zylinder"}, {"headband", "stirnband"}, {"graduate", "doktorhut"}}},
	};

	constexpr float FIRST_ROW = 76.f;
	constexpr float ROW_STEP = 48.f;   // seven rows above the preview
}

BlobEditorState::BlobEditorState() = default;
BlobEditorState::~BlobEditorState() = default;

void BlobEditorState::init()
{
	mConfig.loadFile("config.xml");
	mGlowUnlocked = Story::completed();
	mAuraUnlocked = Story::emperorAuraUnlocked();   // his last stand won
	mDarkUnlocked = Story::darkSelfBeaten();
	mDivineUnlocked = Story::divineAuraUnlocked();

	mColors.assign(std::begin(COLOR_PRESETS), std::end(COLOR_PRESETS));
	for (int side = 0; side < 2; ++side)
	{
		const std::string p = SIDE_PREFIX[side];
		Color c(mConfig.getInteger(p + "_blobby_color_r"),
		        mConfig.getInteger(p + "_blobby_color_g"),
		        mConfig.getInteger(p + "_blobby_color_b"));
		auto it = std::find(mColors.begin(), mColors.end(), c);
		if (it == mColors.end())
		{
			mColors.push_back(c);   // keep a custom colour selectable
			it = mColors.end() - 1;
		}
		mColor[side] = int(it - mColors.begin());
	}
	for (int side = 0; side < 2; ++side)
	{
		mGlow[side] = mConfig.getBool(std::string(SIDE_PREFIX[side]) + "_blobby_glow", false);
		mAura[side] = mAuraUnlocked && mConfig.getBool(std::string(SIDE_PREFIX[side]) + "_blobby_aura", false);
		mDarkAura[side] = mDarkUnlocked && mConfig.getBool(std::string(SIDE_PREFIX[side]) + "_blobby_darkaura", false);
		mDivineAura[side] = mDivineUnlocked && mConfig.getBool(std::string(SIDE_PREFIX[side]) + "_blobby_divineaura", false);
		// the rainbow is a glow now, a reward of the story like the glow
		mRainbow[side] = mGlowUnlocked && mConfig.getBool(std::string(SIDE_PREFIX[side]) + "_blobby_oscillate");
		if (mRainbow[side])
			mGlow[side] = false;
	}

	for (const auto& cat : BlobParts::categories())
	{
		mOptions.push_back(BlobParts::available(cat));
		// the graduate's cap: the reward of the whole tutorial, challenge included
		if (cat == "hat" && !Tutorial::allLearned())
			mOptions.back().erase(std::remove(mOptions.back().begin(), mOptions.back().end(), std::string(Tutorial::REWARD_HAT)),
			                      mOptions.back().end());
		const auto& opts = mOptions.back();
		for (int side = 0; side < 2; ++side)
		{
			const std::string sel = mConfig.getString(BlobParts::configKey(side, cat), BlobParts::defaultFor(cat));
			auto it = std::find(opts.begin(), opts.end(), sel);
			mPart[side].push_back(it == opts.end() ? 0 : int(it - opts.begin()));
		}
	}
}

void BlobEditorState::applyParts(int side)
{
	std::vector<std::string> prefixes;
	const auto& cats = BlobParts::categories();
	for (unsigned c = 0; c < cats.size(); ++c)
	{
		const std::string& name = mOptions[c].at(mPart[side][c]);
		if (name != BlobParts::NONE)
			prefixes.push_back("gfx/blob/" + cats[c] + "_" + name + "_");
	}
	getApp().getRenderManager().setBlobParts(side, prefixes);
}

void BlobEditorState::save()
{
	const auto& cats = BlobParts::categories();
	for (int side = 0; side < 2; ++side)
	{
		const std::string p = SIDE_PREFIX[side];
		mConfig.setBool(p + "_blobby_oscillate", mRainbow[side]);
		mConfig.setBool(p + "_blobby_glow", mGlow[side] || mRainbow[side]);
		mConfig.setBool(p + "_blobby_aura", mAura[side]);
		mConfig.setBool(p + "_blobby_darkaura", mDarkAura[side]);
		mConfig.setBool(p + "_blobby_divineaura", mDivineAura[side]);
		{
			// (the rainbow keeps the colour underneath: it is back when the rainbow is off)
			const Color& c = mColors.at(mColor[side]);
			mConfig.setInteger(p + "_blobby_color_r", c.r);
			mConfig.setInteger(p + "_blobby_color_g", c.g);
			mConfig.setInteger(p + "_blobby_color_b", c.b);
		}
		for (unsigned c = 0; c < cats.size(); ++c)
			mConfig.setString(BlobParts::configKey(side, cats[c]), mOptions[c].at(mPart[side][c]));
	}
	mConfig.saveFile("config.xml");
}

std::string BlobEditorState::partLabel(const std::string& name) const
{
	if (name == BlobParts::NONE)
		return getIMGUI().getText(TextManager::BE_NONE);
	auto lang = PART_NAMES.find(getIMGUI().textMgr().getLang());
	if (lang != PART_NAMES.end())
	{
		auto it = lang->second.find(name);
		if (it != lang->second.end())
			return it->second;
	}
	return name;
}

void BlobEditorState::step_impl()
{
	IMGUI& g = getIMGUI();
	g.doCursor();
	ui::screenBackground(g, 0.5f);

	mSide = ui::tabBar(g, {g.getText(TextManager::ST_BLOB_LEFT), g.getText(TextManager::ST_BLOB_RIGHT)}, mSide);

	float y = FIRST_ROW;

	// colour
	const float time = float(SDL_GetTicks()) / 1000.0f;
	Color shown[2];
	for (int side = 0; side < 2; ++side)
	{
		const float ph = side ? 1.7f : 0.f;
		shown[side] = mRainbow[side]
			? Color(int((std::sin(time * 2 + ph) + 1.0) * 127),
			        int((std::sin(time * 4 + ph) + 1.0) * 127),
			        int((std::sin(time * 3 + ph) + 1.0) * 127))
			: mColors.at(mColor[side]);
	}
	ui::colorStepper(g, y, g.getText(TextManager::BE_COLOR), mColors.at(mColor[mSide]), std::string(),
	                 mColor[mSide], mColors.size());
	y += ROW_STEP;

	// parts
	for (unsigned c = 0; c < mOptions.size(); ++c)
	{
		int& sel = mPart[mSide][c];
		if (ui::stepper(g, y, g.getText(CATEGORY_LABEL[c]), partLabel(mOptions[c].at(sel)), sel, mOptions[c].size()))
			applyParts(mSide);
		y += ROW_STEP;
	}

	// glow: a reward of the story, on top of any colour (also a fixed one)
	if (mGlowUnlocked)
	{
		// the story unlocks the glow and the rainbow glow; the ng+ adds the
		// emperor's aura, the dark self its dark aura
		std::vector<std::string> names = {g.textMgr().translate("off"), g.getText(TextManager::BE_GLOW),
		                                  g.getText(TextManager::ST_RAINBOW)};
		const int auraIdx = mAuraUnlocked ? (int)names.size() : -1;
		if (mAuraUnlocked)
			names.push_back(g.textMgr().translate("emperor's aura"));
		const int darkIdx = mDarkUnlocked ? (int)names.size() : -1;
		if (mDarkUnlocked)
			names.push_back(g.textMgr().translate("dark aura"));
		// and the ng++ the divine aura
		const int divineIdx = mDivineUnlocked ? (int)names.size() : -1;
		if (mDivineUnlocked)
			names.push_back(g.textMgr().translate("divine aura"));
		int sel = mDivineAura[mSide] && divineIdx >= 0 ? divineIdx : mDarkAura[mSide] && darkIdx >= 0 ? darkIdx
		        : mAura[mSide] && auraIdx >= 0 ? auraIdx : mRainbow[mSide] ? 2 : mGlow[mSide] ? 1 : 0;
		ui::stepper(g, y, g.getText(TextManager::BE_GLOW), names[sel], sel, (int)names.size());
		mGlow[mSide] = sel == 1;
		mRainbow[mSide] = sel == 2;
		mAura[mSide] = sel == auraIdx;
		mDarkAura[mSide] = sel == darkIdx;
		mDivineAura[mSide] = sel == divineIdx;
	}
	else
	{
		ui::rowLabel(g, y, g.getText(TextManager::BE_GLOW) + " \xF0\x9F\x94\x92");
		g.doText(g.getNextId(), Vector2(ui::VALUE_CX, y + 17), g.getText(TextManager::BE_GLOW_LOCKED),
		         TF_ALIGN_CENTER | TF_SMALL_FONT);
	}

	// preview: both blobs, the edited one marked
	const float px[2] = {290.f, 510.f};
	const float py = 492.f;
	g.doOverlay(g.getNextId(), Vector2(px[mSide] - 50, py + 46), Vector2(px[mSide] + 50, py + 50), ui::ACCENT, 1.0f);
	for (int side = 0; side < 2; ++side)
		if (mDivineAura[side])
			DivineAura::back(g, Vector2(px[side], py), 1.f, time, shown[side], 1.f);
		else if (mDarkAura[side])
			DarkAura::back(g, Vector2(px[side], py), 1.f, time, shown[side], 1.f);
		else if (mAura[side])
			g.doGlow(g.getNextId(), Vector2(px[side], py + 10), 72.f + 8.f * std::sin(time * 4.f + side), Color(170, 12, 24), 0.7f);
		else if (mGlowUnlocked && (mGlow[side] || mRainbow[side]))
			g.doGlow(g.getNextId(), Vector2(px[side], py + 6), 66.f + 6.f * std::sin(time * 3.f + side),
			         Story::glowColor(shown[side]), 0.55f);
	g.doBlob(g.getNextId(), Vector2(px[0], py), mDarkAura[0] ? DarkAura::darkenBlob(shown[0], 1.f) : shown[0]);
	g.doBlob(g.getNextId(), Vector2(px[1], py), mDarkAura[1] ? DarkAura::darkenBlob(shown[1], 1.f) : shown[1]);
	for (int side = 0; side < 2; ++side)
		if (mDarkAura[side])
			DarkAura::front(g, Vector2(px[side], py), 1.f, time, shown[side], 1.f);
		else if (mDivineAura[side])
			DivineAura::front(g, Vector2(px[side], py), 1.f, time, shown[side], 1.f);
	for (int side = 0; side < 2; ++side)
		if (g.doClickArea(g.getNextId(), Vector2(px[side] - 50, py - 75), Vector2(px[side] + 50, py + 50)))
			mSide = side;

	if (ui::button(g, Vector2(400, 568), g.getText(TextManager::ST_BACK), false, 180) || is_exiting())
	{
		save();
		switchState(new SettingsState(SettingsState::TAB_GRAPHICS));
	}
}

const char* BlobEditorState::getStateName() const
{
	return "BlobEditorState";
}
