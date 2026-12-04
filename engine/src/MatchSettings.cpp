/*=============================================================================
Blobby Volley 3 - Shared match settings (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "MatchSettings.h"

#include "FileSystem.h"
#include "Serve.h"
#include "UserConfig.h"
#include "raknet/BitStream.h"

namespace
{
	void writeStr(RakNet::BitStream& s, const std::string& str)
	{
		const unsigned short n = (unsigned short)std::min<std::size_t>(str.size(), 65535);
		s.Write(n);
		if (n > 0)
			s.Write(str.data(), n);
	}

	bool readStr(RakNet::BitStream& s, std::string& str)
	{
		unsigned short n = 0;
		if (!s.Read(n))
			return false;
		str.resize(n);
		if (n > 0 && !s.Read(&str[0], n))
			return false;
		return true;
	}
}

void MatchSettings::write(RakNet::BitStream& s) const
{
	writeStr(s, rules);
	s.Write(points);
	s.Write(gameFps);
	s.Write(abilities);
	s.Write(draft);
	s.Write(cooldown);
	s.Write(serveBeta);
	s.Write(tempo);
	s.Write(coinToss);
	s.Write((unsigned int)seed);
	s.Write((unsigned char)sets);
	s.Write(hideOpponentServe);
}

bool MatchSettings::read(RakNet::BitStream& s)
{
	unsigned int seedVal = 0;
	unsigned char setsVal = 1;
	bool hideOpponent = false;
	const bool ok = readStr(s, rules) && s.Read(points) && s.Read(gameFps) && s.Read(abilities)
	             && s.Read(draft) && s.Read(cooldown) && s.Read(serveBeta) && s.Read(tempo)
	             && s.Read(coinToss) && s.Read(seedVal) && s.Read(setsVal);
	if (s.Read(hideOpponent))
		hideOpponentServe = hideOpponent;
	seed = seedVal;
	sets = setsVal;
	return ok;
}

MatchSettings MatchSettings::fromConfig(const IUserConfigReader& config)
{
	MatchSettings s;
	s.rules = config.getString("lan_rules", "default.lua");
	if (!rulesAllowed(s.rules))
		s.rules = "default.lua";
	s.points = config.getInteger("lan_points", 15);
	s.gameFps = config.getInteger("lan_gamefps", config.getInteger("gamefps", 75));
	s.abilities = config.getBool("lan_abilities", true);
	s.draft = config.getBool("lan_draft", true);
	s.cooldown = config.getInteger("lan_cooldown", 100);
	s.serveBeta = config.getBool("lan_serve", true);
	s.tempo = config.getBool("lan_tempo", true);
	s.hideOpponentServe = config.getBool("lan_hide_opponent_serve", config.getBool(Serve::CONFIG_HIDE_OPPONENT, false));
	s.coinToss = config.getBool("lan_coin_toss", true);
	s.sets = config.getInteger("lan_sets", 1);
	return s;
}

void MatchSettings::saveTo(UserConfig& config) const
{
	config.setString("lan_rules", rules);
	config.setInteger("lan_points", points);
	config.setInteger("lan_gamefps", gameFps);
	config.setBool("lan_abilities", abilities);
	config.setBool("lan_draft", draft);
	config.setInteger("lan_cooldown", cooldown);
	config.setBool("lan_serve", serveBeta);
	config.setBool("lan_tempo", tempo);
	config.setBool("lan_hide_opponent_serve", hideOpponentServe);
	config.setBool("lan_coin_toss", coinToss);
	config.setInteger("lan_sets", sets);
}

bool MatchSettings::rulesAllowed(const std::string& r)
{
	if (r.empty() || r.find("training") != std::string::npos || r.find("..") != std::string::npos)
		return false;
	return FileSystem::getSingleton().exists("rules/" + r);
}
