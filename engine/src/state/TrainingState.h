/*=============================================================================
Blobby Volley 3 - the Training menu (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "State.h"
#include "Tutorial.h"

/*! \class TrainingState
	\brief Training (main menu): the free training, the serve and the receive
	drills, and the tutorial - its lessons (Tutorial.h), each marked once
	learned. The trainings are played against a bot (LocalGameState::training).
*/
class TrainingState : public State
{
public:
	/// \p tutorial: open on the tutorial (the section of \p lesson, the one
	/// played last, or the list of sections)
	explicit TrainingState(bool tutorial = false, int lesson = -1);
	~TrainingState() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	void stepTutorial();
	void stepSection();
	bool mTutorial;
	int mLast;
	int mSection = -1;                ///< the section open in the tutorial, -1: the list of sections
	bool mLearned[Tutorial::COUNT];   ///< read once (config.xml)
	int mLearnedCount = 0;
};
