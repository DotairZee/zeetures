#include "ClipRecorder.h"

#include "Agent.h"
#include "Camera.h"
#include "ClipFrames.h"
#include "CompoundPart.h"
#include "Engine.h"
#include "PathResolver.h"
#include "PointerAgent.h"
#include "World.h"
#include "common/backend/Backend.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/Creature.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h" // (readPlayerSetting)
#include "openc2eimgui/ReportFiles.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_thread.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fmt/format.h>
#include <fstream>
#include <imgui.h>
#include <imgui_internal.h> // (which window the pointer is over)
#include <limits>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace ClipRecorder {

namespace {

constexpr int kEveryMs = 100; // between pictures
constexpr int kWidest = 800; // pictures are kept no larger than this
constexpr size_t kGifLimit = 9500000; // (GitHub takes images of up to 10 MB)
// Packed pictures: over the first of these, only every other one is taken, and
// over twice as much every fourth (a GIF of so much is five a second or fewer
// in any case: ClipFrames.cpp's stages). The last thirty seconds are cut short
// at the second, and a recording stops at the third; a view that never stops
// scrolling for the whole two minutes stays under it.
constexpr size_t kMuchMemory = 64u * 1024 * 1024;
constexpr size_t kMostKept = 160u * 1024 * 1024;
constexpr size_t kMostMemory = 224u * 1024 * 1024;
constexpr size_t kMostWaiting = 4; // pictures not packed yet
constexpr size_t kLogLines = 200;
constexpr int64_t kNever = std::numeric_limits<int64_t>::max();

int64_t nowMs() {
	using namespace std::chrono;
	static const auto began = steady_clock::now();
	return duration_cast<milliseconds>(steady_clock::now() - began).count();
}

// ---- what the threads share ----

struct Waiting {
	ScreenFrame frame;
	int64_t ms;
};

struct Shared {
	std::mutex lock;
	std::condition_variable changed;
	std::deque<Waiting> queue;
	bool packing = false; // the packer has one in hand
	bool ending = false;
	ClipFrames frames;
	// from when pictures are needed: by the recording, by the last thirty
	// seconds (as an age), and by a GIF about to be made
	int64_t recordFrom = kNever, saveFrom = kNever;
	bool keeping = false;
	std::thread packer;

