/*
 * Joints for a breed's picture that came without them: see BodyDataMatch.h.
 */

#include "BodyDataMatch.h"

#include "BreedSlots.h"
#include "DrawnOver.h"
#include "PathResolver.h"
#include "World.h"
#include "common/creaturesImage.h"
#include "common/io/FileReader.h"
#include "imageManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fmt/format.h>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace BodyDataMatch {

namespace {

constexpr int VIEWS = 10;
using Sizes = std::array<Size, VIEWS>;

std::string stemOf(char part, int species, bool female, int stage, int slot) {
	return fmt::format("{}{}{}{}", part, species + (female ? 4 : 0), stage, breedSlotName(slot));
}

bool sizesOf(const std::string& stem, Sizes& out) {
	auto img = world.gallery->getImage(stem, true);
	if (!img || img->numframes() == 0)
		return false;
	for (unsigned int i = 0; i < VIEWS; i++) {
		const unsigned int f = std::min(i, img->numframes() - 1);
		out[i] = {(int)img->width(f), (int)img->height(f)};
	}
	return true;
}

bool readJoints(const std::string& stem, attFile& out) {
	auto path = findBodyDataFile(stem + ".att");
	if (path.empty())
		return false;
	try {
		FileReader in(path);
		out = ReadAttFile(in);
		return out.nolines >= VIEWS;
	} catch (const std::exception&) {
		return false;
	}
}

// how many of a part's points hang it, or something on it: a body's head,
// limbs and tail, a limb's two ends, the one of a head, hand, foot or tip
int pointsUsed(char part) {
	switch (part) {
		case 'b': return 6;
		case 'a':
		case 'e':
		case 'h':
		case 'j':
		case 'l':
		case 'n': return 1;
		default: return 2;
	}
}

// how far a part's joints lie from what is drawn, on the average of all
// ten views, in pixels; -1 if nothing is drawn
float offPicture(const std::string& stem, char part, const attFile& att) {
	auto img = world.gallery->getImage(stem, true);
	if (!img || img->numframes() < VIEWS)
		return -1;
	float sum = 0;
	int n = 0;
	for (unsigned int f = 0; f < VIEWS; f++) {
		const Image im = img->getImageForFrame(f);
		const int w = im.width, h = im.height;
		if (im.format != if_rgb565 && im.format != if_rgb555 && im.format != if_rgba32)
			return -1;
		std::vector<std::pair<int, int>> drawn;
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				const size_t at = (size_t)y * w + x;
				const bool on = im.format == if_rgba32 ? im.data.data()[at * 4 + 3] != 0 : im.data.data()[at * 2] || im.data.data()[at * 2 + 1];
				if (on)
					drawn.push_back({x, y});
			}
		if (drawn.empty())
			continue;
		for (int j = 0; j < pointsUsed(part) && 2 * j + 1 < (int)att.noattachments[f]; j++) {
			int least = 1 << 30;
			for (auto& [x, y] : drawn) {
				const int dx = x - (int)att.attachments[f][2 * j], dy = y - (int)att.attachments[f][2 * j + 1];
				least = std::min(least, dx * dx + dy * dy);
			}
			sum += std::sqrt((float)least), n++;
		}
	}
	return n ? sum / n : -1;
}

bool sameJoints(char part, const attFile& a, const attFile& b) {
	for (int f = 0; f < VIEWS; f++)
		for (int j = 0; j < 2 * pointsUsed(part); j++)
			if (j >= (int)a.noattachments[f] || j >= (int)b.noattachments[f] || a.attachments[f][j] != b.attachments[f][j])
				return false;
	return true;
}

void scaleJoints(attFile& att, const Sizes& from, const Sizes& to) {
	for (int f = 0; f < VIEWS; f++)
		for (unsigned int j = 0; j < att.noattachments[f]; j++) {
			auto& p = att.attachments[f][j];
			p = (unsigned int)std::max(0, j % 2 ? moved((int)p, from[f].height, to[f].height) : moved((int)p, from[f].width, to[f].width));
		}
}

