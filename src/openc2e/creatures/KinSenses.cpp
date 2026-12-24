/*
 *  KinSenses.cpp
 *  openc2e
 *
 *  Family in the genome bridge. See KinSenses.h.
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

#include "KinSenses.h"

#include "common/devenv.h"
#include "fileformats/genomeFile.h"

#include <algorithm>
#include <cmath>

namespace KinSenses {

bool closeBy(float dx, float dy) {
	return std::fabs(dx) < NEAR_ACROSS && std::fabs(dy) < NEAR_UPDOWN;
}

bool off() {
	static const bool o = devenv("OPENC2E_NO_KIN_NEAR") != nullptr;
	return o;
}

bool bondsOff() {
	static const bool o = devenv("OPENC2E_NO_DRIVE_BONDS") != nullptr;
	return o;
}

int relation(const std::string& me, const std::string& myMother, const std::string& myFather, const std::string& them, const std::string& theirMother,
	const std::string& theirFather) {
	if (me.empty() || them.empty() || me == them)
		return -1;
	if (myMother == them || myFather == them)
		return PARENT;
	if (theirMother == me || theirFather == me)
		return CHILD;
	for (const std::string* mine : {&myMother, &myFather})
		if (!mine->empty() && (*mine == theirMother || *mine == theirFather))
			return SIBLING;
	return -1;
}

bool youngForOppositeSex(int stage) {
	return !off() && stage < 2;
}

bool kinCloseBy(int stage, int relation) {
	if (off() || relation < SIBLING || relation > CHILD)
		return false;
	return relation == CHILD || stage < 2;
}

std::set<int> fedDriveCells(const genomeFile& g, unsigned int driveCells) {
	std::set<int> fed;
	for (auto& gn : g.genes)
		if (auto* r = dynamic_cast<bioReceptorGene*>(gn.get()))
			if (r->organ == 0 && r->tissue == 1 && r->locus >= 19 && (unsigned int)(r->locus - 19) < driveCells && !r->header.flags.notexpressed)
				fed.insert(r->locus - 19);
	return fed;
}

bool driveBond(const creatureInstinctGene& g, unsigned int driveCells, unsigned int attentionCells, const std::set<int>& fed, DriveBond& out) {
	if (driveCells == 0 || attentionCells == 0 || g.action % 16 != 4)
		return false;
	int cell = -1;
	bool creature = false;
	for (int i = 0; i < 3; i++) {
		int lobe = g.lobes[i] % 8;
		if (lobe == 1) {
			int c = (int)(g.neurons[i] % driveCells);
			if (c >= 17 && fed.count(c))
				cell = c;
		} else if (lobe == 2 || lobe == 7) {
			int c = (int)(g.neurons[i] % attentionCells);
			if (c >= 36 && c <= 39)
				creature = true;
		}
	}
	if (cell < 0 || !creature)
		return false;
	out.cell = cell;
	out.strength = g.level / 255.0f;
	return true;
}

float bondWeight(const std::vector<DriveBond>& bonds, const std::vector<int>& levels) {
	float w = 0;
	for (size_t i = 0; i < bonds.size() && i < levels.size(); i++)
		if (levels[i] >= 24)
			w = std::max(w, std::min(levels[i], 255) / 255.0f * bonds[i].strength);
	return w;
}

} // namespace KinSenses
