/*=============================================================================
Blobby Volley 3 - statistics screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "State.h"
#include "Stats.h"

/*! \class StatsState
	\brief Statistics of the matches against the bots and the achievements.
*/
class StatsState : public State
{
public:
	StatsState() = default;
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	Stats::Totals mTotals;
	int mSection = 0;
	int mScroll = 0;
};
