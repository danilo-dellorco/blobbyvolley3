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
 * @file SoundManager.h
 * @brief Contains a class which loads and plays sound
 */

#pragma once

#include <SDL.h>
#include <string>
#include <map>
#include <memory>
#include <vector>
#include "BlobbyDebug.h"

/// \brief struct for holding sound data
struct Sound : public ObjectCounter<Sound>
{
	Sound(const Uint8* data_, int length_, float volume_);

	const Uint8* getCurrentSample() const;
	int advance(int amount);
	bool done() const;

	const Uint8* data = nullptr;
	int length = 0;
	int position = 0;
	float volume = 1.f;
};

/*! \class SoundManager
	\brief class managing game sound.
	\details Managing loading, converting to target format, muting, setting volume
			and, of couse, playing of sounds.
*/
class SoundManager : public ObjectCounter<SoundManager>
{
	public:
		explicit SoundManager();
		~SoundManager();

		bool playSound(const std::string& filename, float volume);
		void setVolume(float volume);
		void setMute(bool mute);

		/// background music: loops \p filename (fading in, the previous track
		/// fades out); the same file again does nothing, "" fades to silence.
		/// \p baseSpeed plays the file faster or slower (and higher or lower):
		/// the same file at another base speed is another track
		void playMusic(const std::string& filename, float baseSpeed = 1.f);
		/// music loudness relative to the sound effects (0..1)
		void setMusicVolume(float volume);
		/// music playback tempo/speed multiplier (1.0 = normal)
		void setMusicSpeed(float speed);
		float getMusicSpeed() const { return mMusicSpeed; }

		// Music tracks (tools/assets/Music.java)
		static constexpr const char* MUSIC_MENU  = "sounds/music_menu.wav";
		static constexpr const char* MUSIC_MATCH = "sounds/music_match.wav";
		static constexpr const char* MUSIC_BOSS  = "sounds/music_boss.wav";   ///< story bosses
		static constexpr const char* MUSIC_EMPEROR = "sounds/music_emperor.wav";   ///< the final boss
		static constexpr const char* MUSIC_TRIUMPH = "sounds/music_triumph.wav";   ///< the emperor beaten
		/// the ng+ final (a match between friends): the menu track, faster
		static constexpr float MUSIC_FRIEND_SPEED = 1.15f;
		/// the dark self: the emperor's track, slowed down (and lower)
		static constexpr float MUSIC_DARK_SPEED = 0.8f;

		// Known Sounds
		static constexpr const char* IMPACT  = "sounds/bums.wav";
		static constexpr const char* WHISTLE = "sounds/pfiff.wav";
		static constexpr const char* CHAT    = "sounds/chat.wav";

	private:

		SDL_AudioDeviceID mAudioDevice = 0;

		/// This maps filenames to sound buffers, which are always in
		/// target format
		std::map<std::string, std::vector<Uint8>> mSoundCache;
		std::vector<Sound> mPlayingSound;
		SDL_AudioSpec mAudioSpec;

		float mVolume;
		bool mMute;
		bool mAudioLocked = false;

		// music: the playing track, and the one fading out
		struct MusicTrack
		{
			std::string name;      ///< file and base speed
			float base = 1.f;      ///< its own speed (playMusic), times mMusicSpeed
			std::shared_ptr<const std::vector<Uint8>> data;
			double position = 0.0;
			float gain = 0.f;      ///< current fade level
			float target = 0.f;    ///< 1 = fading in / playing, 0 = fading out
		};
		std::map<std::string, std::shared_ptr<const std::vector<Uint8>>> mMusicCache;
		MusicTrack mMusic, mMusicOld;
		float mMusicVolume = 0.5f;
		float mMusicSpeed = 1.0f;
		void mixMusic(MusicTrack& track, Uint8* stream, int length);

		void handleCallback(Uint8* stream, int length);

		std::vector<Uint8> loadSound(const std::string& filename) const;
		static void playCallback(void* sound_mgr, Uint8* stream, int length);
};
