/*=============================================================================
Blobby Volley 2 - touch calibration (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include "State.h"
#include "UserConfig.h"

/*! \class TouchCalibrationState
	\brief Interactive calibration screen for follow-finger touch control.
	       Allows the player to move the blob live on the court and customize
	       the thumb sweep margins (wall & net) to match their natural grip.
*/
class TouchCalibrationState : public State
{
public:
	TouchCalibrationState();
	~TouchCalibrationState() override = default;

	void init() override;
	void step_impl() override;
	const char* getStateName() const override { return "TouchCalibrationState"; }

private:
	void save();
	void leave();
	void applyPreset(int preset);

	UserConfig mConfig;
	float mMinX = 0.06f;
	float mMaxX = 0.38f;
	int mPreset = 0; // 0: Comfort, 1: Classic, 2: Ultra-wide, 3: Custom

	float mBlobbyX = 197.f;
	float mBlobbyY = 456.f;
	float mBlobbyVy = 0.f;
	float mLastFingerX = 0.20f;
	bool mHasLastFinger = false;   ///< "set wall / net" need a real finger first
	bool mHasTouch = false;
};
