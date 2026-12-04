/*=============================================================================
Blobby Volley 3 - export and import screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "State.h"
#include "Backup.h"

/*! \class BackupState
	\brief Settings -> more -> "export / import data" (Backup.h).

	Export writes the zip and says where it is. Import lists the zips found
	(newest first), or opens the system file picker where there is one, asks
	once more, imports, and then closes the game: the settings and the story
	progress are read at start.
*/
class BackupState : public State
{
public:
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	enum class Mode { LIST, PICKING, CONFIRM, DONE };

	void stepList();
	void stepPicking();
	void stepConfirm();
	void stepDone();
	void setStatus(const std::string& text);
	void choose(std::vector<uint8_t> zip, const std::string& label);

	Mode mMode = Mode::LIST;
	std::vector<Backup::Stored> mStored;
	int mPage = 0;
	std::vector<uint8_t> mZip;   ///< the file to import, read already
	std::string mZipLabel;
	std::string mStatus;
	std::string mDetail;   ///< second line: where the file is
	unsigned mStatusTicks = 0;
	int mImported = 0;
};
