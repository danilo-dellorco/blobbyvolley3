/*=============================================================================
Blobby Volley 3 - a small zip reader and writer on zlib (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/*! \brief Plain zip archives in memory: stored or deflated entries, no
	zip64, no encryption. Enough for the user data backup (Backup.h), and
	readable by any zip tool.
*/
namespace Zip
{
	struct Entry
	{
		std::string name;            ///< path inside the zip, '/' separated
		std::vector<uint8_t> data;
	};

	std::vector<uint8_t> write(const std::vector<Entry>& entries);

	/// false (and \p error) on anything that is not a sound zip, or when the
	/// unpacked entries together would exceed \p maxTotal bytes
	bool read(const std::vector<uint8_t>& zip, std::vector<Entry>& out,
	          std::size_t maxTotal, std::string& error);
}
