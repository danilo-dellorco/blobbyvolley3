/*=============================================================================
Blobby Volley 2 - match setup screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include "State.h"
#include "UserConfig.h"

/*! \class NewGameState
	\brief Everything about the next local match on one screen: who plays
	       (human or bot + strength) on each side, rules, speed, points to win
	       and background. "Play" saves it to config.xml and starts the match.
*/
class NewGameState : public State
{
public:
	NewGameState();
	~NewGameState() override;
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	void save();

	UserConfig mConfig;

	std::vector<std::string> mPlayers;   ///< [0] = human, then bot scripts (no extension)
	int mPlayer[2] = {0, 0};
	int mStrength[2] = {1, 1};           ///< index into the strength presets

	std::vector<std::string> mRules;     ///< rule files (with .lua)
	int mRule = 0;
	int mSpeed = 2;                      ///< index into the speed presets
	int mPoints = 3;                     ///< index into the points presets
	int mSets = 0;                       ///< index into the match lengths (1, 3, 5 sets)
	std::vector<std::string> mBackgrounds;
	int mBackground = 0;
	bool mAbilities = false;
};