	// (the lock held)
	void letGo(int64_t now) {
		const int64_t kept = keeping ? now - kKeptSeconds * 1000 : kNever;
		const int64_t from = std::min({recordFrom, saveFrom, kept});
		if (from == kNever)
			frames.clear();
		else
			frames.forgetBefore(from);
	}
};
// (never destroyed: a thread may still be at work when the program ends)
Shared& shared() {
	static Shared* s = new Shared;
	return *s;
}

void packPictures() {
	Shared& s = shared();
	std::unique_lock<std::mutex> hold(s.lock);
	while (true) {
		s.changed.wait(hold, [&] { return s.ending || !s.queue.empty(); });
		if (s.queue.empty())
			return;
		Waiting w = std::move(s.queue.front());
		s.queue.pop_front();
		s.packing = true;
		hold.unlock();
		ClipPicture p = clipPicture(w.frame, kWidest);
		w.frame = {};
		hold.lock();
		s.frames.add(w.ms, std::move(p));
		s.letGo(w.ms);
		// (kMostKept)
		while (s.keeping && s.recordFrom == kNever && s.saveFrom == kNever && s.frames.bytes() > kMostKept) {
			const size_t before = s.frames.count();
			s.frames.forgetBefore(s.frames.oldest() + 2 * kEveryMs * 20);
			if (s.frames.count() == before)
				break;
		}
		s.packing = false;
		s.changed.notify_all();
	}
}

// ---- the main thread's ----

// where things stood, once a second: the start and the end of whatever is
// saved are among these
struct Moment {
	int64_t ms;
	unsigned int tick;
	int x, y; // the middle of the view
	float zoom;
	uintmax_t logSize;
};

struct Press {
	int64_t ms;
	std::string what;
};

struct Making {
	std::thread thread;
	std::atomic<bool> done{false}, cancelled{false};
	std::atomic<float> progress{0};
	// (the thread's until done)
	fs::path gif, text;
	std::string error, told;
	int64_t from = 0;
};

struct Main {
	bool recording = false;
	int64_t recordStart = 0;
	bool keeping = false, keepingRead = false;
	int64_t nextDue = 0;
	std::deque<Moment> moments;
	std::deque<Press> presses;
	std::unique_ptr<Making> making;
	fs::path gif, text;
	std::string error;
	unsigned int finished = 0;
};
Main& state() {
	static Main* m = new Main; // (never destroyed, as above)
	return *m;
}

bool wanted() {
	Main& m = state();
	if (!m.recording && !m.keeping)
		return false;
	const int64_t now = nowMs();
	if (now < m.nextDue)
		return false;
	int every = kEveryMs;
	{
		Shared& s = shared();
		std::lock_guard<std::mutex> hold(s.lock);
		if (s.queue.size() >= kMostWaiting)
			return false; // (a computer with no core to spare: this one is missed)
		if (const size_t held = s.frames.bytes(); held > 2 * kMuchMemory)
			every *= 4;
		else if (held > kMuchMemory)
			every *= 2;
	}
	m.nextDue = std::max(m.nextDue + every, now + every / 2);
	return true;
}

void take(ScreenFrame&& f) {
	Shared& s = shared();
	std::lock_guard<std::mutex> hold(s.lock);
	if (!s.packer.joinable())
		s.packer = std::thread(packPictures);
	s.queue.push_back({std::move(f), nowMs()});
	s.changed.notify_all();
}

fs::path logFile() {
	return storageBaseDirectory() / "zeetures-log.txt";
}

uintmax_t logSize() {
	fflush(stdout);
	fflush(stderr);
	std::error_code ec;
	const uintmax_t n = fs::file_size(logFile(), ec);
	return ec ? 0 : n;
}

void noteMoment(int64_t now) {
	Moment n{now, world.worldtickcount, 0, 0, engine.zoom, logSize()};
	if (engine.camera) {
		n.x = (int)engine.camera->getXCentre();
		n.y = (int)engine.camera->getYCentre();
	}
	state().moments.push_back(n);
}

// what may be forgotten of the moments and presses: all before this
void forgetNotes(int64_t before) {
	Main& m = state();
	while (m.moments.size() > 1 && m.moments[1].ms <= before)
		m.moments.pop_front();
	while (!m.presses.empty() && m.presses.front().ms < before)
		m.presses.pop_front();
}

void notePress(std::string what) {
	Main& m = state();
	m.presses.push_back({nowMs(), std::move(what)});
	if (m.presses.size() > 1000)
		m.presses.pop_front();
}

const char* buttonName(int b) {
	return b == 0 ? "left" : b == 1 ? "right" : "middle";
}

// presses on the kits, menus, and bars, which the hand never gets
void noteWindowPresses() {
	const ImGuiIO& io = ImGui::GetIO();
	if (!io.WantCaptureMouse)
		return;
	for (int b = 0; b < 3; b++) {
		if (!ImGui::IsMouseClicked(b))
			continue;
		std::string name = "a window";
		if (const ImGuiWindow* w = ImGui::GetCurrentContext()->HoveredWindow) {
			if (w->RootWindow)
				w = w->RootWindow;
			std::string n = w->Name;
			n = n.substr(0, n.find("##"));
			if (n == "MainMenuBar")
				name = "the menu bar or toolbars";
			else if (n == "Statusbar")
				name = "the status bar";
			else if (n.empty() || (w->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_ChildMenu)))
				name = "a menu or list";
			else
				name = "the window \"" + n + "\"";
		}
		const ImVec2 corner = ImGui::GetMainViewport()->Pos;
		notePress(fmt::format("{} button on {}, at {:.0f}, {:.0f} in the game window", buttonName(b), name, io.MousePos.x - corner.x, io.MousePos.y - corner.y));
	}
}

const char* kindOf(const Agent* creature) {
	return creature->genus == 1 ? "norn" : creature->genus == 2 ? "grendel" : creature->genus == 3 ? "ettin" : "creature";
}

// "2 6 3", with its name in the catalogue if it has one, or a creature's kind
std::string whatItIs(Agent* a) {
	return a->identify() + (dynamic_cast<CreatureAgent*>(a) ? fmt::format(" ({})", kindOf(a)) : "");
}

std::string selectedText() {
	Agent* a = world.selectedcreature.get();
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	if (!ca || !ca->getCreature())
		return "none";
	std::string stage = format_as(ca->getCreature()->getStage());
	for (char& c : stage)
		c = (char)std::tolower((unsigned char)c);
	return fmt::format("{}, {}{}", kindOf(a), stage, ca->getCreature()->isAlive() ? "" : " (dead)");
}

