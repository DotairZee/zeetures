/*
 *  KinSenses.h
 *  openc2e
 *
 *  C2 under a mind: family in the genome bridge (oldCreature::
 *  updateBrainCells), so breeds whose genes read family work as their
 *  authors wired them. Made for Lis Morris's Kai Norns (1999; owner,
 *  2026-12-19), but nothing here names a breed or a chemical: any genome
 *  that uses these cells gets the same.
 *
 *  1. Family close by. The sense lobe's cells 16-18 mean "IT is my
 *  sister/brother", "... mother/father" and "... son/daughter", and 19 "IT
 *  is a member of opposite sex and my genus" (C2 CAOS guide, "Offsets into
 *  SENSE_LOBE"). IT is what the brain attends to. C2's attention moves from
 *  one thing in view to the next all the time, so a baby beside its mother
 *  has her as IT much of the time; a mind's attention stays on what it is
 *  doing, so a baby fed only by "IT is my parent" made almost none of what
 *  its genes make from that cell (the Kai Norns' Maternal Pheromone, and
 *  from it their milk). So the cells are lit by IT, as before, and also by
 *  such a creature close by and in sight: within NEAR_ACROSS across and
 *  NEAR_UPDOWN up or down, the reach of the crowdedness sense
 *  (Creature.cpp). Close by counts for a baby or child seeing a parent or
 *  a sibling, and for any age seeing its own young; adolescents and up
 *  see parents and siblings only as IT, as before (the game's own genomes
 *  have adolescents make Crowded Increase from Parent Pheromone, "maturing
 *  scatter from parents": lit close by, a youth kept beside its mother
 *  went from Crowded about 120 to 240, measured 2026-12-19). Cell 19 for the young (babies and children) is lit the
 *  same way, by any of its genus and the other sex, kin or not; for
 *  adolescents and up it stays the mate cell (a possible mate in sight,
 *  close kin barred: CreatureAI.cpp feedSensoryCells), as the breeding
 *  rules need it.
 *  OPENC2E_NO_KIN_NEAR: IT only, and cell 19 the mate cell at every age,
 *  as before (A/B testing).
 *
 *  2. Genome drives beyond C2's 17. A breed can add drives of its own: a
 *  cell of the drive lobe past the 17 the game has, fed by a receptor gene
 *  from a chemical of its own (the Kai Norns' Broodiness, 199, into cell
 *  17), with an instinct that, while that drive is up, approaches a
 *  creature (C2 action 4, toward a creature category, 36-39). The mind
 *  has no such drive, so it took the instinct as dormant. Read here as the
 *  author meant it (a mother's broodiness only arises while her young is
 *  in view: her Child Pheromone, 118, from cell 18), it becomes a bond:
 *  while the drive is up, the creature keeps near its own young (a baby or
 *  a child of its own), as one imprinted keeps near whom it imprinted on
 *  (MindPerception::companion), going to it in sight and following its
 *  scent out of sight, at a weight of the drive's level times the
 *  instinct's strength, weighed by the mind as one of its own drives
 *  (HomeostatMind addCompanion). Measured 2026-12-19 (a Kai mother made
 *  broody, her baby held 500 px off, 4 runs each): within 200 px of it in
 *  41-50% of the next 4,000 ticks, against 4-20% without the bond.
 *  OPENC2E_NO_DRIVE_BONDS: none (A/B testing).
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

#include <set>
#include <string>
#include <vector>

class creatureInstinctGene;
class genomeFile;

namespace KinSenses {

// the sense lobe's cells (C2 CAOS guide)
enum { SIBLING = 16, PARENT = 17, CHILD = 18, OPPOSITE_SEX = 19 };

// "close by" for the cells above: the crowdedness sense's reach
const float NEAR_ACROSS = 200.0f, NEAR_UPDOWN = 120.0f;
bool closeBy(float dx, float dy);

bool off(); // OPENC2E_NO_KIN_NEAR
bool bondsOff(); // OPENC2E_NO_DRIVE_BONDS

// what THEM is to ME, by the parents each has on record (monikers; empty
// for none): PARENT, CHILD or SIBLING (one parent in common is enough), or
// -1. A creature is nothing to itself.
int relation(const std::string& me, const std::string& myMother, const std::string& myFather, const std::string& them, const std::string& theirMother,
	const std::string& theirFather);

// cell 19 for a creature at this life stage (0 baby ... 6 senile): the
// young's perception, or the mate cell
bool youngForOppositeSex(int stage);
// whether a creature at this life stage senses kin of this relation
// (SIBLING, PARENT, CHILD) close by, as well as IT
bool kinCloseBy(int stage, int relation);

// 2. a genome drive bond: the drive lobe's cell and the instinct's strength
// (0-1)
struct DriveBond {
	int cell = -1;
	float strength = 0;
};
// the drive lobe's cells that receptor genes write (C2 locus 19 + cell:
// after the threshold, leakage and gain loci, ten dendrite loci and six
// chemical slots)
std::set<int> fedDriveCells(const genomeFile& g, unsigned int driveCells);
// whether this instinct is a bond (see above): a condition on a cell of the
// drive lobe (lobe 1, taken modulo its cells) past the first 17 that a
// receptor feeds, another on a creature category (attention or source
// lobe, 7 or 2: 36-39), and the act approach (4). attentionCells: that
// lobe's cells (C2 40).
bool driveBond(const creatureInstinctGene& g, unsigned int driveCells, unsigned int attentionCells, const std::set<int>& fed, DriveBond& out);
// how strongly it keeps near its young (0-1): the strongest bond's drive
// cell level (0-255) times its strength, nothing below the drive lobe's
// usual threshold (24)
float bondWeight(const std::vector<DriveBond>& bonds, const std::vector<int>& levels);

} // namespace KinSenses
