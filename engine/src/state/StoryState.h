/*=============================================================================
Blobby Volley 3 - story mode screens (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include "Color.h"
#include "State.h"
#include "Story.h"
#include "StormFx.h"

/*! \class StoryState
	\brief The story map: one tab per chapter (four tournaments and the
	final), its opponents (hidden until reached), play / restart.
*/
class StoryState : public State
{
public:
	/// \p chapter < 0: the chapter of the next match
	explicit StoryState(int chapter = -1, bool revealFinal = false);
	void step_impl() override;
	const char* getStateName() const override;

private:
	int mChapter;
	int mSelected;               ///< match to play
	bool mConfirmReset = false;
	bool mRevealFinal = false;   ///< the final's tab appears now (after its cinematic)
	unsigned mRevealStart = 0;
	bool mRevealShown = false;   ///< the tab has appeared
};

/*! \class StorySceneState
	\brief A cutscene: the two blobs on the arena of the match and a
	dialogue box (typewriter text, tap to go on, skip).
	- PRE: prologue / chapter intro / the lines before the match, then the
	  versus card with the opponent's powers and "challenge".
	- WIN: the lines after a win (the boss ones close the chapter; after the
	  emperor the epilogue follows), then back to the map.
	- LOSE: the lines after a loss, then retry or map.
*/
class StorySceneState : public State
{
public:
	/// REVEAL: the emperor calls the hero to the final; NGPLUS: he offers the
	/// new game plus (\p match: the final), then "start ng+" or back to the map
	/// DARK_WIN / DARK_LOSE: after the match against the dark self (\p match:
	/// the final, for its arena), then the map or a retry
	/// DARK_LOSE goes on with the emperor's offer (his last stand: yes / no);
	/// LAST_WIN / LAST_LOSE: after the last stand (the emperor on the left)
	/// NGPLUSPLUS: the emperor and pina offer the ng++ (\p match: the final), then "start ng++"
	enum class Kind { PRE, WIN, LOSE, REVEAL, NGPLUS, NGPLUSPLUS, DARK_WIN, DARK_LOSE, LAST_WIN, LAST_LOSE };
	StorySceneState(int match, Kind kind, bool transformed = false);
	~StorySceneState() override;
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;
	Music music() const override;   ///< the boss track from its versus card on

private:
	enum class Phase { DIALOGUE, VERSUS, CHOICE };

	void nextLine();
	void finishDialogue();
	void setRight(Story::Who who);     ///< look of the right blob
	const Story::Look& lookOf(Story::Who who) const;
	std::string speakerName(Story::Who who) const;
	void drawStage(float t);
	void drawDialogue(float t);
	void drawVersus(float t);
	void drawChoice();

	int mMatch;
	Kind mKind;
	bool mTransformed = false;
	StormFx mStorm;                    ///< lightning after the emperor's transformation (and in the reveal)
	// the final's reveal: the glitch line, then the dark stage with the giant shadow
	bool mDark = false;                ///< after the glitch
	unsigned mDarkStart = 0;           ///< SDL ticks when the dark stage began
	int mGlitchBeeps = 0;              ///< static clicks played so far
	void drawGlitch(float since);      ///< the screen breaks up (seconds since the line began)
	Phase mPhase = Phase::DIALOGUE;
	std::vector<Story::Line> mLines;
	int mLine = 0;
	unsigned mLineStart = 0;           ///< SDL ticks when the line appeared
	unsigned mSceneStart = 0;          ///< SDL ticks when the scene began
	int mProgress = 0;                 ///< Story::progress() when the scene began
	bool mLineComplete = false;
	int mRight = -1;                   ///< Story::Who on the right, -1 = nobody
	Color mHeroColor;
	std::string mHeroName;
	bool dark() const { return mKind == Kind::DARK_WIN || mKind == Kind::DARK_LOSE || last(); }
	bool last() const { return mKind == Kind::LAST_WIN || mKind == Kind::LAST_LOSE; }
	bool mDeclined = false;            ///< DARK_LOSE: the emperor's offer refused (retry / map)
	unsigned mEnterStart = 0;          ///< DARK_LOSE: the emperor storms in since (ticks)
	bool mDissolved = false;           ///< LAST_WIN: the dark self is gone
	bool mFallen = false;              ///< LAST_LOSE: the emperor is gone
	bool mFaded = false;               ///< LAST_WIN: the champion has said goodbye and is gone
	std::string mChampionName;         ///< the player's own name (the emperor takes the hero's place)
	// the events without text (Story::GROW, Story::MERGE): they run on their own
	unsigned mEventStart = 0;          ///< SDL ticks when the current one began
	bool mGrown = false;               ///< the ng+ emperor has grown into a giant
	bool mMerged = false;              ///< the dark self and the hero are one
	float eventLength() const;         ///< seconds of the current event, 0 = none
	Story::Look mDarkLook;             ///< the dark self (dark())
};
