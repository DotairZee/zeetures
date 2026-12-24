#include "SDLMixerBackend.h"
#include "common/devenv.h"

#include "common/Ascii.h"
#include "common/Exception.h"
#include "common/NumericCast.h"
#include "common/OutPtr.h"
#include "common/slotmap/DenseSlotMap.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_native_midi/SDL_native_midi.h>
#include <filesystem>
#include <memory>
#include <unordered_map>
#include <mutex>
#include <vector>

namespace fs = std::filesystem;

template <typename T, void (*F)(T*)>
struct deleter {
	void operator()(T* ptr) {
		F(ptr);
	}
};

using MIXAudioDeleter = deleter<MIX_Audio, MIX_DestroyAudio>;
using MIXMixerDeleter = deleter<MIX_Mixer, MIX_DestroyMixer>;
using MIXTrackDeleter = deleter<MIX_Track, MIX_DestroyTrack>;
using NativeMidiSongDeleter = deleter<NativeMidi_Song, NativeMidi_DestroySong>;
using SDLFreeDeleter = deleter<void, SDL_free>;

struct ChannelInfo {
	std::unique_ptr<MIX_Track, MIXTrackDeleter> track;
};

static std::mutex s_channels_mutex;
static DenseSlotMap<ChannelInfo> s_channels;

// Keys of tracks whose "stopped" callback has fired. The callback runs on
// SDL's audio thread while SDL_mixer holds its stream lock, so it must not
// take s_channels_mutex: the main thread holds that while calling MIX_*
// functions, which take the stream lock (lock-order inversion, deadlock).
// s_stopped_mutex is a leaf lock, never held while taking another lock.
static std::mutex s_stopped_mutex;
static std::vector<SlotMapKey> s_stopped_channels;

// Call with s_channels_mutex held, on the main thread.
static void erase_stopped_channels_locked() {
	std::vector<SlotMapKey> stopped;
	{
		std::lock_guard<std::mutex> lock(s_stopped_mutex);
		stopped.swap(s_stopped_channels);
	}
	for (auto key : stopped) {
		s_channels.erase(key);
	}
}
static std::unique_ptr<NativeMidi_Song, NativeMidiSongDeleter> s_midi;
static std::unique_ptr<MIX_Mixer, MIXMixerDeleter> s_mixer;

// Sound files decoded once and kept (the game plays the same few hundred
// files over and over; every play used to reopen and decode its file). A
// Creatures 2 Sounds folder is about 25 MB; past s_cache_limit the oldest
// entries are no longer kept. Voices played from memory are not kept.
struct CachedAudio {
	std::shared_ptr<MIX_Audio> audio;
	SDL_AudioSpec spec;
	size_t bytes;
};
static std::unordered_map<std::string, CachedAudio> s_audio_cache;
static std::vector<std::string> s_audio_cache_order;
static size_t s_audio_cache_bytes = 0;
static const size_t s_cache_limit = 64 * 1024 * 1024;

// developer aid: OPENC2E_WATCH_SOUND prints each sound as it starts
static bool watchSound() {
	static const bool on = devenv("OPENC2E_WATCH_SOUND") != nullptr;
	return on;
}

template <typename F>
static void audio_channel_to_track(AudioChannel source, F&& f) {
	std::lock_guard<std::mutex> lock(s_channels_mutex);
	erase_stopped_channels_locked();
	ChannelInfo* channel_p = s_channels.try_get(SlotMapKey::from_integral(source.handle));
	if (!channel_p) {
		return;
	}
	// Hold lock while callback is using MIX_Track pointer, so it doesn't get destroyed
	// out from under us.
	f(channel_p->track.get());
}

static AudioChannel track_to_audio_channel(std::unique_ptr<MIX_Track, MIXTrackDeleter>&& track) {
	using KeyIntegerType = decltype(SlotMapKey().to_integral());
	static_assert(sizeof(void*) >= sizeof(KeyIntegerType), "");

	MIX_Track* trackp = track.get();
	SlotMapKey key;
	{
		std::lock_guard<std::mutex> lock(s_channels_mutex);
		erase_stopped_channels_locked();
		key = s_channels.insert(ChannelInfo{std::move(track)});
	}

	MIX_SetTrackStoppedCallback(
		trackp, [](void* key_, MIX_Track*) {
			auto key = SlotMapKey::from_integral(numeric_cast<KeyIntegerType>(reinterpret_cast<uintptr_t>(key_)));
			// deferred: see s_stopped_mutex
			std::lock_guard<std::mutex> lock(s_stopped_mutex);
			s_stopped_channels.push_back(key);
		},
		reinterpret_cast<void*>(numeric_cast<uintptr_t>(key.to_integral())));

	return AudioChannel{key.to_integral()};
}