// The joints of the game's picture a part was drawn over, moved onto the
// part by lining up what the two show; how far the part's own are from
// them on average, in pixels and as a share of its size
struct Carried {
	attFile att;
	float alike = 0, off = -1, share = 0;
	// how far each of its own joints is from there, and which are strays
	struct Moved {
		int view;
		unsigned int at;
		float dy;
		bool stray;
	};
	std::vector<Moved> moved;
	attFile own;
	bool copied = false; // its own are the game's joints for some other picture
	// its own with the strays put right: single joints far from where they
	// belong in a view drawn as the source's is, when the rest are not (from
	// the front, one of the Mice Norns' legs hung clear of the body)
	attFile mended;
	std::string strays;
};

bool jointsOfAnother(char part, const attFile& own) {
	for (int species : {0, 1, 2})
		for (int slot = 0; slot < (species ? 1 : 12); slot++)
			for (bool fem : {false, true})
				for (int st = 0; st <= 6; st++) {
					attFile other;
					if (readJoints(stemOf(part, species, fem, st, slot), other) && sameJoints(part, own, other))
						return true;
				}
	return false;
}

const Carried& carriedFor(char part, int species, bool female, int stage, int slot) {
	static std::map<std::tuple<char, int, bool, int, int>, Carried> made;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		made.clear();
	const auto key = std::make_tuple(part, species, female, stage, slot);
	if (auto it = made.find(key); it != made.end())
		return it->second;
	Carried best;
	const std::string stem = stemOf(part, species, female, stage, slot);
	const auto& like = DrawnOver::matches(part, species, female, stage, slot);
	const DrawnOver::Outline* mine = like.empty() ? nullptr : DrawnOver::outlineOf(stem);
	attFile own;
	if (mine && readJoints(stem, own)) {
		for (auto& m : like) {
			if (m.alike < like[0].alike - 0.012f)
				break;
			const DrawnOver::Outline* theirs = DrawnOver::outlineOf(m.stem);
			attFile att;
			if (!theirs || !readJoints(m.stem, att))
				continue;
			float sum = 0;
			int n = 0;
			struct Joint {
				int view;
				unsigned int at;
				float off;
				bool sure;
			};
			std::vector<Joint> joints;
			for (int f = 0; f < VIEWS; f++) {
				auto &a = theirs->views[f], &b = mine->views[f];
				if (a.w <= 0 || b.w <= 0)
					continue;
				// (a limb with both ends in one place was folded away on purpose:
				// from the front and back, the Eryx Grendels' shins, so that
				// they lie flat)
				const auto& ends = own.attachments[f];
				const bool folded = part != 'b' && pointsUsed(part) == 2 && own.noattachments[f] >= 4 && std::hypot((float)(int)ends[0] - (float)(int)ends[2], (float)(int)ends[1] - (float)(int)ends[3]) <= 2;
				const bool sure = !folded && DrawnOver::viewAlike(a, b) + std::min(0.12f, 1.5f / (float)std::min(b.w, b.h)) >= 0.96f;
				for (unsigned int j = 0; j + 1 < att.noattachments[f]; j += 2) {
					auto &x = att.attachments[f][j], &y = att.attachments[f][j + 1];
					const float px = ((float)(int)x - a.x) * b.w / a.w + b.x, py = ((float)(int)y - a.y) * b.h / a.h + b.y;
					if ((int)j < 2 * pointsUsed(part) && j + 1 < own.noattachments[f]) {
						const float off = std::hypot(px - (float)(int)own.attachments[f][j], py - (float)(int)own.attachments[f][j + 1]);
						sum += off, n++;
						joints.push_back({f, j, off, sure && !(part == 'b' && j == 10)}); // (a tail goes where its breed has it)
					}
					x = (unsigned int)std::max(0L, std::lround(px)), y = (unsigned int)std::max(0L, std::lround(py));
				}
			}
			if (n && (best.off < 0 || sum / n < best.off)) {
				best.att = att, best.off = sum / n, best.alike = m.alike;
				best.mended = own, best.strays.clear(), best.own = own, best.moved.clear();
				std::vector<float> offs;
				for (auto& j : joints)
					offs.push_back(j.off);
				std::nth_element(offs.begin(), offs.begin() + (long)offs.size() / 2, offs.end());
				const float far = strayAt(offs[offs.size() / 2], mine->size());
				const auto count = std::count_if(joints.begin(), joints.end(), [&](const Joint& j) { return j.off > far; });
				for (auto& j : joints)
					best.moved.push_back({j.view, j.at, (float)(int)own.attachments[j.view][j.at + 1] - (float)(int)att.attachments[j.view][j.at + 1], count * 4 <= (long)joints.size() && j.sure && j.off > far});
				if (count * 4 <= (long)joints.size())
					for (auto& j : joints)
						if (j.sure && j.off > far) {
							best.mended.attachments[j.view][j.at] = att.attachments[j.view][j.at];
							best.mended.attachments[j.view][j.at + 1] = att.attachments[j.view][j.at + 1];
							best.strays += fmt::format(" {}/{} ({:.0f} px)", j.view, j.at / 2, j.off);
						}
			}
		}
		if (best.off > 0) {
			best.share = best.off / std::max(1.0f, mine->size());
			best.copied = best.off > 2 && jointsOfAnother(part, own);
		}
	}
	return made[key] = std::move(best);
}

