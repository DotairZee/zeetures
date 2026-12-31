#pragma once

#include "Sound.h"
#include "common/audio/AudioBackend.h"
#include "common/slotmap/DenseSlotMap.h"

#include <chrono>
#include <memory>
#include <string>
#include <vector>

using fmilliseconds = std::chrono::duration<float, std::milli>;

class SoundManager {
  public:
	SoundManager();
	~SoundManager();

	void tick();
	// pitch as for playVoice (a world sound, not a voice: the creature-voice
	// switches leave it alone); underWater: muffled (UnderwaterSound.h)
	Sound playSound(std::string filename, bool loop = false, float pitch = 1.0f, bool underWater = false);
	// pitch: playback rate (1 as recorded); other rates play a resampled copy
	// made once in the user data folder's "Voice cache"
	Sound playVoice(std::string filename, float pitch = 1.0f, bool underWater = false);
	// one the player asked to hear, by a button (the Breed Builder's): heard
	// though the game's sounds or creature speech are off (owner, 2026-12-26).
	// At the player's own level for speech; if that is nothing, in full
	Sound playVoiceAsked(std::string filename, float pitch = 1.0f);

	float getVolume();
	void setVolume(float);
	bool isMuted();
	void setMuted(bool);
	bool areCreatureVoicesMuted();
	// the player's own switch for creature speech (bibble), apart from the
	// world's other sounds (isMuted/setMuted)
	bool areVoicesMutedByPlayer() const { return voices_muted; }
	void setVoicesMutedByPlayer(bool muted);
	// the player's own levels (Preferences > Sound), 0-1, on top of the
	// world's (CAOS) volume: world sounds and creature speech apart
	float playerWorldVolume() const { return player_world_volume; }
	float playerVoiceVolume() const { return player_voice_volume; }
	void setPlayerVolumes(float world, float voice);
	// a sound's volume and pan as last set (Help > Sound Report)
	bool levelsOf(Sound s, float& volume, float& pan);

  private:
	friend class Sound;
	struct SoundData {
		SoundData() = default;
		SoundData(SoundData&&) = default;
		SoundData& operator=(SoundData&&) = default;
		SoundData(const SoundData&) = delete;
		SoundData& operator=(const SoundData&) = delete;

		bool isAlive();

		AudioChannel handle{};

		bool is_creature_voice = false;
		bool asked = false; // (playVoiceAsked)
		bool positioned = false;
		float x = 0;
		float y = 0;
		float width = 0;
		float height = 0;
		float lastVolume = -1, lastPan = 0; // (as last set: SoundReport)

		std::chrono::time_point<std::chrono::steady_clock> fade_start{};
		fmilliseconds fade_length{};
	};

	DenseSlotMap<SoundData> sources;
	using SoundId = decltype(sources)::Key;

	void updateVolume(SoundData& source);
	void updateVolumes();
	SoundData* getSoundData(Sound& source);
	Sound startVoice(const std::string& name, float pitch, bool asked, bool underWater);
	Sound getNewSound(AudioChannel handle, bool is_creature_voice = false, bool asked = false);

	bool sound_effects_muted = false;
	bool voices_muted = false;
	float sound_effects_volume = 1.0;
	float player_world_volume = 1.0;
	float player_voice_volume = 1.0;

	float viewpoint_center_x;
	float viewpoint_center_y;
};

extern SoundManager soundmanager;
