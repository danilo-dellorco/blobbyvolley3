/*=============================================================================
Blobby Volley 2
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

#pragma once

/* header include */
#include "LocalGameState.h"

#include <cmath>
#include <cstdlib>
#include <sstream>

#include "Abilities.h"
#include "BlobbyApp.h"
#include "FieldConfig.h"
#include "GameConstants.h"
#include "GameLogic.h"
#include "RenderManager.h"
#include "TextManager.h"
#include "UserConfig.h"
#include "state/UiKit.h"
#include "state/StoryState.h"
#include "Story.h"
#include "DarkAura.h"
#include "Endless.h"
#include "MatchSets.h"
#include "Gamepad.h"
#include "state/EndlessState.h"
#include "state/TrainingState.h"
#include "Haptics.h"
#include "TouchArrows.h"
#include "TouchZone.h"
#include "BlobParts.h"
#include "Blood.h"
#include "Stats.h"
#include "MatchEvents.h"
#include "Serve.h"
#include "MatchHistory.h"
#include "FileWrite.h"
#include "FileRead.h"
#include "FileSystem.h"
#include "state/MatchHistoryState.h"
#include "state/ReplaySelectionState.h"
#include <algorithm>
#include <cstring>

/* includes */
#include "DuelMatch.h"
#include "InputManager.h"
#include "InputDevice.h"
#include "IMGUI.h"
#include "replays/ReplayRecorder.h"
#include "SoundManager.h"
#include "SpeedController.h"
#include "IUserConfigReader.h"

#include "LocalInputSource.h"
#include "ScriptedInputSource.h"
#include "state/LanMatchState.h"
#include "MatchHistory.h"

/// LAN match: the input of a player for the step being played (LocalGameState::lanSteps)
class LanInputSource : public InputSource
{
public:
	void set(const PlayerInputAbs& input) { mNext = input; }
private:
	PlayerInputAbs getNextInput() override { return mNext; }
	PlayerInputAbs mNext;
};

namespace LocalGameInternal
{
	const Color EMPEROR_RED(255, 0, 0);
	const Color EMPEROR_AWAKE_RED(120, 6, 22);

	enum Cine { CINE_NONE, CINE_DARKEN, CINE_TRANSFORM, CINE_EMPEROR_TALK, CINE_HERO_GATHER,
	            CINE_HERO_FLASH, CINE_HERO_TALK, CINE_RESUME, CINE_DONE,
	            CINE_DEFEAT_WAVES, CINE_DEFEAT_REVERT, CINE_DEFEAT_DONE };
	const unsigned CINE_MS[] = {0, 2200, 3800, 0, 2600, 1800, 0, 1600, 0, 2400, 1400, 0};

	static const std::vector<Ability>& EMPEROR_POWERS = Story::emperorPowers();

	enum Final { FINAL_NONE, FINAL_SLOWMO, FINAL_REPLAY, FINAL_DEFEAT, FINAL_WINNER, FINAL_DONE };

	constexpr float TYPE_CPS = 32.f;   // characters per second of the dialogue

	// ability sounds (tools/assets/sounds.py)
	constexpr const char* SND_ABILITY = "sounds/ability.wav";
	constexpr const char* SND_POWER = "sounds/power.wav";
	constexpr const char* SND_SAVE = "sounds/save.wav";
	constexpr const char* SND_BLOCK = "sounds/block.wav";
	constexpr const char* SND_METAL = "sounds/metal.wav";

	// on-screen ability button: half size of the icon and of the touch area
	constexpr float BUTTON_HALF = 36.f;
	constexpr float BUTTON_TOUCH = 56.f;
	// the stack button of the mystery power (smaller, left of it)
	constexpr float STACK_HALF = 24.f;
	constexpr float STACK_TOUCH = 40.f;

	inline float smooth(float x)
	{
		x = std::max(0.f, std::min(1.f, x));
		return x * x * (3 - 2 * x);
	}

	inline Color mix(const Color& a, const Color& b, float t)
	{
		return Color(int(a.r + (b.r - a.r) * t), int(a.g + (b.g - a.g) * t), int(a.b + (b.b - a.b) * t));
	}

	inline Color blend(const Color& a, const Color& b, float t)
	{
		return mix(a, b, t);
	}

	inline std::string abilityIcon(int i)
	{
		return std::string("gfx/ability_") + Abilities::info((Ability)i).id + ".bmp";
	}

	inline std::vector<std::string> wrapText(const std::string& text, unsigned flags, float width)
	{
		std::vector<std::string> lines;
		std::istringstream words(text);
		std::string word, line;
		while (words >> word)
		{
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

	inline std::string utf8Prefix(const std::string& text, int count)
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
}