AudioBackend* SDLMixerBackend::get_instance() {
	static SDLMixerBackend s_sdl_mixer_backend;
	return &s_sdl_mixer_backend;
}

void SDLMixerBackend::play_midi_file(const std::filesystem::path& filename) {
	// TODO: also support SDL_mixer's Timidity/FluidSynth support
	// SDL takes UTF-8 paths so use u8string
	s_midi.reset(NativeMidi_LoadSong(reinterpret_cast<const char*>(filename.u8string().c_str())));
	if (!s_midi) {
		fmt::print("* SDLMixer: Couldn't load {}: {}\n", filename.string(), SDL_GetError());
		return;
	}
	NativeMidi_Start(s_midi.get(), -1); // TODO: is looping forever correct?
	const auto shortname = to_ascii_lowercase(fs::path(filename).filename().string());
	if (watchSound())
		fmt::print("INFO [SDLMixer] Playing {} looping=true\n", shortname);
}

void SDLMixerBackend::midi_set_volume(float volume) {
	NativeMidi_SetVolume(volume);
}

void SDLMixerBackend::midi_stop() {
	s_midi.reset();
}

static std::string sdl_audioformat_to_string(SDL_AudioFormat audioformat) {
	switch (audioformat) {
		case SDL_AUDIO_U8: return "u8";
		case SDL_AUDIO_S8: return "s8";
		case SDL_AUDIO_S16LE: return "s16le";
		case SDL_AUDIO_S16BE: return "s16be";
		case SDL_AUDIO_S32LE: return "s32le";
		case SDL_AUDIO_S32BE: return "s32be";
		case SDL_AUDIO_F32LE: return "f32le";
		case SDL_AUDIO_F32BE: return "f32be";
		default: return fmt::format("{}", fmt::underlying(audioformat));
	}
}

void SDLMixerBackend::init() {
	// TODO: ensure SDLBackend is in use?

	if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
		throw Exception(std::string("SDL error during sound initialization: ") + SDL_GetError());
	}

	if (!MIX_Init()) {
		printf("* SDLMixer: Mix_Init failed: %s\n", SDL_GetError());
	}

	if (!NativeMidi_Init()) {
		printf("* SDLMixer: NativeMidi_Init failed: %s\n", SDL_GetError());
	}

	s_mixer.reset(MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr));
	if (!s_mixer) {
		printf("* SDLMixer: Couldn't create mixer on default device: %s\n", SDL_GetError());
	}

	SDL_AudioSpec actual;
	if (MIX_GetMixerFormat(s_mixer.get(), &actual)) {
		fmt::print("* SDL Mixer: name={} channels={} freq={}Hz format={}\n",
			SDL_GetCurrentAudioDriver(),
			actual.channels,
			actual.freq,
			sdl_audioformat_to_string(actual.format));
	} else {
		fmt::print("* SDL Mixer: error getting format: {}\n", SDL_GetError());
	}
}

