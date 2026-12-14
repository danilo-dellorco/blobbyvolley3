/*=============================================================================
Blobby Volley 3 - story mode screens (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "StoryState.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include <SDL.h>

#include "BlobParts.h"
#include "DarkAura.h"
#include "DivineAura.h"
#include "BlobbyApp.h"
#include "Endless.h"
#include "EndlessState.h"
#include "IMGUI.h"
#include "LocalGameState.h"
#include "RenderManager.h"
#include "SoundManager.h"
#include "TextManager.h"
#include "UiKit.h"
#include "UserConfig.h"

namespace
{
	const Color WON_COLOR(80, 200, 120);
	const Color LOCKED_COLOR(60, 60, 80);
	const Color OFFENSIVE(232, 86, 78), DEFENSIVE(60, 140, 230);

	std::string tr(IMGUI& g, const char* english)
	{
		return g.textMgr().translate(english);
	}

	std::string abilityIcon(Ability a)
	{
		return std::string("gfx/ability_") + Abilities::info(a).id + ".bmp";
	}

	/// a framed power icon
	void powerIcon(IMGUI& g, const Vector2& c, Ability a, float half)
	{
		g.doOverlay(g.getNextId(), c - Vector2(half + 3, half + 3), c + Vector2(half + 3, half + 3),
		            Abilities::info(a).offensive ? OFFENSIVE : DEFENSIVE, 0.9f);
		g.doOverlay(g.getNextId(), c - Vector2(half, half), c + Vector2(half, half), Color(10, 10, 24), 0.9f);
		g.doImage(g.getNextId(), c, abilityIcon(a), Vector2(2 * half, 2 * half));
	}

	/// threat level: ten pips, green to red
	void threatPips(IMGUI& g, const Vector2& left, int level, float size = 9.f)
	{
		for (int i = 0; i < 10; ++i)
		{
			const Vector2 p = left + Vector2(i * (size + 4), 0);
			const float k = i / 9.f;
			const Color on(int(80 + 175 * k), int(210 - 150 * k), 70);
			g.doOverlay(g.getNextId(), p, p + Vector2(size, size), i < level ? on : Color(40, 40, 56), i < level ? 1.f : 0.8f);
		}
	}

	/// greedy word wrap with the proportional font
	std::vector<std::string> wrap(const std::string& text, unsigned flags, int width)
	{
		std::vector<std::string> lines;
		std::string line, word;
		auto flush = [&]() {
			if (word.empty())
				return;
			const std::string test = line.empty() ? word : line + " " + word;
			if (!line.empty() && RenderManager::textWidth(test, flags) > width)
			{
				lines.push_back(line);
				line = word;
			}
			else
				line = test;
			word.clear();
		};
		for (char c : text)
		{
			if (c == ' ')
				flush();
			else
				word += c;
		}
		flush();
		if (!line.empty())
			lines.push_back(line);
		return lines;
	}

	/// the first \p count characters (code points) of \p text
	std::string utf8Prefix(const std::string& text, int count)
	{
		std::size_t i = 0;
		while (i < text.size() && count > 0)
		{
			++i;
			while (i < text.size() && (text[i] & 0xc0) == 0x80)
				++i;
			--count;
		}
		return text.substr(0, i);
	}

	int utf8Length(const std::string& text)
	{
		return TextManager::getUTF8Length(text);
	}

	constexpr float CHARS_PER_SECOND = 48.f;
	/// a resume button sits a little higher: its score line goes under it,
	/// clear of the buttons at the bottom (y 530 ..)
	constexpr float RESUME_Y = 486.f;

	/// the dark self's stage shows in \p chapter (the ng+ final, the emperor beaten)
	bool darkStageOpen(int chapter)
	{
		return Story::ngPlus() && Story::chapters().at(chapter).final && Story::darkSelfUnlocked();
	}

	/// "sets 1 : 0  -  7 : 4" of a suspended match
	std::string suspendedLine(IMGUI& g, const Story::Suspended& s)
	{
		return g.textMgr().translate("sets") + " " + std::to_string(s.sets[0]) + " : " + std::to_string(s.sets[1]) +
		       "   -   " + std::to_string(s.score[0]) + " : " + std::to_string(s.score[1]);
	}
}

// ---------------------------------------------------------------------------
//  the map
// ---------------------------------------------------------------------------

StoryState::StoryState(int chapter, bool revealFinal)
	: mRevealFinal(revealFinal && Story::finalVisible())
{
	if (Story::ngPlusPlus())
		Story::refreshHeroLook();
	const int done = Story::progress();
	const int n = (int)Story::matches().size();
	mSelected = std::min(done, n - 1);
	mChapter = chapter >= 0 ? chapter : Story::chapterOf(mSelected);
	// the final's tab appears a moment after the map: until then the chapter before it
	if (mRevealFinal)
	{
		mRevealStart = SDL_GetTicks();
		mChapter = Story::finalChapter() - 1;
		mSelected = Story::chapters().at(mChapter).first + Story::chapters().at(mChapter).count - 1;
		return;
	}
	if (mChapter == Story::finalChapter() && !Story::finalVisible())
		mChapter = Story::finalChapter() - 1;
	// a chapter chosen explicitly: its first playable match
	const Story::Chapter& c = Story::chapters().at(mChapter);
	if (Story::chapterOf(mSelected) != mChapter && c.first <= done)
		mSelected = std::min(done, c.first + c.count - 1);
	// (the match index after the last: the dark self's stage)
	if (darkStageOpen(mChapter))
		mSelected = n;
}

void StoryState::step_impl()
{
	IMGUI& g = getIMGUI();
	ui::screenBackground(g, 0.6f);

	const auto& matches = Story::matches();
	const auto& chapters = Story::chapters();
	const int done = Story::progress();
	const int total = (int)matches.size();

	// the final's tab: hidden (the story looks like four chapters) until the
	// boss before it is beaten; right after its cinematic it appears here
	const unsigned now = SDL_GetTicks();
	const float revealT = mRevealFinal ? (now - mRevealStart) / 1000.f : 1e6f;
	const bool finalShown = Story::finalVisible() && revealT >= 0.9f;
	if (mRevealFinal && finalShown && !mRevealShown)
	{
		mRevealShown = true;
		mChapter = Story::finalChapter();
		mSelected = chapters[mChapter].first;
		playSound("sounds/metal.wav", 0.9f);
		playSound("sounds/power.wav", 0.8f);
	}

	// chapter tabs: 1..4 and the final; not yet reached ones are locked
	std::vector<std::string> tabs;
	for (int i = 0; i < (int)chapters.size(); ++i)
	{
		if (chapters[i].final && !finalShown)
			continue;
		std::string label = chapters[i].final ? g.getText(TextManager::TR_FINAL) : std::to_string(i + 1);
		if (chapters[i].first > done)
			label += " \xF0\x9F\x94\x92";   // lock
		tabs.push_back(label);
	}
	const int tab = ui::tabBar(g, tabs, mChapter);
	if (tab != mChapter)
	{
		mChapter = tab;
		mConfirmReset = false;
		const Story::Chapter& c = chapters[mChapter];
		mSelected = c.first <= done ? std::min(done, c.first + c.count - 1) : c.first;
		if (mSelected < c.first)
			mSelected = c.first;
		if (darkStageOpen(mChapter))
			mSelected = total;
	}
	const Story::Chapter& chapter = chapters[mChapter];
	const bool chapterOpen = chapter.first <= done;

	// chapter heading
	const std::string heading = chapter.final ? g.getText(TextManager::TR_FINAL)
	                                          : g.getText(TextManager::TR_ROUND) + " " + std::to_string(mChapter + 1);
	const char* run = Story::ngPlusPlus() ? "ng++  -  " : Story::ngPlus() ? "ng+  -  " : "";
	g.doText(GEN_ID, Vector2(400, 70), run + heading + ": " + tr(g, chapter.title),
	         TF_ALIGN_CENTER | TF_HIGHLIGHT);

	// the opponents of the chapter
	float y = 110.f;
	const float rowH = chapter.final && chapter.count == 1 ? 120.f : 76.f;
	for (int i = chapter.first; i < chapter.first + chapter.count; ++i)
	{
		const Story::Match& m = matches[i];
		const bool won = i < done, reached = i <= done, next = i == done, selected = i == mSelected;
		const Color frame = won ? WON_COLOR : (next ? ui::ACCENT : LOCKED_COLOR);
		g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X1, y + rowH), Color(10, 10, 24), selected ? 0.9f : 0.7f);
		g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X0 + 6, y + rowH), frame, 1.f);
		if (selected && reached)
		{
			g.doOverlay(GEN_ID, Vector2(ui::ROW_X0 + 6, y), Vector2(ui::ROW_X1, y + 3), ui::ACCENT, 1.f);
			g.doOverlay(GEN_ID, Vector2(ui::ROW_X0 + 6, y + rowH - 3), Vector2(ui::ROW_X1, y + rowH), ui::ACCENT, 1.f);
		}

		const float x = ui::ROW_X0 + 22;
		if (reached)
		{
			std::string name = tr(g, m.name);
			if (Story::isBoss(i) && !chapter.final)
				name += " - " + g.getText(TextManager::TR_BOSS);
			g.doText(GEN_ID, Vector2(x, y + 8), name, next ? TF_HIGHLIGHT : TF_NORMAL);
			if (won)
				g.doText(GEN_ID, Vector2(x + RenderManager::textWidth(name) + 16, y + 14),
				         g.getText(TextManager::TR_WON), TF_SMALL_FONT | TF_HIGHLIGHT);
			g.doText(GEN_ID, Vector2(x, y + 38),
			         tr(g, m.title) + "  -  " + std::to_string(m.points) + " " + g.getText(TextManager::TR_POINTS) +
			         (m.sets > 0 ? ", " + tr(g, Story::bestOf(m.sets)) : ""),
			         TF_SMALL_FONT);
			threatPips(g, Vector2(x, y + 58), m.threat);

			// powers on the right (the ng+ emperor's own line already says so: no teaser there)
			if (m.powers.empty() && !Story::replay())
				g.doText(GEN_ID, Vector2(ui::ROW_X1 - 16, y + 30), g.getText(TextManager::TR_NO_POWERS) + "?", TF_SMALL_FONT | TF_ALIGN_RIGHT);
			const int np = (int)m.powers.size();
			for (int k = 0; k < np; ++k)
				powerIcon(g, Vector2(ui::ROW_X1 - 36 - (np - 1 - k) * 50, y + rowH / 2), m.powers[k], 20.f);
		}
		else
		{
			g.doText(GEN_ID, Vector2(x, y + 8), "???", TF_NORMAL);
			threatPips(g, Vector2(x, y + 58), m.threat);
		}

		if (reached && g.doClickArea(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X1, y + rowH)))
		{
			mSelected = i;
			mConfirmReset = false;
		}
		y += rowH + 8;
	}

	// the ng+ final: once the emperor is beaten, a stage after him (until then
	// not even its row shows): the dark self, faced in two ways (below)
	const bool darkStage = darkStageOpen(mChapter);
	const bool darkSelected = darkStage && mSelected == total;
	if (darkStage)
	{
		const Story::Match m = Story::darkSelfMatch();
		const bool beaten = Story::darkSelfBeaten();
		const Color frame = beaten ? WON_COLOR : Color(150, 90, 220);
		g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X1, y + rowH), Color(14, 6, 24), darkSelected ? 0.9f : 0.7f);
		g.doOverlay(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X0 + 6, y + rowH), frame, 1.f);
		if (darkSelected)
		{
			g.doOverlay(GEN_ID, Vector2(ui::ROW_X0 + 6, y), Vector2(ui::ROW_X1, y + 3), ui::ACCENT, 1.f);
			g.doOverlay(GEN_ID, Vector2(ui::ROW_X0 + 6, y + rowH - 3), Vector2(ui::ROW_X1, y + rowH), ui::ACCENT, 1.f);
		}
		const float x = ui::ROW_X0 + 22;
		const std::string name = tr(g, m.name);
		g.doText(GEN_ID, Vector2(x, y + 8), name, beaten ? TF_NORMAL : TF_HIGHLIGHT);
		if (beaten)
			g.doText(GEN_ID, Vector2(x + RenderManager::textWidth(name) + 16, y + 14),
			         g.getText(TextManager::TR_WON), TF_SMALL_FONT | TF_HIGHLIGHT);
		// two lines: in one the text ran under the powers on the right
		g.doText(GEN_ID, Vector2(x, y + 38), tr(g, m.title), TF_SMALL_FONT);
		g.doText(GEN_ID, Vector2(x, y + 58),
		         std::to_string(m.points) + " " + g.getText(TextManager::TR_POINTS) + ", " + tr(g, Story::bestOf(m.sets)),
		         TF_SMALL_FONT);
		threatPips(g, Vector2(x, y + 84), m.threat);
		// the clone always, the other three drawn at random in the match
		powerIcon(g, Vector2(ui::ROW_X1 - 186, y + rowH / 2), Ability::NINJA, 20.f);
		for (int k = 0; k < 3; ++k)
			g.doText(GEN_ID, Vector2(ui::ROW_X1 - 136 + k * 50, y + rowH / 2 - 12), "?", TF_ALIGN_CENTER | TF_HIGHLIGHT);
		if (g.doClickArea(GEN_ID, Vector2(ui::ROW_X0, y), Vector2(ui::ROW_X1, y + rowH)))
		{
			mSelected = total;
			mConfirmReset = false;
		}
		y += rowH + 8;
	}

	if (chapter.final && chapterOpen && !Story::replay())
		g.doText(GEN_ID, Vector2(400, y + 20), g.getText(TextManager::TR_NO_POWERS) + "?", TF_ALIGN_CENTER | TF_SMALL_FONT);

	// the final has just appeared: a crimson flash over the tabs and a banner
	if (mRevealShown && revealT < 4.2f)
	{
		const float k = revealT - 0.9f;
		const float flash = std::max(0.f, 1.f - k);
		g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 50), Color(200, 20, 40), 0.7f * flash);
		const float in = std::min(1.f, k / 0.25f) * std::min(1.f, (4.2f - revealT) / 0.5f);
		const float pulse = 0.5f + 0.5f * std::sin(revealT * 9.f);
		g.doOverlay(GEN_ID, Vector2(0, 236), Vector2(800, 344), Color(8, 2, 6), 0.9f * in);
		g.doOverlay(GEN_ID, Vector2(0, 236), Vector2(800, 240), Color(200, 20, 40), in);
		g.doOverlay(GEN_ID, Vector2(0, 340), Vector2(800, 344), Color(200, 20, 40), in);
		g.doGlow(GEN_ID, Vector2(400, 276), 90.f + 20.f * pulse, Color(170, 12, 24), 0.5f * in);
		if (in > 0.1f)
		{
			g.doText(GEN_ID, Vector2(400, 256), tr(g, "final unlocked"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
			g.doText(GEN_ID, Vector2(400, 302), tr(g, "someone is waiting on the first beach"), TF_ALIGN_CENTER | TF_SMALL_FONT);
		}
	}

	// play / champion
	// "ng+ complete" only once the dark self is beaten by the own blobby (the
	// emperor's last stand does not count): finishing the ng+ list only unlocks it
	if (done >= total && (!Story::ngPlus() || Story::darkSelfBeaten()))
		g.doText(GEN_ID, Vector2(400, chapter.final && chapter.count > 1 ? 450 : 430),
		         Story::ngPlusPlus() ? tr(g, "ng++ complete") : Story::ngPlus() ? tr(g, "ng+ complete") : g.getText(TextManager::TR_CHAMPION),
		         TF_ALIGN_CENTER | TF_HIGHLIGHT);
	// the dark self's stage selected: with the own blobby, or (once it has
	// beaten the hero) as the transformed emperor, side by side
	if (darkSelected)
	{
		const bool beaten = Story::darkSelfBeaten();
		Story::Suspended sus;
		const bool resumeDark = Story::suspendedFor(Story::SUSPENDED_DARK_SELF, sus);
		const bool resumeLast = !resumeDark && Story::suspendedFor(Story::SUSPENDED_LAST_STAND, sus);
		if (resumeDark || resumeLast)
		{
			const std::string label = tr(g, "resume") + ": " + (resumeLast ? tr(g, "as the emperor") : tr(g, Story::DARK_SELF_NAME));
			if (ui::button(g, Vector2(400, RESUME_Y), label, true, 360))
			{
				switchState(resumeLast ? LocalGameState::lastStand(true) : LocalGameState::darkSelf(true));
				return;
			}
			g.doText(GEN_ID, Vector2(400, RESUME_Y + 28), suspendedLine(g, sus), TF_ALIGN_CENTER | TF_SMALL_FONT);
		}
		else
		{
			const bool emperorOpen = Story::lastStandUnlocked();
			const float pulse = 0.5f + 0.5f * std::sin(SDL_GetTicks() / 300.f);
			if (!beaten)
				g.doGlow(GEN_ID, Vector2(220, 494), 110.f + 10.f * pulse, Color(90, 70, 140), 0.35f);
			if (ui::button(g, Vector2(220, 494), tr(g, "with your blobby"), !beaten, 320))
			{
				switchState(LocalGameState::darkSelf());
				return;
			}
			if (ui::button(g, Vector2(580, 494), tr(g, "as the emperor"), !beaten && emperorOpen, 320, emperorOpen))
			{
				playSound("sounds/power.wav", 0.9f);
				switchState(LocalGameState::lastStand());
				return;
			}
		}
	}
	// a suspended match of the ng+: resumed at its score, without the talk
	Story::Suspended sus;
	const bool resume = chapterOpen && mSelected <= done && mSelected < total && Story::suspendedFor(mSelected, sus);
	if (resume)
	{
		if (ui::button(g, Vector2(400, RESUME_Y), tr(g, "resume") + ": " + tr(g, matches[mSelected].name), true, 360))
		{
			switchState(LocalGameState::resumeStory(mSelected));
			return;
		}
		g.doText(GEN_ID, Vector2(400, RESUME_Y + 28), suspendedLine(g, sus), TF_ALIGN_CENTER | TF_SMALL_FONT);
	}
	else if (chapterOpen && mSelected <= done && mSelected < total &&
	    ui::button(g, Vector2(400, 494), g.getText(TextManager::TR_PLAY) + ": " + tr(g, matches[mSelected].name), true, 320))
	{
		switchState(new StorySceneState(mSelected, StorySceneState::Kind::PRE));
		return;
	}

	// resetting the progress lives in Settings -> "..." (it is rarely wanted)
	// after the story, beside "back": the endless mode, and the new game plus
	// (the emperor offers it once; then this button switches the map between
	// the story and the ng+)
	const bool post = Story::completed();
	if (post && ui::button(g, Vector2(400, 556), tr(g, "endless"), false, 200))
	{
		switchState(new EndlessState());
		return;
	}
	// the runs in turn: the story, the ng+, and the ng++ once the good ending
	// is reached (the dark self beaten by the own blob)
	const Story::Mode next = Story::mode() == Story::Mode::STORY ? Story::Mode::PLUS
	                       : Story::mode() == Story::Mode::PLUS && Story::ngPlusPlusUnlocked() ? Story::Mode::PLUSPLUS
	                       : Story::Mode::STORY;
	const std::string nextLabel = next == Story::Mode::STORY ? g.getText(TextManager::MNU_LABEL_TOURNAMENT)
	                            : next == Story::Mode::PLUS ? std::string("ng+") : std::string("ng++");
	if (post && ui::button(g, Vector2(650, 556), nextLabel, false, 200))
	{
		if (next == Story::Mode::PLUS && !Story::ngPlusStarted())
			switchState(new StorySceneState(total - 1, StorySceneState::Kind::NGPLUS));
		else if (next == Story::Mode::PLUSPLUS && !Story::ngPlusPlusStarted())
			switchState(new StorySceneState(total - 1, StorySceneState::Kind::NGPLUSPLUS));
		else
		{
			Story::setMode(next);
			switchState(new StoryState());
		}
		return;
	}
	if (ui::button(g, Vector2(post ? 150 : 400, 556), g.getText(TextManager::ST_BACK), false, post ? 180 : 200) || is_exiting())
		switchState(new MainMenuState());
}

const char* StoryState::getStateName() const
{
	return "StoryState";
}

// ---------------------------------------------------------------------------
//  cutscenes
// ---------------------------------------------------------------------------

StorySceneState::StorySceneState(int match, Kind kind, bool transformed)
	: mMatch(match), mKind(kind), mTransformed(transformed)
{
	const Story::Match& m = Story::matches().at(mMatch);
	const int chapter = Story::chapterOf(mMatch);
	auto append = [this](const std::vector<Story::Line>& lines) { mLines.insert(mLines.end(), lines.begin(), lines.end()); };
	switch (mKind)
	{
		case Kind::PRE:
			// (the ng+ and the ng++ do not tell the story again)
			if (mMatch == 0 && !Story::replay())
				append(Story::prologue());
			if (Story::chapters().at(chapter).first == mMatch && !Story::replay())
				append(Story::chapters().at(chapter).intro);
			append(m.pre);
			break;
		case Kind::WIN:
			append(m.win);
			if (mMatch == (int)Story::matches().size() - 1)
				append(Story::ngPlusPlus() ? Story::ngPlusPlusEpilogue() : Story::ngPlus() ? Story::ngPlusEpilogue()
				                                                                         : Story::epilogue());
			break;
		case Kind::NGPLUS:
			append(Story::ngPlusIntro());
			break;
		case Kind::NGPLUSPLUS:
			append(Story::ngPlusPlusIntro());
			break;
		case Kind::LOSE:
			if (mTransformed && Story::isFinal(mMatch))
				append(Story::awakenedEmperorLose());
			else
				append(m.lose);
			break;
		case Kind::REVEAL:
			append(Story::finalRevealLines());
			break;
		case Kind::DARK_WIN:
			append(Story::darkSelfWin());
			break;
		case Kind::DARK_LOSE:
			append(Story::darkSelfLose());
			append(Story::lastStandOffer());
			break;
		case Kind::LAST_WIN:
			append(Story::lastStandWin());
			break;
		case Kind::LAST_LOSE:
			append(Story::lastStandLose());
			break;
	}
	if (dark())
		mDarkLook = Story::darkSelfMatch().look;
}

StorySceneState::~StorySceneState()
{
	// the configured background and the player's own right blob
	UserConfig config;
	config.loadFile("config.xml");
	RenderManager& rm = getApp().getRenderManager();
	rm.setBackground("backgrounds/" + config.getString("background"));
	rm.setBlobParts(RIGHT_PLAYER, BlobParts::fromConfig(config, RIGHT_PLAYER));
	rm.setBlobLook(RIGHT_PLAYER, 1.f, 1.f);
	rm.setBlobAura(RIGHT_PLAYER, 0.f, Color(0, 0, 0));
	rm.setBlobAura(LEFT_PLAYER, 0.f, Color(0, 0, 0));
	rm.setBlobAuraEyes(LEFT_PLAYER, DarkAura::EYES_BOTH);
	rm.setBlobLook(LEFT_PLAYER, 1.f, 1.f);
	rm.setBlobParts(LEFT_PLAYER, BlobParts::fromConfig(config, LEFT_PLAYER));
}

void StorySceneState::init()
{
	UserConfig config;
	config.loadFile("config.xml");
	mHeroColor = Color(config.getInteger("left_blobby_color_r"), config.getInteger("left_blobby_color_g"),
	                   config.getInteger("left_blobby_color_b"));
	mHeroName = config.getString("left_player_name");
	if (mHeroName.empty() || mHeroName == "Left Player")
		mHeroName = getIMGUI().getText(TextManager::TR_YOU);
	mChampionName = mHeroName;
	if (last())
	{
		// the emperor stands where the player was: transformed, a giant
		const Story::Look& e = Story::awakenedEmperorLook();
		mHeroColor = Color(e.r, e.g, e.b);
		mHeroName = getIMGUI().textMgr().translate("the emperor");
		getApp().getRenderManager().setBlobParts(LEFT_PLAYER, Story::parts(e, LEFT_PLAYER));
		getApp().getRenderManager().setBlobLook(LEFT_PLAYER, Abilities::GIANT_SCALE, 1.f);
	}

	if (dark())
	{
		getApp().getRenderManager().setBackground(std::string("backgrounds/") + Story::VOID_BACKGROUND);
		getApp().getRenderManager().setBlobLook(RIGHT_PLAYER, 1.f, 1.f);
	}
	else if (mTransformed && Story::isFinal(mMatch))
	{
		getApp().getRenderManager().setBackground(std::string("backgrounds/") + Story::AWAKENED_BACKGROUND);
		getApp().getRenderManager().setBlobLook(RIGHT_PLAYER, Abilities::GIANT_SCALE, 1.f);
	}
	else
	{
		getApp().getRenderManager().setBackground(std::string("backgrounds/") + Story::matches().at(mMatch).arena);
		// (the ng+ emperor keeps his own size: a friend's match, no transformation)
		getApp().getRenderManager().setBlobLook(RIGHT_PLAYER, 1.f, 1.f);
	}

	// the first one who appears on the right
	for (const auto& l : mLines)
	{
		if (l.who == Story::OPP || l.who == Story::PINA || l.who == Story::SHADOW || l.who == Story::EMPEROR)
		{
			setRight(l.who);
			break;
		}
	}
	if (mRight < 0)
		setRight(Story::OPP);
	mLineStart = mSceneStart = SDL_GetTicks();
	mProgress = Story::progress();   // (read once: the scene's darkness, not every frame)
	if (mLines.empty())
		finishDialogue();
	getInputMgr().suppressTouchUntilRelease();
}

const Story::Look& StorySceneState::lookOf(Story::Who who) const
{
	if (who == Story::PINA)
		return Story::pinaLook();
	// the reveal: the shadow out of the dark, angry eyes and fangs (what he becomes in the final)
	static const Story::Look darkShadow = {26, 8, 14, "angry", "none", "fangs", "none", "none"};
	if (who == Story::SHADOW)
		return mDark ? darkShadow : Story::shadowLook();
	if (who == Story::EMPEROR)
		return Story::baseMatches().back().look;   // the ng+ emperor: his own red, a giant
	if (who == Story::CHAMPION)
		return mDarkLook;   // the player's own blob (the dark self looks just like it)
	if (who == Story::OPP && dark())
		return mDarkLook;
	if (who == Story::OPP && mTransformed && Story::isFinal(mMatch))
		return Story::awakenedEmperorLook();
	return Story::matches().at(mMatch).look;
}

void StorySceneState::setRight(Story::Who who)
{
	if (mRight == (int)who)
		return;
	mRight = (int)who;
	getApp().getRenderManager().setBlobParts(RIGHT_PLAYER, Story::parts(lookOf(who), RIGHT_PLAYER));
}

std::string StorySceneState::speakerName(Story::Who who) const
{
	IMGUI& g = getIMGUI();
	switch (who)
	{
		case Story::HERO:   return mHeroName;
		case Story::OPP:    return g.textMgr().translate(dark() ? Story::DARK_SELF_NAME : Story::matches().at(mMatch).name);
		case Story::EMPEROR: return g.textMgr().translate("the emperor");
		case Story::CHAMPION: return mChampionName;
		case Story::PINA:   return g.textMgr().translate(Story::pinaName());
		case Story::SHADOW: return "???";
		default:            return std::string();
	}
}

void StorySceneState::nextLine()
{
	++mLine;
	mLineComplete = false;
	mLineStart = SDL_GetTicks();
	if (mLine >= (int)mLines.size())
	{
		finishDialogue();
		return;
	}
	const Story::Who who = mLines[mLine].who;
	if (who == Story::GROW)
	{
		// the emperor grows: a deep blow, the ground shakes
		mEventStart = std::max(1u, (unsigned)SDL_GetTicks());
		playSound("sounds/power.wav", 0.8f);
		playSound("sounds/block.wav", 0.7f);
		return;
	}
	if (who == Story::MERGE || who == Story::DISSOLVE || who == Story::FALL || who == Story::FADE)
	{
		mEventStart = std::max(1u, (unsigned)SDL_GetTicks());
		playSound(who == Story::DISSOLVE || who == Story::FADE ? "sounds/save.wav" : "sounds/power.wav", 0.9f);
		return;
	}
	// the emperor storms onto the beach after the dark self took the hero
	if (who == Story::EMPEROR && mKind == Kind::DARK_LOSE && !mEnterStart)
	{
		mEnterStart = std::max(1u, (unsigned)SDL_GetTicks());
		playSound("sounds/metal.wav", 0.9f);
	}
	if (who == Story::GLITCH)
	{
		// the broadcast breaks up: a crackle, then silence (music())
		mGlitchBeeps = 0;
		playSound("sounds/metal.wav", 0.45f);
		return;
	}
	if (mLine > 0 && mLines[mLine - 1].who == Story::GLITCH)
	{
		// out of the dark: the giant shadow, a bolt, a heavy blow
		mDark = true;
		mDarkStart = SDL_GetTicks();
		mRight = -1;   // the shadow's look changes with the dark
		getApp().getRenderManager().setBlobLook(RIGHT_PLAYER, Abilities::GIANT_SCALE, 1.f);
		mStorm.strike(mDarkStart, 570.f);
		playSound("sounds/metal.wav", 1.f);
		playSound("sounds/power.wav", 0.9f);
	}
	if (who == Story::OPP || who == Story::PINA || who == Story::SHADOW || who == Story::EMPEROR || who == Story::CHAMPION)
		setRight(who);
	playSound(SoundManager::CHAT, 0.25f);
}

float StorySceneState::eventLength() const
{
	if (mLine >= (int)mLines.size())
		return 0.f;
	const Story::Who who = mLines[mLine].who;
	return who == Story::GROW ? 1.6f : who == Story::MERGE ? 3.2f
	     : who == Story::DISSOLVE || who == Story::FALL || who == Story::FADE ? 3.f : 0.f;
}

void StorySceneState::finishDialogue()
{
	mGrown = true;   // (a skipped scene: the emperor is a giant all the same)
	mLine = (int)mLines.size();
	switch (mKind)
	{
		case Kind::PRE:
			mPhase = Phase::VERSUS;
			setRight(Story::OPP);
			if (Story::isBoss(mMatch))
				playSound("sounds/power.wav", 0.7f);
			break;
		case Kind::WIN:
			// the emperor of the ng+ beaten: the hero's pride wakes the dark self
			if (Story::ngPlus() && Story::isFinal(mMatch) && !Story::darkSelfBeaten())
			{
				switchState(LocalGameState::darkSelf());
				break;
			}
			// the last boss before the final: the emperor breaks in (once)
			if (Story::revealDue(mMatch))
				switchState(new StorySceneState(mMatch, Kind::REVEAL));
			else
				switchState(new StoryState());
			break;
		case Kind::REVEAL:
			Story::setRevealed();
			switchState(new StoryState(Story::finalChapter(), true));
			break;
		case Kind::DARK_WIN:
		case Kind::LAST_WIN:
			switchState(new StoryState(Story::finalChapter()));
			break;
		case Kind::LAST_LOSE:
			mPhase = Phase::CHOICE;
			break;
		case Kind::DARK_LOSE:
			mPhase = Phase::CHOICE;
			mGrown = true;
			setRight(Story::EMPEROR);   // (a skipped scene: he is there all the same)
			if (!mEnterStart)
				mEnterStart = 1;
			mMerged = true;
			break;
		case Kind::LOSE:
		case Kind::NGPLUS:   // the offer is made: start it, or not
		case Kind::NGPLUSPLUS:
			mPhase = Phase::CHOICE;
			setRight(Story::OPP);
			break;
	}
}

void StorySceneState::drawStage(float t)
{
	IMGUI& g = getIMGUI();
	const Story::Who who = mLine < (int)mLines.size() ? mLines[mLine].who : Story::NARRATOR;
	if (who == Story::CARD)
		return;
	// a soft floor under the blobs
	g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.25f);
	// the reveal after the glitch: the station in the dark, lightning, a crimson glow from below
	const float darkK = mDark ? std::min(1.f, (SDL_GetTicks() - mDarkStart) / 1200.f) : 0.f;
	if (mDark)
	{
		g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(4, 0, 4), 0.72f);
		g.doOverlay(GEN_ID, Vector2(0, 380), Vector2(800, 600), Color(110, 6, 20), 0.25f + 0.1f * std::sin(t * 2.f));
		mStorm.step(SDL_GetTicks(), true);
		mStorm.draw(getApp().getRenderManager(), SDL_GetTicks(), &g);
	}
	// after the transformation the storm goes on over the dark beach
	if (mTransformed && Story::isFinal(mMatch))
	{
		mStorm.step(SDL_GetTicks(), true);
		mStorm.draw(getApp().getRenderManager(), SDL_GetTicks(), &g);
	}
	// the one who speaks hops, the other one breathes
	auto hop = [&](bool speaking, float phase) {
		return speaking ? -std::fabs(std::sin(t * 7.f + phase)) * 14.f : std::sin(t * 2.f + phase) * 2.f;
	};
	const Vector2 left(230, 318 + hop(who == Story::HERO, 0.f));
	// the shadow rises out of the ground in the reveal
	const float rise = mDark ? 260.f * (1.f - darkK) * (1.f - darkK) : 0.f;
	const Vector2 right(570, 318 + rise + hop(who != Story::HERO && who != Story::NARRATOR, 1.3f));
	const Story::Look& look = lookOf((Story::Who)std::max(mRight, 0));
	g.doOverlay(GEN_ID, Vector2(180, 360), Vector2(280, 368), Color(0, 0, 0), 0.35f);
	g.doOverlay(GEN_ID, Vector2(520, 360), Vector2(620, 368), Color(0, 0, 0), 0.35f);
	RenderManager& rm = getApp().getRenderManager();
	const float since = mEventStart ? (SDL_GetTicks() - mEventStart) / 1000.f : 0.f;
	auto smoothK = [](float x) { x = std::max(0.f, std::min(1.f, x)); return x * x * (3 - 2 * x); };


	// the last stand: the emperor on the left (a giant, transformed); won, he
	// turns back while the dark self falls apart; lost, he sinks into the dark
	Vector2 heroAt = left;
	float heroSize = 1.f;
	if (last())
	{
		heroSize = Abilities::GIANT_SCALE;
		const float ep = who == Story::DISSOLVE || who == Story::FALL ? std::min(1.f, since / 3.f) : 0.f;
		if (mKind == Kind::LAST_WIN && (who == Story::DISSOLVE || mDissolved))
		{
			const float k = mDissolved ? 1.f : smoothK((ep - 0.3f) / 0.6f);
			heroSize = Abilities::GIANT_SCALE + (1.f - Abilities::GIANT_SCALE) * k;
			const Story::Look& e = Story::awakenedEmperorLook();
			const Story::Look& o = Story::baseMatches().back().look;
			mHeroColor = Color(int(e.r + (o.r - e.r) * k), int(e.g + (o.g - e.g) * k), int(e.b + (o.b - e.b) * k));
			if (k > 0.5f && !mFallen)
				rm.setBlobParts(LEFT_PLAYER, Story::parts(o, LEFT_PLAYER));   // his own face again
		}
		if (mKind == Kind::LAST_LOSE && (who == Story::FALL || mFallen))
		{
			const float k = mFallen ? 1.f : smoothK(ep / 0.9f);
			heroSize = Abilities::GIANT_SCALE * (1.f - 0.85f * k);
			heroAt.y += 40.f * k;
			g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(4, 0, 6), 0.75f * k);
		}
		rm.setBlobLook(LEFT_PLAYER, heroSize, 1.f);
	}
	// the emperor storms in from the right (after the dark self took the hero)
	Vector2 rightAt = right;
	if (mKind == Kind::DARK_LOSE && mRight == Story::EMPEROR)
	{
		const float k = mEnterStart > 1 ? smoothK((SDL_GetTicks() - mEnterStart) / 700.f) : 1.f;
		rightAt.x = 900.f + (right.x - 900.f) * k;
		rightAt.y -= std::fabs(std::sin(t * 9.f)) * 10.f * (1.f - k);
		rm.setBlobLook(RIGHT_PLAYER, Abilities::GIANT_SCALE, 1.f);
		if (who == Story::EMPEROR && mLine < (int)mLines.size() && std::string(mLines[mLine].text) == "nooooooo!")
			g.doGlow(GEN_ID, rightAt, 90.f + 10.f * std::sin(t * 20.f), Color(255, 40, 30), 0.45f);
	}

	// the merge: the dark self leaps into the hero; who won decides who is left
	const bool merging = who == Story::MERGE;
	const float mp = merging ? std::min(1.f, since / 3.2f) : 0.f;
	Vector2 darkAt = rightAt;
	float darkSize = 1.f;
	float darkStrength = 1.f;
	if (mKind == Kind::LAST_WIN && (who == Story::DISSOLVE || mDissolved))
	{
		// the darkness tears apart and leaves the blob it took: for a moment
		// the champion again, then it fades into light (FADE)
		const float k = mDissolved ? 1.f : smoothK(std::min(1.f, since / 3.f) / 0.7f);
		darkStrength = 1.f - k;
		if (who == Story::FADE)
		{
			const float f = smoothK(std::min(1.f, since / 3.f));
			darkSize = std::max(0.05f, 1.f - 0.95f * f);
			darkAt.y -= 60.f * f;
			for (int i = 0; i < 10; ++i)
			{
				const float ph = std::fmod(since * 0.7f + i * 0.1f, 1.f);
				g.doGlow(GEN_ID, right + Vector2(std::sin(i * 2.1f) * 34.f, -ph * 170.f), 6.f + 5.f * (1.f - ph),
				         Color(255, 245, 210), (1.f - ph) * f);
			}
		}
		if (mDissolved && !mFaded)
			g.doGlow(GEN_ID, darkAt, (64.f + 5.f * std::sin(t * 2.f)) * darkSize, Color(255, 240, 200), 0.35f);
		for (int i = 0; i < 8 && !mDissolved; ++i)
		{
			const float ph = std::fmod(since * 0.9f + i * 0.125f, 1.f);
			g.doSprite(g.getNextId(), right + Vector2(std::sin(i * 2.4f) * 40.f, -ph * 140.f), "gfx/fx_puff.bmp",
			           30.f + 30.f * ph, ph * 180.f, Color(20, 16, 28), 0.6f * (1.f - ph) * k);
		}
	}
	if (merging)
	{
		const float k = smoothK((mp - 0.1f) / 0.6f);
		darkAt = right + (left - right).scale(k);
		darkAt.y -= std::sin(k * 3.14159f) * 120.f;
		darkSize = 1.f - 0.6f * smoothK((mp - 0.55f) / 0.2f);
	}
	const bool heroDark = mKind == Kind::DARK_LOSE && (mMerged || (merging && mp > 0.72f));
	// the ng++ mirror: the dark self in its smoke once more; after its loss the
	// last veil burns into light (from the narrator's line of its win on)
	const bool mirror = Story::isMirror(mMatch) && (mKind == Kind::PRE || mKind == Kind::WIN || mKind == Kind::LOSE);
	bool mirrorLight = false;
	if (mirror && mKind == Kind::WIN)
		for (int i = 0; i <= mLine && i < (int)mLines.size(); ++i)
			mirrorLight = mirrorLight || mLines[i].who == Story::NARRATOR;
	if (mirror && mKind == Kind::WIN && !mirrorLight)
		darkStrength = 0.45f;   // already beaten: thin
	const bool darkRight = mKind == Kind::LAST_WIN ? !mFaded && (darkStrength > 0.01f || who == Story::DISSOLVE)
	                     : mirror ? mRight == Story::OPP && !mirrorLight
	                     : dark() && mRight == Story::OPP && !mMerged && !(merging && mp > 0.72f);
	// (then the dark self is gone: it was the champion's last veil)
	const bool mirrorGone = mirrorLight && mRight == Story::OPP;
	// the ng++ champion still carries the dark: what is left of it after the
	// wins so far (the offer: all of it); a win shows the piece it took away
	// as a flash of light
	const bool ppHero = !dark() && !last() && (Story::ngPlusPlus() || mKind == Kind::NGPLUSPLUS);
	Story::Darkness hd;
	if (ppHero)
		hd = Story::heroDarkness(mKind == Kind::NGPLUSPLUS ? 0 : mProgress);
	const int heroEyes = heroDark ? DarkAura::EYES_BOTH
	                   : (hd.eye[0] ? DarkAura::EYE_LEFT : 0) | (hd.eye[1] ? DarkAura::EYE_RIGHT : 0);
	const float heroAura = heroDark ? 1.f : hd.smoke;
	// the dark burnt into light: the divine aura from the mirror's defeat on
	const bool heroDivine = ppHero && Story::ngPlusPlus() && mProgress > Story::PP_DARK_SELF &&
	                        !(mirror && mKind == Kind::WIN && !mirrorLight);
	// before that, the light under what is left of the dark (it shrinks onto the blob)
	const float heroLight = heroDivine ? 1.f : ppHero && !heroDark ? Story::heroLight(hd) : 0.f;
	if (ppHero && mKind == Kind::WIN)
	{
		const float since = (SDL_GetTicks() - mSceneStart) / 1000.f;
		if (since < 2.5f)
			g.doGlow(GEN_ID, heroAt, 60.f + 50.f * since, Color(245, 250, 255), 0.6f * (1.f - since / 2.5f));
	}
	// the champion freed: its own blob, its own eyes
	const bool championShown = mKind == Kind::LAST_WIN && mDissolved && !mFaded;
	const Color heroLook = mHeroColor;
	// its own eyes give way to the eyes of black fire (RenderManagerSDL::drawBlobParts)
	rm.setBlobAura(RIGHT_PLAYER, darkRight ? darkStrength : 0.f, Color(look.r, look.g, look.b));
	rm.setBlobAura(LEFT_PLAYER, heroAura, heroLook);
	rm.setBlobAuraEyes(LEFT_PLAYER, heroEyes);
	if (heroLight > 0.01f)
		DivineAura::back(g, heroAt, heroSize, t, heroLook, heroLight);
	if (heroAura > 0.01f)
		DarkAura::back(g, heroAt, heroSize, t, heroLook, heroAura);
	if (darkRight)
	{
		rm.setBlobLook(RIGHT_PLAYER, darkSize, 1.f);
		DarkAura::back(g, darkAt, darkSize, t, Color(look.r, look.g, look.b), darkStrength);
	}
	if (championShown)
		rm.setBlobLook(RIGHT_PLAYER, darkSize, 1.f);
	if (!mFallen)
		g.doBlob(GEN_ID, heroAt, heroAura > 0.01f ? DarkAura::darkenBlob(mHeroColor, heroAura) : mHeroColor, LEFT_PLAYER);
	if (last() && !mDissolved && !mFallen)
		g.doGlow(GEN_ID, heroAt, 90.f + 8.f * std::sin(t * 4.f), Color(170, 12, 24), 0.45f);   // his dark fire
	if (mFallen)
		g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(4, 0, 6), 0.75f);
	if ((!dark() && !mirrorGone) || darkRight || championShown || (mKind == Kind::DARK_LOSE && mRight == Story::EMPEROR))
		g.doBlob(GEN_ID, darkRight || championShown ? darkAt : rightAt,
		         darkRight ? DarkAura::darkenBlob(Color(look.r, look.g, look.b), darkStrength) : Color(look.r, look.g, look.b),
		         RIGHT_PLAYER);
	if (darkRight)
		DarkAura::front(g, darkAt, darkSize, t, Color(look.r, look.g, look.b), darkStrength);
	if (heroAura > 0.01f)
		DarkAura::front(g, heroAt, heroSize, t, heroLook, heroAura, heroEyes);
	if (heroLight > 0.01f)
		DivineAura::front(g, heroAt, heroSize, t, heroLook, heroLight);
	if (merging && mp > 0.7f)
	{
		// the moment they become one: light (it goes home) or darkness (it takes him)
		const float flash = std::max(0.f, 1.f - (mp - 0.7f) / 0.3f);
		if (mKind == Kind::DARK_WIN)
		{
			g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(240, 236, 255), 0.75f * flash);
			g.doGlow(GEN_ID, left, 60.f + 160.f * (1.f - flash), Color(255, 245, 220), 0.7f * flash);
		}
		else
			g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(6, 2, 10), 0.85f * flash);
	}
	if (mMerged && mKind == Kind::DARK_WIN)
		g.doGlow(GEN_ID, left, 66.f + 6.f * std::sin(t * 2.f), Color(255, 240, 200), 0.25f);
	if (mRight == Story::SHADOW && mDark)
	{
		// the emperor out of the dark: huge, a pulsing crimson aura
		g.doGlow(GEN_ID, right, 130 + 14 * std::sin(t * 3.f), Color(170, 12, 24), 0.7f * darkK);
	}
	else if (mRight == Story::SHADOW)
	{
		// the emperor hides in the dark
		g.doGlow(GEN_ID, right, 70 + 6 * std::sin(t * 3.f), Color(90, 20, 40), 0.6f);
	}
	else if (darkRight)
	{
		// the dark self in its dark smoke (drawn around its blob above)
	}
	else if (mRight == Story::EMPEROR)
		g.doGlow(GEN_ID, right, 78 + 8 * std::sin(t * 4.f), Color(170, 12, 24), 0.6f);
	else if (mTransformed && Story::isFinal(mMatch) && mRight == Story::OPP)
	{
		// the awakened emperor dark aura
		g.doGlow(GEN_ID, right, 78 + 8 * std::sin(t * 4.f), Color(170, 12, 24), 0.6f);
	}
}

void StorySceneState::drawDialogue(float t)
{
	IMGUI& g = getIMGUI();
	const Story::Line& line = mLines[mLine];
	if (line.who == Story::GLITCH || line.who == Story::GROW || line.who == Story::MERGE || line.who == Story::DISSOLVE ||
	    line.who == Story::FALL || line.who == Story::FADE)
		return;   // drawGlitch, drawStage
	const std::string text = g.textMgr().translate(line.text);
	const int shown = mLineComplete ? 1 << 20 : int((SDL_GetTicks() - mLineStart) / 1000.f * CHARS_PER_SECOND);
	if (shown >= utf8Length(text))
		mLineComplete = true;

	if (line.who == Story::CARD)
	{
		// big title card
		g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(6, 6, 16), 0.85f);
		g.doOverlay(GEN_ID, Vector2(120, 250), Vector2(680, 254), ui::ACCENT, 1.f);
		g.doOverlay(GEN_ID, Vector2(120, 346), Vector2(680, 350), ui::ACCENT, 1.f);
		const auto parts = wrap(text, TF_NORMAL, 600);
		float y = 300.f - parts.size() * 16.f;
		for (const auto& p : parts)
		{
			g.doText(GEN_ID, Vector2(400, y), p, TF_ALIGN_CENTER | TF_HIGHLIGHT);
			y += 32.f;
		}
		mLineComplete = true;
		return;
	}

	// the box: normal font if it fits in 4 lines, small font otherwise
	const bool narrator = line.who == Story::NARRATOR;
	unsigned flags = TF_NORMAL;
	std::vector<std::string> lines = wrap(text, flags, 700);
	if (lines.size() > 4)
	{
		flags = TF_SMALL_FONT;
		lines = wrap(text, flags, 700);
	}
	const float lineH = flags == TF_SMALL_FONT ? 18.f : 30.f;
	const float y0 = 400.f;
	g.doOverlay(GEN_ID, Vector2(30, y0), Vector2(770, 590), Color(8, 8, 20), 0.86f);
	const Color bar = line.who == Story::HERO || line.who == Story::CHAMPION ? ui::ACCENT
	                : line.who == Story::PINA ? Color(250, 170, 200)
	                : line.who == Story::SHADOW ? Color(150, 30, 60)
	                : narrator ? Color(150, 150, 170) : ui::PRIMARY;
	g.doOverlay(GEN_ID, Vector2(30, y0), Vector2(770, y0 + 4), bar, 1.f);

	float y = y0 + 16.f;
	if (!narrator)
	{
		const std::string name = speakerName(line.who);
		// name tag on the side of the speaker
		const bool right = line.who != Story::HERO;
		const float w = RenderManager::textWidth(name) + 28.f;
		const float x0 = right ? 770.f - w - 20.f : 50.f;
		g.doOverlay(GEN_ID, Vector2(x0, y0 - 34), Vector2(x0 + w, y0), bar, 0.95f);
		g.doText(GEN_ID, Vector2(x0 + 14, y0 - 30), name, TF_HIGHLIGHT);
	}
	else
		y += 8.f;

	// typewriter
	int left = shown;
	for (const auto& l : lines)
	{
		if (left <= 0)
			break;
		const int len = utf8Length(l);
		const std::string part = left >= len ? l : utf8Prefix(l, left);
		left -= len + 1;   // the space eaten by the wrap
		if (narrator)
			g.doText(GEN_ID, Vector2(400, y), part, flags | TF_ALIGN_CENTER);
		else
			g.doText(GEN_ID, Vector2(54, y), part, flags);
		y += lineH;
	}

	// "tap to continue" marker
	if (mLineComplete && std::fmod(t, 1.f) < 0.6f)
		g.doOverlay(GEN_ID, Vector2(744, 566), Vector2(756, 578), ui::ACCENT, 1.f);
}

void StorySceneState::drawVersus(float t)
{
	IMGUI& g = getIMGUI();
	const Story::Match& m = Story::matches().at(mMatch);
	const auto& ch = Story::chapters().at(Story::chapterOf(mMatch));
	g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(6, 6, 16), 0.55f);

	// which match
	std::string where = ch.final ? g.getText(TextManager::TR_FINAL)
	                             : g.getText(TextManager::TR_ROUND) + " " + std::to_string(Story::chapterOf(mMatch) + 1) +
	                               "  -  " + std::to_string(mMatch - ch.first + 1) + "/" + std::to_string(ch.count);
	if (Story::isBoss(mMatch) && !ch.final)
		where += "  -  " + g.getText(TextManager::TR_BOSS);
	g.doText(GEN_ID, Vector2(400, 20), where, TF_ALIGN_CENTER | TF_HIGHLIGHT);

	// the two blobs
	const float bob = std::sin(t * 3.f) * 4.f;
	g.doOverlay(GEN_ID, Vector2(30, 70), Vector2(330, 300), Color(10, 10, 24), 0.7f);
	g.doOverlay(GEN_ID, Vector2(470, 70), Vector2(770, 300), Color(10, 10, 24), 0.7f);
	g.doOverlay(GEN_ID, Vector2(470, 70), Vector2(770, 74), Story::isBoss(mMatch) ? ui::PRIMARY : ui::ACCENT, 1.f);
	g.doOverlay(GEN_ID, Vector2(30, 70), Vector2(330, 74), ui::ACCENT, 1.f);
	// the ng++: the dark the champion still carries, and the mirror's own
	RenderManager& rm = getApp().getRenderManager();
	Story::Darkness hd;
	if (Story::ngPlusPlus())
		hd = Story::heroDarkness(mProgress);
	const int heroEyes = (hd.eye[0] ? DarkAura::EYE_LEFT : 0) | (hd.eye[1] ? DarkAura::EYE_RIGHT : 0);
	const Vector2 heroAt(180, 160 + bob), oppAt(620, 160 - bob);
	const Color oppColor(m.look.r, m.look.g, m.look.b);
	const float oppDark = Story::isMirror(mMatch) ? 1.f : 0.f;
	rm.setBlobAura(LEFT_PLAYER, hd.smoke, mHeroColor);
	rm.setBlobAuraEyes(LEFT_PLAYER, heroEyes);
	rm.setBlobAura(RIGHT_PLAYER, oppDark, oppColor);
	const bool heroDivine = Story::ngPlusPlus() && mProgress > Story::PP_DARK_SELF;
	const float heroLight = heroDivine ? 1.f : Story::heroLight(hd);
	if (heroLight > 0.01f)
		DivineAura::back(g, heroAt, 1.f, t, mHeroColor, heroLight);
	if (hd.smoke > 0.01f)
		DarkAura::back(g, heroAt, 1.f, t, mHeroColor, hd.smoke);
	if (oppDark > 0.f)
		DarkAura::back(g, oppAt, 1.f, t, oppColor, oppDark);
	g.doBlob(GEN_ID, heroAt, hd.smoke > 0.01f ? DarkAura::darkenBlob(mHeroColor, hd.smoke) : mHeroColor, LEFT_PLAYER);
	g.doBlob(GEN_ID, oppAt, oppDark > 0.f ? DarkAura::darkenBlob(oppColor, oppDark) : oppColor, RIGHT_PLAYER);
	if (hd.smoke > 0.01f)
		DarkAura::front(g, heroAt, 1.f, t, mHeroColor, hd.smoke, heroEyes);
	if (heroLight > 0.01f)
		DivineAura::front(g, heroAt, 1.f, t, mHeroColor, heroLight);
	if (oppDark > 0.f)
		DarkAura::front(g, oppAt, 1.f, t, oppColor, oppDark);
	g.doText(GEN_ID, Vector2(180, 226), mHeroName, TF_ALIGN_CENTER | TF_HIGHLIGHT);
	g.doText(GEN_ID, Vector2(620, 226), g.textMgr().translate(m.name), TF_ALIGN_CENTER | TF_HIGHLIGHT);
	g.doText(GEN_ID, Vector2(620, 262), g.textMgr().translate(m.title), TF_ALIGN_CENTER | TF_SMALL_FONT);
	const float pulse = 1.f + 0.08f * std::sin(t * 6.f);
	g.doGlow(GEN_ID, Vector2(400, 180), 60 * pulse, Story::isBoss(mMatch) ? Color(255, 90, 40) : Color(255, 200, 60), 0.6f);
	g.doText(GEN_ID, Vector2(400, 168), "vs", TF_ALIGN_CENTER | TF_HIGHLIGHT);

	// powers, points, threat
	g.doOverlay(GEN_ID, Vector2(30, 316), Vector2(770, 480), Color(10, 10, 24), 0.7f);
	if (m.powers.empty())
	{
		// the ng+ emperor's own line already says so: no teaser here
		if (!Story::replay())
			g.doText(GEN_ID, Vector2(400, 340), g.getText(TextManager::TR_NO_POWERS) + "?", TF_ALIGN_CENTER | TF_HIGHLIGHT);
	}
	else
	{
		g.doText(GEN_ID, Vector2(400, 326), g.getText(TextManager::TR_POWERS), TF_ALIGN_CENTER | TF_SMALL_FONT);
		const int np = (int)m.powers.size();
		for (int k = 0; k < np; ++k)
			powerIcon(g, Vector2(400 + (k - (np - 1) / 2.f) * 74, 380), m.powers[k], 28.f);
	}
	g.doText(GEN_ID, Vector2(400, 424),
	         std::to_string(m.points) + " " + g.getText(TextManager::TR_POINTS) + (m.sets > 0 ? ", " + tr(g, Story::bestOf(m.sets)) : "") +
		         (m.decidingPoints > 0 ? ", " + tr(g, "deciding set") + " " + std::to_string(m.decidingPoints) : ""),
		         TF_ALIGN_CENTER | TF_SMALL_FONT);
	const std::string threat = g.getText(TextManager::TR_THREAT);
	const float tw = RenderManager::textWidth(threat, TF_SMALL_FONT);
	const float x0 = 400 - (tw + 12 + 130) / 2;
	g.doText(GEN_ID, Vector2(x0, 448), threat, TF_SMALL_FONT);
	threatPips(g, Vector2(x0 + tw + 12, 450), m.threat);

	if (ui::button(g, Vector2(540, 548), g.getText(TextManager::TR_PLAY), true, 280))
	{
		playSound(SoundManager::WHISTLE, 0.6f);
		switchState(new LocalGameState(mMatch));
		return;
	}
	if (ui::button(g, Vector2(220, 548), g.getText(TextManager::TR_MAP), false, 240) || is_exiting())
		switchState(new StoryState(Story::chapterOf(mMatch)));
}

void StorySceneState::drawChoice()
{
	IMGUI& g = getIMGUI();
	if (mKind == Kind::NGPLUS)
	{
		// the new game plus starts only here, on purpose
		if (ui::button(g, Vector2(540, 548), tr(g, "start ng+"), true, 260))
		{
			playSound("sounds/power.wav", 0.7f);
			Story::startNgPlus();
			switchState(new StoryState(0));
			return;
		}
	}
	else if (mKind == Kind::NGPLUSPLUS)
	{
		// the ng++ too, only on purpose
		if (ui::button(g, Vector2(540, 548), tr(g, "start ng++"), true, 260))
		{
			playSound("sounds/power.wav", 0.7f);
			Story::startNgPlusPlus();
			switchState(new StoryState(0));
			return;
		}
	}
	else if (mKind == Kind::DARK_LOSE && !mDeclined)
	{
		// the emperor's offer: his last stand, played by the player
		g.doText(GEN_ID, Vector2(400, 470), tr(g, "play as the transformed emperor?"), TF_ALIGN_CENTER | TF_HIGHLIGHT);
		if (ui::button(g, Vector2(540, 548), tr(g, "yes"), true, 260))
		{
			playSound("sounds/power.wav", 0.9f);
			switchState(LocalGameState::lastStand());
			return;
		}
		if (ui::button(g, Vector2(220, 548), tr(g, "no"), false, 240) || is_exiting())
			mDeclined = true;
		return;
	}
	else if (ui::button(g, Vector2(540, 548), g.getText(TextManager::TR_RETRY), true, 260))
	{
		switchState(mKind == Kind::LAST_LOSE ? LocalGameState::lastStand() : dark() ? LocalGameState::darkSelf()
		                                                                          : new LocalGameState(mMatch));
		return;
	}
	if (ui::button(g, Vector2(220, 548), g.getText(TextManager::TR_MAP), false, 240) || is_exiting())
		switchState(new StoryState(Story::chapterOf(mMatch)));
}

void StorySceneState::step_impl()
{
	IMGUI& g = getIMGUI();
	const float t = SDL_GetTicks() / 1000.f;
	g.doImage(GEN_ID, Vector2(400.0, 300.0), "background");

	if (mPhase == Phase::VERSUS)
	{
		drawVersus(t);
		return;
	}
	if (mPhase == Phase::CHOICE)
	{
		drawStage(t);
		drawChoice();
		return;
	}

	if (mLine >= (int)mLines.size())
		return;   // switching to the next state
	drawStage(t);
	drawDialogue(t);
	if (mPhase != Phase::DIALOGUE)
		return;

	// the events: no text, no tap, they go on by themselves
	if (eventLength() > 0.f)
	{
		const float since = (SDL_GetTicks() - mEventStart) / 1000.f;
		if (since >= eventLength())
		{
			if (mLines[mLine].who == Story::GROW)
				mGrown = true;
			else if (mLines[mLine].who == Story::DISSOLVE)
			{
				mDissolved = true;
				getApp().getRenderManager().setBackground(std::string("backgrounds/") + Story::FINAL_BACKGROUND);
			}
			else if (mLines[mLine].who == Story::FADE)
				mFaded = true;
			else if (mLines[mLine].who == Story::FALL)
			{
				mFallen = true;
				playSound("sounds/metal.wav", 1.f);
			}
			else
			{
				mMerged = true;
				// light again: the beach is the first beach once more
				if (mKind == Kind::DARK_WIN)
					getApp().getRenderManager().setBackground(std::string("backgrounds/") + Story::FINAL_BACKGROUND);
				playSound(mKind == Kind::DARK_WIN ? "sounds/save.wav" : "sounds/metal.wav", 0.9f);
			}
			nextLine();
		}
		return;
	}
	// the glitch: no text, no tap, it goes on by itself
	if (mLines[mLine].who == Story::GLITCH)
	{
		const float since = (SDL_GetTicks() - mLineStart) / 1000.f;
		drawGlitch(since);
		if (since >= 3.4f)
			nextLine();
		return;
	}

	// skip the whole scene
	if (ui::button(g, Vector2(706, 36), g.getText(TextManager::TR_SKIP), false, 150))
	{
		finishDialogue();
		return;
	}
	if (is_exiting())
	{
		if (mKind == Kind::REVEAL)
			finishDialogue();   // the final appears anyway
		else
			switchState(new StoryState(Story::chapterOf(mMatch)));
		return;
	}
	// tap anywhere below the skip button: complete the line, then the next one
	bool tap = g.doClickArea(GEN_ID, Vector2(0, 90), Vector2(800, 600));
#ifdef BLOBBY_CHEATS
	// test builds: BV_AUTOTAP reads the talks on its own (screenshots)
	if (std::getenv("BV_AUTOTAP") && SDL_GetTicks() - mLineStart > 1300)
	{
		mLineComplete = true;
		tap = true;
	}
#endif
	if (tap)
	{
		if (mLineComplete)
			nextLine();
		else
			mLineComplete = true;
	}
}

const char* StorySceneState::getStateName() const
{
	return "StorySceneState";
}

State::Music StorySceneState::music() const
{
	// the reveal: the music cuts out with the glitch, then the emperor's track
	if (mKind == Kind::REVEAL)
	{
		const bool glitch = mLine < (int)mLines.size() && mLines[mLine].who == Story::GLITCH;
		if (glitch || (mDark && SDL_GetTicks() - mDarkStart < 1500))
			return Music::SILENCE;
		return mDark ? Music::EMPEROR : Music::MENU;
	}
	if (mKind == Kind::DARK_WIN)
		return Music::TRIUMPH;
	if (mKind == Kind::LAST_WIN)
		return Music::MENU;   // a quiet ending
	// the dark self: the emperor's track, slowed down
	if (mKind == Kind::LAST_LOSE)
		return mFallen ? Music::SILENCE : Music::DARK;
	if (mKind == Kind::DARK_LOSE)
		return Music::DARK;
	// the ng++ mirror: the dark self's own track; its win is the light
	if (Story::isMirror(mMatch) && (mKind == Kind::PRE || mKind == Kind::LOSE))
		return mPhase == Phase::VERSUS || mKind == Kind::LOSE ? Music::DARK : Music::MENU;
	if (Story::isMirror(mMatch) && mKind == Kind::WIN)
		return Music::TRIUMPH;
	// the ng+ final, the ng++ emperor and pina: a match between friends (the menu track, faster)
	if (Story::replay() && Story::classicMatch(mMatch) && mKind != Kind::NGPLUS && mKind != Kind::NGPLUSPLUS)
	{
		if (mKind == Kind::WIN)
			return Music::TRIUMPH;
		return mPhase == Phase::VERSUS || mKind == Kind::LOSE ? Music::FRIEND : Music::MENU;
	}
	// the final: the triumph after a win (and the epilogue); after a loss the
	// battle goes on in the music
	if (Story::isFinal(mMatch) && !Story::ngPlusPlus())
	{
		if (mKind == Kind::WIN)
			return Music::TRIUMPH;
		if (mKind == Kind::LOSE)
			return Music::EMPEROR;
	}
	// the tense track starts with the versus card of a boss (the emperor's own)
	if (mPhase != Phase::VERSUS || !Story::isBoss(mMatch))
		return Music::MENU;
	return Story::isFinal(mMatch) && !Story::ngPlusPlus() ? Music::EMPEROR : Music::BOSS;
}

/* The broadcast breaks up: slices of the picture tear sideways in red and
   cyan, frames drop to black, the message of the free match decays letter
   by letter into "it is not over", static clicks, then darkness. */
