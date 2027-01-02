// The breeds a new one can start from (owner, 2026-12-29: "I want to be able
// to start from any breed that is currently installed"): the game's own, and
// those the player has put in. Their pictures and joints are read here, as
// the game itself would show them: a pack's missing ages, sexes, faces, and
// body data are made up for in the same ways as on a living creature
// (SkeletalCreature::skeletonInit).
//
// A project holds only which breed a part is from. The game's own are always
// in the same slots; an installed breed can be removed, or put back in
// another slot, so the project holds its name and its pack's file too, and
// finds it again by those. The pictures are read when they are needed, and
// go into the breed when it is installed, but never into a zip: they are
// their makers' (BreedBuilderExport.cpp).

#include "BreedBuilderInternal.h"
#include "Breeds.h"
#include "PathResolver.h"
#include "madeart/MadeArt.h"
#include "creatures/BodyDataMatch.h"
#include "creatures/BorgNorns.h"
#include "creatures/BreedSlots.h"
#include "creatures/BreedTraits.h"
#include "creatures/PartMend.h"
#include "common/creaturesImage.h"
#include "fileformats/attFile.h"
#include "fileformats/ImageUtils.h"
#include "common/io/FileReader.h"

#include <algorithm>
#include <fmt/format.h>
#include <imgui.h>
#include <map>

namespace fs = std::filesystem;

