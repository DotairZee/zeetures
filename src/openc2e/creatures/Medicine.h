/*
 *  Medicine.h
 *  openc2e
 *
 *  Zeetures's own medicines for Creatures 2 worlds: cough syrup, fever
 *  drops, and a painkiller (owner, 2026-12-02, from a player's stream:
 *  bring back Creatures 1's cough, fever, and pain medicines). They ease a
 *  symptom for a while and do not cure the illness, which runs its course.
 *
 *  Each medicine gives the creature that takes it one chemical of its own,
 *  in slots Creatures 2 leaves unnamed and its genomes never use (none of
 *  the game's six genomes reacts to, emits, or senses them, and their
 *  half-lives are 0): Cough Suppressant (160), Fever Reducer (161), and Pain
 *  Reliever (162). No genome breaks down histamine, fever toxin, or pain on
 *  such a signal, so the engine does it: while a medicine chemical is in the
 *  blood, each biochemistry step (every 2 ticks) takes 1 + level/64 of its
 *  symptom chemical away (histamine B 233, the cough; fever toxin 235), more
 *  than an illness makes, or 1 + level/24 of pain (1), which can come
 *  faster; and the medicine itself fades by 1 every 6 steps (a dose of 150
 *  lasts about three minutes of play). A genome that
 *  gives one of these slots a half-life of its own keeps its own fading.
 *
 *  Recovery is untouched: in the game's genomes the immune organ turns
 *  antigen into antibody (and fever toxin) with no fever toxin, histamine,
 *  or pain among the reactants, and Disease.h ends an illness on the
 *  antibody alone. Fever toxin keeps a creature hot (it drives the immune
 *  organ's heat reaction and slows the organ that cools it), so taking it
 *  away cools a feverish creature without slowing its recovery.
 *
 *  The medicines themselves are objects (2 12 201-203, sprite zmdb, scripts
 *  in additions/medicines.cos), put beside a creature from the Health
 *  Kit's Doctor page; a creature takes one by eating it.
 *
 *  Developer aids: OPENC2E_WATCH_MEDICINE=N prints the medicine and symptom
 *  chemicals of every ill or dosed creature every N ticks. OPENC2E_TEST_DOSE
 *  ="201,202,203" (the medicines' species) has half the ill creatures (every
 *  other one by moniker) take those medicines from OPENC2E_TEST_DOSE_AT
 *  (world tick, default 600) and again every OPENC2E_TEST_DOSE_EVERY ticks
 *  (default 1500) while they are ill, each from a bottle made beside it
 *  and eaten through its own script; the others are the comparison.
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

#include <string>

namespace Medicine {

// the medicine chemicals (C2 slots the game leaves unnamed and unused)
const int COUGH_SUPPRESSANT = 160, FEVER_REDUCER = 161, PAIN_RELIEVER = 162;
// the medicine objects' classifier: 2 12 FIRST_SPECIES + 0, 1, 2
const int FIRST_SPECIES = 201, COUNT = 3;

bool isMedicineChemical(int chem);

// a C2 creature's biochemistry step, before half-lives: each medicine in the
// blood eases its symptom and fades (by its own schedule where the genome
// gives its slot no half-life, halflives[chem] == 0; halflives may be null)
void step(unsigned char* chemicals, const unsigned char* halflives, unsigned int stepCount);
// the half-life pass leaves a medicine chemical alone where the genome gives
// it no half-life (step fades it)
bool fadesItself(int chem, const unsigned char* halflives);

// the CAOS that makes medicine `index` (0 cough syrup, 1 fever drops, 2
// painkiller) at x, y, falling to the floor
std::string makeScript(int index, float x, float y);

// a world tick: the developer aids above
void tick();

} // namespace Medicine
