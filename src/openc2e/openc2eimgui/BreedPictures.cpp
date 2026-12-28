// Saving a breed's body parts as PNGs (BreedPictures.h).

#include "BreedPictures.h"

#include "BreedBuilderInternal.h"
#include "Breeds.h"
#include "DataFolder.h"
#include "FileDialogs.h"
#include "PathResolver.h"
#include "common/Ascii.h"
#include "common/Exception.h"
#include "common/devenv.h"
#include "creatures/Achievements.h"
#include "creatures/BreedSlots.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/pngImage.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fmt/format.h>
#include <fstream>
#include <mutex>
#include <vector>

namespace fs = std::filesystem;

using namespace Openc2eImgui;

namespace BreedPictures {

namespace {

struct Sheet { // one of the game's files
	fs::path from, to; // (to: the folder its pictures go in)
	char part;
};
struct Job {
	std::string label;
	fs::path folder;
	std::vector<Sheet> sheets;
	size_t next = 0;
	int saved = 0, unread = 0;
};

std::mutex s_mutex; // (the folder window may answer from another thread)
std::string s_chosen;
bool s_answered = false;

BreedInfo s_breed; // whose, while the folder window is open
bool s_asking = false;
Who s_who = HATCHERY;
Job s_job;
bool s_working = false;
std::string s_news;

void SDLCALL FolderChosen(void*, const char* const* files, int) {
	std::lock_guard<std::mutex> lock(s_mutex);
	s_chosen = files && *files ? *files : "";
	s_answered = true;
}

std::string PartFolder(char part) {
	for (auto& p : Openc2eImgui::Builder::PARTS)
		if (p.letter == part)
			return p.name;
	return fmt::format("Part {}", part);
}

const char* const READ_ME = R"(The pictures of {0}, saved by Zeetures.

Each folder is a sex, then an age, then a body part. "Far" is the arm or leg
on the side away from you when the creature faces right, "near" the one
toward you.

right-1 to right-4   facing right, at the four angles the part turns through
left-1 to left-4     facing left, the same
front                toward you
back                 away from you

A creature of an age with no folder here wears the pictures of the nearest
younger age that has one, and grows into the next when it is old enough.

A head has these ten for each of its six feelings, with the eyes open and shut.

The background is see-through. Keep it so, and keep a picture's size if you
mean it to go back where it came from. The Breed Builder takes these
pictures: Advanced, on the Sprites tab.

The game's own pictures belong to its makers, and a breed pack's to the people
who drew it. Ask them before you share pictures made from theirs.
)";

void start(const BreedInfo& b, const fs::path& in) {
	Job job;
	job.label = BreedLabel(b);
	for (int female = 0; female < 2; female++)
		for (int age = 0; age < 7; age++)
			for (char part = 'a'; part <= 'n'; part++) {
				// (as the game looks for it: imageManager::getImage)
				const std::string stem = fmt::format("{}{}{}{}", part, b.species + (female ? 4 : 0), age, breedSlotName(b.slot));
				for (const char* ext : {".png", ".s16", ".c16", ".spr"}) {
					const fs::path file = findImageFile(stem + ext);
					std::error_code ec;
					if (file.empty() || !fs::is_regular_file(file, ec))
						continue;
					job.sheets.push_back({file, fs::path(female ? "Female" : "Male") / fmt::format("{} {}", age + 1, Openc2eImgui::Builder::AGES[age]) / PartFolder(part), part});
					break;
				}
			}
	if (job.sheets.empty()) {
		s_news = "This breed has no pictures to save.";
		return;
	}
	// never into a folder that is there: what an artist has drawn over since
	// they were last saved is in it
	const std::string name = folderName(job.label);
	std::error_code ec;
	for (int n = 1;; n++) {
		job.folder = in / DataFolder::fromUtf8(n == 1 ? name : fmt::format("{} {}", name, n));
		if (!fs::exists(job.folder, ec))
			break;
	}
	fs::create_directories(job.folder, ec);
	if (ec) {
		s_news = fmt::format("Couldn't make a folder there: {}", ec.message());
		return;
	}
	std::ofstream(job.folder / "Read me.txt") << fmt::format(fmt::runtime(READ_ME), job.label);
	s_job = std::move(job);
	s_working = true;
}

// one of the game's files; false if a PNG could not be written
bool save(const Sheet& sheet) {
	MultiImage pictures;
	try {
		pictures = ImageUtils::ReadImage(sheet.from);
	} catch (const std::exception& e) {
		fmt::print(stderr, "warning: {} can't be read ({}); not saved\n", DataFolder::utf8(sheet.from), e.what());
		s_job.unread++;
		return true;
	}
	try {
		const fs::path folder = s_job.folder / sheet.to;
		bool made = false;
		for (size_t i = 0; i < pictures.size(); i++) {
			const auto pic = Openc2eImgui::Builder::FromImage(pictures[i]);
			// (nothing in it: the tails of a breed without one)
			bool drawn = false;
			for (size_t p = 3; p < pic.px.size() && !drawn; p += 4)
				drawn = pic.px[p] != 0;
			if (!drawn)
				continue;
			if (!made)
				made = true, fs::create_directories(folder);
			WritePngFile(Openc2eImgui::Builder::ToImage(pic), folder / pictureName(sheet.part, (int)i));
			s_job.saved++;
		}
	} catch (const std::exception& e) {
		s_news = fmt::format("Stopped after {} pictures: {}", s_job.saved, e.what());
		return false;
	}
	return true;
}

} // namespace

