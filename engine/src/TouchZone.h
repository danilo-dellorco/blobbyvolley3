/*=============================================================================
Blobby Volley 2 - follow-finger touch zone (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <algorithm>

#include "GameConstants.h"
#include "Global.h"

/*! \brief Single source of truth for the follow-finger touch mapping.

	All x values are normalised window coordinates (SDL finger x, 0..1), given
	for the LEFT player; the right player uses the mirrored zone (1 - x).

	  [0 .......... minX ============ maxX ... maxX+MOVE_SLACK)   (dead)   (jumpFrom .. 1]
	        clamp to wall   linear map    clamp to net                       jump

	The map is a pure affine function: t = (x - minX) / (maxX - minX), clamped
	to [0, 1], blob target = lo + t * (hi - lo), with lo/hi the real physical
	limits of the blob centre (wall and net collision).
*/
namespace TouchZone
{
	constexpr float DEFAULT_MIN = 0.06f;
	constexpr float DEFAULT_MAX = 0.38f;
	constexpr float MAX_NET     = 0.60f;  ///< highest allowed net edge
	constexpr float MIN_SPAN    = 0.12f;  ///< narrower ranges make the blob twitchy (gain > ~3x)
	constexpr float MOVE_SLACK  = 0.12f;  ///< past the net edge the finger still holds the blob at the net
	constexpr float JUMP_GAP    = 0.15f;  ///< dead band between movement and jump
	constexpr float JUMP_FLOOR  = 0.65f;  ///< jump never starts before this

	/// physical range of the blob centre (PhysicWorld::clampBlob): with a net
	/// the blob may go half into the wall (0) up to the net (360); without a
	/// net it stays inside the walls (33..767)
	const float BLOB_LO      = LEFT_PLANE;                                       // 0
	const float BLOB_NET     = NET_POSITION_X - NET_RADIUS - BLOBBY_LOWER_RADIUS; // 360
	const float FULL_LO      = LEFT_PLANE + BLOBBY_LOWER_RADIUS;                // 33
	const float FULL_HI      = RIGHT_PLANE - BLOBBY_LOWER_RADIUS;               // 767

	/// fixes values read from the config (missing, inverted, too narrow)
	inline void sanitize(float& minX, float& maxX)
	{
		// missing (0/0), inverted or NaN: default
		if (!(maxX > minX))
		{
			minX = DEFAULT_MIN;
			maxX = DEFAULT_MAX;
			return;
		}
		// otherwise keep it, just inside the limits
		minX = std::max(0.f, std::min(minX, MAX_NET - MIN_SPAN));
		maxX = std::max(minX + MIN_SPAN, std::min(maxX, MAX_NET));
	}

	/// presets (settings stepper and calibration screen share them)
	constexpr int PRESET_COUNT  = 4;
	constexpr int PRESET_CUSTOM = 3;
	inline const char* presetKey(int i)
	{
		static const char* const keys[PRESET_COUNT] = {
			"comfort 16:9 (6-38%)",
			"classic (0-45%)",     // 1:1 with the screen in stretch mode: the blob sits under the thumb
			"ultra-wide (8-34%)",
			"custom"
		};
		return keys[std::max(0, std::min(PRESET_COUNT - 1, i))];
	}
	/// sets the range of preset \p i; false (nothing changed) for custom
	inline bool presetRange(int i, float& minX, float& maxX)
	{
		switch (i)
		{
		case 0: minX = 0.06f; maxX = 0.38f; return true;
		case 1: minX = 0.00f; maxX = 0.45f; return true;
		case 2: minX = 0.08f; maxX = 0.34f; return true;
		default: return false;
		}
	}

	/// finger x already mirrored for the right player
	inline float mirrored(float x, PlayerSide side) { return side == RIGHT_PLAYER ? 1.f - x : x; }

	inline bool inMoveZone(float x, float maxX) { return x < maxX + MOVE_SLACK; }
	inline float jumpFrom(float maxX) { return std::max(JUMP_FLOOR, maxX + JUMP_GAP); }
	inline bool inJumpZone(float x, float maxX) { return x > jumpFrom(maxX); }

	/// 0 at the wall edge, 1 at the net edge, clamped
	inline float param(float x, float minX, float maxX)
	{
		const float t = (x - minX) / std::max(1e-3f, maxX - minX);
		return std::max(0.f, std::min(1.f, t));
	}

	/// blob target in field coordinates; \p x is the raw finger x (not mirrored)
	inline float target(float x, float minX, float maxX, PlayerSide side, bool fullField)
	{
		const float t = param(mirrored(x, side), minX, maxX);
		if (fullField)
		{
			// whole field: the finger keeps screen direction (left = left)
			const float leftX = FULL_LO + t * (FULL_HI - FULL_LO);
			return side == RIGHT_PLAYER ? FULL_LO + FULL_HI - leftX : leftX;
		}
		const float leftX = BLOB_LO + t * (BLOB_NET - BLOB_LO);
		return side == RIGHT_PLAYER ? RIGHT_PLANE - leftX : leftX;
	}
}
