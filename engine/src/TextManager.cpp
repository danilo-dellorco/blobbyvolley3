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
#include "TextManager.h"

/* includes */
#include <iostream>
#include <algorithm>
#include <set>

#include "tinyxml2.h"

#include "FileRead.h"

/* implementation */

TextManager::TextManager(std::string l): lang(std::move(l)) {
	mStrings.resize(COUNT);
	setDefault();

	std::string langfile = "lang_"+lang+".xml";

	bool loaded = false;
	try{
		loaded = loadFromXML(langfile);
	} catch(FileLoadException& fle) {
		std::cerr << fle.what() << std::endl;
	}

	if(!loaded){
		std::cerr << "error loading language " << langfile << "!" << std::endl;
		std::cerr << "\tfalling back to english" << std::endl;
	}
}

const std::string& TextManager::getString(STRING str) const{
	return mStrings[str];
}

const std::string& TextManager::translate(const std::string& english) const
{
	auto found = mExtra.find(english);
	return found != mExtra.end() ? found->second : english;
}

std::string TextManager::getLang() const{
	return lang;
}

const int TextManager::getUTF8Length(const std::string& str)
{
	int len = 0;
	for(const char& character : str) {
		len += (character & 0xc0) != 0x80;
	}
	return len;
}

bool TextManager::loadFromXML(const std::string& filename){
	// read and parse file
	auto language_data = FileRead::readXMLDocument(filename);

	if (language_data->Error())
	{
		std::cerr << "Warning: Parse error in " << filename;
		std::cerr << "!" << std::endl;
	}

	const auto* language = language_data->FirstChildElement("language");
	if (!language)
		return false;

	int num_strings = mStrings.size();
	int found_count = 0;

	#ifdef DEBUG
	std::set<std::string> stringsToTranslate;
	for(std::string s: mStrings)
	{
		stringsToTranslate.insert( s );
	}
	#endif // DEBUG

	// this loop assumes that the strings in the xml file are in the correct order
	//  in each step, it reads the next string element and writes it to the next position in mStrings
	for (	const auto* stringel = language->FirstChildElement("string");
			stringel;
			stringel = stringel->NextSiblingElement("string"))

	{

		/// \todo we don't check for duplicate entries!
		const char* e = stringel->Attribute("english");
		const char* t = stringel->Attribute("translation");
		if (t && e)
		{
			#ifdef DEBUG
			// remove every found element
			stringsToTranslate.erase( std::string(e) );
			#endif // DEBUG
			// search the english string and replace it with the translation
			auto found = std::find(mStrings.begin(), mStrings.end(), e);
			if(found != mStrings.end())
			{
				found_count++;
				*found = t;
			}
			// every entry, also for free texts (story), see translate()
			mExtra[e] = t;

		}
		else if(t)
		{
			std::cerr << "error in language file: english not found for " << t << std::endl;
		}
		else if(e)
		{
			std::cerr << "error in language file: translation not found for " << e << std::endl;
		}

	}

	// do we check if we got all?
	if(num_strings != found_count)
	{
		std::cerr << "missing translations: got " << found_count <<
					" out of " << num_strings << " translation entries" << std::endl;

		#ifdef DEBUG
		for(auto e : stringsToTranslate)
		{
			std::cerr << " missing " << e << "\n";
		}
		#endif // DEBUG
	}

	return true;
}

