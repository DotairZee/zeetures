#include "SoundReport.h"

#include "Camera.h"
#include "Engine.h"
#include "SoundManager.h"
#include "World.h"
#include "common/audio/AudioBackend.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <fmt/core.h>
#include <map>
#include <vector>

namespace SoundReport {

namespace {

struct Event {
	double seconds; // since the game started
	unsigned int tick;
	std::string file;
	Outcome what;
	const char* by;
	float volume, pan;
};

constexpr size_t KEEP = 400; // the latest sounds kept
std::deque<Event> s_events;
std::map<std::string, std::array<int, (size_t)Outcome::NUM>> s_byFile;
std::array<int, (size_t)Outcome::NUM> s_totals{};
const auto s_start = std::chrono::steady_clock::now();

const char* outcomeWords(Outcome o) {
	switch (o) {
		case Outcome::PLAYED: return "played";
		case Outcome::OFF_SCREEN: return "not played: off screen";
		case Outcome::NOT_HEARD: return "not played: muffled";
		case Outcome::MISSING: return "not played: no such file";
		case Outcome::NO_DEVICE: return "not played: no audio device";
		default: return "?";
	}
}

} // namespace

void note(const std::string& file, Outcome what, const char* by, float volume, float pan) {
	if (file.empty())
		return;
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - s_start).count();
	s_events.push_back({seconds, world.worldtickcount, file, what, by ? by : "", volume, pan});
	if (s_events.size() > KEEP)
		s_events.pop_front();
	s_byFile[file][(size_t)what]++;
	s_totals[(size_t)what]++;
}

std::string text(const std::string& header) {
	std::string out = "Zeetures sound report\n" + header + "\n\n";
	// the device
	AudioBackend* backend = get_audio_backend();
	std::string device = backend ? backend->describe() : "";
	out += "Audio: " + (device.empty() ? std::string("no audio device (sounds are off)") : device) + "\n";
	// the settings
	out += fmt::format("Sounds: volume {:.0f}%{}; creatures' voices {}\n", soundmanager.getVolume() * 100, soundmanager.isMuted() ? ", muted" : "",
		soundmanager.areVoicesMutedByPlayer() ? "muted" : "on");
	if (engine.camera)
		out += fmt::format("View: {} x {} px of the world at zoom {:.0f}% (sounds play for objects on screen; they fade out between half a screen and a screen and a half from its middle)\n",
			engine.camera->getWidth(), engine.camera->getHeight(), engine.zoom * 100);
	out += fmt::format("World tick {}\n\n", world.worldtickcount);
	// the totals
	int all = 0;
	for (int n : s_totals)
		all += n;
	out += fmt::format("Sounds asked for since the game started: {}\n", all);
	for (size_t i = 0; i < (size_t)Outcome::NUM; i++)
		if (s_totals[i])
			out += fmt::format("  {}: {}\n", outcomeWords((Outcome)i), s_totals[i]);
	// each file, the most asked for first
	std::vector<std::pair<std::string, std::array<int, (size_t)Outcome::NUM>>> files(s_byFile.begin(), s_byFile.end());
	auto sum = [](const std::array<int, (size_t)Outcome::NUM>& a) {
		int n = 0;
		for (int v : a)
			n += v;
		return n;
	};
	std::sort(files.begin(), files.end(), [&](auto& a, auto& b) { return sum(a.second) != sum(b.second) ? sum(a.second) > sum(b.second) : a.first < b.first; });
	out += fmt::format("\nBy sound ({} different; asked / played / off screen / muffled / no such file / no device):\n", files.size());
	for (size_t i = 0; i < files.size() && i < 120; i++) {
		auto& t = files[i].second;
		out += fmt::format("  {:<12} {:>5} {:>5} {:>5} {:>5} {:>5} {:>5}\n", files[i].first, sum(t), t[0], t[1], t[2], t[3], t[4]);
	}
	// the latest
	out += fmt::format("\nThe latest {} (seconds since the game started, world tick, sound, command, what became of it; volume and pan, -1 left to 1 right):\n", s_events.size());
	for (auto& e : s_events) {
		out += fmt::format("  {:8.1f} {:>8} {:<12} {:<6} {}", e.seconds, e.tick, e.file, e.by, outcomeWords(e.what));
		if (e.what == Outcome::PLAYED && e.volume >= 0)
			out += fmt::format(" (volume {:.2f}, pan {:+.2f})", e.volume, e.pan);
		out += "\n";
	}
	return out;
}

} // namespace SoundReport