// what the log said from one of its sizes to another
std::string logBetween(uintmax_t from, uintmax_t to) {
	if (to < from)
		from = 0; // (started afresh on the way: main.cpp tendLog)
	constexpr uintmax_t kMost = 256 * 1024;
	if (to - from > kMost)
		from = to - kMost;
	std::ifstream in(logFile(), std::ios::binary);
	std::string text((size_t)(to - from), '\0');
	in.seekg((std::streamoff)from);
	in.read(text.data(), (std::streamsize)text.size());
	text.resize((size_t)std::max<std::streamsize>(0, in.gcount()));
	text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
	return text;
}

std::string safeText(const std::string& text) {
	std::vector<std::string> homes, names;
	auto home = [&](const char* h) {
		if (!h || !*h)
			return;
		homes.push_back(h);
		std::string last = h;
		while (!last.empty() && (last.back() == '/' || last.back() == '\\'))
			last.pop_back();
		last = last.substr(last.find_last_of("/\\") + 1);
		if (last.size() >= 3)
			names.push_back(last);
	};
	home(SDL_GetUserFolder(SDL_FOLDER_HOME));
	home(std::getenv("HOME"));
	home(std::getenv("USERPROFILE"));
	for (const char* key : {"USER", "USERNAME", "LOGNAME"})
		if (const char* n = std::getenv(key); n && *n)
			names.push_back(n);
	// (accounts that are nobody's name, and words the log uses)
	names.erase(std::remove_if(names.begin(), names.end(), [](const std::string& n) {
		return n == "root" || n == "user" || n == "home" || n == "User" || n == "Users" || n == "admin" || n == "Administrator";
	}),
		names.end());
	return withoutPrivateThings(text, homes, names);
}

std::string textFile(const std::string& title, int64_t from, int64_t to) {
	Main& m = state();
	const Moment* first = nullptr;
	for (auto& n : m.moments)
		if (!first || n.ms <= from)
			first = &n;
	const Moment& last = m.moments.back();
	std::string o = title + "\n\n";
	o += ReportFiles::systemText() + "\n";
	o += fmt::format("Length: {:.1f} seconds\n", (to - from) / 1000.0);
	o += fmt::format("World tick: {} at the start, {} at the end\n", first->tick, last.tick);
	o += fmt::format("Middle of the view: {}, {} at the start, {}, {} at the end\n", first->x, first->y, last.x, last.y);
	o += fmt::format("Zoom: {:.0f}%, speed: {:.0f}x{}\n", last.zoom * 100, engine.speed, world.paused ? ", paused" : "");
	const ImVec2 size = ImGui::GetMainViewport()->Size;
	const float dense = std::max(0.01f, ImGui::GetIO().DisplayFramebufferScale.x);
	o += fmt::format("Game window: {:.0f} by {:.0f} (screen scale {:.0f}%)\n", size.x, size.y, dense * 100);
	o += "Selected creature: " + selectedText() + "\n";
	o += "\nMouse presses (seconds into the clip; places in the world, and what was there as family genus species):\n";
	bool any = false;
	for (auto& p : m.presses)
		if (p.ms >= from && p.ms <= to) {
			any = true;
			o += fmt::format("{:6.1f}  {}\n", (p.ms - from) / 1000.0, p.what);
		}
	if (!any)
		o += "  none\n";
	const std::string log = lastLines(logBetween(first->logSize, last.logSize), kLogLines);
	o += fmt::format("\nThe game's log during the clip (its last {} lines at most):\n", kLogLines);
	o += log.empty() ? "  nothing\n" : log;
	if (o.back() != '\n')
		o += '\n';
	return safeText(o);
}

bool writeFile(const fs::path& p, const char* data, size_t size) {
	std::ofstream f(p, std::ios::binary);
	f.write(data, (std::streamsize)size);
	f.close();
	if (f)
		return true;
	std::error_code ec;
	fs::remove(p, ec); // (no half a file)
	return false;
}

