/*=============================================================================
Blobby Volley 3 - endless mode screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "EndlessState.h"

#include <cmath>
#include <vector>

#include <SDL.h>

#include "Abilities.h"
#include "BlobParts.h"
#include "BlobbyApp.h"
#include "Endless.h"
#include "IMGUI.h"
#include "LocalGameState.h"
#include "RenderManager.h"
#include "SoundManager.h"
#include "StoryState.h"
#include "TextManager.h"
#include "UiKit.h"
#include "UserConfig.h"

namespace
{
	const Color MENTOR_BAR(190, 20, 34);
	const Color OFFENSIVE(232, 86, 78), DEFENSIVE(60, 140, 230);

	/// greedy word wrap with the proportional font
	std::vector<std::string> wrap(const std::string& text, unsigned flags, int width)
	{
		std::vector<std::string> lines;
		std::string line;
		std::size_t pos = 0;
		while (pos <= text.size())
		{
			std::size_t end = text.find(' ', pos);
			if (end == std::string::npos)
				end = text.size();
			const std::string word = text.substr(pos, end - pos);
			pos = end + 1;
			if (word.empty())
				continue;
			const std::string test = line.empty() ? word : line + " " + word;
			if (!line.empty() && RenderManager::textWidth(test, flags) > width)
			{
				lines.push_back(line);
				line = word;
			}
			else
				line = test;
		}
		if (!line.empty())
			lines.push_back(line);
		return lines;
	}
}

EndlessState::EndlessState()
{
	// back from a match that was left before its end: the run is lost
	if (Endless::inMatch())
		Endless::finish(false);
}

EndlessState::~EndlessState()
{
	// the configured background and the player's own blobs
	UserConfig config;
	config.loadFile("config.xml");
	RenderManager& rm = getApp().getRenderManager();
	rm.setBackground("backgrounds/" + config.getString("background"));
	rm.setBlobParts(LEFT_PLAYER, BlobParts::fromConfig(config, LEFT_PLAYER));
	rm.setBlobParts(RIGHT_PLAYER, BlobParts::fromConfig(config, RIGHT_PLAYER));
}

void EndlessState::init()
{
	applyLooks();
	getInputMgr().suppressTouchUntilRelease();
}

void EndlessState::applyLooks()
{
	RenderManager& rm = getApp().getRenderManager();
	rm.setBlobParts(LEFT_PLAYER, Story::parts(Endless::mentorLook(), LEFT_PLAYER));
	const bool running = Endless::phase() == Endless::Phase::RUNNING;
	// his own beach, or the arena of the next rival
	rm.setBackground(std::string("backgrounds/") + (running ? Endless::opponent().arena : Story::FINAL_BACKGROUND));
	if (running)
		rm.setBlobParts(RIGHT_PLAYER, Story::parts(Endless::opponent().look, RIGHT_PLAYER));
}

void EndlessState::step_impl()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	const float t = SDL_GetTicks() / 1000.f;
	ui::screenBackground(g, 0.5f);

	const Endless::Phase phase = Endless::phase();
	const bool running = phase == Endless::Phase::RUNNING;
	const int wave = Endless::wave();
	const int record = Endless::record();

	// heading: the wave, the record
	std::string heading = tm.translate("endless");
	if (running)
		heading += "  -  " + tm.translate("wave") + " " + std::to_string(wave + 1);
	else if (phase == Endless::Phase::OVER)
		heading += "  -  " + tm.translate("run over");
	g.doText(GEN_ID, Vector2(400, 18), heading, TF_ALIGN_CENTER | TF_HIGHLIGHT);
	std::string sub = tm.translate("record") + ": " + std::to_string(record);
	if (phase == Endless::Phase::OVER)
		sub = tm.translate("waves won") + ": " + std::to_string(wave) + "   -   " + sub;
	const bool best = Endless::newRecord() && phase != Endless::Phase::IDLE;
	if (best)
		sub += "   -   " + tm.translate("new record!");
	g.doText(GEN_ID, Vector2(400, 52), sub, TF_ALIGN_CENTER | TF_SMALL_FONT | (best ? TF_HIGHLIGHT : 0));

	// the emperor on the left (alone in the middle without a rival), the rival on the right
	const Story::Look& mentor = Endless::mentorLook();
	const float mx = running ? 180.f : 400.f;
	const float hop = -std::fabs(std::sin(t * 7.f)) * 10.f;
	g.doOverlay(GEN_ID, Vector2(mx - 150, 84), Vector2(mx + 150, 290), Color(10, 10, 24), 0.7f);
	g.doOverlay(GEN_ID, Vector2(mx - 150, 84), Vector2(mx + 150, 88), MENTOR_BAR, 1.f);
	g.doBlob(GEN_ID, Vector2(mx, 170 + hop), Color(mentor.r, mentor.g, mentor.b), LEFT_PLAYER);
	g.doText(GEN_ID, Vector2(mx, 236), tm.translate(Endless::mentorName()), TF_ALIGN_CENTER | TF_HIGHLIGHT);
	if (running)
	{
		const Story::Match& m = Endless::opponent();
		g.doOverlay(GEN_ID, Vector2(470, 84), Vector2(770, 290), Color(10, 10, 24), 0.7f);
		g.doOverlay(GEN_ID, Vector2(470, 84), Vector2(770, 88), ui::ACCENT, 1.f);
		g.doBlob(GEN_ID, Vector2(620, 170 + std::sin(t * 3.f) * 4.f), Color(m.look.r, m.look.g, m.look.b), RIGHT_PLAYER);
		g.doText(GEN_ID, Vector2(620, 228), tm.translate(m.name), TF_ALIGN_CENTER | TF_HIGHLIGHT);
		g.doText(GEN_ID, Vector2(620, 262), tm.translate(m.title), TF_ALIGN_CENTER | TF_SMALL_FONT);
		g.doGlow(GEN_ID, Vector2(400, 180), 56.f + 4.f * std::sin(t * 6.f), Color(255, 200, 60), 0.6f);
		g.doText(GEN_ID, Vector2(400, 168), "vs", TF_ALIGN_CENTER | TF_HIGHLIGHT);
	}

	// what he says
	g.doOverlay(GEN_ID, Vector2(30, 304), Vector2(770, 404), Color(8, 8, 20), 0.86f);
	g.doOverlay(GEN_ID, Vector2(30, 304), Vector2(770, 308), MENTOR_BAR, 1.f);
	const std::string text = tm.translate(Endless::mentorLine());
	unsigned flags = TF_NORMAL;
	std::vector<std::string> lines = wrap(text, flags, 700);
	if (lines.size() > 2)
	{
		flags = TF_SMALL_FONT;
		lines = wrap(text, flags, 700);
	}
	const float lineH = flags == TF_SMALL_FONT ? 20.f : 30.f;
	float y = 356.f - lines.size() * lineH / 2;
	for (const auto& l : lines)
	{
		g.doText(GEN_ID, Vector2(400, y), l, flags | TF_ALIGN_CENTER);
		y += lineH;
	}

	// the wave: the rival's power, the points, the speed
	if (running)
	{
		const Story::Match& m = Endless::opponent();
		const Ability a = m.powers.front();
		const Vector2 c(250, 450);
		const float half = 24.f;
		g.doOverlay(GEN_ID, Vector2(30, 414), Vector2(770, 486), Color(10, 10, 24), 0.7f);
		g.doOverlay(GEN_ID, c - Vector2(half + 3, half + 3), c + Vector2(half + 3, half + 3),
		            Abilities::info(a).offensive ? OFFENSIVE : DEFENSIVE, 0.9f);
		g.doOverlay(GEN_ID, c - Vector2(half, half), c + Vector2(half, half), Color(10, 10, 24), 0.9f);
		g.doImage(GEN_ID, c, std::string("gfx/ability_") + Abilities::info(a).id + ".bmp", Vector2(2 * half, 2 * half));
		g.doText(GEN_ID, Vector2(300, 428), std::to_string(m.points) + " " + g.getText(TextManager::TR_POINTS), TF_SMALL_FONT);
		g.doText(GEN_ID, Vector2(300, 454),
		         g.getText(TextManager::OP_SPEED) + " " + std::to_string(Endless::gameFps() * 100 / 75) + "%", TF_SMALL_FONT);
	}

	if (running)
	{
		if (ui::button(g, Vector2(540, 548), g.getText(TextManager::TR_PLAY), true, 280))
		{
			playSound(SoundManager::WHISTLE, 0.6f);
			switchState(LocalGameState::endless());
			return;
		}
	}
	else if (ui::button(g, Vector2(540, 548), g.getText(phase == Endless::Phase::OVER ? TextManager::TR_RETRY : TextManager::TR_PLAY), true, 280))
	{
		Endless::start();
		applyLooks();
		getInputMgr().suppressTouchUntilRelease();
		return;
	}
	// back: a run that is on waits here (until the app is closed)
	if (ui::button(g, Vector2(220, 548), g.getText(TextManager::ST_BACK), false, 240) || is_exiting())
		switchState(new StoryState());
}

const char* EndlessState::getStateName() const
{
	return "EndlessState";
}