void SDLMixerBackend::shutdown() {
	{
		std::lock_guard<std::mutex> lock(s_channels_mutex);
		s_channels = {};
	}
	{
		std::lock_guard<std::mutex> lock(s_stopped_mutex);
		s_stopped_channels.clear();
	}
	s_audio_cache.clear();
	s_audio_cache_order.clear();
	s_audio_cache_bytes = 0;
	s_mixer.reset();
	MIX_Quit();

	s_midi.reset();
	NativeMidi_Quit();

	SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void SDLMixerBackend::audio_channel_set_volume(AudioChannel source, float v) {
	audio_channel_to_track(source, [&](auto* track) {
		MIX_SetTrackGain(track, v);
	});
}

static void audio_channel_set_pan(AudioChannel source, float pan) {
	audio_channel_to_track(source, [&](auto* track) {
		// Front left and right only, by gains (owner, 2026-12-18: Bunni
		// heard few of the world's sounds). MIX_SetTrack3DPosition(x = pan,
		// 0, 0) put the sound level with the listener's ears, so any pan
		// at all was fully to one side: hard left or right in stereo, and
		// on a device set up as 5.1 or 7.1, the side or rear speakers,
		// which many players don't have. Now the far side keeps a quarter
		// even at a full pan (a screen's width away, where it has faded
		// out anyway); at the screen's edge, pan 0.5, it keeps 62%.
		const float p = SDL_clamp(pan, -1.0f, 1.0f);
		MIX_StereoGains gains;
		gains.left = p > 0 ? 1.0f - 0.75f * p : 1.0f;
		gains.right = p < 0 ? 1.0f + 0.75f * p : 1.0f;
		MIX_SetTrackStereo(track, &gains);
	});
}

std::string SDLMixerBackend::describe() {
	std::string out = fmt::format("driver {}", SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "(none)");
	SDL_AudioSpec mixer;
	if (s_mixer && MIX_GetMixerFormat(s_mixer.get(), &mixer))
		out += fmt::format("; mixing {} channels at {} Hz ({})", mixer.channels, mixer.freq, sdl_audioformat_to_string(mixer.format));
	else
		out += "; no mixer";
	SDL_AudioSpec dev;
	int frames = 0;
	if (SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &dev, &frames))
		out += fmt::format("; the default output: {} channels{} at {} Hz, {} frames a buffer", dev.channels,
			dev.channels == 6 ? " (5.1)" : dev.channels == 8 ? " (7.1)" : dev.channels == 4 ? " (quad)" : dev.channels == 2 ? " (stereo)" : dev.channels == 1 ? " (mono)" : "", dev.freq, frames);
	int n = 0;
	if (SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n)) {
		out += fmt::format("\nplayback devices ({}):", n);
		for (int i = 0; i < n; i++) {
			const char* name = SDL_GetAudioDeviceName(ids[i]);
			SDL_AudioSpec spec;
			int f = 0;
			std::string ch = SDL_GetAudioDeviceFormat(ids[i], &spec, &f) ? fmt::format(", {} channels", spec.channels) : "";
			out += fmt::format("\n  {}{}", name ? name : "(unnamed)", ch);
		}
		SDL_free(ids);
	}
	return out;
}

void SDLMixerBackend::audio_channel_set_pan(AudioChannel source, float pan) {
	return ::audio_channel_set_pan(source, pan);
}

void SDLMixerBackend::audio_channel_fade_out(AudioChannel source, int32_t milliseconds) {
	audio_channel_to_track(source, [&](auto* track) {
		MIX_StopTrack(track, MIX_TrackMSToFrames(track, milliseconds));
	});
}

AudioState SDLMixerBackend::audio_channel_get_state(AudioChannel source) {
	AudioState result = AUDIO_STOPPED;
	audio_channel_to_track(source, [&](auto* track) {
		if (MIX_TrackPlaying(track)) {
			result = AUDIO_PLAYING;
		}
	});
	return result;
}

void SDLMixerBackend::audio_channel_stop(AudioChannel source) {
	audio_channel_to_track(source, [&](auto* track) {
		// Call MIX_StopTrack fading out over one frame to avoid segfaults:
		// https://github.com/libsdl-org/SDL_mixer/issues/852
		MIX_StopTrack(track, 1);
	});
}

// decodes a WAV (the stream is closed); nullptr if it cannot
static std::shared_ptr<MIX_Audio> load_sdl_io(const std::string& name, SDL_IOStream* io, SDL_AudioSpec& spec, size_t& bytes) {
	// Use SDL_LoadWAV because MIX_LoadAudio will read loop points from WAV files
	// and then loop the sound forever, which we don't want. See https://github.com/libsdl-org/SDL_mixer/issues/847
	// These Creatures 1 files have loop points: fall, kito, kitp, tele, pian, show, hmle, hdsk, hfml, sqek
	std::unique_ptr<uint8_t, SDLFreeDeleter> data;
	uint32_t datalen = 0;
	if (!SDL_LoadWAV_IO(io, true, &spec, out_ptr(data), &datalen)) {
		printf("* SDLMixer: error loading %s: %s\n", name.c_str(), SDL_GetError());
		return {};
	}
	MIX_Audio* audio = MIX_LoadRawAudio(s_mixer.get(), data.get(), datalen, &spec);
	if (!audio) {
		printf("* SDLMixer: error loading %s: %s\n", name.c_str(), SDL_GetError());
		return {};
	}
	bytes = datalen;
	return std::shared_ptr<MIX_Audio>(audio, MIX_DestroyAudio);
}

