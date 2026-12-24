#include "CrashReport.h"

#include "ImGuiUtils.h"
#include "PathResolver.h"
#include "SoundReport.h"
#include "World.h"
#include "common/devenv.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_platform.h>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <imgui.h>
#include <string>
#include <vector>
#include <zlib.h>

namespace fs = std::filesystem;

namespace Openc2eImgui {

const char* ZeeturesVersion(); // (C2ToolBar.cpp)

namespace {

constexpr const char* kIssuePage = "https://github.com/DotairZee/zeetures/issues/new";

bool s_open = false;
std::string s_made; // the report made this time (its path), or empty
std::string s_error;

// What goes into a report: the crash file (Windows writes one when Zeetures
// crashes, main.cpp), the last session's log (the one that crashed, once
// Zeetures has been started again), and this session's.
struct Part {
	const char* file;
	const char* what;
};
const Part kParts[] = {
	{"zeetures-crash.dmp", "the crash file"},
	{"zeetures-log-previous.txt", "the last session's log"},
	{"zeetures-log.txt", "this session's log"},
};

std::string whenText(const fs::path& p) {
	std::error_code ec;
	auto t = fs::last_write_time(p, ec);
	if (ec)
		return "";
	// (file time to system time by the two clocks' "now": MSVC's file_clock
	// has no to_sys)
	auto sys = std::chrono::system_clock::now() + std::chrono::duration_cast<std::chrono::system_clock::duration>(t - fs::file_time_type::clock::now());
	std::time_t tt = std::chrono::system_clock::to_time_t(sys);
	char buf[64];
	std::strftime(buf, sizeof buf, "%d %B %Y, %H:%M", std::localtime(&tt));
	return buf[0] == '0' ? buf + 1 : buf;
}

std::vector<uint8_t> readAll(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void put16(std::vector<uint8_t>& o, uint16_t v) {
	o.push_back(v & 0xff);
	o.push_back(v >> 8);
}
void put32(std::vector<uint8_t>& o, uint32_t v) {
	for (int i = 0; i < 4; i++)
		o.push_back((v >> (8 * i)) & 0xff);
}

// a zip file of the named files, each deflated (zlib, raw)
bool writeZip(const fs::path& out, const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files, std::string& err) {
	std::vector<uint8_t> zip, central;
	uint16_t count = 0;
	// (each file dated now, as DOS keeps time)
	std::time_t now = std::time(nullptr);
	std::tm* lt = std::localtime(&now);
	const uint16_t dosTime = (uint16_t)((lt->tm_hour << 11) | (lt->tm_min << 5) | (lt->tm_sec / 2));
	const uint16_t dosDate = (uint16_t)(((lt->tm_year - 80) << 9) | ((lt->tm_mon + 1) << 5) | lt->tm_mday);
	for (auto& [name, data] : files) {
		uLongf bound = compressBound((uLong)data.size()) + 64;
		std::vector<uint8_t> packed(bound);
		z_stream zs{};
		if (deflateInit2(&zs, Z_BEST_COMPRESSION, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
			err = "couldn't start compressing";
			return false;
		}
		zs.next_in = const_cast<Bytef*>(data.data());
		zs.avail_in = (uInt)data.size();
		zs.next_out = packed.data();
		zs.avail_out = (uInt)packed.size();
		int r = deflate(&zs, Z_FINISH);
		uLong packedSize = zs.total_out;
		deflateEnd(&zs);
		if (r != Z_STREAM_END) {
			err = "couldn't compress " + name;
			return false;
		}
		packed.resize(packedSize);
		uint32_t crc = (uint32_t)crc32(0L, data.data(), (uInt)data.size());
		uint32_t offset = (uint32_t)zip.size();
		// local header
		put32(zip, 0x04034b50);
		put16(zip, 20), put16(zip, 0), put16(zip, 8), put16(zip, dosTime), put16(zip, dosDate);
		put32(zip, crc), put32(zip, (uint32_t)packed.size()), put32(zip, (uint32_t)data.size());
		put16(zip, (uint16_t)name.size()), put16(zip, 0);
		zip.insert(zip.end(), name.begin(), name.end());
		zip.insert(zip.end(), packed.begin(), packed.end());
		// its entry in the central directory
		put32(central, 0x02014b50);
		put16(central, 20), put16(central, 20), put16(central, 0), put16(central, 8), put16(central, dosTime), put16(central, dosDate);
		put32(central, crc), put32(central, (uint32_t)packed.size()), put32(central, (uint32_t)data.size());
		put16(central, (uint16_t)name.size()), put16(central, 0), put16(central, 0), put16(central, 0), put16(central, 0);
		put32(central, 0), put32(central, offset);
		central.insert(central.end(), name.begin(), name.end());
		count++;
	}
	uint32_t cdOffset = (uint32_t)zip.size();
	zip.insert(zip.end(), central.begin(), central.end());
	put32(zip, 0x06054b50);
	put16(zip, 0), put16(zip, 0), put16(zip, count), put16(zip, count);
	put32(zip, (uint32_t)central.size()), put32(zip, cdOffset), put16(zip, 0);
	std::ofstream f(out, std::ios::binary);
	f.write((const char*)zip.data(), (std::streamsize)zip.size());
	if (!f) {
		err = "couldn't write " + out.string();
		return false;
	}
	return true;
}

fs::path reportFolder() {
	std::error_code ec;
	if (const char* d = SDL_GetUserFolder(SDL_FOLDER_DESKTOP); d && *d && fs::is_directory(d, ec))
		return fs::path(d);
	return storageBaseDirectory();
}

std::string systemText() {
	return fmt::format("Zeetures {} on {}", ZeeturesVersion(), SDL_GetPlatform());
}

bool makeReport() {
	s_error.clear();
	std::vector<std::pair<std::string, std::vector<uint8_t>>> files;
	std::string about = systemText() + "\n";
	for (auto& part : kParts) {
		fs::path p = storageBaseDirectory() / part.file;
		std::error_code ec;
		if (!fs::exists(p, ec))
			continue;
		files.emplace_back(part.file, readAll(p));
		about += fmt::format("{}: {}\n", part.file, whenText(p));
	}
	if (files.empty()) {
		s_error = "There is no crash file or log to send.";
		return false;
	}
	files.emplace_back("about.txt", std::vector<uint8_t>(about.begin(), about.end()));
	std::time_t now = std::time(nullptr);
	char date[32];
	std::strftime(date, sizeof date, "%Y-%m-%d %H%M", std::localtime(&now));
	fs::path out = reportFolder() / fmt::format("Zeetures crash report {}.zip", date);
	if (!writeZip(out, files, s_error))
		return false;
	s_made = out.string();
	fmt::print("* Crash report: {}\n", s_made);
	return true;
}

std::string urlEncode(const std::string& s) {
	std::string o;
	for (unsigned char c : s) {
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
			o += (char)c;
		else
			o += fmt::format("%{:02X}", c);
	}
	return o;
}

// ---- the sound report ----

bool s_soundOpen = false;
std::string s_soundMade, s_soundError;

bool makeSoundReport() {
	s_soundError.clear();
	std::time_t now = std::time(nullptr);
	char date[32];
	std::strftime(date, sizeof date, "%Y-%m-%d %H%M", std::localtime(&now));
	fs::path out = reportFolder() / fmt::format("Zeetures sound report {}.txt", date);
	std::string text = SoundReport::text(systemText());
	std::ofstream f(out, std::ios::binary);
	f << text;
	if (!f) {
		s_soundError = "Couldn't write " + out.string();
		return false;
	}
	s_soundMade = out.string();
	fmt::print("* Sound report: {}\n", s_soundMade);
	return true;
}

void openSoundIssuePage() {
	std::string name = s_soundMade.empty() ? std::string("the report") : fs::path(s_soundMade).filename().string();
	std::string body = fmt::format(
		"**Which sounds don't you hear?** (the sea, machines, creatures, ...)\n\n\n\n"
		"**Speakers or headphones?** And if you know it, what your computer's sound settings call them (stereo, 5.1, 7.1 ...):\n\n\n\n"
		"**The report:** drag \"{}\" from your Desktop into this box.\n\n"
		"({})\n",
		name, systemText());
	std::string url = fmt::format("{}?title={}&body={}", kIssuePage, urlEncode("Sound: "), urlEncode(body));
	SDL_OpenURL(url.c_str());
}

void openIssuePage() {
	std::string name = s_made.empty() ? std::string("the report") : fs::path(s_made).filename().string();
	std::string body = fmt::format(
		"**What were you doing when Zeetures crashed?**\n\n\n\n"
		"**The report:** drag \"{}\" from your Desktop into this box.\n\n"
		"({})\n",
		name, systemText());
	std::string url = fmt::format("{}?title={}&body={}", kIssuePage, urlEncode("Crash: "), urlEncode(body));
	SDL_OpenURL(url.c_str());
}

} // namespace

void OpenSoundReport() {
	s_soundOpen = true;
	s_soundMade.clear();
	s_soundError.clear();
}

void DrawSoundReport() {
	// developer aid: OPENC2E_TEST_SOUND_REPORT=TICKS makes a report once
	// the world has run that many ticks (and opens the window)
	static long testAt = devenv("OPENC2E_TEST_SOUND_REPORT") ? std::atol(devenv("OPENC2E_TEST_SOUND_REPORT")) : -1;
	if (testAt >= 0 && world.worldtickcount >= (unsigned long)testAt) {
		testAt = -1;
		OpenSoundReport();
		makeSoundReport();
	}
	if (!s_soundOpen)
		return;
	ImGui::SetNextWindowSizeConstraints(ImVec2(420, 0), ImVec2(620, FLT_MAX));
	if (!ImGui::Begin("Sound Report", &s_soundOpen, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
		ImGui::End();
		return;
	}
	ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
	ImGui::TextUnformatted("If you don't hear some of the world's sounds, this report helps the people who make Zeetures find out why.");
	ImGui::Spacing();
	ImGui::TextUnformatted("1. Play for a while where the sounds are missing, then make the report: a text file on your Desktop.");
	ImGui::TextUnformatted("2. Open the report page (on GitHub, which needs a free account), say which sounds you don't hear, and drag the file into the box.");
	ImGui::Spacing();
	ImGui::SeparatorText("What goes in it");
	ImGui::BulletText("your sound device and its speaker setup (stereo, 5.1 ...)");
	ImGui::BulletText("your sound settings and the size of the view");
	ImGui::BulletText("the last few hundred sounds the world asked for, and whether each played");
	ImGui::TextDisabled("It names the game's sound files and your sound devices; nothing else, and nothing is sent until you send it.");
	ImGui::PopTextWrapPos();
	ImGui::Spacing();
	if (ImGui::Button("Make the report"))
		makeSoundReport();
	ImGui::SameLine();
	if (ImGui::Button("Open the report page"))
		openSoundIssuePage();
	if (!s_soundMade.empty()) {
		ImGui::Text("Made: %s", fs::path(s_soundMade).filename().string().c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Show it")) {
			std::string folder = "file://" + fs::path(s_soundMade).parent_path().string();
			SDL_OpenURL(folder.c_str());
		}
	}
	if (!s_soundError.empty())
		ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s", s_soundError.c_str());
	ImGui::End();
}

void OpenCrashReport() {
	s_open = true;
	s_made.clear();
	s_error.clear();
}

void DrawCrashReport() {
	// developer aid: OPENC2E_TEST_CRASH_REPORT makes a report once the
	// window is first drawn (and opens the window)
	static bool test = devenv("OPENC2E_TEST_CRASH_REPORT") != nullptr;
	if (test) {
		test = false;
		OpenCrashReport();
		makeReport();
	}
	if (!s_open)
		return;
	ImGui::SetNextWindowSizeConstraints(ImVec2(420, 0), ImVec2(620, FLT_MAX));
	if (!ImGui::Begin("Report a Crash", &s_open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
		ImGui::End();
		return;
	}
	ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
	ImGui::TextUnformatted("If Zeetures crashed or froze, you can send its report to the people who make it, so they can find out why.");
	ImGui::Spacing();
	ImGui::TextUnformatted("1. Make the report: a zip file on your Desktop.");
	ImGui::TextUnformatted("2. Open the report page (on GitHub, which needs a free account), say what you were doing, and drag the zip into the box.");
	ImGui::Spacing();
	ImGui::SeparatorText("What goes in it");
	bool any = false;
	for (auto& part : kParts) {
		fs::path p = storageBaseDirectory() / part.file;
		std::error_code ec;
		if (!fs::exists(p, ec))
			continue;
		any = true;
		ImGui::BulletText("%s (%s)", part.what, whenText(p).c_str());
	}
	if (!any)
		ImGui::TextDisabled("Nothing yet: no crash file or log has been written.");
	ImGui::TextDisabled("The logs say what the game was doing, and name your worlds, your creatures, and your computer's folders. Nothing else is sent, and nothing is sent until you send it.");
	ImGui::PopTextWrapPos();
	ImGui::Spacing();
	ImGui::BeginDisabled(!any);
	if (ImGui::Button("Make the report"))
		makeReport();
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Open the report page"))
		openIssuePage();
	if (!s_made.empty()) {
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
		ImGui::Text("Made: %s", fs::path(s_made).filename().string().c_str());
		ImGui::PopTextWrapPos();
		ImGui::SameLine();
		if (ImGui::SmallButton("Show it")) {
			std::string folder = "file://" + fs::path(s_made).parent_path().string();
			SDL_OpenURL(folder.c_str());
		}
	}
	if (!s_error.empty())
		ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s", s_error.c_str());
	ImGui::End();
}

} // namespace Openc2eImgui
