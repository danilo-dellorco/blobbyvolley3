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

/* header include */

/* includes */
#include <algorithm>
#include <iostream>

#include <utility>

#include "raknet/RakClient.h"
#include "raknet/PacketEnumerations.h"

#include "Abilities.h"
#include "NetworkState.h"
#include "UiKit.h"
#include "replays/ReplayRecorder.h"
#include "DuelMatch.h"
#include "IMGUI.h"
#include "SoundManager.h"
#include "LocalInputSource.h"
#include "InputDevice.h"
#include "UserConfig.h"
#include "FileExceptions.h"
#include "GenericIO.h"
#include "FileRead.h"
#include "FileSystem.h"
#include "FileWrite.h"
#include "SpeedController.h"
#include "LobbyStates.h"
#include "MatchHud.h"
#include "BlobbyApp.h"
#include "MatchSets.h"
#include "BlobParts.h"
#include "RenderManager.h"
#include "InputManager.h"
#include "Gamepad.h"
#include "Serve.h"

// global variable to save the lag
int CURRENT_NETWORK_LAG = -1;


/* implementation */
NetworkGameState::NetworkGameState( std::shared_ptr<RakClient> client, int rule_checksum, int score_to_win)
	: GameState(new DuelMatch(true, DEFAULT_RULES_FILE, score_to_win))
	, mNetworkState(WAITING_FOR_OPPONENT)
	, mWaitingForReplay(false)
	, mClient(std::move(client))
	, mWinningPlayer(NO_PLAYER)
	, mSelectedChatmessage(0)
	, mChatCursorPosition(0)
	, mRulesChecksum(rule_checksum)
{
}

void NetworkGameState::init()
{
	std::shared_ptr<IUserConfigReader> config = IUserConfigReader::createUserConfigReader("config.xml");
	mOwnSide = (PlayerSide)config->getInteger("network_side");
	mUseRemoteColor = config->getBool("use_remote_color");
	if (mMatch && mMatch->getLogic())
		getInputMgr().setFullField(!mMatch->getLogic()->getField().net);
	mLocalInput.reset(new LocalInputSource(getInputMgr().beginGame(mOwnSide, true)));

	// game is not started until two players are connected
	mMatch->pause();

	// load/init players

	if(mOwnSide == LEFT_PLAYER)
	{
		PlayerIdentity localplayer = config->loadPlayerIdentity(LEFT_PLAYER, true);
		PlayerIdentity remoteplayer = config->loadPlayerIdentity(RIGHT_PLAYER, true);
		mLocalPlayer = &mMatch->getPlayer( LEFT_PLAYER );
		mRemotePlayer = &mMatch->getPlayer( RIGHT_PLAYER );
		mMatch->setPlayers( localplayer, remoteplayer );
	}
	else
	{
		PlayerIdentity localplayer = config->loadPlayerIdentity(RIGHT_PLAYER, true);
		PlayerIdentity remoteplayer = config->loadPlayerIdentity(LEFT_PLAYER, true);
		mLocalPlayer = &mMatch->getPlayer( RIGHT_PLAYER );
		mRemotePlayer = &mMatch->getPlayer( LEFT_PLAYER );
		mMatch->setPlayers( remoteplayer, localplayer );
	}

	mRemotePlayer->setName("");

	// the own blob's parts; the opponent's come with ID_GAME_READY
	getApp().getRenderManager().setBlobParts(mOwnSide, BlobParts::fromConfig(*config, mOwnSide));
	getApp().getRenderManager().setBlobParts(otherSide(), {});

	// check the rules (cached server_rules.lua first, then any local rules/*.lua)
	bool haveRules = mRulesChecksum == 0;
	if (!haveRules)
	{
		auto checkRule = [&](const std::string& filename) {
			try
			{
				FileRead rulesFile("rules/" + filename);
				int sum = rulesFile.calcChecksum(0);
				rulesFile.close();
				if (sum == mRulesChecksum)
				{
					if (filename != DEFAULT_RULES_FILE)
						mMatch->setRules(filename);
					getInputMgr().setFullField(!mMatch->getLogic()->getField().net);
					return true;
				}
			}
			catch (FileLoadException&)
			{
			}
			return false;
		};

		haveRules = checkRule(TEMP_RULES_NAME);
		if (!haveRules)
		{
			for (const auto& f : FileSystem::getSingleton().enumerateFiles("rules", ".lua", true))
			{
				if (checkRule(f))
				{
					haveRules = true;
					break;
				}
			}
		}
	}

	RakNet::BitStream stream2;
	stream2.Write((unsigned char)ID_RULES);
	stream2.Write(!haveRules);
	mClient->Send(&stream2, HIGH_PRIORITY, RELIABLE_ORDERED, 0);
}

