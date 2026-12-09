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

/* header include */
#include "SpeedController.h"

/* includes */
#include <algorithm>
#include <cstdlib>

#include <SDL.h>

/* implementation */
/// this is required to reduce rounding errors. now we have a resolution of
/// 1�s. This is much better than SDL_Delay can handle, but we prevent 
/// accumulation errors.
const int PRECISION_FACTOR = 1000;

SpeedController* SpeedController::mMainInstance = nullptr;

SpeedController::SpeedController(float gameFPS)
{
	mGameFPS = gameFPS;
	mFramedrop = false;
	mDrawFPS = true;
	mFPSCounter = 0;
	mOldTicks = SDL_GetTicks();
	mFPS = 0;
	mBeginSecond = mOldTicks;
	mCounter = 0;
}

SpeedController::~SpeedController() = default;

void SpeedController::setGameSpeed(float fps)
{
	if (fps < 5)
		fps = 5;
	mGameFPS = fps;
	
	mBeginSecond = SDL_GetTicks();
	mCounter = 0;
}

bool SpeedController::doFramedrop() const
{
	return mFramedrop;
}

void SpeedController::setRenderRate(float fps)
{
	fps = std::max(10.f, fps);
	if (fps == mRenderFPS)
		return;   // called every frame: only a change restarts the pacing
	mRenderFPS = fps;
	mBeginSecond = SDL_GetTicks();
	mCounter = 0;
}

void SpeedController::setLockedToGame(bool locked)
{
	if (locked == mLocked)
		return;
	mLocked = locked;
	mBeginSecond = SDL_GetTicks();
	mCounter = 0;
}

float SpeedController::loopRate() const
{
	return mLocked ? mGameFPS : mRenderFPS;
}

int SpeedController::takeSteps()
{
	const Uint64 now = SDL_GetPerformanceCounter();
	const double dt = double(now - mLastStepTime) / SDL_GetPerformanceFrequency();
	mLastStepTime = now;
#ifdef BLOBBY_CHEATS
	// test builds: a recording (BV_RECORD) takes one game step per frame
	static const bool recording = std::getenv("BV_RECORD") != nullptr;
	if (recording)
	{
		mStepFraction = 1.f;
		return 1;
	}
#endif
	if (mLocked)
	{
		mStepFraction = 1.f;
		return 1;
	}
	// not called for a while (pause, menu, ability picker): start afresh
	if (dt > 0.1)
	{
		mStepAccumulator = 0;
		mStepFraction = 1.f;
		return 1;
	}
	mStepAccumulator += dt * mGameFPS;
	int steps = (int)mStepAccumulator;
	mStepAccumulator -= steps;
	// far behind (a slow device): do not try to catch up, slow down instead
	if (steps > 4)
	{
		steps = 4;
		mStepAccumulator = 0;
	}
	mStepFraction = (float)mStepAccumulator;
	return steps;
}

void SpeedController::update()
{
	// the loop runs at the game speed (one step per frame) or, decoupled, at
	// the render rate (the game steps come from takeSteps())
	const float rate = loopRate();
	int rateTicks = std::max( static_cast<int>(PRECISION_FACTOR * 1000 / rate), 1);
	
	static int lastTicks = SDL_GetTicks();

	if (mCounter >= (int)rate)
	{
		const int delta = SDL_GetTicks() - mBeginSecond;
		int wait = 1000 - delta;
		if (wait > 0)
			SDL_Delay(wait);
	}
	if (mBeginSecond + 1000 <= SDL_GetTicks())
	{
		mBeginSecond = SDL_GetTicks();
		mCounter = 0;
	}

	const int delta = SDL_GetTicks() - mBeginSecond;
	if ( (PRECISION_FACTOR * delta) / rateTicks <= mCounter)
	{
		int wait = ((mCounter+1)*rateTicks/PRECISION_FACTOR) - delta;
		if (wait > 0)
			SDL_Delay(wait);
	}
	
	// do we need framedrop?
	// if passed time > time when we should have drawn next frame
	// maybe we should limit the number of consecutive framedrops?
	// for now: we can't do a framedrop if we did a framedrop last frame
	if ( delta * PRECISION_FACTOR > rateTicks * (mCounter + 1) && !mFramedrop)
	{
		mFramedrop = true;
	} else
		mFramedrop = false;
#ifdef BLOBBY_CHEATS
	if (std::getenv("BV_RECORD"))
		mFramedrop = false;   // every frame is recorded
#endif

	mCounter++;

	//calculate the FPS of drawn frames:
	if (mDrawFPS)
	{
		if (lastTicks >= mOldTicks + 1000)
		{
			mOldTicks = lastTicks;
			mFPS = mFPSCounter;
			mFPSCounter = 0;
		}

		if (!mFramedrop)
			mFPSCounter++;
	}

	//update for next call:
	lastTicks = SDL_GetTicks();
}