std::string folderName(const std::string& breed) {
	std::string s;
	for (char c : breed)
		s += (unsigned char)c < 32 || std::string("\\/:*?\"<>|").find(c) != std::string::npos ? '-' : c;
	while (!s.empty() && (s.back() == ' ' || s.back() == '.'))
		s.pop_back();
	while (!s.empty() && (s.front() == ' ' || s.front() == '.'))
		s.erase(0, 1);
	return (s.empty() ? "Breed" : s) + " pictures";
}

std::string pictureName(char part, int frame) {
	std::string name;
	for (char c : PartFolder(part))
		if (c != ',')
			name += c == ' ' ? '-' : to_ascii_lowercase(c);
	const int of = part == 'a' ? 120 : 10; // (BreedBuilder.cpp: how the game's pictures are ordered)
	if (frame >= of)
		return fmt::format("{}-extra-{}.png", name, frame - of + 1);
	if (part == 'a')
		name += fmt::format("-{}-{}", to_ascii_lowercase(std::string(Openc2eImgui::Builder::EXPRESSIONS[frame / 20])), (frame / 10) % 2 ? "shut" : "open");
	const int view = frame % 10;
	return name + (view == 8 ? "-front" : view == 9 ? "-back" : fmt::format("-{}-{}", view < 4 ? "right" : "left", view % 4 + 1)) + ".png";
}

void ask(const BreedInfo& breed, Who who) {
	if (busy())
		return;
	s_who = who;
	s_breed = breed;
	s_asking = true;
	FileDialogs::openFolder("breed-pictures", FolderChosen, nullptr);
}

bool busy() {
	return s_asking || s_working;
}

void tick() {
	// developer aid: OPENC2E_TEST_BREED_PICTURES="species,slot letter" (e.g.
	// "0,l") saves that breed's, where OPENC2E_TEST_FILE_DIALOG says
	if (static bool tried = false; !tried && devenv("OPENC2E_TEST_BREED_PICTURES")) {
		tried = true;
		char letter[8] = {};
		int species;
		if (sscanf(devenv("OPENC2E_TEST_BREED_PICTURES"), "%d,%7s", &species, letter) == 2)
			if (const BreedInfo* b = FindBreed(species, breedSlotFromName(letter)))
				ask(*b);
	}
	if (s_asking) {
		std::string chosen;
		{
			std::lock_guard<std::mutex> lock(s_mutex);
			if (!s_answered)
				return;
			s_answered = false;
			chosen.swap(s_chosen);
		}
		s_asking = false;
		if (!chosen.empty())
			start(s_breed, DataFolder::fromUtf8(chosen));
	}
	if (!s_working)
		return;
	const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(25);
	while (s_job.next < s_job.sheets.size()) {
		if (!save(s_job.sheets[s_job.next++])) {
			s_working = false;
			return;
		}
		if (std::chrono::steady_clock::now() >= until)
			break;
	}
	if (s_job.next < s_job.sheets.size()) {
		s_news = fmt::format("Saving the pictures of {}: {} of {} files ...", s_job.label, s_job.next, s_job.sheets.size());
		return;
	}
	s_working = false;
	s_news = fmt::format("Saved {} pictures of {} in {}.{}", s_job.saved, s_job.label, DataFolder::utf8(s_job.folder),
		s_job.unread ? fmt::format(" ({} of its files couldn't be read.)", s_job.unread) : "");
	fmt::print("* {}\n", s_news);
	if (s_job.saved)
		Achievements::note("tracing_paper");
}

bool news(std::string& message, Who who) {
	if (s_news.empty() || who != s_who)
		return false;
	message = std::move(s_news);
	s_news.clear();
	return true;
}

} // namespace BreedPictures

/* vim: set noet: */
