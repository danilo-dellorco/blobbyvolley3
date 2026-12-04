/*=============================================================================
Blobby Volley 3 - Shared match settings (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cstdint>
#include <string>

namespace RakNet { class BitStream; }
class IUserConfigReader;
class UserConfig;

/*! \brief Rules and Blobby 3 match options shared by LAN and dedicated server. */
struct MatchSettings
{
	std::string rules = "default.lua";
	int points = 15;
	int gameFps = 75;
	bool abilities = true;
	bool draft = false;
	int cooldown = 100;             ///< percent
	bool serveBeta = false;         ///< advanced serve
	bool tempo = false;             ///< rising tempo
	bool hideOpponentServe = false; ///< hide opponent serve gauge/direction
	bool coinToss = true;
	int sets = 1;                   ///< sets of the match: 1, 3 or 5 (MatchSets.h)
	uint32_t seed = 1;              ///< shared random seed

	void write(RakNet::BitStream& s) const;
	bool read(RakNet::BitStream& s);

	static MatchSettings fromConfig(const IUserConfigReader& config);
	void saveTo(UserConfig& config) const;
	/// the rules a network match can be played with (no training)
	static bool rulesAllowed(const std::string& rules);
};
