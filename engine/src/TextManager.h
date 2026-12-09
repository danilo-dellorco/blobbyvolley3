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

/**
 * @file TextManager.h
 * @brief Contains a class which handles different languages for text translations
 */

#pragma once

#include <vector>
#include <string>
#include <map>

/// \brief class for managing the text
/// \details multilanguage support
/// the string can be loaded from a xml file
/// <string english="english" translation="translation />

class TextManager
{
	public:
		/// enumeration for strings
		enum STRING
		{
			// common labels
			LBL_OK,
			LBL_CANCEL,
			LBL_YES,
			LBL_NO,
			LBL_CONF_QUIT,
			LBL_CONTINUE,

			// labels for main menu
			MNU_LABEL_ONLINE,
			MNU_LABEL_LAN,
			MNU_LABEL_START,
			MNU_LABEL_OPTIONS,
			MNU_LABEL_REPLAY,
			MNU_LABEL_CREDITS,
			MNU_LABEL_EXIT,

			// credits
			CRD_PROGRAMMERS,
			CRD_GRAPHICS,
			CRD_THX,

			// replays
			RP_SHOW_AGAIN,
			RP_PLAY,
			RP_DELETE,
			RP_INFO,
			RP_DURATION,
			RP_RESULT,
			RP_CHECKSUM,
			RP_VERSION,
			RP_FILE_OUTDATED,
			RP_FILE_CORRUPT,
			RP_SAVE_NAME,
			RP_WAIT_REPLAY,
			RP_SAVE,

			// game texts
			GAME_WIN,
			GAME_TRY_AGAIN,
			GAME_WAITING,
			GAME_OPP_LEFT,
			GAME_PAUSED,
			GAME_QUIT,

			// network texts
			NET_SERVER_SCAN,
			NET_DIRECT_CONNECT,
			NET_SERVER_INFO,
			NET_ACTIVE_GAMES,
			NET_WAITING_PLAYER,
			NET_HOST_GAME,
			NET_CONNECTING,
			NET_DISCONNECT,
			NET_CON_FAILED,
			NET_SERVER_FULL,
			NET_STAY_ON_SERVER,
			NET_RANDOM_OPPONENT,
			NET_OPEN_GAME,
			NET_JOIN,
			NET_LEAVE,
			NET_SPEED,
			NET_POINTS,
			NET_RULES_TITLE,
			NET_RULES_BY,
			NET_CHALLENGER,

			// options
			OP_TOUCH_TYPE,
			OP_TOUCH_ARROWS,
			OP_TOUCH_DIRECT,
			OP_INPUT_OP,
			OP_GFX_OP,
			OP_MISC,
			OP_VIDEO,
			OP_FULLSCREEN,
			OP_WINDOW,
			OP_RENDER_DEVICE,
			OP_SHOW_SHADOW,
			OP_GRAPHIC_STYLE,
			OP_BLOB_COLORS,
			OP_LEFT_PLAYER,
			OP_RIGHT_PLAYER,
			OP_RED,
			OP_GREEN,
			OP_BLUE,
			OP_MORPHING,
			OP_KEYBOARD,
			OP_MOUSE,
			OP_JOYSTICK,
			OP_JUMP_BUTTON,
			OP_SET_ALL,
			OP_LEFT_KEY,
			OP_RIGHT_KEY,
			OP_JUMP_KEY,
			OP_LEFT_BUTTON,
			OP_RIGHT_BUTTON,
			OP_PRESS_MOUSE_BUTTON,
			OP_PRESS_KEY_FOR,
			OP_MOVING_LEFT,
			OP_MOVING_RIGHT,
			OP_JUMPING,
			OP_PRESS_BUTTON_FOR,
			OP_BACKGROUND,
			OP_VOLUME,
			OP_MUTE,
			OP_FPS,
			OP_BLOOD,
			OP_NETWORK_SIDE,
			OP_LEFT,
			OP_RIGHT,
			OP_SPEED,
			OP_VSLOW,
			OP_SLOW,
			OP_DEFAULT,
			OP_FAST,
			OP_VFAST,
			OP_LANGUAGE,
			OP_DIFFICULTY,
			OP_WEAK,
			OP_MEDIUM,
			OP_STRONG,
			OP_RULES,

			// Blobby Volley Enhanced UI
			ST_SETTINGS,
			ST_TAB_GAME,
			ST_TAB_GRAPHICS,
			ST_TAB_CONTROLS,
			ST_TAB_NETWORK,
			ST_BLOB_LEFT,
			ST_BLOB_RIGHT,
			ST_RAINBOW,
			ST_NAME_LEFT,
			ST_NAME_RIGHT,
			ST_ADVANCED,
			ST_BACK,
			NG_TITLE,
			NG_HUMAN,
			NG_POINTS,
			NG_PLAY,
			OP_EXPERT,
			NET_YOUR_IP,
			ST_SCREEN,
			ST_STRETCHED,
			ST_BANDS,
			ST_CUSTOMIZE,
			BE_COLOR,
			BE_EYES,
			BE_NOSE,
			BE_MOUTH,
			BE_EXTRA,
			BE_HAT,
			BE_NONE,
			ST_BALL,
			ST_ABILITIES,
			AB_CHOOSE,
			AB_ATTACK,
			AB_DEFENCE,
			AB_POWER,
			AB_NINJA,
			AB_JUMP,
			AB_SHRINK,
			AB_ORBS,
			AB_SHIELD,
			AB_POWER_D,
			AB_NINJA_D,
			AB_JUMP_D,
			AB_SHRINK_D,
			AB_ORBS_D,
			AB_SHIELD_D,
			AB_EXTRA,
			AB_HEAVY,
			AB_WALL,
			AB_GIANT,
			AB_EXTRA_D,
			AB_HEAVY_D,
			AB_WALL_D,
			AB_GIANT_D,
			AB_SUPER,
			AB_SUPER_D,
			AB_SAVED,
			AB_COOLDOWN,
			ST_AB_COOLDOWN,
			ST_AB_DOUBLE_TAP,