struct Made {
	bool good = false;
	bool sibling = false; // (from the breed's own picture of another age or sex)
	attFile att;
};
using Key = std::tuple<char, int, bool, int, int>;

} // namespace

float strayAt(float usual, float size) {
	if (usual > 1.5f)
		return 1e9f;
	return std::max({3.0f, 4 * usual + 1, 0.15f * size});
}

bool movedAlike(float one, float other) {
	return std::fabs(one) >= 2 && std::fabs(one - other) <= 1;
}

bool worthTaking(float own, float other) {
	return own >= 0.8f && other >= 0 && other <= 0.6f * own && own - other >= 0.5f;
}

static const Made& nearer(char part, int species, bool female, int stage, int slot) {
	static std::map<Key, Made> made;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		made.clear();
	const auto key = std::make_tuple(part, species, female, stage, slot);
	if (auto it = made.find(key); it != made.end())
		return it->second;
	Made m;
	const std::string own = stemOf(part, species, female, stage, slot);
	Sizes mine;
	attFile att;
	if (part <= 'n' && sizesOf(own, mine) && readJoints(own, att)) {
		const float off = offPicture(own, part, att);
		float best = off;
		std::string from;
		auto take = [&](const attFile& other, const std::string& name, bool sibling) {
			const float d = offPicture(own, part, other);
			if (d >= 0 && d < best)
				best = d, m.att = other, m.sibling = sibling, from = name;
		};
		if (off >= 0.8f) {
			for (bool fem : {female, !female})
				for (int st = 0; st <= 6; st++) {
					const std::string stem = stemOf(part, species, fem, st, slot);
					Sizes theirs;
					attFile other;
					if (stem != own && sizesOf(stem, theirs) && apart(mine.data(), theirs.data(), VIEWS) < 0.01f && readJoints(stem, other))
						take(other, stem, true);
				}
			for (int sl = 0; sl < 26; sl++)
				for (bool fem : {female, !female})
					for (int st = 0; st <= 6; st++) {
						const std::string stem = stemOf(part, 0, fem, st, sl);
						Sizes theirs;
						attFile other;
						if (stem != own && readJoints(stem, other) && sameJoints(part, att, other) && sizesOf(stem, theirs) && apart(mine.data(), theirs.data(), VIEWS) > 0.06f) {
							scaleJoints(other, theirs, mine);
							take(other, stem + ", in proportion", false);
						}
					}
			m.good = !from.empty() && worthTaking(off, best);
			if (m.good)
				fmt::print("* {}'s joints lie {:.1f} px off it: those of {} used ({:.1f})\n", own, off, from, best);
		}
	}
	return made[key] = std::move(m);
}

