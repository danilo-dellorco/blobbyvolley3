/*=============================================================================
Blobby Volley 3 - changelog screen (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include "State.h"
#include "Vector.h"

/*! \class ChangelogState
	\brief The changes of every version (Settings -> "..."), scrollable.

	The text is changelog_<language>.txt (English if there is none): a line
	"v1.2.3" starts a version, a line ending with ':' a section, "- " an
	entry (wrapped to the screen). The font has no quotes, '#' or '>'.
*/
class ChangelogState : public State
{
public:
	/// \p backToMenu: Back returns to the main menu (opened from the update prompt)
	explicit ChangelogState(bool backToMenu = false) : mBackToMenu(backToMenu) {}
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	enum class Kind { VERSION, SECTION, ENTRY, CONTINUED, GAP };
	struct Item
	{
		Kind kind;
		std::string text;
	};
	std::vector<Item> mItems;
	float mTotalHeight = 0.f;

	float mScrollY = 0.f;
	float mVelocityY = 0.f;

	bool mWasPointerDown = false;
	bool mDraggingContent = false;
	bool mDraggingScrollbar = false;
	float mDragStartY = 0.f;
	float mScrollStartY = 0.f;
	float mLastDragY = 0.f;
	unsigned int mLastDragTime = 0;
	unsigned int mLastFrameTicks = 0;
	bool mWaitingRemote = false;
	bool mBackToMenu = false;

	void buildItems(const std::string& text, bool onlyFirstVersion);
	void loadLocalFallback();
	bool isPointerDown() const;
	Vector2 getPointerPos();
};
