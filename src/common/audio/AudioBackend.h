/*
 *  AudioBackend.h
 *  openc2e
 *
 *  Created by Bryan Donlan on Sun Aug 12 2007.
 *  Copyright (c) 2007 Bryan Donlan. All rights reserved.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#pragma once

#include "AudioChannel.h"
#include "AudioState.h"

#include <filesystem>
#include <memory>
#include <stdint.h>
#include <string>

class AudioBackend {
  public:
	virtual ~AudioBackend() {}
	virtual void init() = 0;
	virtual void shutdown() = 0;

	// silent: started at no volume, for a caller that sets the volume at
	// once (else the first moments play at full volume: a "peep" through
	// muted sound, owner 2026-11-14)
	virtual AudioChannel play_clip(const std::filesystem::path& filename, bool looping = false, bool silent = false) = 0;
	virtual AudioChannel play_wav_data(const std::string& name, const uint8_t* data, size_t size, bool looping = false) = 0;
	// a looping clip with a start that plays once: from its beginning to
	// loop_end (sample frames), then from loop_start to loop_end over and
	// over. A backend that can't loops the whole clip.
	virtual AudioChannel play_clip_with_intro(const std::filesystem::path& filename, int64_t loop_start, int64_t loop_end, bool silent = false) {
		(void)loop_start;
		(void)loop_end;
		return play_clip(filename, true, silent);
	}

	virtual void audio_channel_set_volume(AudioChannel, float) = 0;
	virtual void audio_channel_set_pan(AudioChannel, float pan) = 0;
	// the device in words, for Help > Sound Report (empty: no device)
	virtual std::string describe() { return ""; }
	virtual void audio_channel_fade_out(AudioChannel, int32_t milliseconds) = 0;
	virtual AudioState audio_channel_get_state(AudioChannel) = 0;
	virtual void audio_channel_stop(AudioChannel) = 0;

	virtual void play_midi_file(const std::filesystem::path& filename) = 0;
	virtual void midi_set_volume(float) = 0;
	virtual void midi_stop() = 0;
};

// global instance
AudioBackend* get_audio_backend();
void set_audio_backend(AudioBackend*);