/*=============================================================================
Blobby Volley 3 - endless mode screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>

#include "State.h"

/*! \class EndlessState
	\brief The screen between the waves of the endless mode (Endless.h): the
	emperor's word, the record, and
	- no run yet: start one;
	- a run is on: the rival of the next wave (power, points, speed), play;
	- the run is lost: the waves won, a new run.
	A match that was left counts as lost.
*/
class EndlessState : public State
{
public:
	EndlessState();
	~EndlessState() override;
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	void applyLooks();   ///< the emperor (left blob), the rival and its arena
	std::string mBackground;   ///< the player's own, back in the destructor
};