void StorySceneState::drawGlitch(float since)
{
	IMGUI& g = getIMGUI();
	auto hash = [](unsigned n) {
		n = (n << 13) ^ n;
		return ((n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7fffffffu) / float(0x7fffffff);
	};
	const float k = std::min(1.f, since / 3.4f);
	const unsigned frame = SDL_GetTicks() / 45;   // new noise every 45 ms

	// torn slices
	const int slices = 5 + int(16 * k);
	for (int i = 0; i < slices; ++i)
	{
		const unsigned h = frame * 131u + i * 17u;
		const float y = 600.f * hash(h);
		const float hgt = 3.f + 36.f * hash(h + 1) * hash(h + 2);
		const float r = hash(h + 3);
		const Color c = r < 0.4f ? Color(255, 20, 60) : r < 0.75f ? Color(0, 240, 230) : Color(0, 0, 0);
		const float x = (hash(h + 4) - 0.5f) * 120.f * k;
		g.doOverlay(GEN_ID, Vector2(x, y), Vector2(800 + x, y + hgt), c, 0.2f + 0.55f * hash(h + 5));
	}
	// dropped frames, more and more
	if (hash(frame * 7u + 3u) < 0.08f + 0.35f * k)
		g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.92f);
	// the end: darkness
	if (since > 2.4f)
		g.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), std::min(1.f, (since - 2.4f) / 0.8f));

	// the message on every screen, decaying
	std::string msg = g.textMgr().translate("free match, everyone welcome");
	if (since > 2.1f)
		msg = g.textMgr().translate("it is not over.");
	else
	{
		const char* letters = "abcdefghijklmnopqrstuvwxyz";
		for (std::size_t i = 0; i < msg.size(); ++i)
			if ((msg[i] & 0x80) == 0 && msg[i] != ' ' && hash(frame * 53u + i) < 0.75f * k)
				msg[i] = letters[int(hash(frame * 29u + i * 3u) * 25.99f)];
	}
	const float jitter = (hash(frame * 11u) - 0.5f) * 14.f * k;
	const bool visible = since > 2.1f || hash(frame * 5u) >= 0.2f + 0.3f * k;
	if (visible)
	{
		g.doOverlay(GEN_ID, Vector2(120 + jitter, 270), Vector2(680 + jitter, 318), Color(0, 0, 0), 0.7f);
		g.doText(GEN_ID, Vector2(400 + jitter, 280), msg, TF_ALIGN_CENTER | TF_HIGHLIGHT);
	}

	// static: a click now and then
	const int beeps = int(since / 0.33f);
	while (mGlitchBeeps < beeps && since < 2.4f)
	{
		++mGlitchBeeps;
		playSound("sounds/block.wav", 0.12f + 0.2f * hash(mGlitchBeeps * 7u));
	}
}
