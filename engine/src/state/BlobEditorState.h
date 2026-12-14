/*=============================================================================
Blobby Volley 2 - blob editor (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <string>
#include <vector>

#include "Color.h"
#include "State.h"
#include "UserConfig.h"

/*! \class BlobEditorState
	\brief Customise each blob: colour (presets), eyes, nose,
	       mouth, extras and hat, with a live preview of both blobs.
	       Saved to config.xml when leaving (back button / back key).
*/
class BlobEditorState : public State
{
public:
	BlobEditorState();
	~BlobEditorState() override;
	void init() override;
	void step_impl() override;
	const char* getStateName() const override;

private:
	void save();
	void applyParts(int side);
	std::string partLabel(const std::string& name) const;

	UserConfig mConfig;
	int mSide = 0;

	std::vector<Color> mColors;            ///< presets (+ a custom configured one)
	int mColor[2] = {0, 0};                ///< index in mColors
	bool mGlow[2] = {false, false};        ///< glowing blob (unlocked by the story)
	bool mRainbow[2] = {false, false};     ///< the rainbow glow: glowing, the colour cycling (unlocked by the story)
	bool mGlowUnlocked = false;
	bool mAura[2] = {false, false};        ///< the emperor's aura instead (unlocked by the ng+)
	bool mAuraUnlocked = false;
	bool mDarkAura[2] = {false, false};    ///< the dark aura instead (unlocked by the dark self)
	bool mDarkUnlocked = false;
	bool mDivineAura[2] = {false, false};  ///< the divine aura instead (unlocked by the ng++)
	bool mDivineUnlocked = false;

	std::vector<std::vector<std::string>> mOptions;   ///< per category: "none", names...
	std::vector<int> mPart[2];                        ///< per side, per category
};