namespace Openc2eImgui::Builder {

namespace {

// (the slots Creatures 2 itself came with; any others there are packs')
int LastOfTheGames(int species) {
	return species == 0 ? 10 : species <= 2 ? 0 : -1;
}

std::vector<std::vector<Pt>> JointsOf(const attFile& a) {
	std::vector<std::vector<Pt>> out;
	for (unsigned l = 0; l < a.nolines; l++) {
		std::vector<Pt> line;
		for (unsigned k = 0; k + 1 < a.noattachments[l]; k += 2)
			line.push_back({(float)a.attachments[l][k], (float)a.attachments[l][k + 1]});
		out.push_back(line);
	}
	return out;
}

// a file's pictures, as they are on a living creature: with the faces that are
// drawn in as the game reads them (madeart/: the C1 norns' and grendels'),
// and the black the grendels' pictures lost (the last gaps in their hair too:
// imageManager::specksFilled)
std::vector<Pic> PicturesOf(const std::string& stem, const fs::path& file) {
	std::vector<::Image> images;
	if (MadeArt::replacesGame(stem))
		if (auto made = MadeArt::make(stem))
			images = made->images;
	if (images.empty()) {
		for (auto& im : ImageUtils::ReadImage(file))
			images.push_back(im);
		if (MadeArt::mendGrendelPart(images) && stem[0] == 'a')
			for (auto& im : images)
				im = ImageUtils::FillSpecks(im, 8);
	}
	std::vector<Pic> out;
	for (auto& im : images)
		out.push_back(FromImage(im));
	return out;
}

PartSet LoadPartFiles(const std::string& stem) {
	PartSet s;
	fs::path img = findImageFile(stem + ".s16");
	fs::path att = findBodyDataFile(stem + ".att");
	if (img.empty() || att.empty())
		return s;
	try {
		s.frames = PicturesOf(stem, img);
		FileReader r(att);
		s.joints = JointsOf(ReadAttFile(r));
	} catch (const std::exception&) {
		return {};
	}
	s.stem = stem;
	return s;
}

// one file of an installed breed's, mended as the game mends it
PartSet LoadInstalled(int pi, int species, bool female, int age, int slot) {
	PartSet s;
	const char part = PARTS[pi].letter;
	const std::string stem = Stem(pi, species, female, age, slot);
	const fs::path img = findImageFile(stem + ".s16");
	if (img.empty() || BorgNorns::leftOut(part, species, female, age, slot))
		return s;
	try {
		s.frames = PicturesOf(stem, img);
	} catch (const std::exception&) {
		return {};
	}
	if (s.frames.empty())
		return s;
	// (a head with its plain face only, or a view short)
	const size_t have = s.frames.size();
	for (size_t i = have, need = pi == 1 ? 120 : 10; i < need; i++)
		s.frames.push_back(s.frames[std::min(i % 10, have - 1)]);
	const attFile* other = BorgNorns::isPack(species, slot) ? BorgNorns::joints(part, species, female, age, slot) : nullptr;
	if (!other)
		if (const fs::path att = findBodyDataFile(stem + ".att"); !att.empty())
			try {
				FileReader r(att);
				s.joints = JointsOf(ReadAttFile(r));
			} catch (const std::exception&) {
				s.joints.clear();
			}
	if (!other && s.joints.size() < 10)
		other = BodyDataMatch::joints(part, species, female, age, slot);
	else if (!other && !BreedTraits::of(species, slot)) {
		const PartMend::Mended& mended = PartMend::mend(part, species, female, age, slot);
		if (mended.image)
			for (unsigned int f = 0; f < std::min<size_t>(mended.image->numframes(), s.frames.size()); f++)
				s.frames[f] = FromImage(mended.image->getImageForFrame(f));
		other = mended.joints ? &mended.att : BodyDataMatch::better(part, species, female, age, slot);
	}
	if (other)
		s.joints = JointsOf(*other);
	s.stem = stem;
	return s;
}

bool Installed(int species, int slot) {
	const BreedInfo* b = FindBreed(species, slot);
	return slot > LastOfTheGames(species) || (b && b->imported);
}

std::string NameOf(const BreedInfo& b) {
	return b.name.empty() ? "Breed " + breedSlotName(b.slot) : b.name;
}

bool SameBreed(const BreedInfo& b, const Source& s) {
	return b.name == s.name || (!s.file.empty() && b.source == s.file); // (renamed since)
}

} // namespace

// as the engine finds a part: this stage or a younger one, the sex asked
// for or else male; an installed breed's, also a male's from the females, and
// an older one's
const PartSet& PartsOf(int species, int slot, int pi, int age, bool female) {
	Settle(species, slot);
	static std::map<std::string, PartSet> cache, before;
	static unsigned files = 0;
	static int changed = -1;
	const int frame = ImGui::GetCurrentContext() ? ImGui::GetFrameCount() : 0;
	if (breedFilesChangedSince(files)) // (one installed or removed; whoever has hold of a picture keeps it for this frame)
		before.merge(cache), cache.clear(), changed = frame;
	else if (!before.empty() && frame != changed)
		before.clear();
	std::string key = fmt::format("{}/{}/{}/{}/{}", pi, species, age, (int)female, slot);
	auto it = cache.find(key);
	if (it != cache.end())
		return it->second;
	PartSet found;
	if (Installed(species, slot)) {
		std::vector<int> ages;
		for (int st = age; st >= 0; st--)
			ages.push_back(st);
		for (int st = age + 1; st < 7; st++)
			ages.push_back(st);
		for (size_t i = 0; i < ages.size() * 2 && !found.ok(); i++) { // (the younger of both sexes, then the older)
			const size_t younger = (size_t)age + 1, older = ages.size() - younger;
			const bool up = i >= younger * 2;
			const size_t k = up ? i - younger * 2 : i, n = up ? older : younger;
			const bool fem = k < n ? female : !female;
			const int st = ages[(up ? younger : 0) + k % n];
			found = LoadInstalled(pi, species, fem, st, slot), found.age = st, found.female = fem;
		}
	} else
		for (bool fem : {female, false}) {
			for (int st = age; st >= 0 && !found.ok(); st--)
				found = LoadPartFiles(Stem(pi, species, fem, st, slot)), found.age = st, found.female = fem;
			if (found.ok() || !fem)
				break;
		}
	return cache[key] = found;
}
const PartSet& PartsOf(int slot, int pi, int age, bool female) {
	return PartsOf(s_proj.species, slot, pi, age, female);
}

bool HasTail(int species, int slot) {
	Settle(species, slot);
	static std::map<std::pair<int, int>, bool> kept;
	static unsigned files = 0;
	if (breedFilesChangedSince(files))
		kept.clear();
	if (auto it = kept.find({species, slot}); it != kept.end())
		return it->second;
	bool tail = false;
	for (int age = 4; age >= 0 && !tail; age--)
		if (const PartSet& t = PartsOf(species, slot, 6, age, false); t.ok())
			for (size_t i = 3; i < t.frames[0].px.size(); i += 4)
				tail |= t.frames[0].px[i] >= 128;
	return kept[{species, slot}] = tail;
}

const std::vector<GameBreed>& GameBreeds(int species) {
	static std::map<int, std::vector<GameBreed>> kept;
	static unsigned files = 0;
	if (breedFilesChangedSince(files))
		kept.clear();
	auto it = kept.find(species);
	if (it != kept.end())
		return it->second;
	std::vector<GameBreed> out;
	auto readable = [&](int slot) { // (the game has no pictures of the later ages: they wear an earlier one's)
		for (int age = 4; age >= 0; age--)
			if (LoadPartFiles(Stem(1, species, false, age, slot)).ok())
				return true;
		return false;
	};
	for (auto& b : KnownBreeds())
		if (b.species == species && b.slot <= LastOfTheGames(species) && b.inGame && !b.imported && b.bodyData && b.parts.size() >= 12 && readable(b.slot))
			out.push_back({b.slot, NameOf(b), HasTail(species, b.slot)});
	std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.slot < b.slot; });
	return kept[species] = std::move(out);
}

