/*=============================================================================
Blobby Volley 3 - export and import screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "BackupState.h"

#include <algorithm>

#include <SDL.h>

#include "IMGUI.h"
#include "InputManager.h"
#include "SettingsState.h"
#include "SoundManager.h"
#include "TextManager.h"
#include "UiKit.h"

namespace
{
	constexpr int PER_PAGE = 5;
	constexpr float ROW_STEP = 54.f;

	/// "blobby3-backup-20261204-183005.zip" -> "04/12/2026 18:30"
	std::string label(const std::string& name)
	{
		const std::string prefix = "blobby3-backup-";
		if (name.compare(0, prefix.size(), prefix) != 0)
			return name;
		const std::string stamp = name.substr(prefix.size());
		if (stamp.size() >= 15 && stamp[8] == '-')
		{
			std::string out = stamp.substr(6, 2) + "/" + stamp.substr(4, 2) + "/" + stamp.substr(0, 4) + "  " +
			                  stamp.substr(9, 2) + ":" + stamp.substr(11, 2);
			// MediaStore renames a second file with the same name: "... (1).zip"
			const std::size_t extra = stamp.find(" (");
			if (extra != std::string::npos)
				out += stamp.substr(extra, stamp.rfind(')') + 1 - extra);
			return out;
		}
		return name;
	}
}

void BackupState::init()
{
	mStored = Backup::list();
}

void BackupState::setStatus(const std::string& text)
{
	mStatus = text;
	mDetail.clear();
	mStatusTicks = SDL_GetTicks();
}

void BackupState::choose(std::vector<uint8_t> zip, const std::string& name)
{
	mZip = std::move(zip);
	mZipLabel = label(name);
	mMode = Mode::CONFIRM;
	mStatus.clear();
	getIMGUI().resetSelection();
}

void BackupState::step_impl()
{
	IMGUI& g = getIMGUI();
	g.doCursor();
	ui::screenBackground(g, 0.75f);
	switch (mMode)
	{
		case Mode::LIST: stepList(); break;
		case Mode::PICKING: stepPicking(); break;
		case Mode::CONFIRM: stepConfirm(); break;
		case Mode::DONE: stepDone(); break;
	}
}

void BackupState::stepList()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("export / import data"));

	float y = 70.f;
	if (ui::linkRow(g, y, tm.translate("export data")))
	{
		std::string where;
		if (Backup::save(Backup::fileName(), Backup::create(), where))
		{
			setStatus(tm.translate("data exported to"));
			mDetail = where;
			mStored = Backup::list();
			mPage = 0;
		}
		else
			setStatus(tm.translate("export failed"));
	}
	y += ROW_STEP + 10.f;

	g.doText(GEN_ID, Vector2(ui::ROW_X0, y), tm.translate("import from:"), TF_SMALL_FONT | TF_HIGHLIGHT);
	y += 26.f;
	int perPage = PER_PAGE;
	if (Backup::canPick())
	{
		// any zip on the device, also one written by another app
		if (ui::linkRow(g, y, tm.translate("choose a file...")))
		{
			if (Backup::pick())
			{
				mMode = Mode::PICKING;
				mStatus.clear();
				return;
			}
			setStatus(tm.translate("cannot read the file"));
		}
		y += ROW_STEP;
		--perPage;
	}
	else if (mStored.empty())
		g.doText(GEN_ID, Vector2(400, y + 20), tm.translate("no saved data found"), TF_ALIGN_CENTER | TF_SMALL_FONT);

	const int pages = std::max(1, (int(mStored.size()) + perPage - 1) / perPage);
	mPage = std::max(0, std::min(mPage, pages - 1));
	for (int i = mPage * perPage; i < std::min((int)mStored.size(), (mPage + 1) * perPage); ++i)
	{
		if (ui::linkRow(g, y, label(mStored[i].name)))
		{
			std::vector<uint8_t> zip;
			if (Backup::load(mStored[i], zip))
			{
				choose(std::move(zip), mStored[i].name);
				return;
			}
			setStatus(tm.translate("cannot read the file"));
		}
		y += ROW_STEP;
	}

	if (!mStatus.empty() && SDL_GetTicks() - mStatusTicks < 8000)
	{
		g.doText(GEN_ID, Vector2(400, 486), mStatus, TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
		if (!mDetail.empty())
			g.doText(GEN_ID, Vector2(400, 508), mDetail, TF_ALIGN_CENTER | TF_SMALL_FONT);
	}

	if (pages > 1)
	{
		if (mPage > 0 && ui::button(g, Vector2(150, 560), tm.translate("newer"), false, 160))
			--mPage;
		if (mPage < pages - 1 && ui::button(g, Vector2(650, 560), tm.translate("older"), false, 160))
			++mPage;
	}
	if (ui::button(g, Vector2(400, 560), g.getText(TextManager::ST_BACK), false, 200) || is_exiting())
		switchState(new SettingsState(SettingsState::TAB_MORE));
}

void BackupState::stepPicking()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("import data"));
	g.doText(GEN_ID, Vector2(400, 250), tm.translate("choose a file..."), TF_ALIGN_CENTER | TF_SMALL_FONT);

	std::vector<uint8_t> zip;
	std::string name;
	switch (Backup::picked(zip, name))
	{
		case Backup::Pick::DONE:
			choose(std::move(zip), name);
			return;
		case Backup::Pick::CANCELLED:
		case Backup::Pick::NONE:
			mMode = Mode::LIST;
			g.resetSelection();
			return;
		case Backup::Pick::WAITING:
			break;
	}
}

void BackupState::stepConfirm()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("import data"));

	g.doText(GEN_ID, Vector2(400, 150), mZipLabel, TF_ALIGN_CENTER | TF_HIGHLIGHT);
	g.doText(GEN_ID, Vector2(400, 210), tm.translate("your settings and story progress will be replaced"),
	         TF_ALIGN_CENTER | TF_SMALL_FONT);
	g.doText(GEN_ID, Vector2(400, 236), tm.translate("saved matches are added to yours"),
	         TF_ALIGN_CENTER | TF_SMALL_FONT);
	g.doText(GEN_ID, Vector2(400, 262), tm.translate("then the game closes: open it again"),
	         TF_ALIGN_CENTER | TF_SMALL_FONT);

	if (!mStatus.empty())
		g.doText(GEN_ID, Vector2(400, 330), mStatus, TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);

	if (ui::button(g, Vector2(250, 470), tm.translate("import"), true, 220))
	{
		switch (Backup::restore(mZip, mImported))
		{
			case Backup::Result::OK:
				mMode = Mode::DONE;
				mStatus.clear();
				mZip.clear();
				playSound(SoundManager::WHISTLE, 0.6f);
				g.resetSelection();
				return;
			case Backup::Result::NOT_A_BACKUP:
				setStatus(tm.translate("this is not a blobby volley 3 backup"));
				break;
			case Backup::Result::NEWER_FORMAT:
				setStatus(tm.translate("made by a newer version: update the game first"));
				break;
			case Backup::Result::BROKEN:
				setStatus(tm.translate("the file is damaged"));
				break;
			case Backup::Result::WRITE_FAILED:
				setStatus(tm.translate("could not write the data"));
				break;
		}
	}
	if (ui::button(g, Vector2(550, 470), g.getText(TextManager::LBL_CANCEL), false, 220) || is_exiting())
	{
		mMode = Mode::LIST;
		mStatus.clear();
		mZip.clear();
		g.resetSelection();
	}
}

void BackupState::stepDone()
{
	IMGUI& g = getIMGUI();
	const TextManager& tm = g.textMgr();
	ui::title(g, tm.translate("data imported"));
	g.doText(GEN_ID, Vector2(400, 200), tm.translate("files restored") + ": " + std::to_string(mImported),
	         TF_ALIGN_CENTER | TF_SMALL_FONT);
	g.doText(GEN_ID, Vector2(400, 240), tm.translate("the game closes now: open it again"),
	         TF_ALIGN_CENTER | TF_SMALL_FONT | TF_HIGHLIGHT);
	// no way back: the settings in memory are the old ones
	if (ui::button(g, Vector2(400, 470), g.getText(TextManager::LBL_OK), true, 220) || is_exiting())
	{
		Backup::requestExit();
		getInputMgr().setEndBlobby();
	}
}

const char* BackupState::getStateName() const
{
	return "BackupState";
}
