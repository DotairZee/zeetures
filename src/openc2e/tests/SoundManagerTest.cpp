// A voice the player asks to hear (the Breed Builder's play buttons) is heard
// though the game's sounds, or creature speech, are off (owner, 2026-12-26);
// the creatures' own stay silent.
#include "Engine.h"
#include "PathResolver.h"
#include "SoundManager.h"
#include "common/audio/NullAudioBackend.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <vector>

namespace fs = std::filesystem;

namespace {
// (a backend once set stays, so after the test it is as the null one)
struct Playing : NullAudioBackend {
	bool on = true;
	AudioState audio_channel_get_state(AudioChannel) override { return on ? AUDIO_PLAYING : AUDIO_STOPPED; }
};
} // namespace

TEST(SoundManager, AVoiceAskedForIsHeardWithSoundOff) {
	static Playing backend;
	set_audio_backend(&backend);
	const std::vector<DataDirectory> was = data_directories;
	const int version = engine.version;
	const fs::path at = fs::temp_directory_path() / "zeetures-asked-voice-test";
	fs::remove_all(at);
	fs::create_directories(at / "Sounds");
	std::ofstream(at / "Sounds" / "tokk.wav") << "RIFF";
	data_directories = {DataDirectory(at)};
	engine.version = 2;

	SoundManager m;
	auto volume = [&](Sound s) {
		float v = -1, pan = 0;
		EXPECT_TRUE(m.levelsOf(s, v, pan));
		return v;
	};
	Sound theirs = m.playVoice("tokk"), asked = m.playVoiceAsked("tokk");
	EXPECT_FLOAT_EQ(volume(theirs), 1);
	EXPECT_FLOAT_EQ(volume(asked), 1);
	// speech turned down: both quieter
	m.setPlayerVolumes(1, 0.4f);
	EXPECT_FLOAT_EQ(volume(theirs), 0.4f);
	EXPECT_FLOAT_EQ(volume(asked), 0.4f);
	// speech off, then all sound off, while they play or before
	m.setVoicesMutedByPlayer(true);
	m.setMuted(true);
	m.setVolume(0);
	EXPECT_FLOAT_EQ(volume(theirs), 0);
	EXPECT_FLOAT_EQ(volume(asked), 0.4f);
	EXPECT_FLOAT_EQ(volume(m.playVoice("tokk")), 0);
	EXPECT_FLOAT_EQ(volume(m.playVoiceAsked("tokk")), 0.4f);
	// its level at nothing is off too
	m.setPlayerVolumes(0, 0);
	EXPECT_FLOAT_EQ(volume(asked), 1);

	backend.on = false;
	data_directories = was;
	engine.version = version;
	fs::remove_all(at);
}
