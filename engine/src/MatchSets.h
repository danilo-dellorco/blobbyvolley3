/*=============================================================================
Blobby Volley 3 - sets of a match (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <utility>
#include <vector>

/// the sets of a match: 1 (a single set, as ever), 3 or 5 (best of)
/// \return the sets to win; 0 = a single set, nothing is counted
inline int setsToWinOf(int sets)
{
	return sets > 1 ? (sets + 1) / 2 : 0;
}

/// the translation key of a match length (TextManager::translate)
inline const char* setsKey(int sets)
{
	return sets == 1 ? "single set" : sets == 3 ? "best of 3" : "best of 5";
}

/// the final score of each set (left, right) as text: "15-12  9-15  15-13"
inline std::string setScoresText(const std::vector<std::pair<int, int>>& sets)
{
	std::string out;
	for (const auto& s : sets)
		out += (out.empty() ? "" : "  ") + std::to_string(s.first) + "-" + std::to_string(s.second);
	return out;
}
