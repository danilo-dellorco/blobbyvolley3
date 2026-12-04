/*=============================================================================
Blobby Volley 2
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

#pragma once

#include "GameState.h"
#include "MatchSettings.h"
#include "NetworkMessage.h"
#include "PlayerIdentity.h"
#include "Vector.h"

#include <vector>
#include <memory>

class RakClient;
class RakServer;
class DuelMatch;
class InputSource;
class NetworkGame;
class PlayerIdentity;
class DedicatedServer;

/*! \class NetworkGameState
	\brief State for Network Game
	\details state which is responsible for presenting a network game, sending player input to the
				server, managing chat etc.
*/
class NetworkGameState : public GameState
{
public:
	/// create a NetworkGameState with connection to a certain server
	/// \param client A client which has an established connection to the server we want to start the game on.
	NetworkGameState(std::shared_ptr<RakClient> client, int rule_checksum, int score_to_win);

	~NetworkGameState() override;
	void step_impl() override;
	void init() override;
	const char* getStateName() const override;
	bool lockedToGameSpeed() const override { return true; }

private:
	enum
	{
		WAITING_FOR_OPPONENT,
		PICKING_POWER,
		OPPONENT_DISCONNECTED,
		DISCONNECTED,
		SERVER_FULL,
		PLAYING,
		PLAYER_WON,
		PAUSING
	} mNetworkState;

	// these are pointers to mLeftPlayer or mRightPlayer respectively, so we don't need a smart pointer here
	PlayerIdentity* mLocalPlayer;
	PlayerIdentity* mRemotePlayer;

	bool mUseRemoteColor;

	std::unique_ptr<InputSource> mLocalInput;

	bool mWaitingForReplay;

	std::shared_ptr<RakClient> mClient;
	PlayerSide mOwnSide;
	PlayerSide mWinningPlayer;

	// Chat Vars
	std::vector<std::string> mChatlog;
	std::vector<bool > mChatOrigin;
	unsigned mSelectedChatmessage;
	unsigned mChatCursorPosition;
	std::string mChattext;

	// somewhat ugly: we need to keep the rules checksum until we actually initialize the state
	int mRulesChecksum;
	MatchSettings mSettings;
	int mSelectedAbility = 0;
	bool mPickSubmitted = false;

	// the Blobby 3 HUD (MatchHud): the power button and the underhand serve's
	// one, the serve gauge, the rising tempo and the sets
	void drawBlobby3Hud();
	/// the power key, the pad's power button, a click or a touch on the
	/// button: the power goes to the server with the next input
	void powerInput();
	Vector2 powerButton() const;
	bool serveButtonShown() const;
	PlayerSide otherSide() const { return mOwnSide == LEFT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER; }
	bool mPowerTap = false;
	bool mPowerKeyHeld = false;

	// sets (MatchSettings::sets > 1): won by each side, as the server tells them
	int mSetsToWin = 0;
	int mSets[MAX_PLAYERS] = {0, 0};
	PlayerSide mSetWinner = NO_PLAYER;
	unsigned mSetBanner = 0;
};