const attFile* better(char part, int species, bool female, int stage, int slot) {
	// Drawn over one of the game's pictures: its joints, if the part's own
	// are for a different picture of the game's (the Monsoon Vishnu Norns'
	// heads, up to 11 pixels off). Joints an author placed by hand are
	// otherwise theirs to place. (A whole set with joints for another size,
	// as the Devil Norns' young: PartMend.h.)
	if (part <= 'l') {
		const Carried& c = carriedFor(part, species, female, stage, slot);
		if (c.copied && c.alike >= 0.96f) {
			static std::map<std::string, bool> told;
			if (const std::string stem = stemOf(part, species, female, stage, slot); !told[stem]) {
				told[stem] = true;
				fmt::print("* {}'s joints are {:.1f} px from those of the picture it was drawn over: those used\n", stem, c.off);
			}
			return &c.att;
		}
		if (!c.strays.empty()) {
			static std::map<std::string, bool> told;
			if (const std::string stem = stemOf(part, species, female, stage, slot); !told[stem]) {
				told[stem] = true;
				fmt::print("* {}'s stray joints put right (view/joint):{}\n", stem, c.strays);
			}
			// (but not one its author moved alike on the other side, from the
			// front or back: one of the Devel Norns' children's feet was
			// raised and not the other, a hair under being a stray)
			static std::map<std::string, attFile> kept;
			const std::string stem = stemOf(part, species, female, stage, slot);
			if (auto it = kept.find(stem); it != kept.end())
				return &it->second;
			attFile att = c.mended;
			if (part >= 'c') {
				const char other = part <= 'h' ? (part <= 'e' ? part + 3 : part - 3) : (part <= 'j' ? part + 2 : part - 2);
				for (auto& m : c.moved)
					for (auto& o : carriedFor(other, species, female, stage, slot).moved)
						if (m.stray && m.view >= 8 && o.view == m.view && o.at == m.at && !o.stray && movedAlike(m.dy, o.dy)) {
							att.attachments[m.view][m.at] = c.own.attachments[m.view][m.at];
							att.attachments[m.view][m.at + 1] = c.own.attachments[m.view][m.at + 1];
						}
			}
			return &(kept[stem] = att);
		}
	}
	const Made& own = nearer(part, species, female, stage, slot);
	if (own.good)
		return &own.att;
	// A set whose joints are mostly wrong is not believed for the rest: all
	// those of the Denali Norns' male child are muddled, but the head's fell
	// on the hair, and the child went about with its face to the ground.
	int wrong = 0;
	for (char other = 'c'; other <= 'l'; other++) {
		const Made& o = nearer(other, species, female, stage, slot);
		wrong += o.good && o.sibling;
	}
	const Made& body = nearer('b', species, female, stage, slot);
	if (body.good && body.sibling && wrong >= 5)
		return joints(part, species, female, stage, slot);
	return nullptr;
}

float apart(const Size* a, const Size* b, int views) {
	float sum = 0;
	for (int i = 0; i < views; i++)
		sum += std::fabs(std::log(std::max(1, a[i].width) / (float)std::max(1, b[i].width))) + std::fabs(std::log(std::max(1, a[i].height) / (float)std::max(1, b[i].height)));
	return sum / (2 * views);
}

int moved(int point, int from, int to) {
	return from <= 0 || from == to ? point : (int)std::lround(point * (double)to / from);
}

const attFile* joints(char part, int species, bool female, int stage, int slot) {
	static std::map<Key, Made> made;
	static unsigned seen = 0;
	if (breedFilesChangedSince(seen))
		made.clear();
	const auto key = std::make_tuple(part, species, female, stage, slot);
	if (auto it = made.find(key); it != made.end())
		return it->second.good ? &it->second.att : nullptr;
	Made m;
	Sizes mine;
	const std::string own = stemOf(part, species, female, stage, slot);
	if (part <= 'n' && sizesOf(own, mine)) {
		float best = 1.0f; // (nothing much like it: left to the older rules)
		Sizes from{};
		std::string model;
		auto look = [&](int sp, bool fem, int st, int sl, float handicap) {
			const std::string stem = stemOf(part, sp, fem, st, sl);
			Sizes theirs;
			attFile att;
			if (stem == own || !sizesOf(stem, theirs))
				return;
			const float d = apart(mine.data(), theirs.data(), VIEWS) + handicap;
			if (d >= best || !readJoints(stem, att))
				return;
			best = d, from = theirs, model = stem, m.att = att, m.good = true;
		};
		// (the same sex and the nearest age first: the first of equals stays)
		for (int away = 0; away <= 6; away++)
			for (bool fem : {female, !female})
				for (int st : {stage - away, stage + away})
					if (st >= 0 && st <= 6)
						look(species, fem, st, slot, 0);
		if (best > 0.01f)
			for (int sp : {species, 0})
				for (int sl = 0; sl < 26; sl++)
					for (bool fem : {female, !female})
						for (int st = 0; st <= 6; st++)
							if (sl != slot || sp != species)
								look(sp, fem, st, sl, 0.05f);
		if (m.good) {
			scaleJoints(m.att, from, mine);
			fmt::print("* {} has no joints of its own to go by: {}'s used ({:.2f} apart in size)\n", own, model, best);
		}
	}
	auto& kept = made[key] = std::move(m);
	return kept.good ? &kept.att : nullptr;
}

} // namespace BodyDataMatch
