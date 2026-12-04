/*=============================================================================
Blobby Volley 3 - match history screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include "State.h"
#include "Vector.h"
#include "MatchHistory.h"

/*! \class MatchHistoryState
	\brief The last matches (Settings -> "..." -> match history).

	The list shows every saved match (MatchHistory), newest first. A match
	opens its account for people (the .txt of MatchLog), scrollable, with
	buttons: watch its replay (LocalGameState::watch), share the text, share
	the technical log (JSON lines, for an analysis after a bug), delete.
*/
class MatchHistoryState : public State
{
public:
	/// \p open: show that match at once (back from its replay)
	explicit MatchHistoryState(const std::string& open = "");
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	void stepList();
	void stepMatch();
	void openMatch(int index);
	bool pointerDown() const;
	Vector2 pointer();

	std::vector<MatchHistory::Entry> mEntries;
	std::string mOpenBase;
	int mOpen = -1;                  ///< the match shown, -1 = the list
	int mPage = 0;
	std::vector<std::string> mLines; ///< the account, wrapped
	float mScroll = 0.f;
	bool mWasDown = false;
	bool mDragging = false;
	float mDragY = 0.f, mDragScroll = 0.f;
	bool mConfirmDelete = false;
	std::string mStatus;             ///< "shared", "copied", ...
	unsigned mStatusTicks = 0;
};