static AudioChannel play_audio(MIX_Audio* audio, const SDL_AudioSpec& spec, const std::string& name, const std::string& shortname, bool looping, bool silent, int64_t loop_start = -1, int64_t loop_end = -1) {
	std::unique_ptr<MIX_Track, MIXTrackDeleter> track(MIX_CreateTrack(s_mixer.get()));
	if (!track) {
		printf("* SDLMixer: error creating track for %s: %s\n", name.c_str(), SDL_GetError());
		return {};
	}
	MIX_SetTrackAudio(track.get(), audio);

	if (looping) {
		MIX_SetTrackLoops(track.get(), -1);
	}

	MIX_Track* trackp = track.get();
	auto channel = track_to_audio_channel(std::move(track));

	// set initial panning, which will reduce volume a bit
	// (assumes mono audio, which isn't always true, there are a few true stereo WAV files)
	audio_channel_set_pan(channel, 0.0f);

	if (silent)
		MIX_SetTrackGain(trackp, 0.0f); // the caller sets its volume next

	// now start the track (with a start played once, then a part of it
	// looped: play_clip_with_intro)
	if (looping && loop_end > 0) {
		SDL_PropertiesID props = SDL_CreateProperties();
		SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, -1);
		SDL_SetNumberProperty(props, MIX_PROP_PLAY_MAX_FRAME_NUMBER, loop_end);
		SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOP_START_FRAME_NUMBER, std::max<int64_t>(0, loop_start));
		MIX_PlayTrack(trackp, props);
		SDL_DestroyProperties(props);
	} else
		MIX_PlayTrack(trackp, 0);

	if (watchSound())
		fmt::print("INFO [SDLMixer] Playing {} format={}/{}Hz/{}{}\n", shortname, spec.channels, spec.freq, sdl_audioformat_to_string(spec.format), looping ? " looping=true" : "");

	return channel;
}

static AudioChannel play_sdl_io(const std::string& name, const std::string& shortname, SDL_IOStream* io, bool looping, bool silent = false) {
	SDL_AudioSpec spec;
	size_t bytes = 0;
	auto audio = load_sdl_io(name, io, spec, bytes);
	if (!audio)
		return {};
	// (the track holds its own reference to the audio)
	return play_audio(audio.get(), spec, name, shortname, looping, silent);
}

AudioChannel SDLMixerBackend::play_clip(const fs::path& filename, bool looping, bool silent) {
	return play_clip_with_intro_impl(filename, looping, silent, -1, -1);
}

AudioChannel SDLMixerBackend::play_clip_with_intro(const fs::path& filename, int64_t loop_start, int64_t loop_end, bool silent) {
	return play_clip_with_intro_impl(filename, true, silent, loop_start, loop_end);
}

AudioChannel SDLMixerBackend::play_clip_with_intro_impl(const fs::path& filename, bool looping, bool silent, int64_t loop_start, int64_t loop_end) {
	// SDL takes UTF-8 paths so use u8string
	const auto shortname = to_ascii_lowercase(filename.filename().string());
	// (UTF-8: path::string() cannot give every Windows path)
	const auto u8name = filename.u8string();
	const std::string key(reinterpret_cast<const char*>(u8name.c_str()), u8name.size());
	auto it = s_audio_cache.find(key);
	if (it == s_audio_cache.end()) {
		CachedAudio c;
		c.audio = load_sdl_io(key, SDL_IOFromFile(reinterpret_cast<const char*>(filename.u8string().c_str()), "rb"), c.spec, c.bytes);
		if (!c.audio)
			return {};
		while (s_audio_cache_bytes + c.bytes > s_cache_limit && !s_audio_cache_order.empty()) {
			auto old = s_audio_cache.find(s_audio_cache_order.front());
			if (old != s_audio_cache.end()) {
				s_audio_cache_bytes -= old->second.bytes;
				s_audio_cache.erase(old);
			}
			s_audio_cache_order.erase(s_audio_cache_order.begin());
		}
		s_audio_cache_bytes += c.bytes;
		s_audio_cache_order.push_back(key);
		it = s_audio_cache.emplace(key, std::move(c)).first;
	}
	return play_audio(it->second.audio.get(), it->second.spec, key, shortname, looping, silent, loop_start, loop_end);
}

AudioChannel SDLMixerBackend::play_wav_data(const std::string& name, const uint8_t* buf, size_t size, bool looping) {
	return play_sdl_io(name, name, SDL_IOFromMem((void*)buf, size), looping);
}