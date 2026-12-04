/*=============================================================================
Blobby Volley 3 - vibration (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

/*! \brief Short vibrations through SDL haptics (the phone vibrator on
	Android). Each kind of event can be switched on and off in the settings
	(config.xml keys below); nothing happens without a vibrator. */
namespace Haptics
{
	enum class Event
	{
		SET,       ///< the own blob played the ball up (set, dig): light
		SPIKE,     ///< the own blob hit the ball flat / down to the other side: strong
		ABILITY,   ///< the own special ability was used
		POINT,     ///< a point was scored
		UI,        ///< a menu button / setting was tapped: a very short tick
		ARROW      ///< an on-screen arrow (touch arrow keys) was pressed: a very short tick
	};

	constexpr const char* CONFIG_ENABLED = "vibration";
	constexpr const char* CONFIG_HITS = "vibration_hits";
	constexpr const char* CONFIG_ABILITIES = "vibration_abilities";
	constexpr const char* CONFIG_POINTS = "vibration_points";
	constexpr const char* CONFIG_ARROWS = "touch_arrows_haptic";   ///< off by default

	/// read the switches from config.xml (call after the settings changed)
	void reloadSettings();
	/// vibrate for \p e if enabled
	void vibrate(Event e);
}
