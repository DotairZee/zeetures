/*
 * Joints for a breed's picture that came without them: see BodyDataMatch.h.
 */

#include "BodyDataMatch.h"

#include "BreedSlots.h"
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

struct Made {
	bool good = false;
	bool sibling = false; // (from the breed's own picture of another age or sex)
	attFile att;
};
using Key = std::tuple<char, int, bool, int, int>;

} // namespace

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
