/*=============================================================================
Blobby Volley 3 - game guide (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "State.h"

/*! \class GuideState
	\brief Pages explaining rules, controls, physics, powers, modes, rule sets
	       and bots, with illustrations (gfx/guide_*.bmp) and the power icons.
*/
class GuideState : public State
{
public:
	GuideState() = default;
	void step_impl() override;
	const char* getStateName() const override;

private:
	int mPage = 0;
};