NetworkGameState::~NetworkGameState()
{
	CURRENT_NETWORK_LAG = -1;
	mClient->Disconnect(50);
}

void NetworkGameState::step_impl()
{
	IMGUI& imgui = getIMGUI();

	packet_ptr packet;
	while (nullptr != (packet = mClient->Receive()))
	{
		switch(packet->data[0])
		{
			case ID_GAME_UPDATE:
			{
				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);	//ID_GAME_UPDATE
				unsigned timeBack;
				stream.Read(timeBack);
				CURRENT_NETWORK_LAG = SDL_GetTicks() - timeBack;
				DuelMatchState ms;
				/// \todo this is a performance nightmare: we create a new reader for every packet!
				///			there should be a better way to do that
				std::shared_ptr<GenericIn> in = createGenericReader(&stream);
				in->generic<DuelMatchState> (ms);
				// inject network data into game
				mMatch->setState( ms );
				break;
			}

			case ID_GAME_EVENTS:
			{
				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);	//ID_GAME_EVENTS
				//printf("Physic packet received. Time: %d\n", ival);
				// read events
				char event = 0;
				for(stream.Read(event); event != 0; stream.Read(event))
				{
					char side;
					float intensity = -1;
					stream.Read(side);
					if( event == MatchEvent::BALL_HIT_BLOB )
						stream.Read(intensity);
					MatchEvent me{ MatchEvent::EventType(event), (PlayerSide)side, intensity };
					mMatch->trigger( me );
				}
				break;
			}
			case ID_WIN_NOTIFICATION:
			{
				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);	//ID_WIN_NOTIFICATION
				stream.Read((int&)mWinningPlayer);

				// last point must not be added anymore, because
				// the score is also simulated local, so it is already
				// right. under strange circumstances this need not
				// be true, but then the score is set to the correy value
				// by ID_BALL_RESET

				mNetworkState = PLAYER_WON;
				break;
			}
			case ID_OPPONENT_DISCONNECTED:
			{
				// In this state, a leaving opponent would not be very surprising
				if (mNetworkState != PLAYER_WON)
					mNetworkState = OPPONENT_DISCONNECTED;
				break;
			}
			case ID_PAUSE:
				if (mNetworkState == PLAYING)
				{
					mNetworkState = PAUSING;
					mMatch->pause();
				}
				break;
			case ID_UNPAUSE:
				if (mNetworkState == PAUSING)
				{
					SDL_StopTextInput();
					mNetworkState = PLAYING;
					mMatch->unpause();
				}
				break;
			case ID_GAME_READY:
			{
				char charName[16];
				RakNet::BitStream stream(packet->data, packet->length, false);

				stream.IgnoreBytes(1);	// ignore ID_GAME_READY

				// read gamespeed
				int speed;
				stream.Read(speed);
				SpeedController::getMainInstance()->setGameSpeed(speed);

				// read playername
				stream.Read(charName, sizeof(charName));

				// ensures that charName is null terminated
				charName[sizeof(charName)-1] = '\0';

				// read colors
				int temp;
				stream.Read(temp);
				auto ncolor = Color(temp);

				mRemotePlayer->setName(charName);

				setDefaultReplayName(mLocalPlayer->getName(), mRemotePlayer->getName());

				// check whether to use remote player color
				if(mUseRemoteColor)
				{
					mRemotePlayer->setStaticColor(ncolor);
				}

				if (stream.GetNumberOfUnreadBits() >= 8 && mSettings.read(stream))
				{
					mMatch->setTempoEnabled(mSettings.tempo);
					mMatch->abilities().setCooldownScale(mSettings.cooldown / 100.f);
					mSetsToWin = setsToWinOf(mSettings.sets);

					// the opponent's look (hats, eyes, rainbow colour)
					bool oscillate = false;
					std::vector<std::string> parts;
					if (readBlobLook(stream, oscillate, parts))
					{
						getApp().getRenderManager().setBlobParts(otherSide(), parts);
						if (mUseRemoteColor)
							mRemotePlayer->setOscillating(oscillate);
					}
				}
				else
				{
					// an older server: none of the Blobby 3 options
					mSettings = MatchSettings();
					mSettings.abilities = false;
					mSettings.serveBeta = false;
					mSettings.tempo = false;
					mSettings.sets = 1;
				}

				if (mSettings.abilities)
				{
					mSelectedAbility = 0;
					mPickSubmitted = false;
					mNetworkState = PICKING_POWER;
					mMatch->pause();
				}
				else
				{
					mNetworkState = PLAYING;
					// start game
					mMatch->unpause();

					// game ready whistle
					playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
				}
				break;
			}
			case ID_SERVER_PICK:
			{
				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);
				unsigned char ownAb = 0, oppAb = 0;
				if (stream.Read(ownAb) && stream.Read(oppAb))
				{
					const PlayerSide oppSide = (mOwnSide == LEFT_PLAYER) ? RIGHT_PLAYER : LEFT_PLAYER;
					mMatch->abilities().setAbility(mOwnSide, (Ability)ownAb);
					mMatch->abilities().setAbility(oppSide, (Ability)oppAb);
					if (mNetworkState == PICKING_POWER || mNetworkState == WAITING_FOR_OPPONENT)
					{
						mNetworkState = PLAYING;
						mMatch->unpause();
						playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
					}
				}
				break;
			}
			case ID_SERVER_SET:
			{
				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);
				unsigned char own = 0, opp = 0, toWin = 0;
				if (!stream.Read(own) || !stream.Read(opp) || !stream.Read(toWin))
					break;
				const int before[MAX_PLAYERS] = {mSets[LEFT_PLAYER], mSets[RIGHT_PLAYER]};
				mSetsToWin = toWin;
				mSets[mOwnSide] = own;
				mSets[otherSide()] = opp;
				mSetWinner = mSets[mOwnSide] > before[mOwnSide] ? mOwnSide : otherSide();
				// the match goes on: who took this set (the last one has the win screen)
				if (own < toWin && opp < toWin)
				{
					mSetBanner = std::max(1u, (unsigned)SDL_GetTicks());
					playSound(SoundManager::WHISTLE, ROUND_START_SOUND_VOLUME);
				}
				break;
			}
			case ID_RULES_CHECKSUM:
			{
				assert(0);
				break;
			}
			case ID_RULES:
			{
				RakNet::BitStream stream(packet->data, packet->length, false);

				stream.IgnoreBytes(1);	// ignore ID_RULES

				int rulesLength;
				stream.Read(rulesLength);
				if (rulesLength)
				{
					std::vector<char> rulesString(rulesLength + 1, '\0');
					stream.Read(rulesString.data(), rulesLength);
					FileWrite rulesFile("rules/"+TEMP_RULES_NAME);
					rulesFile.write(rulesString.data(), rulesLength);
					rulesFile.close();
					mMatch->setRules(TEMP_RULES_NAME);
				}
				else
				{
					// either old server, or we have to use fallback ruleset
					mMatch->setRules( FALLBACK_RULES_NAME );
				}
				// the server's field (no net in soccer): the touch then reaches the whole field
				getInputMgr().setFullField(!mMatch->getLogic()->getField().net);

				break;
			}
			// status messages we don't care about
			case ID_REMOTE_DISCONNECTION_NOTIFICATION:
			case ID_REMOTE_CONNECTION_LOST:
			case ID_SERVER_STATUS:
			case ID_REMOTE_NEW_INCOMING_CONNECTION:
			case ID_REMOTE_EXISTING_CONNECTION:
				break;
			case ID_DISCONNECTION_NOTIFICATION:
			case ID_CONNECTION_LOST:
				if (mNetworkState != PLAYER_WON)
					mNetworkState = DISCONNECTED;
				break;
			case ID_NO_FREE_INCOMING_CONNECTIONS:
				mNetworkState = SERVER_FULL;
				break;
			case ID_CHAT_MESSAGE:
			{
				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);	// ID_CHAT_MESSAGE
				// Insert Message in the log and focus the last element
				char message[31];
				stream.Read(message, sizeof(message));
				message[30] = '\0';

				// Insert Message in the log and focus the last element
				mChatlog.push_back((std::string) message);
				mChatOrigin.push_back(false);
				mSelectedChatmessage = mChatlog.size() - 1;
				playSound(SoundManager::CHAT, ROUND_START_SOUND_VOLUME);
				break;
			}
			case ID_REPLAY:
			{
				/// \todo we should take more action if server sends replay
				///		even if not requested!
				if(!mWaitingForReplay)
					break;

				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);	// ID_REPLAY

				// read stream into a dummy replay recorder
				std::shared_ptr<GenericIn> reader = createGenericReader( &stream );
				ReplayRecorder dummyRec;
				dummyRec.receive( *reader );
				// and save that
				saveReplay(dummyRec);

				// mWaitingForReplay will be set to false even if replay could not be saved because
				// the server won't send it again.
				mWaitingForReplay = false;

				break;
			}

			// we never do anything that should cause such a packet to be received!
			case ID_CONNECTION_REQUEST_ACCEPTED:
			case ID_CONNECTION_ATTEMPT_FAILED:
				assert( 0 );
				break;

			case ID_BLOBBY_SERVER_PRESENT:
			{
				// this should only be called if we use the stay on server option
				RakNet::BitStream stream(packet->data, packet->length, false);
				stream.IgnoreBytes(1);	//ID_BLOBBY_SERVER_PRESENT
				ServerInfo info(stream,	mClient->PlayerIDToDottedIP(packet->playerId), packet->playerId.port);

				if (packet->length == ServerInfo::BLOBBY_SERVER_PRESENT_PACKET_SIZE )
				{
					switchState(new LobbyState(info, PreviousState::MAIN));
				}
				break;
			}
			default:
				printf("Received unknown Packet %d\n", packet->data[0]);
				std::cout<<packet->data<<"\n";
				break;
		}
	}

	// does this generate any problems if we pause at the exact moment an event is set ( i.e. the ball hit sound
	// could be played in a loop)?
	presentGame();
	presentGameUI();
	if (mNetworkState == PLAYING || mNetworkState == PAUSING || mNetworkState == PLAYER_WON)
		drawBlobby3Hud();

	if (is_exiting() && mNetworkState != PLAYING)
	{
		if(mNetworkState == PAUSING)
		{
			// end pause
			RakNet::BitStream stream;
			stream.Write((unsigned char)ID_UNPAUSE);
			mClient->Send(&stream, HIGH_PRIORITY, RELIABLE_ORDERED, 0);
		}
		else
		{
			switchState(new MainMenuState);
		}
	}
	else if (is_exiting() && mSaveReplay)
	{
		mSaveReplay = false;
		getIMGUI().resetSelection();
	}
	else if (!mErrorMessage.empty())
	{
		displayErrorMessageBox();
	}
	else if (mSaveReplay)
	{
		if ( displaySaveReplayPrompt() )
		{

			// request replay from server
			RakNet::BitStream stream;
			stream.Write((unsigned char)ID_REPLAY);
			mClient->Send(&stream, LOW_PRIORITY, RELIABLE_ORDERED, 0);

			mSaveReplay = false;
			mWaitingForReplay = true;
		}
	}
	else if (mWaitingForReplay)
	{
		imgui.doOverlay(GEN_ID, Vector2(150, 200), Vector2(650, 400));
		imgui.doText(GEN_ID, Vector2(190, 220), TextManager::RP_WAIT_REPLAY);
		if (imgui.doButton(GEN_ID, Vector2(440, 330), TextManager::LBL_CANCEL))
		{
			mSaveReplay = false;
			mWaitingForReplay = false;
			imgui.resetSelection();
		}
		imgui.doCursor();
	}
	else switch (mNetworkState)
	{
		case WAITING_FOR_OPPONENT:
		{
			imgui.doOverlay(GEN_ID, Vector2(100.0, 210.0),
					Vector2(700.0, 310.0));
			imgui.doText(GEN_ID, Vector2(150.0, 250.0),
					TextManager::GAME_WAITING);
			break;
		}
		case PICKING_POWER:
		{
			static const TextManager::STRING ABILITY_NAME[] = {
				TextManager::AB_POWER, TextManager::AB_NINJA, TextManager::AB_JUMP, TextManager::AB_SHRINK, TextManager::AB_HEAVY,
				TextManager::AB_ORBS, TextManager::AB_SHIELD, TextManager::AB_WALL, TextManager::AB_GIANT, TextManager::AB_EXTRA};
			static const TextManager::STRING ABILITY_DESC[] = {
				TextManager::AB_POWER_D, TextManager::AB_NINJA_D, TextManager::AB_JUMP_D, TextManager::AB_SHRINK_D, TextManager::AB_HEAVY_D,
				TextManager::AB_ORBS_D, TextManager::AB_SHIELD_D, TextManager::AB_WALL_D, TextManager::AB_GIANT_D, TextManager::AB_EXTRA_D};

			imgui.doCursor();
			imgui.doOverlay(GEN_ID, Vector2(0, 0), Vector2(800, 600), Color(0, 0, 0), 0.72f);
			imgui.doText(GEN_ID, Vector2(400, 22), TextManager::AB_CHOOSE, TF_ALIGN_CENTER | TF_HIGHLIGHT);

			const int n = Abilities::count();
			const float pitch = 78.f;
			const float iconY = 200.f;
			for (int i = 0; i < n; ++i)
			{
				const Vector2 c(400 + (i - (n - 1) / 2.f) * pitch, iconY);
				const bool sel = mSelectedAbility == i;
				const auto& info = Abilities::info((Ability)i);
				const Color frame = info.offensive ? Color(232, 86, 78) : Color(60, 140, 230);
				imgui.doOverlay(GEN_ID, c - Vector2(37, 37), c + Vector2(37, 37), sel ? Color(255, 198, 46) : frame, sel ? 1.0f : 0.55f);
				imgui.doOverlay(GEN_ID, c - Vector2(32, 32), c + Vector2(32, 32), Color(10, 10, 24), 0.9f);
				imgui.doImage(GEN_ID, c, std::string("gfx/ability_") + info.id + ".bmp", Vector2(56, 56));
				if (imgui.doClickArea(GEN_ID, c - Vector2(pitch / 2, 56), c + Vector2(pitch / 2, 56)) && !mPickSubmitted)
					mSelectedAbility = i;
			}

			const int i = mSelectedAbility;
			const bool off = Abilities::info((Ability)i).offensive;
			const int seconds = (mMatch->abilities().cooldown((Ability)i) + 37) / 75;
			const std::string kind = imgui.getText(off ? TextManager::AB_ATTACK : TextManager::AB_DEFENCE);
			imgui.doText(GEN_ID, Vector2(400, iconY + 62), imgui.getText(ABILITY_NAME[i]) + " - " + kind,
			             TF_ALIGN_CENTER | TF_HIGHLIGHT);
			imgui.doText(GEN_ID, Vector2(400, iconY + 94), imgui.getText(ABILITY_DESC[i]), TF_ALIGN_CENTER | TF_SMALL_FONT);
			imgui.doText(GEN_ID, Vector2(400, iconY + 118),
			             imgui.getText(TextManager::AB_COOLDOWN) + " " + std::to_string(seconds) + " s",
			             TF_ALIGN_CENTER | TF_SMALL_FONT);

			if (!mPickSubmitted)
			{
				if (ui::button(imgui, Vector2(400, 548), imgui.getText(TextManager::NG_PLAY), true, 260))
				{
					mPickSubmitted = true;
					RakNet::BitStream s;
					s.Write((unsigned char)ID_SERVER_PICK);
					s.Write((unsigned char)mSelectedAbility);
					mClient->Send(&s, HIGH_PRIORITY, RELIABLE_ORDERED, 0);
				}
			}
			else
			{
				imgui.doText(GEN_ID, Vector2(400, 534), imgui.getText(TextManager::GAME_WAITING), TF_ALIGN_CENTER | TF_SMALL_FONT);
			}
			break;
		}
		case OPPONENT_DISCONNECTED:
		{
			imgui.doCursor();

			displayQueryPrompt(200,
				TextManager::GAME_OPP_LEFT,
				std::make_tuple(TextManager::LBL_OK, [&](){ switchState(new MainMenuState); }),
				std::make_tuple(TextManager::RP_SAVE, [&](){ mSaveReplay = true; imgui.resetSelection(); }),
				std::make_tuple(TextManager::NET_STAY_ON_SERVER, [&](){
					// Send a blobby server connection request
					RakNet::BitStream stream;
					stream.Write((unsigned char)ID_BLOBBY_SERVER_PRESENT);
					stream.Write(BLOBBY_VERSION_MAJOR);
					stream.Write(BLOBBY_VERSION_MINOR);
					mClient->Send(&stream, LOW_PRIORITY, RELIABLE_ORDERED, 0);
				 }));
			break;
		}
		case DISCONNECTED:
		{
			imgui.doCursor();
			imgui.doOverlay(GEN_ID, Vector2(100.0, 210.0),
					Vector2(700.0, 370.0));
			imgui.doText(GEN_ID, Vector2(120.0, 250.0),
					TextManager::NET_DISCONNECT);
			if (imgui.doButton(GEN_ID, Vector2(230.0, 320.0),
					TextManager::LBL_OK))
			{
				switchState(new MainMenuState);
			}
			if (imgui.doButton(GEN_ID, Vector2(350.0, 320.0), TextManager::RP_SAVE))
			{
				mSaveReplay = true;
				imgui.resetSelection();
			}
			break;
		}
		case SERVER_FULL:
		{
			imgui.doCursor();
			imgui.doOverlay(GEN_ID, Vector2(100.0, 210.0),Vector2(700.0, 370.0));
			imgui.doText(GEN_ID, Vector2(200.0, 250.0),	TextManager::NET_SERVER_FULL);
			if (imgui.doButton(GEN_ID, Vector2(350.0, 300.0), TextManager::LBL_OK))
			{
				switchState(new MainMenuState);
			}
			break;
		}
		case PLAYING:
		{
			mMatch->step();

			mLocalInput->updateInput();
			PlayerInputAbs input = mLocalInput->getRealInput();
			powerInput();
			if (mPowerTap)
			{
				// the first (only) power: used once by the server, in its next step
				input.setPower(1);
				mPowerTap = false;
			}

			if (is_exiting())
			{
				RakNet::BitStream stream;
				stream.Write((unsigned char)ID_PAUSE);
				mClient->Send(&stream, HIGH_PRIORITY, RELIABLE_ORDERED, 0);
			}
			RakNet::BitStream stream;
			stream.Write((unsigned char)ID_INPUT_UPDATE);
			stream.Write( SDL_GetTicks() );
			input.writeTo(stream);
			mClient->Send(&stream, HIGH_PRIORITY, UNRELIABLE_SEQUENCED, 0);
			break;
		}
		case PLAYER_WON:
		{
			mMatch->updateEvents(); // so the last whistle will be sounded
			displayWinningPlayerScreen(mWinningPlayer);
			if (imgui.doButton(GEN_ID, Vector2(290, 360), TextManager::LBL_OK))
			{
				switchState(new MainMenuState());
			}
			if (imgui.doButton(GEN_ID, Vector2(380, 360), TextManager::RP_SAVE))
			{
				mSaveReplay = true;
				imgui.resetSelection();
			}
			break;
		}
		case PAUSING:
		{
			// Query
			displayQueryPrompt(20,
				TextManager::GAME_PAUSED,
				std::make_tuple(TextManager::LBL_CONTINUE, [&](){
					RakNet::BitStream stream;
					stream.Write((unsigned char)ID_UNPAUSE);
					mClient->Send(&stream, HIGH_PRIORITY, RELIABLE_ORDERED, 0);
				}),
				std::make_tuple(TextManager::GAME_QUIT,    [&](){ switchState(new MainMenuState); }),
				std::make_tuple(TextManager::RP_SAVE, [&](){ mSaveReplay = true; imgui.resetSelection(); }));

			static unsigned sLastPausePingTimer = 0;
			static int sCachedPausePing = -1;
			const unsigned now = SDL_GetTicks();
			if (sLastPausePingTimer == 0 || now - sLastPausePingTimer >= 2000 || sCachedPausePing < 0)
			{
				sCachedPausePing = CURRENT_NETWORK_LAG >= 0 ? CURRENT_NETWORK_LAG : (mClient ? mClient->GetLastPing() : -1);
				sLastPausePingTimer = now;
			}
			if (sCachedPausePing >= 0)
			{
				const std::string latStr = imgui.textMgr().translate("latency") + ": " + std::to_string(std::max(1, sCachedPausePing)) + " ms";
				const Color latColor = sCachedPausePing < 50 ? Color(100, 230, 120) : (sCachedPausePing < 120 ? Color(255, 200, 50) : Color(240, 80, 80));
				const int w = RenderManager::textWidth(latStr, TF_SMALL_FONT);
				imgui.doOverlay(GEN_ID, Vector2(780 - w - 16, 26), Vector2(780, 48), Color(20, 20, 35), 0.75f);
				imgui.doOverlay(GEN_ID, Vector2(780 - w - 16, 46), Vector2(780, 48), latColor, 1.0f);
				imgui.doText(GEN_ID, Vector2(780 - 8, 28), latStr, TF_ALIGN_RIGHT | TF_SMALL_FONT | TF_HIGHLIGHT);
			}

			// Chat
			imgui.doChatbox(GEN_ID, Vector2(10, 240), Vector2(790, 500), mChatlog, mSelectedChatmessage, mChatOrigin);
			if (imgui.doEditbox(GEN_ID, Vector2(30, 510), 30, mChattext, mChatCursorPosition, 0, true))
			{

				// GUI-Hack, so that we can send messages
				if ((getInputMgr().getLastActionKey() == "Return") && (!mChattext.empty()))
				{
					RakNet::BitStream stream;
					char message[31];

					strncpy(message, mChattext.c_str(), sizeof(message));
					stream.Write((unsigned char)ID_CHAT_MESSAGE);
					stream.Write(message, sizeof(message));
					mClient->Send(&stream, LOW_PRIORITY, RELIABLE_ORDERED, 0);
					mChatlog.push_back(mChattext);
					mChatOrigin.push_back(true);
					mSelectedChatmessage = mChatlog.size() - 1;
					mChattext = "";
					mChatCursorPosition = 0;
					playSound(SoundManager::CHAT, ROUND_START_SOUND_VOLUME);
				}
			}
			imgui.doCursor();
		}
	}
}