// the GIF's own thread
void make(Making* k, int64_t from, int64_t to, std::string text) {
	SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
	const auto began = std::chrono::steady_clock::now();
	Shared& s = shared();
	ClipReel reel;
	size_t held;
	{
		std::unique_lock<std::mutex> hold(s.lock);
		s.changed.wait(hold, [&] { return !s.packing && (s.queue.empty() || s.queue.front().ms > to); });
		reel = s.frames.reel(from, to);
		held = s.frames.bytes();
		s.saveFrom = kNever;
		s.letGo(to);
	}
	try {
		const ClipGif gif = makeClipGif(reel, kGifLimit, [k](float p) {
			k->progress = p;
			return !k->cancelled;
		});
		if (k->cancelled) {
			k->error = "It was stopped before it was finished.";
		} else if (gif.bytes.empty()) {
			k->error = "There was nothing to make a clip of.";
		} else {
			text += fmt::format("\nThe picture: {} by {}, up to {:.0f} a second, {:.1f} MB{}\n", gif.width, gif.height, 1000.0 / gif.everyMs, gif.bytes.size() / 1e6,
				gif.shortened ? fmt::format(" (only the last {:.0f} seconds fitted)", gif.seconds) : "");
			// (the text first: a GIF without it is never left as if whole)
			if (!writeFile(k->text, text.data(), text.size()) || !writeFile(k->gif, reinterpret_cast<const char*>(gif.bytes.data()), gif.bytes.size())) {
				std::error_code ec;
				fs::remove(k->text, ec);
				k->error = "Couldn't write to " + ReportFiles::folderName() + ".";
			} else {
				const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
				k->told = fmt::format("* Clip saved: {} ({}x{}, {} pictures, {:.1f} s, {:.2f} MB; {} pictures kept in {:.1f} MB; made in {:.1f} s, {} tries)\n",
					ReportFiles::toUtf8(k->gif), gif.width, gif.height, gif.pictures, gif.seconds, gif.bytes.size() / 1e6, reel.frames.size(), held / 1e6, took, gif.tries);
			}
		}
	} catch (const std::exception& e) {
		k->error = std::string("The clip could not be made: ") + e.what();
	}
	k->done = true;
}

void makeOf(int64_t from) {
	Main& m = state();
	const int64_t to = nowMs();
	noteMoment(to);
	m.gif.clear();
	m.text.clear();
	m.error.clear();
	m.making = std::make_unique<Making>();
	Making& k = *m.making;
	// a name not taken yet
	const std::string base = "Zeetures clip " + ReportFiles::stamp();
	std::string name = base;
	std::error_code ec;
	const fs::path folder = ReportFiles::folder();
	for (int n = 2; fs::exists(folder / (name + ".gif"), ec) || fs::exists(folder / (name + ".txt"), ec); n++)
		name = fmt::format("{} ({})", base, n);
	k.gif = folder / (name + ".gif");
	k.text = folder / (name + ".txt");
	std::string text = textFile(name, from, to);
	{
		Shared& s = shared();
		std::lock_guard<std::mutex> hold(s.lock);
		s.saveFrom = from;
		s.recordFrom = kNever;
	}
	k.thread = std::thread(make, &k, from, to, std::move(text));
}

// the GIF is made, or not: said on the main thread
void finishMaking() {
	Main& m = state();
	m.making->thread.join();
	m.error = m.making->error;
	if (m.error.empty()) {
		m.gif = m.making->gif;
		m.text = m.making->text;
		fmt::print("{}", m.making->told);
	} else
		fmt::print("* Clip: {}\n", m.error);
	m.making.reset();
	m.finished++;
}

void connect() {
	static bool connected = false;
	if (connected)
		return;
	connected = true;
	get_backend()->setFrameSink({wanted, take});
}

} // namespace

void tick() {
	Main& m = state();
	if (m.making && m.making->done) {
		const bool good = m.making->error.empty();
		finishMaking();
		if (good)
			Achievements::note("caught_on_camera");
	}
	if (!keeping() && !m.recording)
		return;
	const int64_t now = nowMs();
	if (m.moments.empty() || now - m.moments.back().ms >= 1000)
		noteMoment(now);
	if (ImGui::GetCurrentContext())
		noteWindowPresses();
	forgetNotes(std::min(m.recording ? m.recordStart : kNever, m.keeping ? now - kKeptSeconds * 1000 : kNever));
	if (m.recording && (now - m.recordStart >= kLongestSeconds * 1000 || memoryUsed() > kMostMemory))
		stop();
}

void start() {
	Main& m = state();
	if (m.recording || m.making)
		return;
	connect();
	forgetMade();
	m.recordStart = nowMs();
	m.nextDue = 0;
	if (!m.keeping) {
		m.moments.clear();
		m.presses.clear();
	}
	noteMoment(m.recordStart);
	{
		Shared& s = shared();
		std::lock_guard<std::mutex> hold(s.lock);
		s.recordFrom = m.recordStart;
	}
	m.recording = true;
	fmt::print("* Clip: recording\n");
}

void stop() {
	Main& m = state();
	if (!m.recording)
		return;
	m.recording = false;
	fmt::print("* Clip: recorded {:.1f} s\n", (nowMs() - m.recordStart) / 1000.0);
	makeOf(m.recordStart);
}