			MNU_LABEL_TOURNAMENT,
			MNU_LABEL_STATS,
			CRD_BV3,
			ST_DRAFT,
			ST_VIBRATION,
			ST_VIB_HITS,
			ST_VIB_POWERS,
			ST_VIB_POINTS,
			TR_TITLE,
			TR_ROUND,
			TR_POINTS,
			TR_WON,
			TR_PLAY,
			TR_RESTART,
			TR_CHAMPION,
			TR_FINAL,
			TR_SKIP,
			TR_RETRY,
			TR_MAP,
			TR_THREAT,
			TR_NO_POWERS,
			TR_YOU,
			TR_THE_END,
			TR_SURE,
			TR_BOSS,
			TR_POWERS,
			TR_UNLOCK_BG,
			ST_TAB_AUDIO,
			ST_MUSIC_MENU,
			ST_MUSIC_GAME,
			ST_MUSIC_VOLUME,
			ST_FRAME_RATE,
			ST_CHANGELOG,
			ST_RESET_STORY,
			BE_GLOW,
			BE_GLOW_LOCKED,
			AB_DUPLICATE,
			STAT_TITLE,
			STAT_PLAYED,
			STAT_WON,
			STAT_POINTS,
			STAT_POWERS,
			STAT_RALLY,
			ACH_TITLE,
			ACH_UNLOCKED,
			ACH_FIRST_WIN,
			ACH_FIRST_WIN_D,
			ACH_PERFECT,
			ACH_PERFECT_D,
			ACH_COMEBACK,
			ACH_COMEBACK_D,
			ACH_POWER_USER,
			ACH_POWER_USER_D,
			ACH_COLLECTOR,
			ACH_COLLECTOR_D,
			ACH_MARATHON,
			ACH_MARATHON_D,
			ACH_CHAMPION,
			ACH_CHAMPION_D,
			TRAIN_CHANGE,

			MNU_VS_BOT,
			MNU_VS_PLAYER,
			ST_TAB_MORE,
			PAUSE_TITLE,
			PAUSE_RESUME,
			PAUSE_RESTART,
			PAUSE_QUIT,
			GUIDE_TITLE,
			GUIDE_T_RULES,
			GUIDE_R1,
			GUIDE_R2,
			GUIDE_R3,
			GUIDE_R4,
			GUIDE_R5,
			GUIDE_R6,
			GUIDE_T_CONTROLS,
			GUIDE_C1,
			GUIDE_C2,
			GUIDE_C3,
			GUIDE_C4,
			GUIDE_C5,
			GUIDE_C6,
			GUIDE_T_PHYSICS,
			GUIDE_P1,
			GUIDE_P2,
			GUIDE_P3,
			GUIDE_P4,
			GUIDE_P5,
			GUIDE_P6,
			GUIDE_T_ATTACK,
			GUIDE_T_DEFENCE,
			GUIDE_T_MODES,
			GUIDE_M1,
			GUIDE_M2,
			GUIDE_M3,
			GUIDE_M4,
			GUIDE_M5,
			GUIDE_M6,
			GUIDE_T_RULESETS,
			GUIDE_S1,
			GUIDE_S2,
			GUIDE_S3,
			GUIDE_S4,
			GUIDE_S5,
			GUIDE_S6,
			GUIDE_S7,
			GUIDE_S8,
			GUIDE_S9,
			GUIDE_S10,
			GUIDE_S11,
			GUIDE_T_BOTS,
			GUIDE_B1,
			GUIDE_B2,
			GUIDE_B3,
			GUIDE_B4,
			GUIDE_B5,
			GUIDE_B6,
			GUIDE_B7,
			GUIDE_B8,
			GUIDE_PREV,
			GUIDE_NEXT,
			UPDATE_NOTIFICATION,

			COUNT
		};

		explicit TextManager(std::string language);

		/// returns the string identified by str
		const std::string& getString(STRING str) const;

		/// translation of a free English text (story dialogues) from the
		/// language file, the text itself if there is none
		const std::string& translate(const std::string& english) const;

		std::string getLang() const;

		/// returns count of utf-8 characters
		static const int getUTF8Length(const std::string& str);

		static const std::map<std::string, std::string>& languageNames();
	private:

		/// vector with all strings
		std::vector<std::string> mStrings;
		/// translations of texts that are not in mStrings
		std::map<std::string, std::string> mExtra;

		/// string with language name
		std::string lang;

		/// loads the language data from an xml file
		bool loadFromXML(const std::string& file);

		/// sets the strings to the default values
		void setDefault();
};