Vector2 NetworkGameState::powerButton() const
{
	// as in a local match with one human: bottom centre, just beside the net
	// post in the other half (a finger sliding to the net does not run into it)
	return Vector2(mOwnSide == LEFT_PLAYER ? 400.f + 70.f : 400.f - 70.f, 600.f - 62.f);
}

bool NetworkGameState::serveButtonShown() const
{
	if (!mSettings.serveBeta || mMatch->server() != mOwnSide || mMatch->serveStriking() || mMatch->serverRepositioning())
		return false;
	const Serve::Phase phase = mMatch->servePhase();
	return phase == Serve::HOLD || phase == Serve::CHARGE || phase == Serve::LOCK;
}

void NetworkGameState::powerInput()
{
	const bool powers = mSettings.abilities && mMatch->abilities().ability(mOwnSide, 0) != Ability::NONE;
	// the underhand serve's button is the power button while serving (HOLD)
	const bool under = serveButtonShown() && mMatch->servePhase() == Serve::HOLD;
	if (!powers && !under)
		return;

	// keyboard: S or arrow down (alone on the keyboard: both), the pad's power button
	const bool key = getInputMgr().isKeyPressed(SDLK_s) || getInputMgr().isKeyPressed(SDLK_DOWN) ||
	                 getInputMgr().gamepad().active(Gamepad::POWER);
	bool tap = key && !mPowerKeyHeld;
	mPowerKeyHeld = key;

	// touch: a finger coming down on the button (multi-touch: the other thumb keeps moving)
	for (const InputManager::Tap& t : getInputMgr().taps())
	{
		const Vector2 d = t.pos - powerButton();
		if (std::fabs(d.x) < MatchHud::BUTTON_TOUCH && std::fabs(d.y) < MatchHud::BUTTON_TOUCH)
			tap = true;
	}
	if (tap && (under || mMatch->abilities().ready(mOwnSide, 0)))
		mPowerTap = true;
}