bool recording() {
	return state().recording;
}

double recordedSeconds() {
	return state().recording ? (nowMs() - state().recordStart) / 1000.0 : 0.0;
}

static void keep(bool on) {
	state().keeping = on;
	if (on)
		connect();
	Shared& s = shared();
	std::lock_guard<std::mutex> hold(s.lock);
	s.keeping = on;
	if (!on)
		s.letGo(nowMs());
}

bool keeping() {
	Main& m = state();
	if (!m.keepingRead) {
		m.keepingRead = true;
		if (readPlayerSetting("clip-keep") == "1")
			keep(true);
	}
	return m.keeping;
}

void setKeeping(bool on) {
	if (keeping() == on)
		return;
	keep(on);
	writePlayerSetting("clip-keep", on ? "1" : "0");
}

double keptSeconds() {
	if (!state().keeping)
		return 0;
	Shared& s = shared();
	std::lock_guard<std::mutex> hold(s.lock);
	if (s.frames.count() == 0)
		return 0;
	return std::clamp((nowMs() - s.frames.oldest()) / 1000.0, 0.0, (double)kKeptSeconds);
}

void saveLast() {
	Main& m = state();
	if (m.making || m.recording || !m.keeping)
		return;
	const int64_t now = nowMs();
	int64_t from = now - kKeptSeconds * 1000;
	{
		Shared& s = shared();
		std::lock_guard<std::mutex> hold(s.lock);
		if (s.frames.count() == 0)
			return;
		from = std::max(from, s.frames.oldest());
	}
	fmt::print("* Clip: the last {:.1f} s\n", (now - from) / 1000.0);
	makeOf(from);
}

bool making() {
	return state().making != nullptr;
}

float madeSoFar() {
	return state().making ? state().making->progress.load() : 0.0f;
}

const fs::path& madeGif() {
	return state().gif;
}

const fs::path& madeText() {
	return state().text;
}

const std::string& error() {
	return state().error;
}

void forgetMade() {
	Main& m = state();
	m.gif.clear();
	m.text.clear();
	m.error.clear();
}

unsigned int finished() {
	return state().finished;
}

size_t memoryUsed() {
	Shared& s = shared();
	std::lock_guard<std::mutex> hold(s.lock);
	return s.frames.bytes();
}

void noteWorldPress(unsigned int button, int x, int y) {
	Main& m = state();
	if (!m.recording && !m.keeping)
		return;
	const int b = button == buttonleft ? 0 : button == buttonright ? 1 : button == buttonmiddle ? 2 : -1;
	if (b < 0)
		return; // (the wheel)
	// what a click there meets, or what would be picked up, or what is there
	CompoundPart* part = world.partAt(x, y, true, false, b == 0);
	Agent* under = part ? part->getParent() : nullptr;
	if (!under && b == 1)
		if (CompoundPart* p = world.partAt(x, y, true, true, false))
			under = p->getParent();
	std::string what = under ? whatItIs(under) : std::string("nothing");
	if (!under)
		if (Agent* behind = world.agentAt(x, y, false, false))
			what = "nothing that can be pressed; " + whatItIs(behind) + " is there";
	std::string holding;
	if (Agent* hand = world.hand(); hand && hand->carrying)
		holding = ", the hand holding " + whatItIs(hand->carrying.get());
	notePress(fmt::format("{} button at {}, {}: {}{}", buttonName(b), x, y, what, holding));
}

void beforeQuit() {
	if (state().recording && !state().making)
		stop();
}

void finishAtQuit(const std::function<void()>& beat) {
	Main& m = state();
	if (m.making) {
		fmt::print("* Clip: finishing it before the program ends\n");
		get_backend()->hideWindows();
		// (developer aid: OPENC2E_TEST_CLIP_WAIT=MS gives up that soon)
		const char* sooner = devenv("OPENC2E_TEST_CLIP_WAIT");
		const int64_t began = nowMs(), longest = sooner ? std::atoi(sooner) : 20000;
		while (!m.making->done) {
			if (nowMs() - began > longest)
				m.making->cancelled = true;
			if (beat)
				beat();
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
		}
		finishMaking();
	}
	m.recording = m.keeping = false;
	Shared& s = shared();
	{
		std::lock_guard<std::mutex> hold(s.lock);
		s.queue.clear();
		s.ending = true;
	}
	s.changed.notify_all();
	if (s.packer.joinable())
		s.packer.join();
}

std::string withoutNames(const std::string& text) {
	return safeText(text);
}

} // namespace ClipRecorder
