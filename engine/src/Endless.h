/*=============================================================================
Blobby Volley 3 - endless mode data (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "Story.h"

/*! \brief The endless mode, after the story: one rival of the story after
	another until the first lost match. The emperor is the mentor now.

	Every wave is a 1 vs 1 against a rival of the story (never the emperor)
	with a single power. The bot script, its skill, the points to win and the
	game speed grow with the wave; once they are all at their top the rival's
	power recharges faster and faster. The run lives in memory only (leaving
	the app ends it); the record (waves won in a row) is kept in config.xml.
*/
namespace Endless
{
	/// points to win: FIRST_POINTS in the first wave, one more every wave
	constexpr int FIRST_POINTS = 5;
	constexpr int MAX_POINTS = 11;
	constexpr const char* CONFIG_RECORD = "endless_record";

	/// the story is completed
	bool unlocked();

	enum class Phase
	{
		IDLE,      ///< no run yet
		RUNNING,   ///< between two waves, or in a match
		OVER,      ///< the last run was lost
	};
	Phase phase();

	/// a new run from the first wave
	void start();
	/// waves won in this run (= the 0-based wave to play next)
	int wave();

	/// the rival of the wave to play: look, name and arena of a story match,
	/// script / skill / points / one power of the wave. No scenes
	const Story::Match& opponent();
	/// game speed of the wave (75 = 100%)
	int gameFps();
	/// cooldown multiplier of the rival's power (1 until everything else is at its top)
	float cooldownScale();

	/// the match of the wave has started: leaving it now loses the run
	void beginMatch();
	bool inMatch();
	/// the match is over (or was left): the next wave and the record, or the end of the run
	void finish(bool won);

	/// most waves won in a row (config.xml)
	int record();
	/// this run has beaten the old record
	bool newRecord();

	/// what the emperor says now (English, see TextManager::translate): the
	/// welcome, a tip against the rival's power or a word between two waves,
	/// the goodbye after a lost run
	const char* mentorLine();
	const Story::Look& mentorLook();
	const char* mentorName();
}