void TextManager::setDefault()
{
	// Hardcoded default language
	mStrings[LBL_OK] = "ok";
	mStrings[LBL_CANCEL] = "cancel";
	mStrings[LBL_YES] = "yes";
	mStrings[LBL_NO] = "no";
	mStrings[LBL_CONF_QUIT] = "really quit?";
	mStrings[LBL_CONTINUE] = "continue";

	mStrings[MNU_LABEL_ONLINE] = "online game";
	mStrings[MNU_LABEL_LAN] = "lan game";
	mStrings[MNU_LABEL_START] = "start";
	mStrings[MNU_LABEL_OPTIONS] = "options";
	mStrings[MNU_LABEL_REPLAY] = "watch replay";
	mStrings[MNU_LABEL_CREDITS] = "credits";
	mStrings[MNU_LABEL_EXIT] = "exit";

	mStrings[CRD_PROGRAMMERS] = "programmers:";
	mStrings[CRD_GRAPHICS] = "graphics:";
	mStrings[CRD_THX] = "special thanks at:";

	mStrings[RP_SHOW_AGAIN] = "show again";
	mStrings[RP_PLAY] = "play";
	mStrings[RP_DELETE] = "delete";
	mStrings[RP_INFO] = "info";
	mStrings[RP_DURATION] = "duration:";
	mStrings[RP_RESULT] = "result:";
	mStrings[RP_CHECKSUM] = "checksum error";
	mStrings[RP_FILE_CORRUPT] = "file is corrupt";
	mStrings[RP_VERSION] = "version error";
	mStrings[RP_FILE_OUTDATED] = "file is outdated";
	mStrings[RP_SAVE_NAME] = "name of the replay:";
	mStrings[RP_WAIT_REPLAY] = "receiving replay...";
	mStrings[RP_SAVE] = "save replay";

	mStrings[GAME_WIN] = "has won the game!";
	mStrings[GAME_TRY_AGAIN] = "try again";
	mStrings[GAME_WAITING] = "waiting for opponent...";
	mStrings[GAME_OPP_LEFT] = "opponent left the game";
	mStrings[GAME_PAUSED] = "game paused";
	mStrings[GAME_QUIT] = "quit";

	mStrings[NET_SERVER_SCAN] = "scan for servers";
	mStrings[NET_DIRECT_CONNECT] = "direct connect";
	mStrings[NET_SERVER_INFO] = "server info";
	mStrings[NET_ACTIVE_GAMES] = "games: ";
	mStrings[NET_WAITING_PLAYER] = "waiting player: ";
	mStrings[NET_HOST_GAME] = "host game";
	mStrings[NET_CONNECTING] = "connecting to server ...";
	mStrings[NET_DISCONNECT] = "disconnected from server";
	mStrings[NET_CON_FAILED] = "connection failed";
	mStrings[NET_SERVER_FULL] = "server full";
	mStrings[NET_STAY_ON_SERVER] = "stay on server";
	mStrings[NET_RANDOM_OPPONENT] = "random";
	mStrings[NET_OPEN_GAME] = "open game";
	mStrings[NET_JOIN] = "join game";
	mStrings[NET_LEAVE] = "leave game";
	mStrings[NET_SPEED] = "speed: ";
	mStrings[NET_POINTS] = "points: ";
	mStrings[NET_RULES_TITLE] = "rules: ";
	mStrings[NET_RULES_BY] = " by ";
	mStrings[NET_CHALLENGER] = "challenger: ";

	mStrings[OP_TOUCH_TYPE] = "touch input type:";
	mStrings[OP_TOUCH_ARROWS] = "arrow keys";
	mStrings[OP_TOUCH_DIRECT] = "swipe";
	mStrings[OP_INPUT_OP] = "input options";
	mStrings[OP_GFX_OP] = "graphic options";
	mStrings[OP_MISC] = "misc options";
	mStrings[OP_VIDEO] = "video settings";
	mStrings[OP_FULLSCREEN] = "fullscreen mode";
	mStrings[OP_WINDOW] = "window mode";
	mStrings[OP_RENDER_DEVICE] = "render device";
	mStrings[OP_SHOW_SHADOW] = "show shadow";
	mStrings[OP_GRAPHIC_STYLE] = "graphic style";
	mStrings[OP_BLOB_COLORS] = "blob colors";
	mStrings[OP_LEFT_PLAYER] = "left player";
	mStrings[OP_RIGHT_PLAYER] = "right player";
	mStrings[OP_RED] = "red";
	mStrings[OP_GREEN] = "green";
	mStrings[OP_BLUE] = "blue";
	mStrings[OP_MORPHING] = "morphing blob?";
	mStrings[OP_KEYBOARD] = "keyboard";
	mStrings[OP_MOUSE] = "mouse";
	mStrings[OP_JOYSTICK] = "joystick";
	mStrings[OP_JUMP_BUTTON] = "jump button";
	mStrings[OP_SET_ALL] = "set all";
	mStrings[OP_LEFT_KEY] = "left key";
	mStrings[OP_RIGHT_KEY] = "right key";
	mStrings[OP_JUMP_KEY] = "jump key";
	mStrings[OP_LEFT_BUTTON] = "left button";
	mStrings[OP_RIGHT_BUTTON] = "right button";
	mStrings[OP_PRESS_MOUSE_BUTTON] = "press mouse button for";
	mStrings[OP_PRESS_KEY_FOR] = "press key for";
	mStrings[OP_MOVING_LEFT] = "moving left";
	mStrings[OP_MOVING_RIGHT] = "moving right";
	mStrings[OP_JUMPING] = "jumping";
	mStrings[OP_PRESS_BUTTON_FOR] = "press button for";
	mStrings[OP_BACKGROUND] = "background:";
	mStrings[OP_VOLUME] = "volume:";
	mStrings[OP_MUTE] = "mute";
	mStrings[OP_FPS] = "show fps";
	mStrings[OP_BLOOD] = "contact effects";
	mStrings[OP_NETWORK_SIDE] = "network side:";
	mStrings[OP_LEFT] = "left";
	mStrings[OP_RIGHT] = "right";
	mStrings[OP_SPEED] = "gamespeed:";
	mStrings[OP_VSLOW] = "very slow";
	mStrings[OP_SLOW] = "slow";
	mStrings[OP_DEFAULT] = "default";
	mStrings[OP_FAST] = "fast";
	mStrings[OP_VFAST] = "very fast";
	mStrings[OP_LANGUAGE] = "language";
	mStrings[OP_DIFFICULTY] = "bot strength";
	mStrings[OP_WEAK] = "weak";
	mStrings[OP_MEDIUM] = "medium";
	mStrings[OP_STRONG] = "strong";
	mStrings[OP_RULES] = "rules:";
	mStrings[ST_SETTINGS] = "settings";
	mStrings[ST_TAB_GAME] = "game";
	mStrings[ST_TAB_GRAPHICS] = "graphics";
	mStrings[ST_TAB_CONTROLS] = "controls";
	mStrings[ST_TAB_NETWORK] = "network";
	mStrings[ST_BLOB_LEFT] = "left blob";
	mStrings[ST_BLOB_RIGHT] = "right blob";
	mStrings[ST_RAINBOW] = "rainbow";
	mStrings[ST_NAME_LEFT] = "left name";
	mStrings[ST_NAME_RIGHT] = "right name";
	mStrings[ST_ADVANCED] = "advanced keys";
	mStrings[ST_BACK] = "back";
	mStrings[NG_TITLE] = "new game";
	mStrings[NG_HUMAN] = "human";
	mStrings[NG_POINTS] = "points to win";
	mStrings[NG_PLAY] = "play!";
	mStrings[OP_EXPERT] = "expert";
	mStrings[NET_YOUR_IP] = "your ip:";
	mStrings[ST_SCREEN] = "screen";
	mStrings[ST_STRETCHED] = "stretched";
	mStrings[ST_BANDS] = "4:3 bands";
	mStrings[ST_CUSTOMIZE] = "customize blob";
	mStrings[BE_COLOR] = "colour";
	mStrings[BE_EYES] = "eyes";
	mStrings[BE_NOSE] = "nose";
	mStrings[BE_MOUTH] = "mouth";
	mStrings[BE_EXTRA] = "extras";
	mStrings[BE_HAT] = "hat";
	mStrings[BE_NONE] = "none";
	mStrings[ST_BALL] = "ball";
	mStrings[ST_ABILITIES] = "special abilities";
	mStrings[AB_CHOOSE] = "choose your ability";
	mStrings[AB_ATTACK] = "attack";
	mStrings[AB_DEFENCE] = "defence";
	mStrings[AB_POWER] = "power shot";
	mStrings[AB_NINJA] = "ninja";
	mStrings[AB_JUMP] = "jetpack";
	mStrings[AB_SHRINK] = "mini blob";
	mStrings[AB_ORBS] = "guardian orbs";
	mStrings[AB_SHIELD] = "shield";
	mStrings[AB_POWER_D] = "your next touch fires the ball much faster";
	mStrings[AB_NINJA_D] = "a shadow blob sets the ball up for you, its set on the 2nd touch gives you a super smash; it smashes on the 3rd";
	mStrings[AB_JUMP_D] = "hold jump to fly up; jet exhaust deflects balls underneath";
	mStrings[AB_SHRINK_D] = "your opponent shrinks for a few seconds";
	mStrings[AB_ORBS_D] = "seven orbs circle you and fire back balls that hit them";
	mStrings[AB_SHIELD_D] = "saves one point: the ball bounces off your floor or goal";
	mStrings[AB_EXTRA] = "extra touches";
	mStrings[AB_HEAVY] = "heavy ball";
	mStrings[AB_WALL] = "super wall";
	mStrings[AB_GIANT] = "giant blob";
	mStrings[AB_EXTRA_D] = "up to two touches beyond three, until the point ends";
	mStrings[AB_HEAVY_D] = "your next touch makes the ball heavy: weak reception, then lighter";
	mStrings[AB_WALL_D] = "a wall in mid-air sends attacks back (breaks after 3 hits or a super shot)";
	mStrings[AB_GIANT_D] = "you grow much bigger and jump higher for a few seconds";
	mStrings[AB_SUPER] = "super blob";
	mStrings[AB_SUPER_D] = "an aura of power: faster, higher jumps and a little harder hits for a few seconds";
	mStrings[AB_SAVED] = "saved!";
	mStrings[AB_COOLDOWN] = "recharge";
	mStrings[ST_AB_COOLDOWN] = "ability recharge";
	mStrings[ST_AB_DOUBLE_TAP] = "double tap: ability";

	mStrings[MNU_LABEL_TOURNAMENT] = "story";
	mStrings[MNU_LABEL_STATS] = "statistics";
	mStrings[CRD_BV3] = "blobby volley 3:";
	mStrings[ST_DRAFT] = "power draft";
	mStrings[ST_VIBRATION] = "vibration";
	mStrings[ST_VIB_HITS] = "vibrate on hits";
	mStrings[ST_VIB_POWERS] = "vibrate on powers";
	mStrings[ST_VIB_POINTS] = "vibrate on points";
	mStrings[TR_TITLE] = "the great liberation";
	mStrings[TR_ROUND] = "chapter";
	mStrings[TR_POINTS] = "points to win";
	mStrings[TR_WON] = "won";
	mStrings[TR_PLAY] = "challenge";
	mStrings[TR_RESTART] = "restart";
	mStrings[TR_CHAMPION] = "the ball is free again!";
	mStrings[TR_FINAL] = "final";
	mStrings[TR_SKIP] = "skip";
	mStrings[TR_RETRY] = "retry";
	mStrings[TR_MAP] = "story map";
	mStrings[TR_THREAT] = "threat";
	mStrings[TR_NO_POWERS] = "no powers for anyone";
	mStrings[TR_YOU] = "you";
	mStrings[TR_THE_END] = "the end";
	mStrings[TR_SURE] = "erase progress?";
	mStrings[TR_BOSS] = "boss";
	mStrings[TR_POWERS] = "powers";
	mStrings[TR_UNLOCK_BG] = "unlocked: the classic background!";
	mStrings[ST_TAB_AUDIO] = "audio";
	mStrings[ST_MUSIC_MENU] = "music in menus";
	mStrings[ST_MUSIC_GAME] = "music in matches";
	mStrings[ST_MUSIC_VOLUME] = "music volume";
	mStrings[ST_FRAME_RATE] = "frame rate";
	mStrings[ST_CHANGELOG] = "changelog";
	mStrings[ST_RESET_STORY] = "reset story progress";
	mStrings[BE_GLOW] = "glow";
	mStrings[BE_GLOW_LOCKED] = "win the story to unlock";
	mStrings[AB_DUPLICATE] = "duplicate!";
	mStrings[STAT_TITLE] = "statistics";
	mStrings[STAT_PLAYED] = "matches played";
	mStrings[STAT_WON] = "matches won";
	mStrings[STAT_POINTS] = "points scored";
	mStrings[STAT_POWERS] = "powers used";
	mStrings[STAT_RALLY] = "longest rally";
	mStrings[ACH_TITLE] = "achievements";
	mStrings[ACH_UNLOCKED] = "achievement unlocked:";
	mStrings[ACH_FIRST_WIN] = "first victory";
	mStrings[ACH_FIRST_WIN_D] = "win a match";
	mStrings[ACH_PERFECT] = "perfect game";
	mStrings[ACH_PERFECT_D] = "win without conceding a point";
	mStrings[ACH_COMEBACK] = "comeback";
	mStrings[ACH_COMEBACK_D] = "win after being 5 points behind";
	mStrings[ACH_POWER_USER] = "power user";
	mStrings[ACH_POWER_USER_D] = "use 50 powers";
	mStrings[ACH_COLLECTOR] = "collector";
	mStrings[ACH_COLLECTOR_D] = "use every power at least once";
	mStrings[ACH_MARATHON] = "marathon";
	mStrings[ACH_MARATHON_D] = "a rally with 15 crossings of the net";
	mStrings[ACH_CHAMPION] = "champion";
	mStrings[ACH_CHAMPION_D] = "beat the emperor";
	mStrings[TRAIN_CHANGE] = "change power";

	mStrings[MNU_VS_BOT] = "vs bot";
	mStrings[MNU_VS_PLAYER] = "vs player";
	mStrings[ST_TAB_MORE] = "...";
	mStrings[PAUSE_TITLE] = "pause";
	mStrings[PAUSE_RESUME] = "resume";
	mStrings[PAUSE_RESTART] = "restart match";
	mStrings[PAUSE_QUIT] = "quit match";
	mStrings[GUIDE_TITLE] = "game guide";
	mStrings[GUIDE_T_RULES] = "the rules";
	mStrings[GUIDE_R1] = "two blobs, one ball and a net in the middle.";
	mStrings[GUIDE_R2] = "the ball must not touch the floor on your side.";
	mStrings[GUIDE_R3] = "you may touch it up to 3 times, then it must go over.";
	mStrings[GUIDE_R4] = "every mistake gives a point to the other player.";
	mStrings[GUIDE_R5] = "default: 15 points and 2 points of lead to win.";
	mStrings[GUIDE_R6] = "the serving player waits until you touch the ball.";
	mStrings[GUIDE_T_CONTROLS] = "controls";
	mStrings[GUIDE_C1] = "swipe: the blob runs to your finger on your side.";
	mStrings[GUIDE_C2] = "arrow keys: left and right buttons on your side.";
	mStrings[GUIDE_C3] = "jump: touch the other half of the screen.";
	mStrings[GUIDE_C4] = "hold jump longer and the blob jumps higher.";
	mStrings[GUIDE_C5] = "power: the button next to the net post.";
	mStrings[GUIDE_C6] = "pause: the button at the top, with quick settings.";
	mStrings[GUIDE_T_PHYSICS] = "physics";
	mStrings[GUIDE_P1] = "the ball flies on a parabola and spins.";
	mStrings[GUIDE_P2] = "it bounces off the walls and off the top of the net.";
	mStrings[GUIDE_P3] = "where it hits your blob decides where it goes.";
	mStrings[GUIDE_P4] = "a hit on top of the head sends it straight up: a set.";
	mStrings[GUIDE_P5] = "hit it from behind to push it over the net.";
	mStrings[GUIDE_P6] = "jump to meet it high and send it down: a spike.";
	mStrings[GUIDE_T_ATTACK] = "powers: attack";
	mStrings[GUIDE_T_DEFENCE] = "powers: defence";
	mStrings[GUIDE_T_MODES] = "game modes";
	mStrings[GUIDE_M1] = "vs bot: set up a match against a bot or a friend.";
	mStrings[GUIDE_M2] = "vs player: play online or in the local network.";
	mStrings[GUIDE_M3] = "story: four tournaments and a final boss, every rival stronger.";
	mStrings[GUIDE_M4] = "training rules: no score and quick powers to try.";
	mStrings[GUIDE_M5] = "power draft: choose your power from 3 random ones.";
	mStrings[GUIDE_M6] = "statistics: your matches and the achievements.";
	mStrings[GUIDE_T_RULESETS] = "rule sets";
	mStrings[GUIDE_S1] = "default: a point for every mistake.";
	mStrings[GUIDE_S2] = "classic: you score only when you serve.";
	mStrings[GUIDE_S3] = "blitz: the first to 2 points wins.";
	mStrings[GUIDE_S4] = "one hit wonder: one touch only.";
	mStrings[GUIDE_S5] = "the double: exactly two touches every time.";
	mStrings[GUIDE_S6] = "tennis: the ball may bounce once, one touch.";
	mStrings[GUIDE_S7] = "firewall: hitting a wall gives a point away.";
	mStrings[GUIDE_S8] = "sticky mode: no jumping during the rally.";
	mStrings[GUIDE_S9] = "jumping jack: the blobs never stop jumping.";
	mStrings[GUIDE_S10] = "back defence: the first touch from the back court.";
	mStrings[GUIDE_S11] = "soccer: no net, push the ball into the goal.";
	mStrings[GUIDE_T_BOTS] = "the bots";
	mStrings[GUIDE_B1] = "bots are lua scripts in the scripts folder.";
	mStrings[GUIDE_B2] = "reduced: calm and steady, good to start.";
	mStrings[GUIDE_B3] = "com 11: plays safe and attacks on the third touch.";
	mStrings[GUIDE_B4] = "axji: quick, attacks after two touches.";
	mStrings[GUIDE_B5] = "gintonic: mixes sets and smashes, hard to read.";
	mStrings[GUIDE_B6] = "hyp: the strongest, precise and fast.";
	mStrings[GUIDE_B7] = "kicker plays soccer; strength adds delay and errors.";
	mStrings[GUIDE_B8] = "bots use their powers when they help them.";
	mStrings[GUIDE_PREV] = "previous";
	mStrings[GUIDE_NEXT] = "next";
	mStrings[UPDATE_NOTIFICATION] = "please visit https://blobbyvolley.de for a new version of blobby volley";
}

/// map to map abbreviations to full name (e.g. de to deutsch)
namespace {
	using lang_map_t = std::map<std::string, std::string>;
	lang_map_t makeLanguageNamesMap() {
		std::map<std::string, std::string> map {
				{"de", "deutsch"},
				{"en", "english"},
				{"fr", "français"},
				{"es", "español"},
				{"it", "italiano"},
				{"cs", "česky"},
		};
		return map;
	}
}

const lang_map_t& TextManager::languageNames()
{
	static lang_map_t map = makeLanguageNamesMap();
	return map;
}