void NetworkGameState::drawBlobby3Hud()
{
	IMGUI& imgui = getIMGUI();
	RenderManager& rm = getApp().getRenderManager();
	const AbilityState& ab = mMatch->abilities();
	std::vector<std::pair<Vector2, Vector2>> blockers;

	MatchHud::tempoPips(imgui, *mMatch);
	MatchHud::setPips(imgui, mSetsToWin, mSets[LEFT_PLAYER], mSets[RIGHT_PLAYER]);
	if (mSetWinner != NO_PLAYER)
		MatchHud::setBanner(imgui, mSetBanner, mSets[LEFT_PLAYER] + mSets[RIGHT_PLAYER], mMatch->getPlayer(mSetWinner).getName());

	// the advanced serve: the arrow and the gauge over the server's ball
	const PlayerSide server = mMatch->server();
	const Serve::Phase phase = mMatch->servePhase();
	float alpha = 0.f;
	if (mMatch->serverRepositioning())
		alpha = 0.f;
	else if (mMatch->serveStriking())
		alpha = std::max(0.f, 1.f - 5.f * mMatch->serveStrikeProgress());
	else if (phase == Serve::HOLD || phase == Serve::CHARGE || phase == Serve::LOCK)
		alpha = 1.f;
	if (mSettings.serveBeta && alpha > 0.f && server != NO_PLAYER && (!mSettings.hideOpponentServe || server == mOwnSide))
		MatchHud::serveGauge(imgui, *mMatch, mMatch->getBallPosition(), server == LEFT_PLAYER, alpha);

	const Vector2 c = powerButton();
	const Vector2 touch(MatchHud::BUTTON_TOUCH, MatchHud::BUTTON_TOUCH);
	if (serveButtonShown())
	{
		const bool on = mMatch->serveUnderChosen() || phase == Serve::LOCK;
		MatchHud::serveUnderButton(imgui, rm, c, mOwnSide, on, phase == Serve::HOLD);
		blockers.emplace_back(c - touch, c + touch);
		if (phase == Serve::HOLD && imgui.doClickArea(imgui.getNextId(), c - touch, c + touch) && BLOBBY_ON_DESKTOP)
			mPowerTap = true;
	}
	else if (mSettings.abilities)
	{
		// the own power: the big button; the opponent's: a small icon at the top
		const Ability own = ab.ability(mOwnSide, 0);
		if (own != Ability::NONE)
		{
			const bool ready = ab.ready(mOwnSide, 0) && !mMatch->powersLocked();
			MatchHud::powerButton(imgui, c, MatchHud::BUTTON_HALF, own, ready, ab.slotActive(mOwnSide, 0), ab.cooldownLeft(mOwnSide, 0));
			blockers.emplace_back(c - touch, c + touch);
			if (imgui.doClickArea(imgui.getNextId(), c - touch, c + touch) && BLOBBY_ON_DESKTOP && ab.ready(mOwnSide, 0))
				mPowerTap = true;
		}
	}
	if (mSettings.abilities)
	{
		const PlayerSide other = otherSide();
		const Ability theirs = ab.ability(other, 0);
		if (theirs != Ability::NONE)
		{
			const Vector2 o(other == LEFT_PLAYER ? 150.f : 650.f, 82.f);
			MatchHud::powerButton(imgui, o, 22.f, theirs, ab.ready(other, 0) && !mMatch->powersLocked(),
			                      ab.slotActive(other, 0), ab.cooldownLeft(other, 0));
		}
	}
	getInputMgr().setTouchBlockers(std::move(blockers));
}

const char* NetworkGameState::getStateName() const
{
	return "NetworkGameState";
}

// definition of syslog for client hosted games
void syslog(int pri, const char* format, ...)
{
	// do nothing?
}

// debug counters
int SWLS_PacketCount;
int SWLS_Connections;
int SWLS_Games;
int SWLS_GameSteps;
int SWLS_ServerEntered;