const GameBreed* FindGameBreed(int species, int slot) {
	Settle(species, slot);
	for (auto& b : GameBreeds(species))
		if (b.slot == slot)
			return &b;
	return nullptr;
}

std::vector<GameBreed> StartBreeds(int species) {
	static std::map<int, std::vector<GameBreed>> kept;
	static unsigned files = 0;
	if (breedFilesChangedSince(files))
		kept.clear();
	auto it = kept.find(species);
	if (it == kept.end()) {
		std::vector<GameBreed> more;
		for (auto& b : KnownBreeds())
			if (b.species == species && Installed(species, b.slot) && !b.disabled && b.parts.count('a') && b.parts.count('b') && PartsOf(species, b.slot, 1, 4, false).ok() && PartsOf(species, b.slot, 0, 4, false).ok())
				more.push_back({b.slot, NameOf(b), HasTail(species, b.slot), true});
		std::sort(more.begin(), more.end(), [](auto& a, auto& b) { return a.name != b.name ? a.name < b.name : a.slot < b.slot; });
		std::map<std::string, int> named;
		for (auto& b : more)
			named[b.name]++;
		for (auto& b : more) // (two of a name)
			if (named[b.name] > 1)
				b.name += " (" + breedSlotName(b.slot) + ")";
		auto all = GameBreeds(species);
		all.insert(all.end(), more.begin(), more.end());
		it = kept.emplace(species, std::move(all)).first;
	}
	auto out = it->second;
	// (not the breed being made, from when it was last installed)
	if (s_proj.species == species && s_proj.slot >= 0)
		std::erase_if(out, [&](auto& b) {
			const BreedInfo* own = b.installed && b.slot == s_proj.slot ? FindBreed(species, b.slot) : nullptr;
			return own && own->source.rfind("Breed Builder: ", 0) == 0;
		});
	return out;
}

std::vector<GameBreed> PartBreeds(int own) {
	auto out = StartBreeds(own);
	for (int k = 0; k < 3; k++)
		if (k != own)
			for (auto b : StartBreeds(k)) {
				b.slot = FromOf(k, b.slot, own);
				out.push_back(std::move(b));
			}
	return out;
}

std::string KindWord(int from) {
	return SpeciesWord(KindOf(from, s_proj.species));
}

std::string TakenName(int species, int slot) {
	if (slot == LEFT_OUT)
		return "none at all";
	const auto s = species == s_proj.species ? s_proj.sources.find(slot) : s_proj.sources.end();
	Settle(species, slot);
	if (const GameBreed* b = FindGameBreed(species, slot))
		return b->name;
	const BreedInfo* b = FindBreed(species, slot);
	if (s != s_proj.sources.end() && !s->second.name.empty() && !(b && SameBreed(*b, s->second)))
		return s->second.name;
	return b ? NameOf(*b) : "breed " + breedSlotName(slot);
}

void NoteSource(Project& p, int from) {
	if (from < 0)
		return;
	int species = p.species, slot = from;
	Settle(species, slot);
	const BreedInfo* b = Installed(species, slot) ? FindBreed(species, slot) : nullptr;
	if (b)
		p.sources[from] = {b->name, b->source};
	else
		p.sources.erase(from);
}

bool SourceGone(const Project& p, int from) {
	auto s = p.sources.find(from);
	if (from < 0 || s == p.sources.end())
		return false;
	int species = p.species, slot = from;
	Settle(species, slot);
	const BreedInfo* b = FindBreed(species, slot);
	return !b || !SameBreed(*b, s->second);
}

void SettleSources(Project& p) {
	std::map<int, int> moved;
	for (auto& [slot, s] : p.sources)
		if (SourceGone(p, slot) && !s.name.empty())
			for (auto& b : KnownBreeds())
				if (b.species == KindOf(slot, p.species) && b.name == s.name && Installed(b.species, b.slot)) {
					moved[slot] = FromOf(b.species, b.slot, p.species);
					break;
				}
	if (moved.empty())
		return;
	std::map<int, Source> sources;
	for (auto& [slot, s] : p.sources)
		if (!moved.count(slot))
			sources[slot] = s;
	for (auto& [slot, to] : moved)
		if (!sources.count(to))
			sources[to] = p.sources[slot];
		else
			moved[slot] = slot, sources[slot] = p.sources[slot]; // (that place is another's: left as it was)
	for (auto& part : p.parts)
		if (auto m = moved.find(part.from); m != moved.end())
			part.from = m->second;
	for (auto& h : p.hers)
		if (auto m = moved.find(h.from); m != moved.end())
			h.from = m->second;
	p.sources = std::move(sources);
}

} // namespace Openc2eImgui::Builder
