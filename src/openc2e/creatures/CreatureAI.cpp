/*
 *  CreatureAI.cpp
 *  openc2e
 *
 *  Created by Alyssa Milburn on Sat May 15 2010.
 *  Copyright (c) 2004-2010 Alyssa Milburn. All rights reserved.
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

#include "SpritePart.h"
#include "creatures/Assimilation.h"
#include "creatures/Collective.h"
#include "creatures/Drying.h"
#include "creatures/Achievements.h"
#include "madeart/MadeArt.h"
#include "common/creaturesImage.h"
#include "creatures/Experiments.h"
#include "creatures/Hive.h"
#include "Interbreeding.h"
#include <set>
#include <tuple>
#include "Blackboard.h"
#include "Weather.h"
#include "Profile.h"
#include "common/devenv.h"
#include "creatures/Comfort.h"
#include "creatures/Pheromones.h"
#include "creatures/Breeding.h"
#include "creatures/Kinds.h"
#include "creatures/Disease.h"
#include "creatures/BrainOrgan.h"
#include "creatures/Flight.h"
#include "creatures/FlightWeather.h"
#include "creatures/HiveQueen.h"
#include "creatures/HandHolding.h"
#include "creatures/Dancing.h"
#include "creatures/NewVerbs.h"
#include "creatures/Lightning.h"
#include "creatures/LookAhead.h"
#include "creatures/MealWatch.h"
#include "caosValue.h"
#include "CreatureAgent.h"
#include "SkeletalCreature.h"
#include "caosScript.h"
#include "Engine.h"
#include "World.h"
#include "creatures/Nature.h"
#include "creatures/Quirks.h"
#include "Lift.h"
#include "historyManager.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "c2eBrain.h"
#include "c2eCreature.h"
#include "common/Random.h"
#include "oldBrain.h"
#include "CreatureSpeech.h"
#include "HandWave.h"
#include "PointerAgent.h"
#include "Language.h"
#include "creatures/Thoughts.h"
#include "creatures/Dreams.h"
#include "oldCreature.h"
#include "Temperament.h"
#include "BrainProfiles.h"
#include "KinSenses.h"
#include "Nursing.h"
#include <map>
#include <optional>
#include <sstream>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <stdint.h>

// Who is near it that its senses tell of: a possible mate in sight, family
// close by, and (for the young) the other sex. Reads the world and changes
// nothing in it.
oldCreature::Near oldCreature::whoIsNear() {
	Near nearby;
	const bool young = KinSenses::youngForOppositeSex((int)stage);
	const bool kin = !KinSenses::off() && world.history;
	std::string me, myMother, myFather;
	if (kin) {
		me = world.history->findMoniker(genome);
		if (world.history->hasMoniker(me)) {
			monikerData& m = world.history->getMoniker(me);
			myMother = m.mother;
			myFather = m.father;
		}
	}
	const float cx = parentagent->x + parentagent->getWidth() / 2.0f, cy = parentagent->y + parentagent->getHeight() / 2.0f;
	// (a copy: the list can be made again meanwhile)
	for (Agent* a : std::vector<Agent*>(world.creaturesNow())) {
		if (!a || a->family != 4 || a == parentagent)
			continue;
		const bool otherSexOfGenus = Interbreeding::mayPair(a, parentagent); // (its own kind, or one it may breed with)
		const bool close = kin && KinSenses::closeBy(a->x + a->getWidth() / 2.0f - cx, a->y + a->getHeight() / 2.0f - cy);
		if (!close && (nearby.mate || !otherSexOfGenus))
			continue;
		auto* ca = dynamic_cast<CreatureAgent*>(a);
		if (!ca || !ca->getCreature() || !ca->getCreature()->isAlive())
			continue;
		bool sighted = false, looked = false;
		auto inSight = [&] {
			if (!looked)
				sighted = agentInSight(AgentRef(a)), looked = true;
			return sighted;
		};
		if (otherSexOfGenus && ca->getCreature()->isFemale() != female) {
			if (young && close && !nearby.otherSex && inSight())
				nearby.otherSex = true;
			// close kin, with someone else to choose (Breeding.h)
			if (!nearby.mate && inSight() && !kinBarred(parent, ca))
				nearby.mate = true;
		}
		if (close && !me.empty()) {
			std::string them = world.history->findMoniker(ca->getCreature()->getGenome());
			if (!world.history->hasMoniker(them))
				continue;
			monikerData& t = world.history->getMoniker(them);
			int rel = KinSenses::relation(me, myMother, myFather, them, t.mother, t.father);
			if (KinSenses::kinCloseBy((int)stage, rel) && !nearby.kin[rel - KinSenses::SIBLING] && inSight())
				nearby.kin[rel - KinSenses::SIBLING] = true;
		}
	}
	return nearby;
}

// C2, under a mind: two kinds of the replaced brain's sensory cells feed body
// chemistry through the genome's emitters, so they are set here from what the
// creature perceives (the brain itself does not run). The attention lobe
// (tissue 2): the cell of the category attended to. The sensory-situation
// lobe (tissue 5), cell 19: a creature of its own genus and the other sex in
// sight (the norn's instincts pair it with Sex Drive and the kiss). A norn's
// sex drive chemical (13) is made from 115 and the fertility hormone 114, and
// 115 from what those two cells emit (116 while attending to a norn, 120 with
// the other sex in sight); without them no creature ever felt sex drive, and
// the world's kiss script, which asks both partners for more than 64 of it,
// never let any mate (found 2026-11-10, starting on breeding).
void oldCreature::feedSensoryCells() {
	if (engine.version != 2 || !brain)
		return;
	// the source lobe (2) and the attention lobe (7, from 2026-11-17: some
	// genomes' emitters read it): the category attended to
	for (unsigned int tissue : {2u, 7u})
		if (oldLobe* att = brain->getLobeByTissue(tissue))
			for (unsigned int n = 0; n < att->getNoNeurons(); n++) {
				oldNeuron* cell = att->getNeuron(n);
				cell->state = cell->output = ((int)n == attn && attention) ? 255 : 0;
			}
	if (oldLobe* sit = brain->getLobeByTissue(5); sit && sit->getNoNeurons() > 19) {
		// looked for on the mind's cadence (every 4 ticks), not every tick:
		// a scan of every agent, run by every creature (performance,
		// 2026-11-13); creatures only, and the cheap tests first. With it,
		// family and (for the young) the other sex close by (KinSenses.h)
		const bool young = KinSenses::youngForOppositeSex((int)stage);
		if (ticks % 4 == 0) {
			// (looked for ahead of the tick with the rest: LookAhead.h)
			const Near n = look.nearTick == world.tickcount && look.nearReady ? look.nearby : whoIsNear();
			look.nearReady = false;
			mateInSight = n.mate;
			otherSexNear = n.otherSex;
			std::copy_n(n.kin, 3, kinNear);
		}
		oldNeuron* cell = sit->getNeuron(KinSenses::OPPOSITE_SEX);
		cell->state = cell->output = (young ? (otherSexNear || itOtherSex) : mateInSight) ? 255 : 0;
	}
}

// A genome drive bond (KinSenses.h): while its drive is up, its own young
// (a baby or a child it is the mother or father of) to keep near: the one
// in sight, else the nearest; where it is, whether it is in sight, and how
// strongly (0-1). False: no bond up, or no young of its own.
bool oldCreature::keepNearYoung(std::string& who, float& x, float& y, bool& seen, float& weight) {
	if (driveBonds.empty() || KinSenses::bondsOff() || !brain || !world.history)
		return false;
	oldLobe* drive = brain->getLobeByTissue(1);
	if (!drive)
		return false;
	std::vector<int> levels;
	for (auto& b : driveBonds)
		levels.push_back(b.cell >= 0 && (unsigned int)b.cell < drive->getNoNeurons() ? drive->getNeuron(b.cell)->state : 0);
	const std::string me = world.history->findMoniker(genome);
	if (me.empty())
		return false;
	// (and while her Oxytocin lasts, in sight or not: Nursing::motherPull)
	weight = std::max(KinSenses::bondWeight(driveBonds, levels), Nursing::motherPull(me));
	if (weight <= 0)
		return false;
	const float cx = parentagent->x + parentagent->getWidth() / 2.0f, cy = parentagent->y + parentagent->getHeight() / 2.0f;
	float best = 1e18f;
	bool bestSeen = false;
	for (auto& a : world.agents) {
		auto* ca = a && a->family == 4 && a.get() != parentagent && !a->isDying() ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		oldCreature* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!oc || !oc->isAlive() || (int)oc->getStage() > 1 || Experiments::frozen(a.get()))
			continue;
		std::string them = world.history->findMoniker(oc->getGenome());
		if (!world.history->hasMoniker(them))
			continue;
		monikerData& t = world.history->getMoniker(them);
		if (t.mother != me && t.father != me)
			continue;
		float ax = a->x + a->getWidth() / 2.0f, ay = a->y + a->getHeight() / 2.0f;
		float d = std::hypot(ax - cx, ay - cy);
		bool inSight = agentInSight(AgentRef(a));
		if ((inSight && !bestSeen) || (inSight == bestSeen && d < best)) {
			best = d;
			bestSeen = inSight;
			who = them;
			x = ax, y = ay;
		}
	}
	seen = bestSeen;
	return best < 1e17f;
}

// C1/C2 under a mind: the involuntary actions (reflexes) the genes trigger
// through the involuntary-action loci (a female's egg laying, sneezing,
// coughing, shivering, falling asleep, the throes of dying) run the world's
// scripts 64-71 as in the original brain path, which a mind replaces; before,
// none ran, so a pregnant female never laid her egg (found 2026-11-10,
// breeding). As reflexes they interrupt what the creature is doing; each
// script starts by setting its own latency (LTCY), so it does not repeat at
// once.
// None while asleep, as in the original brain path (which stops at sleep): a
// very sleepy creature's falling asleep (event 69, Sleepiness over 230) began
// again over the sleep it was in. Nor while it lies down to sleep by itself
// (event 41), nor while the mind has a reason to stay awake (MindOutput::
// resistSleep).
void oldCreature::tickInvoluntaryActions() {
	if (zombie)
		return;
	bool lyingDown = parentagent->getLastScript() == 41 && !parentagent->vmStopped();
	// Sneezing, coughing and shivering (2-4) come more often the stronger
	// their trigger (dose-response; owner, 2026-11-26): below its typical
	// level (the median when it fires, in a copy of Home: sneeze 20, cough
	// 3, shiver 12) the pause each sets itself (LTCY) runs down at level /
	// typical level of the usual speed, down to a tenth, so a mildly ill
	// creature sneezes now and then; at or above it, as before, so a badly
	// ill one sneezes as often as ever. (Letting strong triggers run it down
	// faster, up to three times, doubled sneezes and coughs in a copy of
	// Home, and every one interrupts eating.) The other reflexes (flinching,
	// laying an egg, falling asleep, dying) are as before.
	// OPENC2E_NO_GRADED_REFLEXES for comparison.
	static const bool ungraded = devenv("OPENC2E_NO_GRADED_REFLEXES") != nullptr;
	static const float typical[8] = {0, 0, 20, 3, 12, 0, 0, 0};
	for (unsigned int i = 0; i < 8; i++) {
		if (involactionlatency[i] > 0) {
			if (!ungraded && typical[i] > 0 && involaction[i] > 0) {
				involactionCredit[i] += std::clamp(involaction[i] / typical[i], 0.1f, 1.0f);
				while (involactionCredit[i] >= 1.0f && involactionlatency[i] > 0) {
					involactionCredit[i] -= 1.0f;
					involactionlatency[i]--;
				}
			} else
				involactionlatency[i]--;
			continue;
		}
		involactionCredit[i] = 0.0f;
		if (involaction[i] > 0 && !asleep && !(i == 5 && (resistsleep || lyingDown))) {
			static const bool watchReflexes = devenv("OPENC2E_WATCH_REFLEXES") != nullptr; // developer aid
			if (watchReflexes && i >= 2 && i <= 4)
				fmt::print("* REFLEX {} level {}\n", i == 2 ? "sneeze" : i == 3 ? "cough" : "shiver", (int)involaction[i]);
			parentagent->queueScript(i + 64);
		}
	}
}

// SAYN (the world's "express need" action ends with it): the creature says
// its strongest need, worded for its age (CreatureSpeech).
void oldCreature::sayNeed() {
	unsigned int ndrives = (engine.version == 1) ? 16 : 17;
	int best = -1, level = 0;
	for (unsigned int i = 0; i < ndrives; i++)
		if ((int)getDrive(i) > level) {
			level = getDrive(i);
			best = (int)i;
		}
	// the same need again within about 30 s: the gesture only (an adult
	// asking for sleep eleven times running in a test, 2026-11-10)
	static const bool every = devenv("OPENC2E_TEST_SPEECH") != nullptr; // developer aid: no pause
	if (!every && best == lastNeedSaid && ticks < lastNeedTick + 300)
		return;
	lastNeedSaid = best;
	lastNeedTick = ticks;
	if (best >= 0)
		noteNeedRemark(best); // (so "then ..." can answer it)
	creatureSays(parentagent, (int)stage, best < 0 ? phraseFor("babble", parentagent, this) : phraseFor(fmt::format("need:{}:{}", best, level), parentagent, this));
}

void oldCreature::tickBrain() {
	// developer aid: OPENC2E_WATCH_MONIKER=XXXX prints that creature's sleep
	// and body every 50 ticks
	if (static const char* wm = devenv("OPENC2E_WATCH_MONIKER"); wm && ticks % 50 == 0 && world.history && world.history->findMoniker(genome) == wm)
		fmt::print("* WATCH {} t{}: asleep {} unconscious {} script {} {} sleepy {} tired {} hunger {} chem41 {} chem24 {} light {} tod {} ATP {} at {:.0f},{:.0f}\n", wm, world.tickcount,
			asleep, unconscious, parentagent->getLastScript(), parentagent->vmStopped() ? "stopped" : "running", (int)getChemical(7), (int)getChemical(6),
			(int)getChemical(3), (int)getChemical(41), (int)getChemical(24), dynamic_cast<c2Creature*>(this) ? (int)dynamic_cast<c2Creature*>(this)->sense(4) : -1, world.timeofday, (int)getChemical(99), parentagent->x, parentagent->y);
	// developer aid: OPENC2E_WATCH_SLEEP prints each falling asleep and waking,
	// with the body's hunger, tiredness and sleepiness (0-255) at the time
	if (static const bool watchSleep = devenv("OPENC2E_WATCH_SLEEP") != nullptr; watchSleep && asleep != sleepseen) {
		fmt::print("* WATCH SLEEP t{} unid {} stage {} {} after {} ticks; hunger {} tired {} sleepy {}; script event {} {}\n", world.tickcount, parentagent->getUNID(), (int)stage,
			asleep ? "falls asleep" : "wakes", world.tickcount - sleepseenat, (int)getDrive(2), (int)getDrive(5), (int)getDrive(6),
			parentagent->getLastScript(), parentagent->vmStopped() ? "ended" : "running");
		sleepseen = asleep;
		sleepseenat = world.tickcount;
	}
	// developer aid: OPENC2E_WATCH_SEX=N prints, every N ticks, what makes a
	// grown norn's urge to mate (C2's chemicals, 0-255)
	if (static const char* ws = devenv("OPENC2E_WATCH_SEX"); ws && engine.version == 2 && (int)stage >= 2 && genus == 0 && atoi(ws) > 0 && ticks % atoi(ws) == 0) {
		auto c = [&](int id) { return (int)getChemical((unsigned char)id); };
		fmt::print("* WATCH SEX t{} unid {} {} stage {} at ({:.0f}, {:.0f}): drive {} (13: {}) fertile {} receptive {}; attending norn 116: {} other sex 120: {} both 115: {} fertility hormone 114: {} 113: {} 105: {} 106: {}; mate in sight {}; hunger {} sleepy {} tired {} {}\n",
			world.tickcount, parentagent->getUNID(), female ? "female" : "male", (int)stage, parentagent->x, parentagent->y, (int)getDrive(12), c(13), (int)getFertile(), (int)getReceptive(),
			c(116), c(120), c(115), c(114), c(113), c(105), c(106), mateInSight ? 1 : 0, (int)getDrive(2), (int)getDrive(6), (int)getDrive(5), asleep ? "asleep" : "");
	}
	if (mind) {
		tickMind();
		// the brain is replaced, but its chemical relay lobes are body chemistry
		static const bool norelay = devenv("OPENC2E_NO_RELAY") != nullptr; // for A/B testing
		{
			PROFILE_SCOPE("creature: brain relays");
			if (brain && !norelay)
				brain->tickChemicalRelays();
		}
		{
			PROFILE_SCOPE("creature: senses and involuntary");
			feedSensoryCells();
			tickInvoluntaryActions();
		}
		return;
	}

	if (asleep) {
		attn = -1;
		decn = -1;
		attention.clear(); // TODO: doesn't belong here
		if (!dreaming)
			return; // TODO
	}

	// TODO: correct timing?
	if ((ticks % 4) != 0)
		return;

	if (dreaming) {
		// TODO
	}

	// TODO

	chooseAgents();

	// TODO

	brain->tick();

	// TODO

	AgentRef oldattn = attention;
	int olddecn = decn;

	// TODO: doesn't belong here
	if (attn >= 0 && attn < (int)chosenagents.size())
		attention = chosenagents[attn];

	if (zombie)
		return; // TODO: docs say zombies "don't process decision scripts", correct?

	// involuntary actions
	for (unsigned int i = 0; i < 8; i++) {
		if (involactionlatency[i] > 0) {
			involactionlatency[i]--;
			continue;
		}

		// TODO
		if (parentagent->vmStopped() && involaction[i] > 0) {
			parentagent->queueScript(i + 64);
		}
	}

	// TODO
	if (parentagent->vmStopped() || oldattn != attention || olddecn != decn) {
		// TODO
		// a new action stops any walking the last one left going (a walk
		// action starts walking again itself): an eat whose target had gone
		// left a norn walking east into the volcano's wall while it "ate"
		// the fruit behind it (owner, 2026-11-09)
		if (auto* ca = dynamic_cast<CreatureAgent*>(parentagent))
			ca->stopWalking();
		parentagent->queueScript(decn + 16); // Extra scripts
	}
}

void c2eCreature::tickBrain() {
	if (asleep) {
		attn = -1;
		decn = -1;
		attention.clear(); // TODO: doesn't belong here
		if (!dreaming)
			return; // TODO
	}

	// TODO: correct timing?
	if ((ticks % 4) != 0)
		return;

	if (dreaming) {
		// TODO: this returns a bool (whether it did an instinct or not), shouldn't we do non-instinct dreaming or something if it's false?
		// .. if not, make it a void ;p
		processInstinct();
		return;
	}

	c2eLobe* drivlobe = brain->getLobeById("driv");
	if (drivlobe) {
		for (unsigned int i = 0; i < 20 && i < drivlobe->getNoNeurons(); i++) {
			drivlobe->setNeuronInput(i, drives[i]);
		}
	}

	/*c2eLobe *verblobe = brain->getLobeById("verb");
	if (verblobe) {
		for (unsigned int i = 0; i < verblobe->getNoNeurons(); i++) {
			verblobe->setNeuronInput(i, 0.0f); // TODO
		}
	}
	
	c2eLobe *nounlobe = brain->getLobeById("noun");
	if (nounlobe) {
		for (unsigned int i = 0; i < nounlobe->getNoNeurons(); i++) {
			nounlobe->setNeuronInput(i, 0.0f); // TODO
		}	
	}*/

#ifndef _CREATURE_STANDALONE
	// TODO: situ, detl

	chooseAgents();

	c2eLobe* visnlobe = brain->getLobeById("visn");
	if (visnlobe) {
		for (unsigned int i = 0; i < visnlobe->getNoNeurons() && i < chosenagents.size(); i++) {
			AgentRef a = chosenagents[i];
			if (!a)
				continue;

			// TODO: use eye position? see Creature::agentInSight
			float ourxpos = parentagent->x + (parentagent->getWidth() / 2.0f);
			float theirxpos = a->x + (a->getWidth() / 2.0f);
			float distance = theirxpos - ourxpos;

			// TODO: squash result into appropriate range?
			visnlobe->setNeuronInput(i, distance / parentagent->range);
		}
	}

	c2eLobe* smellobe = brain->getLobeById("smel");
	if (smellobe) {
		// TODO
	}
#endif

	brain->tick();

#ifndef _CREATURE_STANDALONE
	AgentRef oldattn = attention;
	int olddecn = decn;

	c2eLobe* attnlobe = brain->getLobeById("attn");
	if (attnlobe) {
		attn = attnlobe->getSpareNeuron();
	}

	c2eLobe* decnlobe = brain->getLobeById("decn");
	if (decnlobe) {
		// TODO: check bounds of mappinginfo
		decn = mappinginfo[decnlobe->getSpareNeuron()];
	}

	// TODO: doesn't belong here
	if (attn >= 0 && attn < (int)chosenagents.size())
		attention = chosenagents[attn];

	if (zombie)
		return; // TODO: docs say zombies "don't process decision scripts", correct?

	// fire scripts as needed
	// TODO: doesn't belong here
	// TODO: deal with decisions which don't have agents attached
	// TODO: deal with moving between ATTNs which don't have a choseagent right now (eg, nothing in sight)
	if (parentagent->vmStopped() || oldattn != attention || olddecn != decn) {
		if (attention && dynamic_cast<CreatureAgent*>(attention.get())) {
			parentagent->queueScript(decn + 32); // 'on creatures'
		} else {
			parentagent->queueScript(decn + 16); // 'on agents'
		}
	}

	// involuntary actions
	for (unsigned int i = 0; i < 8; i++) {
		if (involactionlatency[i] > 0) {
			involactionlatency[i]--;
			continue;
		}

		if (involaction[i] > 0.0f) {
			parentagent->queueScript(i + 64);
		}
	}
#endif
}

bool c2eCreature::processInstinct() {
	if (unprocessedinstincts.empty())
		return false;

	creatureInstinctGene* g = unprocessedinstincts.front();
	unprocessedinstincts.pop_front();

	// *** work out which verb neuron to fire by reverse-mapping from the mapping table
	int actualverb = reverseMapVerbToNeuron(g->action);
	// we have no idea which verb neuron to use, so no instinct processing
	if (actualverb == -1)
		return false;

	// *** debug output

	/*fmt::print("*** processing instinct for verb #{}\n", actualverb);
	fmt::print("reinforce using drive #{} at level {}\n", (int)g->drive, ((int)g->level - 128) / 128.0f);
	for (unsigned int i = 0; i < 3; i++) {
		if (g->lobes[i] != 255) {
			fmt::print("input: lobe tissue #{}, neuron #{}\n", (int)(g->lobes[i] - 1), (int)g->neurons[i]);
		}
	}*/

	/*
	 * instinct processing! a production by fuzzie in conjunction with coffee
	 *
	 * this is mostly guesswork because instincts seem to take place in a single tick in the engine,
	 * making them pretty difficult to observe
	 *
	 * we reset the brain by setting pre-REM chemical to full and ticking it once, then we set REM to full
	 * and perform two ticks: one with just the inputs set, and once with a response in the 'resp' lobe
	 */

	// *** sanity checks/setup

	c2eLobe* resplobe = brain->getLobeById("resp");
	c2eLobe* verblobe = brain->getLobeById("verb");
	// no response/verb lobe? no instincts for you, then..
	if (!resplobe || !verblobe)
		return false;

	// if action/drive are beyond the size of the relevant lobe, can't process instinct
	if ((unsigned int)actualverb >= verblobe->getNoNeurons())
		return false;
	if (g->drive >= resplobe->getNoNeurons())
		return false;

	c2eLobe* inputlobe[3] = {0, 0, 0};

	for (unsigned int i = 0; i < 3; i++) {
		// TODO: what about unused?
		uint8_t lobetissueid = g->lobes[i];
		if (lobetissueid == 255)
			continue;
		/* fuzzie would like to take this opportunity to quote from the pygenes source:
		 * Apparently, someone decided that because the rows are 1 above the lobe IDs, they should write the ROW NUMBER into the file, instead. Someone, somewhere, needs SHOOTING. */
		lobetissueid -= 1;
		inputlobe[i] = brain->getLobeByTissue(lobetissueid);
		// TODO: should we really barf out if this happens?
		if (!inputlobe[i])
			return false;
		if (g->neurons[i] >= inputlobe[i]->getNoNeurons())
			return false;
	}

	// *** reset brain

	// TODO: is this a sensible place to wipe the lobes?
	for (auto& lobe : brain->lobes)
		lobe.second->wipe();

	// TODO: non-hardcode 212/213? they seem to be in "Brain Parameters" catalogue tag
	// TODO: won't learning be sort of ruined by the repeated application of pre-REM?
	chemicals[212] = 1.0f; // pre-REM to full
	chemicals[213] = 0.0f; // REM to null
	brain->tick();
	chemicals[212] = 0.0f; // pre-REM to null
	chemicals[213] = 1.0f; // REM to full

	// *** set inputs and tick

	for (unsigned int i = 0; i < 3; i++) {
		// TODO: eeeevil hack - it looks like this is required, but is there no better way?
		if (g->lobes[i] == 3) {
			/*
			 * the visn lobe subtracts input from 1.0 to get distance of object, so 1.0 is no good
			 * we use 0.1, like c2e seems to feed it (the joys of hacked genetics and brain-in-a-vat!)
			 */
			// TODO: shouldn't we check lobe size?
			c2eLobe* visnlobe = brain->getLobeById("visn");
			if (visnlobe)
				visnlobe->setNeuronInput(g->neurons[i], 0.1f);
		}

		if (inputlobe[i])
			inputlobe[i]->setNeuronInput(g->neurons[i], 1.0f);
	}
	verblobe->setNeuronInput(actualverb, 1.0f);
	brain->tick();

	// *** set response and tick

	// TODO: shouldn't we make sure that decn/attn achieved the desired result?
	// TODO: should we set the input neurons again here? (it seems to work without - fuzzie)

	// TODO: TODO: TODO: check division of g->level!!
	// g->drive seems to be a direct mapping
	resplobe->setNeuronInput(g->drive, ((int)g->level - 128) / 128.0f);
	brain->tick();

	// *** finish off and return

	// TODO: shouldn't REM be present throughout sleep?
	chemicals[213] = 0.0f; // REM to null

	// wipe the lobes again, to stop any issues with neurons being set which shouldn't be at the end of an instinct run
	// TODO: is wiping the lobes here truly what we should do?
	for (auto& lobe : brain->lobes)
		lobe.second->wipe();

	//fmt::print("*** instinct done\n");
	//fmt::print("\n");

	return true;
}

#include "AgentHelpers.h"

// where a creature looks from (see agentInSight)
static void eyePoint(Agent* parentagent, float& ex, float& ey) {
	ex = parentagent->x + parentagent->getWidth() / 2.0f;
	ey = parentagent->y + parentagent->getHeight() / 2.0f;
	if (engine.version == 2)
		if (auto* sc = dynamic_cast<SkeletalCreature*>(parentagent)) {
			float raw = sc->x + sc->attachmentX(sc->isLeftFootDown() ? 11 : 12, 1);
			float fx = sc->footX();
			if (fx != raw)
				ex = fx;
		}
}

bool Creature::agentInSight(AgentRef a) {
#ifndef _CREATURE_STANDALONE
	if (a->invisible() || Experiments::frozen(a.get())) // (frozen in the cryo cabinet: out of the world)
		return false;

	// TODO: specify x/y location for eyes
	// TODO: check open cabin?
	// At Albia's seam a creature's body can be drawn across the wall at the
	// edge of the map while its foot stands on the near side (the library's
	// west wall): it looks from above its foot, not from the middle of the
	// body in the rock beyond, from where it saw the volcano's critters
	// through the wall (owner, 2026-11-10).
	if (engine.version == 2)
		if (auto* sc = dynamic_cast<SkeletalCreature*>(parentagent)) {
			float raw = sc->x + sc->attachmentX(sc->isLeftFootDown() ? 11 : 12, 1);
			float fx = sc->footX();
			if (fx != raw)
				return agentPartlyVisible(parentagent, a.get(), fx, parentagent->y + parentagent->getHeight() / 2.0f);
		}
	return agentPartlyVisible(parentagent, a.get());
#else
	return false;
#endif
}

void Creature::chooseAgents() {
#ifndef _CREATURE_STANDALONE
	chooseAgentsInto(chosenagents, Weather::sightFactor(parentagent));
#endif
}

void Creature::chooseAgentsInto(std::vector<AgentRef>& chosenagents, float sight) {
#ifndef _CREATURE_STANDALONE
	// zot any chosen agents which went out of range, went invisible or changed category
	for (unsigned int i = 0; i < chosenagents.size(); i++) {
		AgentRef a = chosenagents[i];
		if (a) {
			if (a->category != (int)i || !agentInSight(a))
				chosenagents[i].clear();
			// C1/C2: re-pick the nearest each time, except what the creature is
			// acting on now (so it is not switched mid-action)
			else if (engine.version < 3 && a != attention)
				chosenagents[i].clear();
		}
	}

	std::vector<std::vector<AgentRef> > possibles(chosenagents.size());

	// the eye point once, not for every object (performance, 2026-11-13)
	float ex, ey;
	eyePoint(parentagent, ex, ey);
	// fog (WeatherCreatures.cpp): it sees less far while it looks round
	const float fullRange = parentagent->range;
	parentagent->range = fullRange * sight;
	struct RangeBack {
		Agent* a;
		float r;
		~RangeBack() { a->range = r; }
	} rangeBack{parentagent, fullRange};
	// (and where it is, once: 2026-12-12)
	MetaRoom* eyeMeta = world.map->metaRoomAt(ex, ey);
	const std::shared_ptr<Room> eyeRoom = world.map->roomAt(ex, ey);
	// (over World::agentsNow, a plain array in the same order, and each
	// object's size asked once: performance, 2026-12-12. Nothing here runs a
	// script or makes or kills an object, so the array stays as it is.)
	const bool grendel = engine.version == 2 && parentagent->family == 4 && parentagent->genus == 2;
	const float lookRange = parentagent->range;
	for (Agent* a : world.agentsNow()) {
		// if agent category is -1 or outside of our #categories, continue
		if (a->category < 0)
			continue;
		if (a->category >= (int)chosenagents.size())
			continue;
		// (a grendel notices some coats from further off, and some hardly at
		// all: CoatEffects.h)
		if (grendel) {
			parentagent->range = lookRange;
			if (a->family == 4 && a->genus != 2)
				if (auto* ca = dynamic_cast<CreatureAgent*>(a))
					if (auto* seen = dynamic_cast<oldCreature*>(ca->getCreature()))
						parentagent->range = lookRange * seen->coat.seen;
		}

		// if we already chose an agent from this category, continue
		if (chosenagents[a->category])
			continue;

		// Out of range by its top or left edge alone: the nearest point
		// agentPartlyVisible measures to is at least that far, whatever the
		// object's size, so it would refuse it too (the same sums, without
		// asking the size; 2026-12-12)
		{
			const double dx = a->x > ex ? (double)(a->x - ex) : 0.0;
			const double dy = a->y > ey ? (double)(a->y - ey) : 0.0;
			if (dx * dx + dy * dy > (double)parentagent->range * parentagent->range)
				continue;
		}

		if (a->invisible() || !agentPartlyVisibleSized(parentagent, a, (float)a->getWidth(), (float)a->getHeight(), ex, ey, eyeMeta, eyeRoom))
			continue;
		// the Pointer toolbar's invisible hand: creatures do not notice it
		if (world.handInvisible && a == (Agent*)world.hand())
			continue;

		possibles[a->category].push_back(a->shared_from_this());
	}
	parentagent->range = lookRange;
	if (static const bool check = devenv("OPENC2E_CHECK_LOOK") != nullptr; check) {
		// (developer aid: the old walk over world.agents beside the new, each look)
		static unsigned long looks = 0, differ = 0;
		std::vector<std::vector<Agent*>> old(chosenagents.size());
		for (auto& a : world.agents) {
			if (!a || a->category < 0 || a->category >= (int)chosenagents.size() || chosenagents[a->category])
				continue;
			if (a->invisible() || !agentPartlyVisible(parentagent, a.get(), ex, ey, eyeMeta, eyeRoom))
				continue;
			if (world.handInvisible && a.get() == (Agent*)world.hand())
				continue;
			old[a->category].push_back(a.get());
		}
		bool same = true;
		for (unsigned int i = 0; i < old.size() && same; i++) {
			same = old[i].size() == possibles[i].size();
			for (unsigned int j = 0; same && j < old[i].size(); j++)
				same = possibles[i][j].get() == old[i][j];
		}
		looks++;
		if (!same)
			differ++;
		if (looks % 5000 == 0)
			fmt::print("* CHECK_LOOK {} looks, {} differ\n", looks, differ);
	}

	for (unsigned int i = 0; i < chosenagents.size(); i++) {
		if (!chosenagents[i])
			chosenagents[i] = selectRepresentativeAgent(i, possibles[i]);
	}
#endif
}


// Can a creature walking sideways from room "from" get to touch an object
// spanning x0-x1? It crosses into the next room on that side through a
// doorway it fits through (permeability at least its size), stepping up no
// more than a little; a wall (a closed doorway, like the one between the
// incubator bank and the pond, behind which the pond's water pump stands)
// stops it. A floor line it fits through (floor value at least its size, as
// in the desert lift's shaft) is walked under, on the room's bottom. Before
// this, an object at the creature's height behind a wall counted as
// reachable, and a norn walked into that wall for as long as it wanted the
// pump (owner, 2026-11-09).
float walkFloorAt(Room& r, float x, int fit) {
	if (fit <= r.floorvalue) { // passable floor line: the room's bottom edge
		float t = r.x_right > r.x_left ? (x - r.x_left) / (float)(r.x_right - r.x_left) : 0;
		return r.y_left_floor + (r.y_right_floor - (float)r.y_left_floor) * std::clamp(t, 0.0f, 1.0f);
	}
	return r.floorYatX(x);
}

// Albia wraps: its east and west edges join through doorways (the rooms at
// x 8240-8352 open onto those at x 0). The width of a wrapping world's map,
// or 0, and how far to shift room n (by that width) to put it on the side of
// x nearest to it, so that rooms across the seam lie beside each other.
static float wrapWidth() {
	if (engine.version != 2 || !world.map)
		return 0.0f;
	for (unsigned int i = 0; i < world.map->getMetaRoomCount(); i++)
		if (MetaRoom* m = world.map->getMetaRoom(i); m && m->wraparound())
			return (float)m->width();
	return 0.0f;
}
static float seamShift(const Room& n, float x, float w) {
	if (w <= 0.0f)
		return 0.0f;
	float c = (n.x_left + n.x_right) / 2.0f;
	if (c - x > w / 2.0f)
		return -w;
	if (c - x < -w / 2.0f)
		return w;
	return 0.0f;
}

// The next room walking off room r on one side (east or west), at boundary
// x bx (in r's own terms), or null where that side is a wall. The room's
// shift across the seam is returned in nshift (bx - nshift is the boundary in
// the next room's own terms). With dry, water does not count; with
// fallsCount, a doorway down into a room wholly below (a drop) counts.
static std::shared_ptr<Room> walkOnFrom(const Room& r, bool east, int fit, bool dry, bool fallsCount, float w, float& nshift) {
	float bx = east ? (float)r.x_right : (float)r.x_left;
	float fy = walkFloorAt(const_cast<Room&>(r), bx, fit);
	float rc = (r.x_left + r.x_right) / 2.0f;
	std::shared_ptr<Room> next;
	float bestd = 1e9f;
	// (forEachDoor: the same doors in the same order as getDoors, without
	// building a list each step; 2026-12-12)
	r.forEachDoor([&](const std::shared_ptr<Room>& n, const RoomDoor& door) {
		if (door.perm < fit || (dry && n->deepWater()))
			return;
		float s = seamShift(*n, rc, w);
		if (east ? n->x_left + s + 2 < r.x_right : n->x_right + s > r.x_left + 2)
			return; // not on that side
		float nbx = bx - s;
		float nf = walkFloorAt(*n, nbx, fit);
		if (nf < fy - 40) {
			// a floor line far above: walked under, along the room's
			// bottom edge, when that is level with here (the desert
			// lift's lower stop, under its shaft's floor line); else a climb
			float t = n->x_right > n->x_left ? (nbx - n->x_left) / (float)(n->x_right - n->x_left) : 0;
			float bottom = n->y_left_floor + (n->y_right_floor - (float)n->y_left_floor) * std::clamp(t, 0.0f, 1.0f);
			if (std::fabs(bottom - fy) > 40)
				return;
			nf = bottom;
		}
		if (std::min(n->y_left_ceiling, n->y_right_ceiling) > fy) { // wholly below this floor: a fall, not a walk
			if (!fallsCount)
				return;
			nf = fy; // open, whatever the depth
		}
		float dd = std::fabs(nf - fy);
		if (dd < bestd) {
			bestd = dd;
			next = n;
			nshift = s;
		}
	});
	return next;
}

// Does stepping off room r on one side end in water (deep water through the
// doorway, or a floor that opens down into it, a few rooms down)? Used to
// stop a creature walking up to an object over the end of a dock (it walked
// off the east dock's end reaching for an object there and sank; 2026-11-12).
std::shared_ptr<Room> walkOffWaterRoom(const Room& r, bool east, int fit, bool shallowToo = false);
bool walkOffEndsInWater(const Room& r, bool east, int fit) {
	return walkOffWaterRoom(r, east, fit) != nullptr;
}

// The dry room walking off room r on one side goes on into (a fall down
// included), or none where that side is a wall: the walks in Drying's map
// for the trip back to the water. The seam is crossed as the walk crosses it.
std::shared_ptr<Room> walkOnRoom(const Room& r, bool east, int fit) {
	float ns = 0.0f;
	return walkOnFrom(r, east, fit, true, true, wrapWidth(), ns);
}

// The water room that stepping off room r on one side ends in (as
// walkOffEndsInWater), or none: Drying.h asks it which water a creature can
// get into, shallow water too if asked (the pond).
std::shared_ptr<Room> walkOffWaterRoom(const Room& r, bool east, int fit, bool shallowToo) {
	const float w = wrapWidth();
	float ns = 0.0f;
	std::shared_ptr<Room> n = walkOnFrom(r, east, fit, false, true, w, ns);
	// Planks over the water beside: a floor that ends level with the top of
	// a pool, where a dry room above the pool holds raised planks a step up,
	// is walked onto the planks, not into the pool. The incubator's ramp
	// (room 113) ends at x 1170 level with its pool's top (1352), under the
	// boardwalk's planks (room 109, 1319): this was taken for a way into the
	// pool, and drying frogs across the world aimed for it and walked up onto
	// the boardwalk again and again until they fainted (2026-12-16).
	if (n && n->type == 2) {
		const float bx = east ? (float)r.x_right : (float)r.x_left;
		const float fy = walkFloorAt(const_cast<Room&>(r), bx, fit);
		const float rc = (r.x_left + r.x_right) / 2.0f;
		bool planks = false;
		r.forEachDoor([&](const std::shared_ptr<Room>& m, const RoomDoor& door) {
			if (planks || door.perm < fit || m->type == 2 || m->floorpoints.empty())
				return;
			float s = seamShift(*m, rc, w);
			if (east ? m->x_left + s + 2 < r.x_right : m->x_right + s > r.x_left + 2)
				return; // not on that side
			const float mx = bx - s;
			float t = m->x_right > m->x_left ? (mx - m->x_left) / (float)(m->x_right - m->x_left) : 0;
			const float bottom = m->y_left_floor + (m->y_right_floor - (float)m->y_left_floor) * std::clamp(t, 0.0f, 1.0f);
			const float mf = m->floorYatX(mx);
			if (mf <= fy && mf >= fy - 40 && bottom - mf >= 8)
				planks = true;
		});
		if (planks)
			return nullptr;
	}
	for (int depth = 0; n && depth < 4; depth++) {
		if (n->deepWater() || (shallowToo && n->type == 2))
			return n;
		std::shared_ptr<Room> below;
		float nf = std::max(n->y_left_floor, n->y_right_floor);
		for (auto& [m, d2] : n->getDoors())
			if (d2.perm >= fit && std::min(m->y_left_ceiling, m->y_right_ceiling) + 2 >= nf)
				below = m;
		n = below;
	}
	return nullptr;
}

// Is the end of room r on one side a wall over a drop: no way on at this size
// (not even a fall), and beyond it only rooms behind doorways that are shut
// and have never opened, none with a floor near this one's level (open air,
// its floor far below)? The temple's top floor (room 311) ends at x 4894
// over the desert (room 10, a perm-0 doorway, its floor ~240 px down).
// Walking up to such an end, a creature's front foot landed a stride out
// over the air, and the wall's push-back threw it back a stride, again and
// again, with half its body hanging over the drop (2026-12-08). A shut
// doorway onto a level floor (an airlock's, a lift's) is not one.
bool walkOffIsDropWall(const Room& r, bool east, int fit) {
	const float w = wrapWidth();
	float ns = 0.0f;
	if (walkOnFrom(r, east, fit, false, true, w, ns))
		return false;
	const float bx = east ? (float)r.x_right : (float)r.x_left;
	const float fy = walkFloorAt(const_cast<Room&>(r), bx, fit);
	const float rc = (r.x_left + r.x_right) / 2.0f;
	bool beyond = false;
	for (auto& [n, door] : const_cast<Room&>(r).getDoors()) {
		float s = seamShift(*n, rc, w);
		if (east ? n->x_left + s + 2 < r.x_right : n->x_right + s > r.x_left + 2)
			continue; // not on that side
		if (std::min(n->y_left_ceiling, n->y_right_ceiling) >= fy || std::max(n->y_left_floor, n->y_right_floor) <= fy)
			continue; // wholly below or above the floor's level: not beside it
		if (door.everOpen || walkFloorAt(*n, bx - s, fit) <= fy + 40)
			return false; // a doorway that opens, or a floor beyond near this one's level
		beyond = true;
	}
	if (beyond)
		return true;
	// Nor is there any room beside it at the floor's level, but there is one
	// a short way below just beyond: a floor ending over a drop with no
	// doorway down, only the gap between the maps' rooms. The island's upper
	// cave (room 1045) ends at x 7178 over a roomless gap, its floor 16 px
	// above the water rooms under it; the cave beside it (1186) ends at
	// x 7548 over the gap above room 1048. A creature walking out there had
	// its middle over the gap, the ledge rescue (Creature.cpp) set it back
	// on the floor it had left, and it walked out again, bobbing at the end
	// for minutes (2026-12-08). (OPENC2E_NO_GAP_EDGE_STOP to compare)
	static const bool noGap = devenv("OPENC2E_NO_GAP_EDGE_STOP") != nullptr;
	if (noGap || !world.map)
		return false;
	const float out = east ? bx + 4.0f : bx - 4.0f;
	if (world.map->roomAt(out, fy - 20.0f) || world.map->roomAt(out, fy - 2.0f))
		return false; // (a room beside at the floor's level: walked into or a wall)
	for (float k = 4.0f; k <= 200.0f; k += 4.0f)
		if (world.map->roomAt(out, fy + k))
			return true;
	return false;
}

static bool walkableTo(const std::shared_ptr<Room>& from, float x0, float x1, int fit) {
	// from dry land, a way through water does not count: the pond's ramp
	// made the fish in it "reachable" from the bank, and norns walked in after
	// them (regression batch reg2, owner's pond, 2026-11-09)
	const bool dry = from->type != 2;
	// across the seam the short way round: the object on the side nearest
	// the creature, and each room kept beside the last (off: its shift)
	const float w = wrapWidth();
	{
		float oc = (x0 + x1) / 2.0f, fc = (from->x_left + from->x_right) / 2.0f;
		if (w > 0 && oc - fc > w / 2.0f)
			x0 -= w, x1 -= w;
		else if (w > 0 && oc - fc < -w / 2.0f)
			x0 += w, x1 += w;
	}
	std::shared_ptr<Room> r = from;
	float off = 0.0f;
	for (int step = 0; r && step < 30; step++) {
		if (r->x_right + off > x0 && r->x_left + off < x1)
			return true; // standing in this room it can touch the object
		bool east = x0 >= r->x_right + off;
		float nshift = 0.0f;
		r = walkOnFrom(*r, east, fit, dry, false, w, nshift);
		off += nshift;
	}
	return false;
}

// Which room the creature's senses start from, and its x in that room's
// terms. openc2e wraps an agent by its top-left corner, so at Albia's seam a
// creature can stand with its foot just past x 0 (in the library) while its
// corner, and so the middle of its body, is at x ~8300, in the sealed rock
// beyond the library's west wall: judged from there, the wall's doorways and
// the things beyond it were all wrong, and a grendel walked into that wall for
// good (owner, 2026-11-10). Such a creature is judged by its foot.
static std::shared_ptr<Room> senseRoom(Agent* a, float cx, float cy, float& sx) {
	sx = cx;
	if (!world.map)
		return nullptr;
	if (engine.version == 2)
		if (auto* sc = dynamic_cast<SkeletalCreature*>(a)) {
			float raw = sc->x + sc->attachmentX(sc->isLeftFootDown() ? 11 : 12, 1);
			float fx = sc->footX();
			if (fx != raw) { // the foot is past the edge of the map: across the seam
				sx = fx;
				if (auto r = sc->footRoom())
					return r;
				return world.map->roomAt(fx, cy);
			}
			// wading: the middle is in the air above shallow water, but the
			// creature walks the water's bed; its senses of direction (smell,
			// walls, water ahead) are the bed's (the pond's bed is the way to
			// the cave behind its waterfall, owner 2026-11-10)
			if (auto r = sc->footRoom(); r && r->shallowWater())
				return r;
		}
	return world.map->roomAt(cx, cy);
}

AgentRef oldCreature::selectRepresentativeAgent(int type, const std::vector<AgentRef>& possibles) {
	// The nearest one, with height counting extra: an object on another floor
	// is much harder to reach than one the same distance away on this floor;
	// food-smelling ones count as nearer.
	// (openc2e picked one at random, often unreachable.)
	(void)type;
	if (possibles.empty())
		return AgentRef();
	float cx = parentagent->x + parentagent->getWidth() / 2.0f;
	float cy = parentagent->y + parentagent->getHeight() / 2.0f;
	float sx = cx;
	std::shared_ptr<Room> here = engine.version == 2 ? senseRoom(parentagent, cx, cy, sx) : nullptr;
	const int fit = std::max(1, parentagent->size);
	AgentRef best;
	float bestcost = 0;
	const bool milkOnly = Nursing::milkOnly(this);
	for (auto& a : possibles) {
		float ax = a->x + a->getWidth() / 2.0f, ay = a->y + a->getHeight() / 2.0f;
		float cost = std::fabs(ax - cx) + 4.0f * std::fabs(ay - cy);
		// (asked once: it reads the object's food information, 2026-12-12;
		// food for the young only is none to an older one: foodMaxStage;
		// solid food none to a baby that lives on milk: Nursing::milkOnly)
		const float now = (int)getStage() > foodMaxStage(a.get()) || (milkOnly && !foodNeedsNoDigesting(a.get())) ? 0.0f : edibleNow(a.get());
		// one the creature cannot walk to (behind a wall) only if nothing else
		if (here && !walkableTo(here, (float)a->x, a->x + a->getWidth(), fit))
			cost += 5000.0f;
		// nor scenery it can do nothing with (not activatable, carryable or
		// food), like the airlock's drain machine, if anything else is there
		if (engine.version <= 2 && !(a->attr & (1 | 4)) && now <= 0)
			cost += 3000.0f;
		// nor food that cannot be eaten yet (our bushes' unripe fruit, an
		// empty honey pot), if anything else is there. Since 0.60.0 the mind
		// is not offered "eat" on such food (SeenAgent::eatable); with one
		// unripe fruit nearest, the whole kind went uneaten while ripe fruit
		// lay a little farther off, and a player's newly hatched baby was at
		// full Hunger within minutes (2026-12-03). Before, it tried the
		// unripe fruit, was refused, and passed it over for the next.
		else if (static const bool eatUnready = devenv("OPENC2E_EAT_UNREADY") != nullptr;
				 engine.version <= 2 && !eatUnready && edibleScent(a.get()) > 0.0f && now <= 0.0f)
			cost += 3000.0f;
		// passed over by the mind (its use kept doing nothing): notice others first
		for (auto& po : passedover)
			if (po.first == a && ticks < po.second)
				cost = cost * 6.0f + 500.0f;
		// The smell of food draws attention: in a category that mixes food
		// with things that are not (a fruit and its seed), the food is
		// noticed first unless it is much farther away.
		cost *= 1.0f - 0.6f * std::max(0.0f, now);
		if (!best || cost < bestcost) {
			best = a;
			bestcost = cost;
		}
	}
	return best;
}

AgentRef c2eCreature::selectRepresentativeAgent(int type, const std::vector<AgentRef>& possibles) {
	// TODO: proper selection method
	(void)type;
	if (possibles.size() > 0)
		return rand_choice(possibles);
	else
		return AgentRef();
}

int c2eCreature::reverseMapVerbToNeuron(unsigned int verb) {
	// TODO: reverse-mapping like this seems utterly horrible, is it correct?
	int actualverb = -1;
	for (unsigned int i = 0; i < mappinginfo.size(); i++) {
		if (mappinginfo[i] == verb)
			actualverb = (int)i;
	}
	return actualverb;
}

void oldCreature::handleStimulus(unsigned int id) {
	StimulusEvent s;
	s.numbered = true;
	s.id = id;
	handleStimulus(s);
}

void oldCreature::hearPraise(bool good) {
	if (!mind || !alive || !genome)
		return;
	// what this creature's genome gives for a pat (1) or a slap (3), as
	// applyStimulusChemistry finds it, at half strength, and only the
	// feeling of it: a word neither hurts nor soothes pain or injury (C2's
	// slap is pain, fear and anger; its pain stands in for the punishment
	// chemical here, so "no" is still blame the mind learns from)
	const unsigned int id = good ? 1 : 3;
	creatureStimulusGene* g = nullptr;
	for (auto& gene : genome->genes)
		if (auto* x = dynamic_cast<creatureStimulusGene*>(gene.get()))
			if ((engine.version == 2 ? x->stim % 46 : x->stim) == id && isGeneExpressed(x) && (!g || x->header.switchontime >= g->header.switchontime))
				g = x;
	pendingPraise = good ? 0.5f : -0.5f;
	if (!g)
		return;
	StimulusEvent s;
	s.input = -1;
	s.source = AgentRef((Agent*)world.hand());
	s.command = good ? "yes" : "no";
	static const int touchOnly[] = {18, 31, 35, 48}; // pain and injury, up and down
	int hurt = 0, n = 0;
	for (unsigned int i = 0; i < 4; i++) {
		int chem = g->drives[i], amount = g->amounts[i];
		if (chem == 0 || chem == 255 || amount <= 0)
			continue;
		if (std::find(std::begin(touchOnly), std::end(touchOnly), chem) != std::end(touchOnly)) {
			hurt += chem == 18 || chem == 31 ? amount : 0;
			continue;
		}
		s.chem[n] = chem;
		s.amount[n++] = std::max(1, amount / 2);
	}
	const int blame = punishChem > 0 && punishChem < 255 ? punishChem : 53;
	if (!good && n < 4 && hurt > 0 && std::find(s.chem.begin(), s.chem.end(), blame) == s.chem.end()) {
		s.chem[n] = blame;
		s.amount[n++] = std::max(1, hurt / 2);
	}
	handleStimulus(s);
	static const bool watch = devenv("OPENC2E_WATCH_SPEECH") != nullptr;
	if (watch)
		fmt::print("* PRAISE \"{}\" unid {}: chemicals {} {}, {} {}, {} {}, {} {}\n", s.command, parentagent->getUNID(), s.chem[0], s.amount[0], s.chem[1], s.amount[1], s.chem[2], s.amount[2], s.chem[3], s.amount[3]);
}

// What lightning's gifts do to a stimulus felt (owner, 2026-12-13): a
// beast-friend feels no sting or bite from critters (a beehive stings
// whoever disturbs it); a featherweight hit by another creature is knocked
// back, and hurt the more (they lose pushes and fights)
static bool harmChem(int ch) {
	return ch == 18 || ch == 31; // pain, injury
}

static void struckCosts(oldCreature* self, Agent* body, StimulusEvent& felt) {
	Agent* src = felt.source.get();
	if (!src || !body || src == body)
		return;
	const bool critter = src->family == 2 && (src->genus == 16 || src->genus == 17 || (src->category >= 17 && src->category <= 20));
	if (critter && Lightning::beastFriend(body))
		for (size_t k = 0; k < 4; k++)
			if (harmChem(felt.chem[k]))
				felt.amount[k] = 0;
	if (src->family == 4 && Lightning::featherweight(body)) {
		bool hit = false;
		for (size_t k = 0; k < 4; k++)
			if (harmChem(felt.chem[k]) && felt.amount[k] > 0) {
				felt.amount[k] = std::min(255, (int)std::lround(felt.amount[k] * 1.3f));
				hit = true;
			}
		if (hit) {
			body->velx = body->x + body->getWidth() / 2.0f < src->x + src->getWidth() / 2.0f ? -5.0f : 5.0f;
			body->vely = -4.0f;
		}
	}
	// (an erythristic one's blows hurt it less: CoatEffects.h)
	if (const float less = CoatEffects::painFactor(self->coat.coat); less < 1)
		for (size_t k = 0; k < 4; k++)
			if (felt.chem[k] == 18)
				felt.amount[k] = (int)std::lround(felt.amount[k] * less);
}

// the Hivemind (Hive.h): a member in pain, the others of its hive near it
// feel a little of it (owner, 2026-12-13)
static void hivePain(oldCreature* self, Agent* body, const StimulusEvent& felt) {
	int pain = 0;
	for (size_t k = 0; k < 4; k++)
		if (harmChem(felt.feltChem[k]) && felt.feltAmount[k] > 0)
			pain += felt.feltAmount[k];
	if (pain <= 0 || !world.history)
		return;
	const std::string mon = world.history->findMoniker(self->getGenome());
	// (the collective is one hive: Collective.h)
	auto hiveOf = [](Agent* a, const std::string& m) { return Collective::linked(a) ? std::string(Collective::GERM) : HiveQueen::member(a) ? std::string(HiveQueen::HIVE) : Experiments::hiveOf(m); };
	const std::string hive = hiveOf(body, mon);
	if (hive.empty())
		return;
	const float bx = body->x + body->getWidth() / 2.0f, by = body->y + body->getHeight() / 2.0f;
	const unsigned char share = (unsigned char)std::min(40, pain / 4);
	for (auto& a : world.agents) {
		auto* ca = a && a.get() != body && !a->isDying() && a->family == 4 ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!oc || !oc->isAlive() || std::fabs(a->x + a->getWidth() / 2.0f - bx) > 600 || std::fabs(a->y + a->getHeight() / 2.0f - by) > 400)
			continue;
		if (hiveOf(a.get(), world.history->findMoniker(oc->getGenome())) == hive && share > 0)
			oc->addChemical(1, share); // (Pain)
	}
}

void oldCreature::handleStimulus(const StimulusEvent& s) {
	// Only active with a pluggable mind; the original brain path still
	// ignores stimuli, as before.
	if (!mind)
		return;
	if (!alive)
		return;
	StimulusEvent felt = s;
	if (engine.version == 2 && felt.source)
		struckCosts(this, parentagent, felt);
	MealWatch::before(this, parentagent, felt); // (developer aid)
	applyStimulusChemistry(felt);
	MealWatch::after(this, felt);
	if (engine.version == 2)
		hivePain(this, parentagent, felt);
	// a creature harmed or helped may mark whoever did it with a scent
	// (pheromones.txt mark rules)
	if (engine.version == 2 && felt.source) {
		Pheromones::felt(parentagent, this, felt.source.get(), felt.feltChem, felt.feltAmount);
		// a blow from another creature may assimilate it (Collective.h,
		// Assimilation.h)
		if (felt.source.get() != parentagent && dynamic_cast<CreatureAgent*>(felt.source.get()))
			for (size_t k = 0; k < 4; k++)
				if (harmChem(felt.feltChem[k]) && felt.feltAmount[k] > 0) {
					Collective::blow(parentagent, felt.source.get());
					Assimilation::blow(parentagent, felt.source.get());
					break;
				}
		// what made it feel so, for when it is asked "why" (Reasons.h)
		Reasons::felt(parentagent, this, felt);
		// and its feeling for whoever did it moves (Relationships.h)
		Relationships::felt(parentagent, this, felt.source.get(), felt.feltChem, felt.feltAmount);
	}
	// what it does to a young creature's temperament (Temperament.h): hurt
	// (pain, injury, punishment), comfort (reward, needs for pleasure and
	// company and play eased), and a fight when another creature hurt it
	// (both of them)
	if (engine.version == 2) {
		float harm = 0, help = 0;
		for (size_t k = 0; k < 4; k++) {
			int ch = felt.feltChem[k], am = felt.feltAmount[k];
			if (am <= 0)
				continue;
			float f = am / 128.0f;
			if (ch == 18 || ch == 31) // pain, injury
				harm += f;
			else if (ch == 53) // punishment
				harm += 0.7f * f;
			else if (ch == 52) // reward
				help += f;
			else if (ch == 36 || ch == 42 || ch == 45) // need for pleasure, loneliness, boredom eased
				help += 0.7f * f;
		}
		if (harm > 0)
			temperamentExperience(EXPERIENCE_HURT, harm);
		// comfort and play come from the hand, other creatures and toys, not
		// from a meal (eating rewards too)
		Agent* from = felt.source.get();
		bool caring = from && from != parentagent && (from == (Agent*)world.hand() || dynamic_cast<CreatureAgent*>(from) || from->category == 13);
		if (help > 0 && caring)
			temperamentExperience(EXPERIENCE_COMFORT, help);
		if (harm > 0 && felt.source && felt.source.get() != parentagent)
			if (auto* other = dynamic_cast<CreatureAgent*>(felt.source.get()))
				if (auto* oc = dynamic_cast<oldCreature*>(other->getCreature())) {
					temperamentExperience(EXPERIENCE_FIGHT, harm);
					oc->temperamentExperience(EXPERIENCE_FIGHT, 0.5f * harm);
				}
	}
	// a toy played with while frightened: a familiar one eases fear and
	// stress, felt as the toy's own effects are (Comfort.h)
	if (engine.version == 2 && felt.source)
		Comfort::felt(parentagent, this, felt);
	// the sense cell it names (a pat lights "patted", a slap "slapped" ...)
	if (felt.feltSense >= 0 && felt.feltSense < 32 && felt.feltSenseIntensity > 0)
		senseFromStimuli[felt.feltSense] = std::max(senseFromStimuli[felt.feltSense], (float)std::min(felt.feltSenseIntensity, 255));
	if (pendingstimuli.size() < 64)
		pendingstimuli.push_back(felt);
}

// The body side of a stimulus: add the chemicals the world (full form) or
// the creature's own genome (numbered form, via stimulus genes) specifies.
// Only the chemical part is used; brain-related gene fields are ignored.
// Not implemented: the 'modulate' and 'addoffset' gene flags.
void oldCreature::applyStimulusChemistry(StimulusEvent& s) {
	// a blow lessened (Collective.h: the collective's shields, the Shield
	// recipe): asked once, when pain or injury comes from another creature
	float hurts = -1;
	auto lessened = [&](int chem, int amount, bool harm) {
		if (engine.version != 2 || !s.source || (chem != 18 && chem != 31 && chem != 53))
			return amount;
		if (hurts < 0)
			hurts = harm ? Collective::shield(parentagent, s.source.get()) : 1.0f;
		return (int)std::lround((float)amount * hurts);
	};
	if (s.numbered) {
		creatureStimulusGene* g = nullptr;
		for (auto& gene : genome->genes) {
			if (auto* x = dynamic_cast<creatureStimulusGene*>(gene.get())) {
				// genes that have switched on by now (shouldProcessGene only
				// passes those switching on at this very stage, so adults
				// felt nothing). C2: the stimulus number wraps round (mod
				// 46), and the gene of the latest stage wins, whatever their
				// order in the genome (of one stage, the last)
				unsigned int stim = engine.version == 2 ? x->stim % 46 : x->stim;
				if (stim == s.id && isGeneExpressed(x) && (!g || x->header.switchontime >= g->header.switchontime))
					g = x;
			}
		}
		if (!g)
			return;
		if (asleep && !g->whenasleep)
			return;
		s.feltSense = g->sensoryneuron;
		s.feltSenseIntensity = g->intensity;
		bool harm = false;
		for (unsigned int i = 0; i < 4; i++)
			harm |= harmChem(g->drives[i]) && g->amounts[i] > 0;
		for (unsigned int i = 0; i < 4; i++) {
			if (g->drives[i] != 0 && g->drives[i] != 255 && g->amounts[i] > 0) {
				// laying gives no Oxytocin: a mother gets it when her baby
				// hatches (Nursing.h; OPENC2E_NO_NURSING: as the genome says)
				if (engine.version == 2 && Nursing::dropFromStimulus(s.id, g->drives[i])) {
					fmt::print("* NURSING t{}: laying's Oxytocin {} left out (it comes at hatching)\n", world.tickcount, (int)g->amounts[i]);
					continue;
				}
				const int amount = lessened(g->drives[i], g->amounts[i], harm);
				addChemical(g->drives[i], (unsigned char)amount);
				s.feltChem[i] = g->drives[i];
				s.feltAmount[i] = amount;
			}
		}
	} else {
		s.feltSense = s.input;
		s.feltSenseIntensity = s.intensity;
		bool harm = false;
		for (unsigned int i = 0; i < 4; i++)
			harm |= harmChem(s.chem[i]) && s.amount[i] > 0;
		for (unsigned int i = 0; i < 4; i++) {
			int chem = s.chem[i], amount = s.amount[i];
			// (the Hivemind Ettins' own object's signs: Zeetures sends its own)
			if (engine.version == 2 && HiveQueen::any() && HiveQueen::fromTheirObject(parentagent, s.source.get(), chem))
				continue;
			if (chem > 0 && chem < 255 && amount > 0) {
				amount = lessened(chem, std::min(amount, 255), harm);
				addChemical((unsigned char)chem, (unsigned char)std::min(amount, 255));
				s.feltChem[i] = chem;
				s.feltAmount[i] = std::min(amount, 255);
			}
		}
	}
}

// Lists the decision scripts (events 16-47) the world defines for this
// creature, and whether each acts on the attended object.
// Something calls for its attention: the hand that touches it, names it or
// tells it to look, or a thing the hand names (CreatureSpeech.cpp
// answerHand says when speaking calls it to the hand).
void oldCreature::callTo(int category, bool toLookAtIt) {
	// (called round to the hand: what it was looking at, kept, unless it was
	// told to look at the hand itself)
	if (category == 1 && toLookAtIt)
		beforeHand.clear();
	else if (category == 1) {
		Agent* hand = (Agent*)world.hand();
		Agent* was = attention.get();
		if (was && was != hand && was != parentagent && was->category >= 2 && was->category <= 35) {
			beforeHand = attention;
			beforeHandTick = std::max(1u, world.worldtickcount); // (Language's clock)
		} else if (was == hand && beforeHand)
			beforeHandTick = std::max(1u, world.worldtickcount);
	}
	calledCategory = category;
	calledTick = std::max(1u, world.tickcount);
	lookAt.clear();
	lookAtHandCalled = category == 1 && toLookAtIt;
}

// Waved at (creatures/HandWave.h): each mind tick, whether the hand is
// waving by its head, for how long, and whether a wave it is held by ends
// (asleep, or the hand and it out of earshot of each other; told to "look"
// at something else: answerHand). Its attention is held on the hand, over
// every other thing (Caitlin, 2026-12-09: "keep their attention
// undividedly on the hand until a fail state is reached"; for a day only
// its head turned, and the creature's view showed what it attended to
// instead); what it does without a thing (walking, resting) goes on.
void oldCreature::updateWave() {
	PointerAgent* hand = world.hand();
	if (engine.version != 2 || !hand || world.handInvisible || !isAlive() || isAsleep() || unconscious) {
		if (wavedAt)
			endWave(!hand || world.handInvisible ? "the hand went" : "asleep or out");
		waveSince = waveLast = 0;
		return;
	}
	float hx, hy;
	HandWave::headOf(parentagent, hx, hy);
	const uint64_t now = HandWave::nowMs();
	static const bool watchWave = devenv("OPENC2E_WATCH_WAVE") != nullptr;
	if (wavedAt) {
		if (watchWave)
			fmt::print("* WAVE HOLDS unid {} t{}: attending {}, head {}\n", parentagent->getUNID(), world.tickcount, attention ? (attention.get() == (Agent*)hand ? std::string("the hand") : fmt::format("category {}", attention->category)) : std::string("nothing"),
				[&] { auto* sk = dynamic_cast<SkeletalCreature*>(parentagent); return !sk ? std::string("?") : sk->headOnHand ? std::string("on the hand") : (sk->facing() == (hand->pointerX() > hx ? 2u : 3u) ? "its own (facing the hand) " : "its own (facing away) ") + sk->headState(); }());
		// (Caitlin: "if they... walk out of range (equal to the range of
		// hearing)... If you move the hand out of range yourself")
		// (earshot as CreatureSpeech.cpp's inEarshot: 350 px across, 150 up or down)
		// (not while the hand still waves by it, going round a group)
		if ((std::fabs(parentagent->x + parentagent->getWidth() / 2.0f - hand->pointerX()) > 350 ||
			 std::fabs(parentagent->y + parentagent->getHeight() / 2.0f - hand->pointerY()) > 150) &&
			HandWave::distanceTo(hx, hy) > HandWave::range())
			endWave("out of earshot of the hand");
		return;
	}
	if (watchWave && std::hypot((float)hand->pointerX() - hx, (float)hand->pointerY() - hy) < 200)
		fmt::print("* WAVE NEAR unid {} t{} ms{}: waving {}, {:.0f} px from the waving, hand {:.0f} px from its head\n", parentagent->getUNID(), world.tickcount, now % 100000,
			HandWave::waving(), HandWave::distanceTo(hx, hy), std::hypot((float)hand->pointerX() - hx, (float)hand->pointerY() - hy));
	if (HandWave::distanceTo(hx, hy) <= HandWave::range()) {
		if (!waveSince || now - waveLast > 800)
			waveSince = now; // (a new wave: a pause of under a second keeps the old one going)
		waveLast = now;
		if (now - waveSince >= HandWave::holdMs()) {
			wavedAt = true;
			beforeHand.clear(); // (what it looked at before is not what the hand's words are about)
			if (devenv("OPENC2E_WATCH_SPEECH") || devenv("OPENC2E_WATCH_WAVE"))
				fmt::print("* WAVED AT unid {} stage {} t{}: its attention on the hand\n", parentagent->getUNID(), (int)getStage(), world.tickcount);
		}
	} else if (waveSince && now - waveLast > 800)
		waveSince = waveLast = 0;
}

// Its own ride on a lift (C2 category 27), as others see it: at setting off,
// who on that floor (within 60 px up or down) has it in sight, awake and not
// riding themselves; at being let off at least 100 px higher or lower, each
// of them learns the ride (their next mind tick: seenRides). Only a ride it
// set going itself (its attention on the lift, pushing, pulling or
// stopping it) is one to learn, as for its own learning
// (HomeostatMind::learnRide).
void oldCreature::watchRide() {
	Agent* v = parentagent->invehicle.get();
	const float cx = parentagent->x + parentagent->getWidth() / 2.0f, cy = parentagent->y + parentagent->getHeight() / 2.0f;
	if (v && !rideWatch.on) {
		rideWatch = RideWatch();
		rideWatch.on = true;
		rideWatch.x = cx, rideWatch.y = cy;
		rideWatch.decision = (v->category == 27 && attention.get() == v && decn >= 1 && decn <= 3) ? decn : -1;
		if (rideWatch.decision < 0)
			return;
		for (auto& a : world.agents) {
			auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
			auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
			if (!oc || oc == this || !oc->isAlive() || oc->isAsleep() || a->invehicle)
				continue;
			if (std::fabs(a->y + a->getHeight() / 2.0f - cy) > 60.0f || !oc->agentInSight(AgentRef(parentagent)))
				continue;
			rideWatch.watchers.push_back(a);
		}
	} else if (!v && rideWatch.on) {
		rideWatch.on = false;
		if (rideWatch.decision < 0 || std::fabs(cy - rideWatch.y) < 100.0f)
			return;
		int n = 0;
		for (auto& w : rideWatch.watchers)
			if (auto* ca = w ? dynamic_cast<CreatureAgent*>(w.get()) : nullptr)
				if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()); oc && oc->isAlive())
					oc->seenRides.push_back({rideWatch.x, rideWatch.y, cy, rideWatch.decision}), n++;
		if (n && devenv("OPENC2E_WATCH_RIDES"))
			fmt::print("* RIDE SEEN t{}: unid {} rode from {:.0f},{:.0f} to y {:.0f}; {} watched\n", world.tickcount, parentagent->getUNID(), rideWatch.x, rideWatch.y, cy, n);
		rideWatch.watchers.clear();
	}
}

// Its own swim across deep water, as others see it (owner, 2026-12-15:
// creatures learn ways across water by watching): at going in from dry land
// (walked or stepped in, not carried or dropped in), who has it in sight,
// awake, on dry land and within 150 px up or down; at climbing out onto
// land at least 150 px along from where it went in (not into a vehicle,
// nor lifted out), each of them learns the crossing (their next mind tick:
// seenSwims), as its own swims teach it (HomeostatMind::learnSwimLink).
void oldCreature::watchSwim() {
	auto* sk = dynamic_cast<SkeletalCreature*>(parentagent);
	if (!sk)
		return;
	const float cx = parentagent->x + parentagent->getWidth() / 2.0f, cy = parentagent->y + parentagent->getHeight() / 2.0f;
	if (!sk->swimming()) {
		if (swimWatch.on) {
			swimWatch.on = false;
			int n = 0;
			if (swimWatch.from && isAlive() && !parentagent->invehicle && !parentagent->carriedby && std::fabs(cx - swimWatch.fromX) >= 150.0f)
				for (auto& w : swimWatch.watchers)
					if (auto* ca = w ? dynamic_cast<CreatureAgent*>(w.get()) : nullptr)
						if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature()); oc && oc->isAlive())
							oc->seenSwims.push_back({swimWatch.fromX, swimWatch.fromY, cx, cy}), n++;
			if (n && devenv("OPENC2E_WATCH_SWIM"))
				fmt::print("* WATCH SWIM t{} unid {} SEEN crossing from {:.0f},{:.0f} to {:.0f},{:.0f}; {} watched\n", world.tickcount, parentagent->getUNID(), swimWatch.fromX, swimWatch.fromY, cx, cy, n);
			swimWatch.watchers.clear();
		}
		if (!parentagent->carriedby && !parentagent->invehicle && !parentagent->falling) {
			swimWatch.dryX = cx, swimWatch.dryY = cy;
			swimWatch.dryTick = world.tickcount;
		}
		return;
	}
	if (swimWatch.on)
		return;
	swimWatch.on = true;
	swimWatch.from = !(sk->carriedTick() && world.tickcount <= sk->carriedTick() + 50) && world.tickcount <= swimWatch.dryTick + 40;
	swimWatch.fromX = swimWatch.dryX, swimWatch.fromY = swimWatch.dryY;
	swimWatch.watchers.clear();
	if (!swimWatch.from)
		return;
	for (auto& a : world.agents) {
		auto* ca = a ? dynamic_cast<CreatureAgent*>(a.get()) : nullptr;
		auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		auto* osk = ca ? dynamic_cast<SkeletalCreature*>(a.get()) : nullptr;
		if (!oc || oc == this || !oc->isAlive() || oc->isAsleep() || a->invehicle || a->carriedby || (osk && osk->swimming()))
			continue;
		if (std::fabs(a->y + a->getHeight() / 2.0f - swimWatch.fromY) > 150.0f || !oc->agentInSight(AgentRef(parentagent)))
			continue;
		swimWatch.watchers.push_back(a);
	}
}

void oldCreature::endWave(const char* why) {
	wavedAt = false;
	waveSince = waveLast = 0;
	if (devenv("OPENC2E_WATCH_SPEECH") || devenv("OPENC2E_WATCH_WAVE"))
		fmt::print("* WAVE ENDS unid {} t{}: {}\n", parentagent ? parentagent->getUNID() : 0, world.tickcount, why);
}

// Waved at with the hand holding something: its eyes go to what the hand
// holds, not the hand (Caitlin, 2026-12-10: "if the hand is holding
// something when you grab its attention, instead of looking at you it looks
// at what you're holding"), so the hand's words name that thing. A creature
// the hand holds counts too, but not this one.
Agent* oldCreature::waveFocus() const {
	PointerAgent* hand = world.hand();
	if (!hand)
		return nullptr;
	Agent* held = hand->carrying.get();
	if (held && held != parentagent && !held->isDying() && held->category >= 0 && held->category != 1 && held->category < (int)chosenagents.size())
		return held;
	return hand;
}

int oldCreature::waveCategory() const {
	Agent* f = waveFocus();
	return f && f != (Agent*)world.hand() ? f->category : 1;
}

void oldCreature::noteNeedRemark(int need) {
	remarkNeed = need;
	remarkTick = std::max(1u, world.tickcount);
}

void oldCreature::buildMindActions() {
	mindactions.clear();
	for (int n = 0; n < 32; n++) {
		std::shared_ptr<script> s = parentagent->findScript(16 + n);
		if (!s)
			continue;
		std::string code = s->code;
		std::transform(code.begin(), code.end(), code.begin(), [](unsigned char ch) { return std::tolower(ch); });
		bool needsObject = code.find("_it_") != std::string::npos || code.find("appr") != std::string::npos || code.find("aim:") != std::string::npos;
		mindactions.push_back({n, needsObject});
	}
}

void oldCreature::seeAround(MindPerception& p, const std::vector<AgentRef>& chosenagents, bool thingsOnly) {
	float cx = parentagent->x + parentagent->getWidth() / 2.0f;
	float cy = parentagent->y + parentagent->getHeight() / 2.0f;
	const bool milkOnly = Nursing::milkOnly(this);
	auto see = [&](AgentRef a, unsigned int i) {
		float ax = a->x + a->getWidth() / 2.0f;
		float ay = a->y + a->getHeight() / 2.0f;
		// walking only moves the creature sideways, and it must touch the object
		// (APPR): reachable only if their heights overlap
		bool reachable = !(a->y + a->getHeight() < parentagent->y || a->y > parentagent->y + parentagent->getHeight() + (engine.version == 2 ? REACH_BELOW : 0.0f)); // (a little below its feet: AgentHelpers.h)
		// and nothing but open doorways between (not a wall)
		if (reachable && engine.version == 2 && world.map)
			if (float sx; std::shared_ptr<Room> here = senseRoom(parentagent, cx, cy, sx))
				if (!(reachable = walkableTo(here, (float)a->x, a->x + a->getWidth(), std::max(1, parentagent->size))) && devenv("OPENC2E_TEST_REACH"))
					fmt::print("* REACH {} {} {} at {:.0f},{:.0f} behind a wall from {:.0f},{:.0f}\n", (int)a->family, (int)a->genus, a->species, ax, ay, cx, cy);
		// C2 marks what may be activated (attr 4): the airlock's drain machine
		// (2 3 4, attr 0) is run only by its two doors, which close the sea
		// door first; a norn activating it directly drained the chamber with
		// the doors shut (owner, 2026-11-09)
		// in deep water, out of reach on foot: reachable by swimming if the
		// creature is in that water already, or it would step off into
		// water going toward it; by diving if it lies under the surface
		// (swimming, phase 4: the mind decides whether it will). Open water
		// only: what is under a ceiling is left alone.
		bool wet = false, swimReach = false, under = false;
		if (engine.version == 2 && world.map && !a->carriedby && !dynamic_cast<CreatureAgent*>(a.get())) {
			float surface;
			bool open;
			if (SkeletalCreature::deepWaterAt(ax, ay, surface, open) && open) {
				wet = true;
				under = ay > surface + 30.0f;
				if (!reachable) {
					auto* sk = dynamic_cast<SkeletalCreature*>(parentagent);
					if (sk && sk->swimming())
						swimReach = true;
					else if (float sx; std::shared_ptr<Room> here = senseRoom(parentagent, cx, cy, sx))
						swimReach = here->type != 2 && walkOffEndsInWater(*here, ax > cx, std::max(1, parentagent->size));
				}
			}
		}
		bool activatable = engine.version > 2 || (a->attr & 4);
		// another creature can always be acted on (kiss, tickle, push: the
		// world's creature-on-creature scripts), whatever its attributes
		if (dynamic_cast<CreatureAgent*>(a.get()))
			activatable = true;
		// (each field by name: a field added among them shifted the values of
		// a list given in order, 0.60.0)
		SeenAgent sa;
		sa.category = (int)i;
		sa.agent = a;
		sa.distance = std::hypot(ax - cx, ay - cy);
		sa.x = ax;
		sa.y = ay;
		sa.edible = edibleNow(a.get());
		sa.reachable = reachable;
		sa.wet = wet;
		sa.swimReach = swimReach;
		sa.under = under;
		sa.activatable = activatable;
		sa.carryable = engine.version > 2 || (a->attr & 1); // C2 attr 1: creatures may pick it up
		// Food that cannot be eaten as it is now is not offered to the mind to
		// eat (OPENC2E_EAT_UNREADY: offered as before, for comparison). It no
		// longer smelled of food, but eating was still pleasant, so creatures
		// bit our bushes' unripe fruit 100-128 times a 10-minute Full copy for
		// nothing (2026-12-02)
		static const bool eatUnready = devenv("OPENC2E_EAT_UNREADY") != nullptr, ignoreTouch = devenv("OPENC2E_IGNORE_TOUCH") != nullptr;
		if (engine.version <= 2 && !eatUnready && !dynamic_cast<CreatureAgent*>(a.get()))
			sa.eatable = !(a->c2touch >= 0 && !(a->c2touch & 64) && !ignoreTouch) && !(edibleScent(a.get()) > 0.0f && sa.edible <= 0.0f);
		// Food for the young only (the Baby's Milk bottles: foodMaxStage) is
		// not food to an older creature: it neither smells of food to them
		// nor is offered to eat (owner, 2026-12-19: milk for babies only)
		if (engine.version <= 2 && (int)getStage() > foodMaxStage(a.get())) {
			sa.edible = 0.0f;
			sa.eatable = false;
		}
		// nor is solid food to a baby whose genes cannot digest it yet but
		// live on milk (Nursing::milkOnly; 2026-12-23)
		if (engine.version == 2 && sa.edible > 0.0f && milkOnly && !foodNeedsNoDigesting(a.get())) {
			sa.edible = 0.0f;
			sa.eatable = false;
		}
		// (developer aid: OPENC2E_WATCH_EATABLE says, once per kind, why food
		// with a food scent is not offered to eat)
		if (static const bool watchEatable = devenv("OPENC2E_WATCH_EATABLE") != nullptr; watchEatable && !sa.eatable && edibleScent(a.get()) > 0.0f) {
			static std::set<std::tuple<int, int, int>> said;
			if (said.insert({(int)a->family, (int)a->genus, (int)a->species}).second) {
				auto* sp = dynamic_cast<SpritePart*>(a->part(0));
				fmt::print("* EATABLE no: {} {} {} touch {} pose {} scent {:.2f} edible now {:.2f}\n", (int)a->family, (int)a->genus, a->species, a->c2touch,
					sp ? (int)sp->getPose() : -1, edibleScent(a.get()), sa.edible);
			}
		}
		// a teaching machine: how many of its words are still new to it
		if (auto* bb = dynamic_cast<Blackboard*>(a.get()); bb && activatable && engine.version == 2) {
			int n = 0, unknown = 0;
			for (size_t w = 0; w < bb->wordCount(); w++) {
				const unsigned int id = bb->wordIdAt(w);
				if (id >= engine.wordlist.size() || bb->wordTextAt(w).empty())
					continue;
				n++;
				if (id >= vocab.size() || vocab[id] < WORD_KNOWN)
					unknown++;
			}
			sa.newWords = n > 0 ? (float)unknown / n : 0.0f;
		}
		// another creature: who it is and what this one feels about it
		if (auto* ca = dynamic_cast<CreatureAgent*>(a.get()); ca && engine.version == 2)
			if (auto* oc = dynamic_cast<oldCreature*>(ca->getCreature())) {
				sa.who = world.history->findMoniker(oc->getGenome());
				sa.genus = oc->getGenus();
				sa.female = oc->isFemale();
				sa.stage = (int)oc->getStage();
				// its Hunger drive (C2 drive 2, as the census reads it). C2 keeps
				// drives apart from the chemicals: chemical 150 is not hunger
				// there and does not move (2026-11-20: about 60% of Home's
				// creatures stuck at 248, so sharing went to the wrong friends)
				sa.hunger = oc->getDrive(2) / 255.0f;
				sa.kin = closeKin(p.self, sa.who);
				sa.ill = Disease::isIll(sa.who);
				sa.poisoned = oc->getChemical(140) > 50;
				sa.pain = oc->getDrive(0) / 255.0f;
				if (const Bond* b = Relationships::bondOf(this, sa.who)) {
					sa.affinity = b->affinity;
					sa.fear = b->fear;
					sa.familiarity = b->familiarity;
				}
			}
		// one that breathes only water (an adult MerNorn) does not see a
		// vehicle as a thing to use: a lift, a boat or the submarine takes it
		// out of the water, where it suffocates (2026-12-16; GPAS too)
		if (engine.version == 2 && dynamic_cast<Vehicle*>(a.get()) && breathesOnlyWater())
			return;
		p.visible.push_back(sa);
	};
	// the volcanic bushes' fruit is seen apart (MIND_HEALING_FRUIT): the one
	// noticed as fruit, if it is one, and else the nearest in sight
	// (OPENC2E_NO_HEALING_KIND: the fruit stays plain fruit to the mind, to compare)
	static const bool noHealingKind = devenv("OPENC2E_NO_HEALING_KIND") != nullptr;
	auto healing = [](Agent* a) {
		return !noHealingKind && engine.version == 2 && a && a->family == 2 && a->genus == 25 && a->var[2].hasInt() && a->var[2].getInt() == 2;
	};
	// rotten fruit too (MIND_ROTTEN_FRUIT), when one is what is noticed as
	// fruit; the nearest good fruit in sight is then seen as well, so a rotten
	// one lying nearer never hides it
	auto rotten = [](Agent* a) {
		return engine.version == 2 && a && a->family == 2 && a->genus == 25 && a->species == 149;
	};
	bool healingSeen = false, rottenSeen = false;
	for (unsigned int i = 0; i < chosenagents.size(); i++)
		if (chosenagents[i]) {
			bool h = mind && healing(chosenagents[i].get());
			bool r = mind && rotten(chosenagents[i].get());
			see(chosenagents[i], r ? (unsigned int)MIND_ROTTEN_FRUIT : h ? (unsigned int)MIND_HEALING_FRUIT : i);
			healingSeen = healingSeen || h;
			rottenSeen = rottenSeen || r;
		}
	if (thingsOnly)
		return;
	if (rottenSeen) {
		AgentRef best;
		float bestd = 1e18f;
		for (Agent* a : std::vector<Agent*>(world.genus25Now())) { // (a copy: the list can be rebuilt meanwhile)
			if (!a || a->family != 2 || a->genus != 25 || a->isDying() || a->carriedby || rotten(a) || healing(a) || edibleNow(a) <= 0.0f)
				continue;
			float d = std::hypot(a->x - cx, a->y - cy);
			if (d < bestd && agentInSight(AgentRef(a))) {
				bestd = d;
				best = AgentRef(a);
			}
		}
		if (best)
			see(best, 25u);
	}
	if (mind && engine.version == 2 && !healingSeen) {
		AgentRef best;
		float bestd = 1e18f;
		for (Agent* a : std::vector<Agent*>(world.genus25Now())) { // (a copy: the list can be rebuilt meanwhile)
			if (!a || a->genus != 25 || a->isDying() || !healing(a) || a->carriedby)
				continue;
			float d = std::hypot(a->x - cx, a->y - cy);
			if (d < bestd && agentInSight(AgentRef(a))) {
				bestd = d;
				best = AgentRef(a);
			}
		}
		if (best)
			see(best, (unsigned int)MIND_HEALING_FRUIT);
	}
	// C2: every other creature in sight too, not only the one noticed for
	// its kind, so the mind can tell individuals apart
	if (engine.version == 2 && mind)
		for (Agent* a : std::vector<Agent*>(world.creaturesNow())) { // (a copy: the list can be rebuilt meanwhile)
			if (!a || a->family != 4 || a == parentagent || a->isDying() || a->category < 0 || a->category >= (int)chosenagents.size())
				continue;
			auto* ca = dynamic_cast<CreatureAgent*>(a);
			if (!ca || !ca->getCreature() || !ca->getCreature()->isAlive() || chosenagents[a->category] == AgentRef(a))
				continue;
			if (agentInSight(AgentRef(a)))
				see(AgentRef(a), (unsigned int)a->category);
		}
}

bool oldCreature::seeOne(Agent* a, SeenAgent& s) {
	if (!a || a->category < 0 || a->category >= (int)chosenagents.size() || !agentInSight(AgentRef(a)))
		return false;
	std::vector<AgentRef> one(chosenagents.size());
	one[a->category] = AgentRef(a);
	MindPerception p;
	p.self = world.history->findMoniker(getGenome());
	seeAround(p, one, true);
	if (p.visible.empty())
		return false;
	s = p.visible[0];
	return true;
}

// Will it look about on the next tick (tickMind)?
bool oldCreature::looksNextTick() {
	return engine.version == 2 && mind && mindborn && isAlive() && !unconscious && !wavedAt && !lookAt && ticks % 4 == 0 && !chosenagents.empty();
}

void oldCreature::lookInto(Look& l) {
	l.attention = attention;
	l.acting = !parentagent->vmStopped();
	l.chosen = chosenagents;
	chooseAgentsInto(l.chosen, l.sight);
	MindPerception p;
	p.self = world.history->findMoniker(getGenome());
	seeAround(p, l.chosen);
	l.visible = std::move(p.visible);
	l.nearby = whoIsNear();
}

// The look made ahead for this tick, if there is one and nothing has happened
// since that it would not know of: its attention on another thing, a wave, a
// call to look at something, or the end of what it was doing. What has died or
// gone meanwhile is left out.
bool oldCreature::useLook() {
	const bool good = look.ready && look.tick == world.tickcount && look.attention == attention && !wavedAt && !lookAt && look.chosen.size() == chosenagents.size();
	look.ready = false;
	if (!good)
		return false;
	// Its action ended after it looked, and it chooses its next on this tick,
	// or food near it has been made, moved, or taken: it looks again. By the
	// look made ahead alone it went off as the food it had asked a vendor for
	// dropped, or after what another had just eaten: a sixth fewer meals.
	static long uses = 0, agains = 0;
	uses++;
	if ((look.acting && parentagent->vmStopped()) || LookAhead::foodChangedNear(parentagent)) {
		agains++;
		return false;
	}
	if (static const bool count = devenv("OPENC2E_WATCH_LOOK_AGE") != nullptr; count && uses % 10000 == 0)
		fmt::print("* LOOK AGE: {} looks made ahead, {} made again\n", uses, agains);
	auto gone = [](const AgentRef& a) {
		Agent* it = a.get();
		return !it || it->isDying() || it->invisible();
	};
	for (size_t i = 0; i < look.chosen.size(); i++)
		if (look.chosen[i] && (gone(look.chosen[i]) || look.chosen[i]->category != (int)i))
			look.chosen[i].clear();
	look.visible.erase(std::remove_if(look.visible.begin(), look.visible.end(), [&](const SeenAgent& s) { return gone(s.agent); }), look.visible.end());
	// developer aid: OPENC2E_LOOK_AGAIN makes the look again now, by the same
	// way (to tell what comes of a look's age from what comes of the way)
	if (static const bool again = devenv("OPENC2E_LOOK_AGAIN") != nullptr; again) {
		const float sight = Weather::sightFactor(parentagent);
		look.sight = sight;
		lookInto(look);
	}
	// developer aid: OPENC2E_WATCH_LOOK_AGE prints how the looks made ahead
	// differ from ones made now, a line for each kind of difference
	if (static const bool watch = devenv("OPENC2E_WATCH_LOOK_AGE") != nullptr; watch) {
		static std::map<std::string, long> tally;
		static long looks = 0;
		Look now;
		now.sight = Weather::sightFactor(parentagent);
		lookInto(now);
		looks++;
		for (size_t i = 0; i < now.chosen.size(); i++)
			if (now.chosen[i].get() != look.chosen[i].get())
				tally[fmt::format("chosen {} {}", i, !look.chosen[i] ? "new" : !now.chosen[i] ? "lost" : "other")]++;
		for (auto& n : now.visible) {
			auto o = std::find_if(look.visible.begin(), look.visible.end(), [&](const SeenAgent& s) { return s.agent.get() == n.agent.get(); });
			if (o == look.visible.end()) {
				tally[fmt::format("not seen then {}{}", n.who.empty() ? n.category : 100, n.edible > 0.0f ? " food" : "")]++;
				continue;
			}
			auto note = [&](const char* what, bool differs) {
				if (differs)
					tally[fmt::format("{} {}", what, n.who.empty() ? n.category : 100)]++;
			};
			note("category", n.category != o->category);
			note("reachable now", n.reachable && !o->reachable);
			note("reachable then", !n.reachable && o->reachable);
			note("edible", n.edible != o->edible);
			note("eatable", n.eatable != o->eatable);
			note("carryable", n.carryable != o->carryable);
			note("activatable", n.activatable != o->activatable);
			note("swimReach", n.swimReach != o->swimReach);
			note("distance > 10", std::fabs(n.distance - o->distance) > 10.0f);
			if (n.edible > 0.0f && n.distance != o->distance)
				tally["food: distance"]++;
			if (n.edible > 0.0f)
				tally["(food seen)"]++;
		}
		for (auto& o : look.visible)
			if (std::none_of(now.visible.begin(), now.visible.end(), [&](const SeenAgent& s) { return s.agent.get() == o.agent.get(); }))
				tally[fmt::format("not seen now {}{}", o.who.empty() ? o.category : 100, o.edible > 0.0f ? " food" : "")]++;
		if (now.nearby.mate != look.nearby.mate)
			tally["mate in sight"]++;
		if (now.visible.size() == look.visible.size())
			for (size_t i = 0; i < now.visible.size(); i++)
				if (now.visible[i].agent.get() != look.visible[i].agent.get()) {
					tally["order"]++;
					break;
				}
		if (looks % 20000 == 0) {
			std::vector<std::pair<long, std::string>> most;
			for (auto& [what, n] : tally)
				most.push_back({n, what});
			std::sort(most.rbegin(), most.rend());
			fmt::print("* LOOK AGE: {} looks\n", looks);
			for (size_t i = 0; i < most.size() && i < 40; i++)
				fmt::print("*   LOOK AGE {} {}\n", most[i].first, most[i].second);
		}
	}
	chosenagents.swap(look.chosen);
	look.used = true;
	look.nearReady = true;
	look.nearTick = world.tickcount;
	return true;
}

MindPerception oldCreature::buildPerception() {
	MindPerception p;
	p.creatureId = parentagent->getUNID();
	if (engine.version == 2)
		p.self = world.history->findMoniker(getGenome());
	p.temperament = temperament.z;
	static const bool noMindGenes = devenv("OPENC2E_NO_MIND_GENES") != nullptr; // (to compare: every mind gene average)
	if (!noMindGenes)
		std::copy_n(mindGenes.z.begin(), p.mindGenes.size(), p.mindGenes.begin()); // (the mind's eight: swimming is the body's, Swimming.cpp)
	// fearless (Lightning.h): slow to learn from pain and danger, so they
	// walk into water, fights and grendels (owner, 2026-12-13)
	if (Lightning::fearless(parentagent))
		p.mindGenes[MG_DANGER] = std::min(p.mindGenes[MG_DANGER], -2.5f);
	p.season = (int)world.season;
	p.timeOfDay = (int)world.timeofday;
	p.seasonalStrength = SeasonalRhythm::strength(Pheromones::seasonalZ(parentagent, seasonalZ)); // (its rules may set it: a recipe)
	p.tick = ticks / 4;
	p.stage = stage;
	p.asleep = asleep;
	p.dozing = parentagent->getLastScript() == 69 && !parentagent->vmStopped();
	p.dreaming = dreaming;
	p.electrophile = Lightning::electrophile(parentagent);
	p.plantEater = Lightning::plantEater(parentagent);
	p.brainDaze = BrainOrgan::daze(this);
	// dazed by lightning: learns slowly and chooses less surely (owner,
	// 2026-12-13), and loses their way (the brain's symptoms, below)
	const bool struckDazed = Lightning::dazed(parentagent);
	if (struckDazed)
		p.brainDaze = std::max(p.brainDaze, 0.5f);
	p.wordHearings = machineWordHearings;
	p.wordHearingsCategory = machineWordCategory;
	machineWordHearings = 0;
	p.brainLearning = BrainOrgan::learning(this);
	p.stressLearning = BrainOrgan::stressLearning(this);
	p.brainSymptoms = BrainOrgan::symptoms(this);
	if (struckDazed)
		p.brainSymptoms = std::max(p.brainSymptoms, 0.35f);
	p.brainFearScale = BrainOrgan::fearScale(this);
	p.female = female;
	p.genus = (int)genus;
	p.machineMinder = Nature::way(this, Nature::MACHINE_MINDER);
	static const bool noSides = devenv("OPENC2E_NO_SIDES") != nullptr; // (to compare)
	p.companySense = noSides ? 0.0f : Nature::way(this, Nature::COMPANY_SENSE);
	// (the superstitious make half as much again of a sign)
	p.signSense = Nature::way(this, Nature::SIGN_SENSE) * (1.0f + 0.5f * std::min(1.0f, Quirks::strength(this, Quirks::SUPERSTITIOUS)));
	p.sky = {Weather::rainingNow(), Weather::stormNow(), Weather::spell() == Weather::HEATWAVE && Weather::on() ? Weather::mixNow() : 0.0f, Weather::spell() == Weather::SNOW && Weather::on() ? Weather::mixNow() : 0.0f};
	p.skySeen = Weather::knowsSky(parentagent);
	p.unwell = engine.version == 2 && Disease::isIll(p.self);
	if (PointerAgent* hand = engine.version == 2 && !world.handInvisible ? world.hand() : nullptr; hand && hand->carrying.get() != parentagent)
		p.handHere = std::fabs(hand->pointerX() - (parentagent->x + parentagent->getWidth() / 2.0f)) < 300.0f && std::fabs(hand->pointerY() - (parentagent->y + parentagent->getHeight() / 2.0f)) < 200.0f;
	p.breedsWith = Interbreeding::partners((int)genus);
	unsigned int ndrives = (engine.version == 1) ? 16 : 17;
	for (unsigned int i = 0; i < ndrives; i++)
		p.drives[i] = getDrive(i);
	// weatherproof (Lightning.h): the body still feels the cold and heat
	// (and is harmed by bitter cold and fierce heat), but the mind is not told
	if (engine.version == 2 && Lightning::weatherproof(parentagent))
		p.drives[3] = p.drives[4] = 0;
	p.chemicals = chemicals;

	float cx = parentagent->x + parentagent->getWidth() / 2.0f;
	float cy = parentagent->y + parentagent->getHeight() / 2.0f;
	const bool milkOnly = Nursing::milkOnly(this);
	if (look.used) {
		look.used = false;
		p.visible = std::move(look.visible);
		look.visible.clear();
	} else
		seeAround(p, chosenagents);
	// who keeps company with whom (SeenAgent::friends)
	if (engine.version == 2 && Relationships::groupsOn())
		for (auto& s : p.visible) {
			auto* ca = s.who.empty() ? nullptr : dynamic_cast<CreatureAgent*>(s.agent.get());
			auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
			if (!oc)
				continue;
			for (auto& o : p.visible)
				if (!o.who.empty() && o.who != s.who && std::hypot(o.x - s.x, o.y - s.y) < 250.0f)
					if (const Bond* b = Relationships::bondOf(oc, o.who); b && b->affinity >= 0.25f)
						s.friends.push_back(o.who);
			if (const Bond* b = Relationships::bondOf(oc, p.self); b && b->affinity >= 0.25f && s.distance < 250.0f)
				s.friends.push_back(p.self);
		}

	p.stimuli = pendingstimuli;
	p.wordPraise = pendingPraise;
	// the hand's pats and slaps (C2's stimuli 1 and 3, by the creatures' own
	// scripts: "doif from eq pntr stm# writ targ 1"). It no longer looks
	// round at the hand (a playtester, 2026-12-05: a touch is praise or
	// blame for what it is doing, and turning it round got in the way; it
	// looks at the hand when told to: CreatureSpeech.cpp answerHand)
	for (auto& s : pendingstimuli)
		if (engine.version == 2 && s.numbered && (s.id == 1 || s.id == 3)) {
			(s.id == 1 ? p.handPat : p.handSlap) = true;
			Achievements::note(s.id == 1 ? "good_norn" : "firm_but_fair", world.history->findMoniker(getGenome()));
			// (developer aid: OPENC2E_WATCH_TOUCH prints each)
			if (static const bool watchTouch = devenv("OPENC2E_WATCH_TOUCH") != nullptr; watchTouch)
				fmt::print("* TOUCH unid {} t{}: {}\n", parentagent->getUNID(), world.tickcount, s.id == 1 ? "pat" : "slap");
			// (care, or a blow: BrainOrgan.h)
			if (s.id == 1)
				BrainOrgan::touched(this, 1.0f);
			else
				BrainOrgan::slapped(this);
			if (s.id == 3)
				Lightning::slapped(parentagent); // (Frankenstein's creature, spurned)
			// (for its dreams; and a tickle in its sleep eases a nightmare)
			Dreams::noteHand(this, s.id == 1);
			Relationships::handTouched(this, s.id == 1, s.feltChem, s.feltAmount);
			if (s.id == 1)
				Dreams::soothe(this);
			touchedTick = std::max(1u, world.tickcount);
		}
	if (spoken.tick != 0 && world.tickcount >= spoken.tick && world.tickcount - spoken.tick < 400) {
		p.heardVerb = spoken.verb;
		p.heardNoun = spoken.noun;
		p.heardNamed = spoken.named;
		// a baby half way to a word for the hand imprints on it, for life
		if (!imprintedOnHand && getStage() == 0 && handWordLearned(this) >= 0.5f) {
			imprintedOnHand = true;
			if (devenv("OPENC2E_WATCH_SPEECH"))
				fmt::print("* IMPRINTED on the hand: unid {}\n", parentagent ? parentagent->getUNID() : 0);
		}
		// (or imprinted on the hand by the Cryolab's Imprinting: phase 5)
		p.imprinted = imprintedOnHand || Experiments::imprintOf(world.history->findMoniker(getGenome())) == "hand";
		p.heardAge = (int)(world.tickcount - spoken.tick) / 4;
		p.answeredNeed = spoken.answers;
	}
	// (a "look", or a thing held while watched, lasts longer: HomeostatMind's
	// lookTicks, 30 mind ticks of 4)
	// (and told to look at the hand itself, the same: until 2026-12-09 only
	// a thing was held)
	const bool held = lookAt || lookAtHandCalled;
	if (calledTick != 0 && world.tickcount >= calledTick && world.tickcount - calledTick < (held ? 130u : 100u)) {
		p.calledCategory = calledCategory;
		p.calledAge = (int)(world.tickcount - calledTick) / 4;
		p.calledToLook = held;
	}
	p.seenRides.swap(seenRides);
	seenRides.clear();
	p.seenSwims.swap(seenSwims);
	seenSwims.clear();
	if (wavedAt) {
		p.attentionOnHand = true;
		p.heldCategory = waveCategory();
		p.calledCategory = p.heldCategory, p.calledAge = 0, p.calledToLook = true;
	}
	p.actions = &mindactions;
	p.actionFinished = parentagent->vmStopped();
	p.currentAttention = attn;
	p.currentDecision = decn;
	p.x = cx;
	p.y = cy;
	if (world.map)
		if (MetaRoom* m = world.map->wrappingMetaRoomNear(cx, cy))
			p.wrapWidth = (float)m->width();
	p.riding = (bool)parentagent->invehicle;
	p.groups = Relationships::groupsOn();
	p.openKinds = Nature::way(this, Nature::OPEN_KINDS);
	if (joinAgainst && world.worldtickcount < joinUntil) {
		p.joinAgainst = joinAgainst;
		p.joinWith = joinWith;
	}
	if (defendFrom && world.worldtickcount < defendUntil) {
		p.defendFrom = defendFrom;
		p.defendFor = defendFor;
		p.defendWeight = defendWeight;
	}
	if (auto* sc = dynamic_cast<SkeletalCreature*>(parentagent); sc && sc->lastFall.tick && sc->lastFall.tick != fallSeenTick) {
		fallSeenTick = sc->lastFall.tick;
		p.fellHeight = sc->lastFall.height;
		p.fellHurt = sc->lastFall.hurt;
		Dreams::noteFall(this, sc->lastFall.hurt);
		p.fellFromX = sc->lastFall.fromX;
		p.fellFromY = sc->lastFall.fromY;
	}
	if (auto* sc = dynamic_cast<SkeletalCreature*>(parentagent)) {
		p.walledCount = sc->wallBumps();
		p.walledDir = sc->wallBumpDir();
		p.scriptMoved = sc->scriptMoveTick() > 0 && world.tickcount <= sc->scriptMoveTick() + 5;
	}
	p.carried = (bool)parentagent->carriedby || HandHolding::isLed(parentagent) || Dancing::isDancing(parentagent); // (or led by the hand: it goes where it is taken; or dancing)
	if (parentagent->carrying)
		p.carryingCategory = parentagent->carrying->category;
	if (world.map)
		p.inRoom = (bool)world.map->roomAt(cx, cy);
	if (engine.version == 2 && world.map) {
		float sx = cx;
		std::shared_ptr<Room> here = senseRoom(parentagent, cx, cy, sx);
		if (here) {
			// which side a neighbouring room is on (across the seam the short
			// way round: Albia's east and west edges join)
			const float w = wrapWidth();
			const float hc = (here->x_left + here->x_right) / 2.0f;
			auto westOf = [&](const Room& n) { return n.x_right + seamShift(n, hc, w) <= here->x_left + 2; };
			auto eastOf = [&](const Room& n) { return n.x_left + seamShift(n, hc, w) + 2 >= here->x_right; };
			p.scentHere = here->foodscent;
			// sense of place: this room, its metaroom and its neighbours
			p.room = (int)here->id;
			if (MetaRoom* mr = world.map->metaRoomAt((unsigned int)std::max(0.0f, cx), (unsigned int)std::max(0.0f, cy)))
				p.metaroom = (int)mr->id;
			p.roomX = (here->x_left + here->x_right) / 2.0f;
			p.roomFloor = (float)std::max(here->y_left_floor, here->y_right_floor);
			{
				const int fitNear = std::max(1, parentagent->size);
				unsigned int hFloor = std::max(here->y_left_floor, here->y_right_floor);
				unsigned int hCeiling = std::min(here->y_left_ceiling, here->y_right_ceiling);
				for (auto& [n, door] : here->getDoors()) {
					if (door.perm < fitNear)
						continue;
					MindPerception::RoomNear rn;
					rn.id = (int)n->id;
					rn.x = (n->x_left + n->x_right) / 2.0f + seamShift(*n, hc, w);
					rn.floor = (float)std::max(n->y_left_floor, n->y_right_floor);
					rn.water = n->type == 2;
					if (westOf(*n))
						rn.side = 10;
					else if (eastOf(*n))
						rn.side = 11;
					else if (std::max(n->y_left_floor, n->y_right_floor) <= hCeiling + 2)
						rn.side = -1;
					else if (std::min(n->y_left_ceiling, n->y_right_ceiling) + 2 >= hFloor)
						rn.side = 1;
					else
						continue;
					p.roomsNear.push_back(rn);
				}
			}
			// only doorways the creature fits through count for its senses of
			// direction (smell spreads through narrower gaps, but following it
			// there walked creatures into walls: the middle lift's lower stop
			// smells strongly of food to the west through a gap no norn passes)
			const int fit = std::max(1, parentagent->size);
			unsigned int floor = std::max(here->y_left_floor, here->y_right_floor);
			unsigned int ceiling = std::min(here->y_left_ceiling, here->y_right_ceiling);
			for (auto& [n, door] : here->getDoors()) {
				if (door.perm < fit)
					continue;
				float* side;
				if (westOf(*n))
					side = &p.scentWest;
				else if (eastOf(*n))
					side = &p.scentEast;
				else if (std::max(n->y_left_floor, n->y_right_floor) <= ceiling + 2)
					side = &p.scentUp;
				else if (std::min(n->y_left_ceiling, n->y_right_ceiling) + 2 >= floor)
					side = &p.scentDown;
				else
					continue;
				*side = std::max(*side, n->foodscent);
			}
			// To a baby that lives on milk alone (Nursing::milkOnly) no other
			// food smells of food.
			if (milkOnly)
				p.scentHere = p.scentWest = p.scentEast = p.scentUp = p.scentDown = 0.0f;
			// One with the Milk-seeking gene (Nursing::seeksMilk; every Kai
			// norn) smells the nearest milk, over any other food: its nurser
			// with milk ready, a bottle, or a Baby's Milk vendor (2 8 480),
			// which drops one for it (additions/milk-vendor.cos) but counts as
			// 300 px farther off than it is.
			if (Nursing::seeksMilk(this)) {
				Agent* best = nullptr;
				float bestd = 1e9f;
				if (Nursing::ForBaby fb; Nursing::forBaby(world.history->findMoniker(getGenome()), fb) && fb.feeds && fb.milk > 0 && fb.agent)
					if (const float d = std::hypot(fb.agent->x - parentagent->x, fb.agent->y - parentagent->y); d < Nursing::MILK_REACH)
						bestd = d, best = fb.agent.get();
				for (auto& a : world.agents) {
					if (!a || a->isDying() || a->family != 2 || a->carriedby)
						continue;
					const bool vendor = a->genus == 8 && a->species == 480;
					if (!vendor && !(a->genus == 6 && foodNeedsNoDigesting(a.get()) && edibleNow(a.get()) > 0.0f))
						continue;
					const float d = std::hypot(a->x - parentagent->x, a->y - parentagent->y);
					if (d < Nursing::MILK_REACH && d + (vendor ? 300.0f : 0.0f) < bestd)
						bestd = d + (vendor ? 300.0f : 0.0f), best = a.get();
				}
				if (best) {
					const float dx = best->x + best->getWidth() / 2.0f - (parentagent->x + parentagent->getWidth() / 2.0f);
					const float dy = best->y + best->getHeight() - (parentagent->y + parentagent->getHeight());
					if (std::fabs(dy) > 150.0f)
						*(dy < 0 ? &p.scentUp : &p.scentDown) = 1.0f;
					else if (std::fabs(dx) > 40.0f)
						*(dx < 0 ? &p.scentWest : &p.scentEast) = 1.0f;
					else
						p.scentHere = 1.0f;
				}
			}
			// a food-finder (a power from lightning: Lightning.h) smells the
			// nearest food anywhere in sight of the map, whichever way it is
			if (!milkOnly && Lightning::foodFinder(parentagent)) {
				Agent* best = nullptr;
				float bestd = 1e9f;
				for (auto& a : world.agents) {
					if (!a || a->isDying() || a->family != 2 || a->carriedby || edibleNow(a.get()) <= 0.0f)
						continue;
					float d = std::hypot(a->x - parentagent->x, a->y - parentagent->y);
					if (d < bestd && d > 40.0f)
						bestd = d, best = a.get();
				}
				if (best) {
					float dx = best->x - parentagent->x, dy = best->y - parentagent->y;
					if (std::fabs(dy) > 150.0f)
						*(dy < 0 ? &p.scentUp : &p.scentDown) = 1.0f;
					else
						*(dx < 0 ? &p.scentWest : &p.scentEast) = 1.0f;
				}
			}
			// urges from smelled scents, with the same senses of direction
			for (auto& u : Pheromones::urgesFor(parentagent, this)) {
				MindPerception::ScentUrge su;
				su.scent = Pheromones::channelName(u.channel);
				su.avoid = u.avoid;
				su.drive = u.drive;
				su.weight = u.weight;
				su.tend = u.tend;
				su.bring = u.bring;
				su.dropAt = u.dropAt;
				su.anyKind = u.anyKind;
				su.tendHurt = u.anyKind || u.heal;
				// (phase 5) serving the scent's giver, standing up for it, and
				// going after one marked with the scent
				auto monikerOfAgent = [](Agent* a) {
					auto* ca = dynamic_cast<CreatureAgent*>(a);
					return ca && ca->getCreature() ? world.history->findMoniker(ca->getCreature()->getGenome()) : std::string();
				};
				auto standUp = [&](Agent* foe, const std::string& forWhom, float weight, const char* why) {
					if (!foe || foe == parentagent || foe->family != 4 || foe->isDying())
						return;
					if (!agentInSight(AgentRef(foe)))
						return;
					const bool fresh = defendFrom != AgentRef(foe) || world.worldtickcount >= defendUntil;
					defendFrom = AgentRef(foe);
					defendUntil = world.worldtickcount + 200;
					defendFor = forWhom;
					defendWeight = std::max(0.1f, weight);
					p.defendFrom = defendFrom;
					p.defendFor = defendFor;
					p.defendWeight = defendWeight;
					static const bool watchTend = devenv("OPENC2E_WATCH_TEND") != nullptr;
					if (watchTend && fresh)
						fmt::print("* {} t{}: {} goes for {} ({})\n", why, world.tickcount, world.history->findMoniker(getGenome()), monikerOfAgent(foe), forWhom);
				};
				if (u.serve) {
					su.serving = true;
					su.serve = u.master ? monikerOfAgent(u.master) : std::string();
					su.serveFollow = u.serveFollow;
					su.serveBring = u.serveBring;
					if (u.serveGuard && u.master)
						standUp(Pheromones::hurtBy(u.master, 50), su.serve, u.weight, "GUARD");
					// (an angry queen's drones clear the others from around her)
					if (u.serveGuard && u.master && HiveQueen::any())
						standUp(HiveQueen::intruder(parentagent, u.master), su.serve, u.weight, "FOR THE QUEEN");
				}
				if (u.defend)
					for (Agent* m : u.marked)
						if (m->family == 4 && agentInSight(AgentRef(m))) {
							standUp(m, "the young", u.weight, "DEFEND MARKED");
							break;
						}
				// (its own trail: its signature scent, where it has been lately)
				const std::string selfMon = u.ownTrail ? world.history->findMoniker(getGenome()) : std::string();
				if (u.ownTrail)
					su.scent = "own-trail";
				auto level = [&](const Room& r) {
					if (u.ownTrail)
						return Pheromones::signatureIn(r, selfMon);
					return u.channel >= 0 && (size_t)u.channel < r.scent.size() ? r.scent[u.channel] : 0.0f;
				};
				su.here = level(*here);
				for (auto& [n, door] : here->getDoors()) {
					if (door.perm < fit)
						continue;
					float* side;
					if (westOf(*n))
						side = &su.west;
					else if (eastOf(*n))
						side = &su.east;
					else if (std::max(n->y_left_floor, n->y_right_floor) <= ceiling + 2)
						side = &su.up;
					else if (std::min(n->y_left_ceiling, n->y_right_ceiling) + 2 >= floor)
						side = &su.down;
					else
						continue;
					*side = std::max(*side, level(*n));
				}
				p.scentUrges.push_back(su);
			}
			// Frankenstein's creature knows it is not alone: a pull toward the
			// nearest of its kind, which loneliness follows (owner, 2026-11-26;
			// Lightning.h)
			if (float kx = 0, ky = 0; Lightning::kindredDirection(parentagent, kx, ky)) {
				MindPerception::ScentUrge su;
				su.scent = "kindred";
				su.drive = 7; // Lonely
				su.weight = 1.0f;
				su.here = 0.2f;
				if (std::fabs(ky) > 150.0f)
					(ky < 0 ? su.up : su.down) = 1.0f;
				else
					(kx < 0 ? su.west : su.east) = 1.0f;
				p.scentUrges.push_back(su);
			}
			// the own scents of the creatures the mind longs for
			if (CreatureMind* m = getMind())
				for (auto& who : m->wantedSignatures()) {
					MindPerception::SignatureSense ss;
					ss.who = who;
					ss.here = Pheromones::signatureIn(*here, who);
					for (auto& [n, door] : here->getDoors()) {
						if (door.perm < fit)
							continue;
						float* side;
						if (westOf(*n))
							side = &ss.west;
						else if (eastOf(*n))
							side = &ss.east;
						else if (std::max(n->y_left_floor, n->y_right_floor) <= ceiling + 2)
							side = &ss.up;
						else if (std::min(n->y_left_ceiling, n->y_right_ceiling) + 2 >= floor)
							side = &ss.down;
						else
							continue;
						*side = std::max(*side, Pheromones::signatureIn(*n, who));
					}
					p.signatures.push_back(ss);
				}
			// imprinting (phase 5, the "imprint" rule): whom it imprinted on
			// is the first it sees once the rule holds and it is awake, out
			// of every vehicle and hand; then it keeps near that one
			{
				int imprintOn = 0;
				if (float w = Pheromones::imprintFor(parentagent, this, &imprintOn); w > 0) {
					const std::string self = world.history->findMoniker(getGenome());
					std::string on = Experiments::imprintOf(self);
					PointerAgent* hand = world.hand();
					auto handSeen = [&](float& hx, float& hy) {
						if (!hand || world.handInvisible || hand->carrying.get() == parentagent)
							return false;
						hx = (float)hand->pointerX();
						hy = (float)hand->pointerY();
						return std::fabs(hx - cx) < 400.0f && std::fabs(hy - cy) < 200.0f;
					};
					if (on.empty() && !self.empty() && isAlive() && !isAsleep() && !unconscious && !parentagent->carriedby && !parentagent->invehicle) {
						const SeenAgent* first = nullptr;
						if (imprintOn != 2)
							for (auto& s : p.visible)
								if (!s.who.empty() && s.who != self && (!first || s.distance < first->distance))
									first = &s;
						float hx = 0, hy = 0;
						bool hand1 = imprintOn != 1 && handSeen(hx, hy);
						float handDist = hand1 ? std::hypot(hx - cx, hy - cy) : 1e9f;
						if (hand1 && (!first || handDist < first->distance))
							on = "hand";
						else if (first)
							on = first->who;
						if (!on.empty()) {
							Experiments::setImprint(self, on);
							if (on != "hand") {
								Bond& b = bonds[on];
								b.affinity = std::max(b.affinity, w);
								b.familiarity = std::max(b.familiarity, 0.5f);
								b.friend_ = true;
							}
						}
					}
					if (!on.empty()) {
						p.companion.who = on;
						p.companion.weight = w;
						if (on == "hand") {
							float hx = 0, hy = 0;
							p.companion.seen = handSeen(hx, hy);
							p.companion.x = hx, p.companion.y = hy;
						} else {
							for (auto& s : p.visible)
								if (s.who == on) {
									p.companion.seen = true;
									p.companion.x = s.x, p.companion.y = s.y;
								}
							// its own scent, to follow when it is out of sight
							MindPerception::SignatureSense ss;
							ss.who = on;
							ss.here = Pheromones::signatureIn(*here, on);
							for (auto& [n, door] : here->getDoors()) {
								if (door.perm < fit)
									continue;
								float* side;
								if (westOf(*n))
									side = &ss.west;
								else if (eastOf(*n))
									side = &ss.east;
								else if (std::max(n->y_left_floor, n->y_right_floor) <= ceiling + 2)
									side = &ss.up;
								else if (std::min(n->y_left_ceiling, n->y_right_ceiling) + 2 >= floor)
									side = &ss.down;
								else
									continue;
								*side = std::max(*side, Pheromones::signatureIn(*n, on));
							}
							p.signatures.push_back(ss);
						}
					}
				}
			}
			// one creature's own scent, here and to each side (to follow them by)
			auto smellOut = [&](const std::string& who) {
				MindPerception::SignatureSense ss;
				ss.who = who;
				ss.here = Pheromones::signatureIn(*here, who);
				for (auto& [n, door] : here->getDoors()) {
					if (door.perm < fit)
						continue;
					float* side;
					if (westOf(*n))
						side = &ss.west;
					else if (eastOf(*n))
						side = &ss.east;
					else if (std::max(n->y_left_floor, n->y_right_floor) <= ceiling + 2)
						side = &ss.up;
					else if (std::min(n->y_left_ceiling, n->y_right_ceiling) + 2 >= floor)
						side = &ss.down;
					else
						continue;
					*side = std::max(*side, Pheromones::signatureIn(*n, who));
				}
				p.signatures.push_back(ss);
			};
			// a genome's own drive that keeps it near its young (KinSenses.h;
			// the Kai Norns' broodiness), unless it is imprinted on someone:
			// kept as an imprint is
			if (p.companion.who.empty() && !driveBonds.empty() && isAlive() && !isAsleep() && !unconscious && !parentagent->carriedby && !parentagent->invehicle) {
				MindPerception::Companion young;
				if (keepNearYoung(young.who, young.x, young.y, young.seen, young.weight)) {
					young.need = young.weight;
					p.companion = young;
					// a broody parent close beside their young (Close Beside)
					if (young.seen && std::hypot(young.x - (parentagent->x + parentagent->getWidth() / 2.0f), young.y - (parentagent->y + parentagent->getHeight() / 2.0f)) < 200.0f)
						Achievements::note("brood_watch", world.history->findMoniker(getGenome()));
					if (!young.seen) {
						smellOut(young.who);
					}
				}
			}
			// nursing (Nursing.h): a baby's nurser, a nurser's baby nursing
			// now, and a wet-nurse father's hungry motherless baby close by
			if (engine.version == 2 && isAlive() && !p.self.empty()) {
				auto where = [&](const std::string& who, bool& seen, float& x, float& y) {
					for (auto& s : p.visible)
						if (s.who == who) {
							seen = true;
							x = s.x, y = s.y;
						}
				};
				Nursing::ForBaby fb;
				if ((int)getStage() == 0 && Nursing::forBaby(p.self, fb)) {
					p.nurse.who = fb.who;
					p.nurse.agent = fb.agent;
					p.nurse.feeds = fb.feeds;
					p.nurse.contact = fb.contact;
					p.nurse.nursing = fb.nursing;
					p.nurse.mother = fb.mother;
					p.nurse.milk = fb.milk;
					where(fb.who, p.nurse.seen, p.nurse.x, p.nurse.y);
					// (out of sight: a baby with the Milk-seeking gene heads for
					// them all the same; their own scent, by which any other
					// looks for them, is too faint to follow from far off, and
					// one stood about 1,100 px from its father, 2026-12-30)
					if (Agent* na = fb.agent.get(); na && !p.nurse.seen && fb.feeds && Nursing::seeksMilk(this) &&
													std::hypot(na->x - parentagent->x, na->y - parentagent->y) < Nursing::MILK_REACH) {
						p.nurse.sensed = true;
						p.nurse.x = na->x + na->getWidth() / 2.0f;
						p.nurse.y = na->y + na->getHeight();
					} else if (!p.nurse.seen && fb.feeds)
						smellOut(fb.who);
				}
				if (Nursing::nursingNow(p.self, p.nursingBaby.who, p.nursingBaby.agent))
					where(p.nursingBaby.who, p.nursingBaby.seen, p.nursingBaby.x, p.nursingBaby.y);
				if (Nursing::hungryOrphanNear(p.self, p.orphan.who, p.orphan.agent, p.orphan.hunger))
					where(p.orphan.who, p.orphan.seen, p.orphan.x, p.orphan.y);
			}
			// water ahead on either side (to stay out of seas when walking)
			for (auto& [n, door] : here->getDoors()) {
				if (door.perm < fit || !n->deepWater())
					continue;
				if (westOf(*n))
					p.waterWest = true;
				else if (eastOf(*n))
					p.waterEast = true;
			}
			// drops ahead: stepping through a side where the floor beyond is
			// much lower is a fall (off a dock or a ledge); a step, small or
			// large, that ends in water counts as water ahead (the east dock
			// ends 24 px above a "floor" that is the sea's surface, open to the
			// water below: a norn following a smell walked off it and sank;
			// owner, 2026-11-12)
			for (auto& [n, door] : here->getDoors()) {
				if (door.perm < fit || n->type == 2)
					continue;
				bool west = westOf(*n), east = eastOf(*n);
				if (!west && !east)
					continue;
				float bx = west ? (float)here->x_left : (float)here->x_right;
				// the room a step that way goes into, as the foot takes it
				// (SkeletalCreature::snapDownFoot): of the rooms on that side,
				// the one whose floor is nearest the floor here, none far above.
				// The desert lift's shaft (room 12, its walk-over floor at y
				// 573-598) borders rooms below that line too (15 to the west,
				// 14 to the east), reached only by falling down the shaft; their
				// floors read as ~300 px drops both ways, so starving norns there
				// were offered no walk to food (2026-11-19). A real drop beyond
				// the side is still followed down from the room stepped into.
				{
					float herefloor = here->floorYatX(bx);
					float mine = std::fabs(n->floorYatX(bx - seamShift(*n, hc, w) + (west ? -2.0f : 2.0f)) - herefloor);
					bool nearer = false;
					for (auto& [o, d3] : here->getDoors()) {
						if (o == n || d3.perm < fit || o->type == 2 || (west ? !westOf(*o) : !eastOf(*o)))
							continue;
						float ox = bx - seamShift(*o, hc, w) + (west ? -2.0f : 2.0f);
						if (ox < o->x_left || ox > o->x_right)
							continue;
						float of = o->floorYatX(ox);
						if (of < herefloor - 40.0f)
							continue; // (a floor far above is a wall, not a step)
						if (std::fabs(of - herefloor) < mine)
							nearer = true;
					}
					if (nearer)
						continue;
				}
				// where would the step end? follow open floors down a few
				// rooms, a little way past the side (where a creature
				// stepping off comes down): the drop is to the floor it would
				// land on, not the next room's floor line when that is open
				// air (the upper-east ledge's end: 63 px to room 179's open
				// floor, but 400 px to where norns landed; 2026-11-13)
				float nx = bx - seamShift(*n, hc, w) + (west ? -25.0f : 25.0f);
				float land = n->floorYatX(nx);
				std::shared_ptr<Room> r = n;
				for (int depth = 0; r && depth < 4; depth++) {
					if (r->deepWater()) {
						(west ? p.waterWest : p.waterEast) = true;
						break;
					}
					std::shared_ptr<Room> below;
					float rfloor = r->floorYatX(nx);
					for (auto& [m, d2] : r->getDoors())
						if (d2.perm >= fit && std::min(m->y_left_ceiling, m->y_right_ceiling) + 2 >= std::max(r->y_left_floor, r->y_right_floor) &&
							m->x_left <= nx && m->x_right >= nx && m->type != 2 && std::fabs(m->y_left_ceiling + (m->y_right_ceiling - m->y_left_ceiling) * (nx - m->x_left) / std::max(1.0f, (float)(m->x_right - m->x_left)) - rfloor) < 6.0f)
							below = m;
					if (!below) {
						// (water below: the loop above's first test, next time)
						for (auto& [m, d2] : r->getDoors())
							if (d2.perm >= fit && m->deepWater() && std::min(m->y_left_ceiling, m->y_right_ceiling) + 2 >= std::max(r->y_left_floor, r->y_right_floor))
								below = m;
						if (!below)
							break;
					} else
						land = below->floorYatX(nx);
					r = below;
				}
				float drop = land - here->floorYatX(bx);
				if (drop > 60.0f)
					(west ? p.dropWest : p.dropEast) = std::max(west ? p.dropWest : p.dropEast, drop);
			}
			{
				// developer aid: OPENC2E_WATCH_DROPS prints each change of the
				// drops a creature sees ahead
				static const bool watchdrops = devenv("OPENC2E_WATCH_DROPS") != nullptr;
				static std::map<int, std::pair<int, int>> lastdrops;
				std::pair<int, int> nowd{(int)p.dropWest, (int)p.dropEast};
				if (watchdrops && lastdrops[parentagent->getUNID()] != nowd) {
					fmt::print("* WATCH DROPS unid {} room {} at {:.0f},{:.0f}: west {} east {}\n", parentagent->getUNID(), here->id, p.x, p.y, nowd.first, nowd.second);
					lastdrops[parentagent->getUNID()] = nowd;
				}
			}
			{
				static const bool watchwater = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
				static std::map<int, int> lastwater;
				int now = (p.waterWest ? 1 : 0) | (p.waterEast ? 2 : 0);
				if (watchwater && lastwater[parentagent->getUNID()] != now) {
					fmt::print("* WATCH WATER unid {} room {} ({}-{}) water ahead{}{}\n", parentagent->getUNID(), here->id,
						here->x_left, here->x_right, p.waterWest ? " west" : "", p.waterEast ? " east" : "", now ? "" : ": none");
					lastwater[parentagent->getUNID()] = now;
				}
			}
			// a wall right ahead: walking that way from where the foot stands
			// goes nowhere (no doorway the creature fits through goes on at
			// walking height, nor down). Wandering walks met no such sense and
			// a grendel walked into the library's west wall for good (owner,
			// 2026-11-10). Only standing: the foot's room is known.
			if (auto* sc = dynamic_cast<SkeletalCreature*>(parentagent))
				if (std::shared_ptr<Room> fr = sc->footRoom()) {
					float fx = sc->footX();
					fx -= seamShift(*fr, fx, w); // in the foot room's own terms
					for (bool east : {false, true}) {
						float edge = east ? (float)fr->x_right : (float)fr->x_left;
						if (std::fabs(fx - edge) > 30.0f)
							continue;
						float ns = 0.0f;
						if (!walkOnFrom(*fr, east, fit, false, true, w, ns))
							(east ? p.wallEast : p.wallWest) = true;
					}
					static const bool watchwall = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
					static std::map<int, int> lastwall;
					int wallnow = (p.wallWest ? 1 : 0) | (p.wallEast ? 2 : 0);
					if (watchwall && lastwall[parentagent->getUNID()] != wallnow) {
						fmt::print("* WATCH WALL unid {} foot {:.0f} room {} ({}-{}) wall{}{}\n", parentagent->getUNID(), fx, fr->id,
							fr->x_left, fr->x_right, p.wallWest ? " west" : "", p.wallEast ? " east" : "");
						lastwall[parentagent->getUNID()] = wallnow;
					}
				}
			// water: the way to the nearest dry room through open doors
			// in water when the middle is, or the feet are (wading in a shallow
			// pond, the middle stays in the air room above it)
			// (wading on the bed of shallow water with the head above it is
			// walking, not being in water: the pond's bed is the way to the
			// cave behind its waterfall)
			p.breath = breathLeft();
			p.spokenAway = spokenAway;
			spokenAway = 0;
			p.breathesWater = breathesWater();
			p.dryness = p.breathesWater ? dryness : 0.0f;
			// one that breathes only water (an adult MerNorn), out of it, is
			// as pressed as one dried out: it suffocates on land in under a
			// minute, long before it would dry (owner, 2026-12-16)
			if (p.breathesWater && !breathesAir() && !Drying::inWater(parentagent))
				p.dryness = 1.0f;
			if (auto* sk = dynamic_cast<SkeletalCreature*>(parentagent))
				p.seaHome = hasLandForm() && sk->livesUnderWater();
			if (p.dryness >= (p.seaHome ? 0.02f : 0.3f) && !Drying::waterTripStep(parentagent, p.waterX, p.waterY, &p.waterLiftX, &p.waterLiftToY))
				p.waterX = p.waterY = p.waterLiftX = p.waterLiftToY = -1;
			if (auto* sk = dynamic_cast<SkeletalCreature*>(parentagent))
				p.swimming = sk->swimming();
			if (auto* sk = dynamic_cast<SkeletalCreature*>(parentagent); sk && p.swimming && sk->livesUnderWater())
				sk->swimmableRooms(p.waterRooms);
			if (auto* sk = dynamic_cast<SkeletalCreature*>(parentagent)) { // (flight: Flying.cpp)
				p.flying = sk->flying();
				p.flyEnergy = flyEnergy;
				p.canFly = !p.flying && sk->canFly();
				if (p.canFly) {
					p.flightWay = [sk](float x, float y, FlightOffer& o) {
						SkeletalCreature::FlightWay way;
						if (!sk->flightWay(x, y, way))
							return false;
						o.landY = way.floorY, o.effort = way.effort, o.distance = way.length;
						return true;
					};
					sk->flightPerches(p.perches);
					float mx = parentagent->x + parentagent->getWidth() / 2.0f, my = parentagent->y + 6.0f;
					const FlightWeather::Sky sky = FlightWeather::at(parentagent, mx, my);
					const bool open = !FlightWeather::covered(mx, my);
					const float bold = temperament.z[BOLDNESS];
					p.flyMood = FlightWeather::mood(flyWeather, sky);
					p.flyUrge = FlightWeather::urge(sky, Flight::geneOf(parentagent).style(), p.flyMood, bold, FlightWeather::rainAt(mx, my), open ? FlightWeather::afterRain() : 0.0f, FlightWeather::rainbowAt(mx, my),
						Weather::on() ? FlightWeather::othersUp(parentagent, mx, my) : 0);
					p.flyCover = open ? FlightWeather::wantsCover(FlightWeather::stormNear(), bold) : 0.0f;
					p.flyReach = FlightWeather::reach(sky.fog, flySkill);
				}
				p.seenFlights.swap(seenFlights);
				seenFlights.clear();
			}
			p.falling = parentagent->falling && !p.carried && !p.riding;
			p.swimSkill = (swimSkill.stayUp + swimSkill.stroke + swimSkill.wayOut) / 3.0f;
			p.diveSkill = swimSkill.under;
			{
				auto* sk = dynamic_cast<SkeletalCreature*>(parentagent);
				p.canSwim = NewVerbs::swimming() || breathesWater() || (sk && sk->hasTail());
			}
			// told to swim: the nearest water it could walk to
			if (p.heardVerb == NewVerbs::SWIM && p.heardAge >= 0 && p.canSwim && here->type != 2) {
				float nearest = 1500.0f;
				const int size = std::max(1, parentagent->size);
				for (int way : {-1, 1}) {
					const bool east = way > 0;
					std::shared_ptr<Room> at = here;
					float walked = east ? here->x_right - p.x : p.x - here->x_left;
					for (int k = 0; at && k < 16 && walked < nearest; k++) {
						if (walkOffEndsInWater(*at, east, size)) {
							nearest = walked, p.waterWay = way;
							break;
						}
						std::shared_ptr<Room> next = walkOnRoom(*at, east, size);
						if (!next || std::fabs(next->floorYatX((float)(east ? next->x_left : next->x_right)) - at->floorYatX((float)(east ? at->x_right : at->x_left))) > 60.0f)
							break; // (a wall, or a drop)
						at = next;
						walked += (float)(at->x_right - at->x_left);
					}
				}
			}
			p.inWater = here->type == 2;
			if (!p.inWater)
				if (std::shared_ptr<Room> feet = world.map->roomAt(sx, parentagent->y + parentagent->getHeight() - 2))
					p.inWater = feet->type == 2;
			if (p.inWater && !here->deepWater())
				if (std::shared_ptr<Room> feet = world.map->roomAt(sx, parentagent->y + parentagent->getHeight() - 2); feet && feet->shallowWater() && p.breath >= 1.0f)
					p.inWater = false;
			if (p.inWater) {
				struct Step {
					std::shared_ptr<Room> room;
					int way, depth;
				};
				std::vector<Step> queue;
				std::vector<Room*> seen{here.get()};
				// sideways only to a room whose floor is within a step of the
				// floor walked from (40 px, as steps up are walked): the
				// submarine's berth (room 149, floor 906) lies east of the
				// east sea's middle (151) and west of its east end (150), 270
				// px above the seabed, so a norn there was sent east from one
				// and west from the other, back and forth along the seabed for
				// good, and never tried the jump pad beside it (2026-11-18)
				// (floors as walked: a water room's bed may slope up to its
				// exit, as the pond's ramp does; at the edge the two share)
				auto withinStep = [&](Room& n, Room& from, float fromFloor) {
					bool west = n.x_right <= from.x_left + 2;
					float edge = west ? (float)n.x_right - 1.0f : (float)n.x_left + 1.0f;
					return n.floorYatX(edge) + 40.0f >= fromFloor;
				};
				float feet = parentagent->y + parentagent->getHeight();
				for (auto& [n, door] : here->getDoors()) {
					if (door.perm < fit)
						continue;
					int way = 0;
					if (westOf(*n))
						way = withinStep(*n, *here, feet) ? 10 : 0;
					else if (eastOf(*n))
						way = withinStep(*n, *here, feet) ? 11 : 0;
					else if (std::max(n->y_left_floor, n->y_right_floor) <= ceiling + 2)
						way = 0; // up: not on foot (lifts are handled by the mind)
					else if (std::min(n->y_left_ceiling, n->y_right_ceiling) + 2 >= floor)
						way = 1;
					if (way)
						queue.push_back({n, way, 1});
				}
				for (size_t i = 0; i < queue.size() && i < 200; i++) {
					Step st = queue[i];
					if (std::find(seen.begin(), seen.end(), st.room.get()) != seen.end())
						continue;
					seen.push_back(st.room.get());
					if (st.room->type != 2) {
						p.dryWay = st.way;
						p.dryRooms = st.depth;
						break;
					}
					if (st.depth >= 8)
						continue;
					for (auto& [n, door] : st.room->getDoors()) {
						if (door.perm < fit)
							continue;
						// on foot only sideways or down: a room above (such as
						// the surface over the sea) cannot be climbed up to
						unsigned int nfloor = std::max(n->y_left_floor, n->y_right_floor);
						unsigned int rceiling = std::min(st.room->y_left_ceiling, st.room->y_right_ceiling);
						if (nfloor <= rceiling + 2)
							continue;
						// (sideways only: a room below is reached by going down)
						bool side = n->x_right <= st.room->x_left + 2 || n->x_left + 2 >= st.room->x_right;
						if (side) {
							bool west = n->x_right <= st.room->x_left + 2;
							float edge = west ? (float)st.room->x_left + 1.0f : (float)st.room->x_right - 1.0f;
							if (!withinStep(*n, *st.room, st.room->floorYatX(edge)))
								continue;
						}
						queue.push_back({n, st.way, st.depth + 1});
					}
				}
			}
		}
	}
	Quirks::look(this, p);
	CoatEffects::look(this, p);
	return p;
}

// Temperament drift (Temperament.h): an experience of a kind and size, at
// this creature's life stage. Its temperament is its inborn one plus the
// drift; the mind takes it up on its next tick. A shift of another 0.1 in
// any trait is logged.
void oldCreature::refreshTemperament() {
	temperament = Temperaments::withDrift(temperamentBorn, temperamentDrift);
	for (int i = 0; i < NUM_TRAITS; i++)
		temperament.z[i] = std::clamp(temperament.z[i] + geneShift[i], -2.0f, 2.0f);
}

Temperament oldCreature::inheritableTemperament() const {
	return Temperaments::withDrift(temperamentBorn, temperamentDrift);
}

void oldCreature::temperamentExperience(int kind, float size) {
	static const bool off = devenv("OPENC2E_NO_TEMPERAMENT_DRIFT") != nullptr; // (A/B testing)
	if (off || engine.version != 2 || size == 0.0f)
		return;
	// the reactive young are shaped more by hurt and by comfort alike
	// (differential susceptibility: Temperament.h, LEARN_SHAPED_BY_HURT and
	// LEARN_SHAPED_BY_COMFORT)
	if (kind == EXPERIENCE_HURT)
		size *= Temperaments::learningFactor(temperament, Temperaments::LEARN_SHAPED_BY_HURT);
	else if (kind == EXPERIENCE_COMFORT)
		size *= Temperaments::learningFactor(temperament, Temperaments::LEARN_SHAPED_BY_COMFORT);
	if (!Temperaments::experience(temperamentDrift, kind, size, (int)stage))
		return;
	refreshTemperament();
	Temperament drifted = Temperaments::withDrift(temperamentBorn, temperamentDrift);
	for (int i = 0; i < NUM_TRAITS; i++) {
		float moved = drifted.z[i] - temperamentBorn.z[i];
		if (std::fabs(moved - driftLogged[i]) >= 0.1f) {
			driftLogged[i] = moved;
			std::string who = world.history ? world.history->findMoniker(genome) : std::string();
			fmt::print("* {}'s temperament: {} {:+.2f} since it hatched ({})\n", who, Temperaments::traitName(i), moved,
				moved > 0 ? Temperaments::highWord(i) : Temperaments::lowWord(i));
		}
	}
}

// C2 under a mind: the genome's emitters that read the replaced brain's
// cells keep working, as their authors wired them, because those cells are
// set here from what the creature perceives and does (the brain itself does
// not run; feedSensoryCells does the attention lobe and the mate cell).
// Meanings from the C2 CAOS guide: the sense lobe's 32 situations (tissue
// 5), the drive lobe (1: the 17 drives) and the decision lobe (6: the
// action under way). The senses also go to the mind, for the instincts that
// name them. Stimuli light the sense cell their gene or script names (a pat
// "patted"), fading over a second or two.
void oldCreature::updateBrainCells(MindPerception& p) {
	// (OPENC2E_NO_GENOME_BRIDGE: as before, for A/B testing)
	static const bool off = devenv("OPENC2E_NO_GENOME_BRIDGE") != nullptr;
	if (engine.version != 2 || !brain || off)
		return;
	// which chemicals its decision lobe learns from: the receptors on that
	// lobe's first two chemical slots (loci 13 and 14)
	if (rewardChem < 0) {
		rewardChem = 52;
		punishChem = 53;
		for (auto& gene : genome->genes)
			if (auto* r = dynamic_cast<bioReceptorGene*>(gene.get()); r && r->organ == 0 && r->tissue == 6) {
				if (r->locus == 13)
					rewardChem = r->chemical;
				else if (r->locus == 14)
					punishChem = r->chemical;
			}
	}
	p.rewardChem = rewardChem;
	p.punishChem = punishChem;
	// brain add-ons of a custom genome: roles for the mind (BrainProfiles.h)
	if (!brainProfileRead) {
		brainProfileRead = true;
		BrainProfiles::Result r = BrainProfiles::read(*genome);
		// (OPENC2E_NO_BRAIN_PROFILES: read and logged, not applied; A/B testing)
		static const bool off = devenv("OPENC2E_NO_BRAIN_PROFILES") != nullptr;
		if (!off)
			brainSettings = r.settings;
		if (r.any()) {
			std::string who = world.history ? world.history->findMoniker(genome) : std::string();
			for (auto& line : BrainProfiles::describe(r))
				fmt::print("* {} brain: {}\n", who, line);
		}
	}
	p.brainSettings = &brainSettings;
	// a bad fall, or nearly drowning, shapes a young temperament too
	if (p.fellHurt > 0)
		temperamentExperience(EXPERIENCE_HURT, 2.0f * p.fellHurt);
	if (p.inWater && !p.breathesWater && p.breath < 0.3f)
		temperamentExperience(EXPERIENCE_HURT, 0.05f);
	if (temperamentDrift.fightRecent != 0.0f) {
		Temperaments::fadeFights(temperamentDrift);
		if (ticks % 200 == 0)
			refreshTemperament();
	}

	std::array<float, 32> s{};
	for (int i = 0; i < 32; i++) {
		s[i] = senseFromStimuli[i];
		senseFromStimuli[i] = senseFromStimuli[i] < 2.0f ? 0.0f : senseFromStimuli[i] * 0.9f;
	}
	auto set = [&](int i, float v) { s[i] = std::max(s[i], std::clamp(v, 0.0f, 255.0f)); };
	if (!brainCellsStarted) {
		brainCellsStarted = true;
		lastWallBumps = p.walledCount;
	}
	if (p.walledCount != lastWallBumps)
		set(2, 255); // bumped into a wall
	lastWallBumps = p.walledCount;
	if (p.wallWest || p.wallEast)
		set(3, 255); // near a wall
	if (p.riding)
		set(4, 255); // in a vehicle
	// IT: what it is attending to
	Agent* it = attention.get();
	if (it) {
		float dx = (it->x + it->getWidth() / 2.0f) - p.x, dy = (it->y + it->getHeight() / 2.0f) - p.y;
		if (p.wrapWidth > 0 && std::fabs(dx) > p.wrapWidth / 2.0f)
			dx -= (dx > 0 ? p.wrapWidth : -p.wrapWidth);
		float dist = std::sqrt(dx * dx + dy * dy);
		if (lastIt.get() == it && lastItDistance >= 0) {
			if (dist < lastItDistance - 2.0f)
				set(10, 255); // approaching
			else if (dist > lastItDistance + 2.0f)
				set(11, 255); // moving away
		}
		lastIt = attention;
		lastItDistance = dist;
		set(12, 255.0f * (1.0f - dist / 400.0f)); // how near
		auto* ca = dynamic_cast<CreatureAgent*>(it);
		set(ca ? 15 : 14, 255); // a creature, or an object
		if (ca && ca->getCreature() && world.history) {
			std::string me = world.history->findMoniker(genome), them = world.history->findMoniker(ca->getCreature()->getGenome());
			if (!me.empty() && !them.empty() && world.history->hasMoniker(me) && world.history->hasMoniker(them)) {
				monikerData& m = world.history->getMoniker(me);
				monikerData& t = world.history->getMoniker(them);
				if (m.mother == them || m.father == them) {
					// (not for a baby whose genes make milk from it: Nursing.h)
					if (Nursing::parentCellByProximity(this))
						set(17, 255); // my parent
				}
				else if (t.mother == me || t.father == me)
					set(18, 255); // my child
				else if ((!m.mother.empty() && (m.mother == t.mother || m.mother == t.father)) || (!m.father.empty() && (m.father == t.father || m.father == t.mother)))
					set(16, 255); // my brother or sister
			}
		}
		// (the young's cell 19: IT is of its genus and the other sex)
		itOtherSex = ca && ca->getCreature() && Interbreeding::mayPair(it, parentagent) && ca->getCreature()->isFemale() != female;
	} else {
		lastIt = AgentRef();
		lastItDistance = -1;
		itOtherSex = false;
	}
	// family close by and in sight, as well as IT (KinSenses.h); a baby
	// whose genes make milk from "parent nearby" has that cell lit only
	// while it nurses at a nurser who has milk for it (Nursing.h)
	for (int k = 0; k < 3; k++)
		if (kinNear[k] && (KinSenses::SIBLING + k != Nursing::PARENT_CELL || Nursing::parentCellByProximity(this)))
			set(KinSenses::SIBLING + k, 255);
	if (Nursing::milkCellLit(this))
		set(Nursing::PARENT_CELL, 255);
	if (KinSenses::youngForOppositeSex((int)stage) ? (otherSexNear || itOtherSex) : mateInSight)
		set(19, 255);
	{
		int dir = (p.currentDecision == 26) ? 10 : (p.currentDecision == 27) ? 11 : p.currentDecision;
		if ((dir == 10 && p.dropWest > 40.0f) || (dir == 11 && p.dropEast > 40.0f))
			set(28, 255); // walking toward an edge
	}
	if (parentagent->falling && !p.carried && !p.riding && !p.inWater)
		set(30, 255); // falling
	if (p.fellHeight > 0)
		set(31, 255); // landed

	if (oldLobe* sense = brain->getLobeByTissue(5))
		for (unsigned int n = 0; n < 32 && n < sense->getNoNeurons(); n++) {
			if (n == 19)
				continue; // feedSensoryCells
			oldNeuron* cell = sense->getNeuron(n);
			cell->state = cell->output = (unsigned char)std::lround(s[n]);
		}
	if (oldLobe* drive = brain->getLobeByTissue(1))
		for (unsigned int n = 0; n < 17 && n < drive->getNoNeurons(); n++) {
			oldNeuron* cell = drive->getNeuron(n);
			cell->state = cell->output = p.drives[n];
		}
	if (oldLobe* decision = brain->getLobeByTissue(6))
		for (unsigned int n = 0; n < decision->getNoNeurons(); n++) {
			oldNeuron* cell = decision->getNeuron(n);
			cell->state = cell->output = ((int)n == decn) ? 255 : 0;
		}
	for (int i = 0; i < 32; i++)
		p.senses[i] = (unsigned char)std::lround(s[i]);
	// developer aid: OPENC2E_WATCH_CREATURES lists the lit senses now and then
	static const bool watch = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
	if (watch && ticks % 200 == 0) {
		std::string lit;
		for (int i = 0; i < 32; i++)
			if (p.senses[i] >= 64)
				lit += fmt::format(" {}", i);
		if (!lit.empty())
			fmt::print("* WATCH SENSES unid {} lit:{} (reward chem {}, punishment {})\n", parentagent->getUNID(), lit, rewardChem, punishChem);
	}
}

// Genome instincts, translated for a mind (gene-translation.md, section 3).
// A C2 instinct has up to three conditions, each a lobe and a cell, an
// action, a reinforcing chemical and a strength. Read so that any genome's
// brain works, custom ones (Nova, Canny, Akamai...) and bred hybrids
// included:
// - each byte is taken modulo its range: the lobe 0-7 (lobe 0: no
//   condition, whatever the cell), the cell within the named lobe's cells,
//   the action 0-15;
// - a lobe the brain perceives directly (its gene's perception flag) is
//   read as it is. Another is read through the first lobe (from lobe 1 up)
//   of the same size whose dendrites read it: in the game's genomes the
//   source lobe (2) and the noun lobe (4) both come to attention (7), which
//   reads them (a dendrite's source past the last lobe wraps round, lobe
//   mod count). A lobe nothing perceives drops that condition;
// - the condition's meaning is the role of the lobe it comes to: the
//   game's lobes by their place (1 drives, 2 and 7 the object's category,
//   3 heard verbs, 4 heard nouns, 5 senses), an added lobe by the role
//   BrainProfiles gives it (object roles: the object's category; noticing
//   needs change: drives);
// - a condition that cannot be read is dropped, not the instinct; an
//   instinct with no condition left is skipped;
// - chemical 53 punishes, any other rewards.
// Sense 19 (the other sex of the creature's own genus in sight, set by
// feedSensoryCells) names the object of the act: a creature of its own genus
// (category 35 + genus), as the sex instincts mean it (Sex Drive with the
// other sex in sight: kiss).
namespace {

struct InstinctLobe {
	unsigned int cells = 0; // as its gene sizes it
	bool perceived = false; // its gene's perception flag
	int reads[2] = {-1, -1}; // the lobes its two dendrite sets read
	std::string role; // an added lobe's role (BrainProfiles), or ""
};

std::vector<InstinctLobe> instinctLobes(oldBrain* brain, const genomeFile& genome) {
	std::vector<InstinctLobe> out;
	if (!brain)
		return out;
	for (oldLobe* lobe : brain->lobes) {
		InstinctLobe l;
		if (oldBrainLobeGene* g = lobe ? lobe->getGene() : nullptr) {
			l.cells = (unsigned int)g->width * g->height;
			l.perceived = g->perceptflag != 0;
			l.reads[0] = g->dendrite1.srclobe;
			l.reads[1] = g->dendrite2.srclobe;
		}
		out.push_back(l);
	}
	for (auto& a : BrainProfiles::read(genome).addOns)
		if (a.lobe >= 0 && (size_t)a.lobe < out.size())
			out[a.lobe].role = a.role;
	return out;
}

// the lobe a condition on this one is read through, or -1
int perceivedThrough(int named, const std::vector<InstinctLobe>& lobes) {
	if (named < 0 || (size_t)named >= lobes.size())
		return -1;
	if (lobes[named].perceived)
		return named;
	// (a dendrite's source lobe past the last wraps round, lobe mod count, as
	// the brain is wired: a hybrid that lost an added lobe reads lobe 2 again)
	const int count = (int)lobes.size();
	for (size_t j = 1; j < lobes.size(); j++)
		if (lobes[j].cells == lobes[named].cells && ((lobes[j].reads[0] >= 0 && lobes[j].reads[0] % count == named) || (lobes[j].reads[1] >= 0 && lobes[j].reads[1] % count == named)))
			return (int)j;
	return -1;
}

// what a condition read through this lobe means, if anything
std::optional<InnateCondition::Kind> lobeMeaning(int lobe, const InstinctLobe& l) {
	switch (lobe) {
		case 1: return InnateCondition::Drive;
		case 2:
		case 7: return InnateCondition::Attention;
		case 3: return InnateCondition::HeardVerb;
		case 4: return InnateCondition::HeardNoun;
		case 5: return InnateCondition::Sense;
	}
	if (l.role == "object-good" || l.role == "object-bad" || l.role == "search" || l.role == "choice")
		return InnateCondition::Attention;
	if (l.role == "drive-change")
		return InnateCondition::Drive;
	return std::nullopt;
}

} // namespace

static bool translateInstinct(creatureInstinctGene* g, InnateInstinct& out, int genus, const std::vector<InstinctLobe>& lobes, std::string* why = nullptr) {
	out.reward = (g->drive != 53);
	out.decision = g->action % 16;
	out.strength = g->level / 255.0f;
	out.signature = fmt::format("{}.{}.{}.{}.{}.{}-{}-{}-{}", g->lobes[0], g->neurons[0], g->lobes[1], g->neurons[1],
		g->lobes[2], g->neurons[2], g->action, g->drive, g->level);
	int read = 0;
	for (int i = 0; i < 3; i++) {
		int named = g->lobes[i] % 8;
		if (named == 0)
			continue;
		int at = perceivedThrough(named, lobes);
		auto meaning = at >= 0 && lobes[named].cells > 0 ? lobeMeaning(at, lobes[at]) : std::nullopt;
		if (!meaning) {
			if (why)
				*why += fmt::format(" [lobe {} cell {}: dropped]", named, (int)g->neurons[i]);
			continue;
		}
		int neuron = g->neurons[i] % lobes[named].cells;
		if (why)
			*why += fmt::format(" [lobe {} cell {} -> lobe {}]", named, neuron, at);
		read++;
		switch (*meaning) {
			case InnateCondition::Sense:
				if (neuron == 19 && genus >= 1 && genus <= 4)
					out.conditions.push_back({InnateCondition::Attention, 35 + genus});
				else if (neuron == 15) {
					// "it is a creature": any of the creature categories (36-39)
					for (int c = 36; c <= 39; c++)
						out.conditions.push_back({InnateCondition::Attention, c});
				} else if (neuron == 14)
					; // "it is an object": any object, no condition
				else
					out.conditions.push_back({InnateCondition::Sense, neuron});
				break;
			default: out.conditions.push_back({*meaning, neuron}); break;
		}
	}
	return read > 0;
}

void oldCreature::tickMind() {
	// same cadence as the original brain path
	if ((ticks % 4) != 0)
		return;
	// unconscious: no thought, no choices (C2; see updateConsciousness)
	if (unconscious)
		return;

	updateWave();
	watchRide();
	watchSwim();
	{
		PROFILE_SCOPE("creature: choose what to notice");
		if (!useLook())
			chooseAgents();
	}
	// waved at: the hand (or what it holds: waveFocus) is the one thing it
	// attends to, in sight or not (it stays while the hand and it are in
	// earshot: updateWave)
	if (wavedAt && world.hand() && chosenagents.size() > 1)
		chosenagents[waveCategory()] = AgentRef(waveFocus());
	// told to "look" at a thing: that one of its kind, while it is in sight
	// and the call lasts (rather than the nearest of the kind)
	if (lookAt) {
		if (lookAt->isDying() || lookAt->category != calledCategory || world.tickcount < calledTick || world.tickcount - calledTick >= 130 || calledCategory < 0 ||
			calledCategory >= (int)chosenagents.size())
			lookAt.clear();
		else if (agentInSight(lookAt)) // (out of sight for a step, it is not forgotten)
			chosenagents[calledCategory] = lookAt;
	}
	if (!mindborn)
		buildMindActions();
	MindPerception p = [&] { PROFILE_SCOPE("creature: perception"); return buildPerception(); }();
	PROFILE_SCOPE("creature: tickMind after perception");
	updateBrainCells(p);
	pendingstimuli.clear();
	pendingPraise = 0;
	if (engine.version == 2 && !unprocessedinstincts.empty()) {
		// developer aid: OPENC2E_DEBUG_INSTINCTS=1 prints how each instinct
		// gene was read
		static const bool debug = devenv("OPENC2E_DEBUG_INSTINCTS") != nullptr;
		std::vector<InstinctLobe> lobes = instinctLobes(brain, *genome);
		if (debug) {
			std::string t;
			for (size_t i = 0; i < lobes.size(); i++)
				t += fmt::format(" {}:{}{}<{},{}{}", i, lobes[i].cells, lobes[i].perceived ? "p" : "", lobes[i].reads[0], lobes[i].reads[1],
					lobes[i].role.empty() ? "" : " " + lobes[i].role);
			fmt::print("* Instinct lobes {}:{}\n", world.history ? world.history->findMoniker(genome) : std::string(), t);
		}
		// genome drives beyond C2's 17 that keep it near its young (KinSenses.h)
		const unsigned int driveCells = lobes.size() > 1 ? lobes[1].cells : 0, attentionCells = lobes.size() > 7 ? lobes[7].cells : 0;
		const std::set<int> fed = KinSenses::bondsOff() ? std::set<int>() : KinSenses::fedDriveCells(*genome, driveCells);
		while (!unprocessedinstincts.empty()) {
			InnateInstinct inst;
			std::string why;
			if (KinSenses::DriveBond b; KinSenses::driveBond(*unprocessedinstincts.front(), driveCells, attentionCells, fed, b)) {
				auto same = std::find_if(driveBonds.begin(), driveBonds.end(), [&](const KinSenses::DriveBond& o) { return o.cell == b.cell; });
				if (same == driveBonds.end()) {
					driveBonds.push_back(b);
					fmt::print("* {} keeps near its young while its drive cell {} is up (instinct strength {:.2f})\n", world.history ? world.history->findMoniker(genome) : std::string(), b.cell, b.strength);
				} else
					same->strength = std::max(same->strength, b.strength);
			}
			bool kept = translateInstinct(unprocessedinstincts.front(), inst, parentagent->genus, lobes, debug ? &why : nullptr);
			if (kept)
				p.newInstincts.push_back(inst);
			if (debug)
				fmt::print("* Instinct {} {}:{} -> action {} {} ({} conditions)\n", world.history ? world.history->findMoniker(genome) : std::string(),
					inst.signature, why, inst.decision, kept ? "kept" : "skipped", inst.conditions.size());
			unprocessedinstincts.pop_front();
		}
	}
	// grendels' and ettins' C2 genes have no instinct pairing the Sex drive
	// with a kiss, as a norn's do, so the longing Kinds gives them led
	// nowhere: in 2026-12-19's tests, ettin pairs never once kissed and
	// grendels only now and then, when bored (Kinds.h kissInstinct; the mind
	// keeps it by its signature)
	if (engine.version == 2 && !kindsKissGiven) {
		InnateInstinct inst;
		if (Kinds::kissInstinct(this, inst)) {
			kindsKissGiven = true;
			p.newInstincts.push_back(inst);
		}
	}
	// ... and where the player lets kinds interbreed (Interbreeding.h), the
	// same for each of the others they may breed with, a little weaker than
	// for their own; given when the setting is chosen, if they are alive then
	if (engine.version == 2 && (p.breedsWith & ~crossKissGiven & ~(1u << genus)) != 0)
		for (int g = 0; g <= 3; g++) {
			if (g == (int)genus || !(p.breedsWith & (1u << g)) || (crossKissGiven & (1u << g)))
				continue;
			crossKissGiven |= 1u << g;
			InnateInstinct inst;
			if (Kinds::crossKissInstinct(this, g, inst))
				p.newInstincts.push_back(inst);
		}

	if (!mindborn) {
		mindborn = true;
		mind->born(p);
	}
	static const bool watchrides = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
	if (watchrides && p.riding != wasriding) {
		Agent* v = parentagent->invehicle.get();
		fmt::print("* WATCH RIDE unid {} {} at ({:.0f}, {:.0f}){}\n", parentagent->getUNID(), p.riding ? "boards" : "leaves", p.x, p.y,
			v ? fmt::format(" vehicle {} {} {}", (int)v->family, (int)v->genus, v->species) : std::string());
	}
	wasriding = p.riding;
	MindOutput out = [&] { PROFILE_SCOPE("creature: mind"); return mind->tick(p); }();
	for (auto& who : out.sharedRite)
		Relationships::sharedRite(this, who);
	for (auto& h : out.happened) { // (Achievements.h)
		Achievements::note(h, world.history->findMoniker(getGenome()));
		if ((h == "weather_maker" || h == "pigeon_logic") && !Achievements::earned("common_knowledge")) { // (five who believe the same)
			std::map<std::tuple<int, bool, int, int>, int> held;
			for (Agent* ag : world.creaturesNow())
				if (auto* ca = dynamic_cast<CreatureAgent*>(ag))
					if (auto* oc = dynamic_cast<c2Creature*>(ca->getCreature()); oc && oc->getMind())
						for (auto& b : oc->getMind()->beliefs())
							if (b.strength >= 0.25f && ++held[{b.happening, b.comes, b.category, b.decision}] == 5)
								Achievements::note("common_knowledge", world.history->findMoniker(getGenome()));
		}
	}
	mindIntoWater = out.intoWater;
	mindSwimTo = out.swimToX;
	mindDive = out.dive, mindDiveX = out.diveX, mindDiveY = out.diveY;
	mindSurface = out.surface;
	if (out.fly)
		mindFly = true, mindFlyX = out.flyX, mindFlyY = out.flyY;
	if (out.noveltyOutcome != 0)
		temperamentExperience(EXPERIENCE_EXPLORE, (float)out.noveltyOutcome);
	// curiosity satisfied (C2: boredom decrease 45, need-for-pleasure decrease 36)
	if (out.curiositySatisfied > 0.0f && engine.version == 2) {
		auto amount = (unsigned char)std::clamp((int)std::lround(out.curiositySatisfied), 0, 255);
		if (amount > 0) {
			addChemical(45, amount);
			addChemical(36, amount);
		}
	}
	if (out.passOver) {
		passedover.erase(std::remove_if(passedover.begin(), passedover.end(), [&](auto& po) { return !po.first || ticks >= po.second || po.first == out.passOver; }), passedover.end());
		passedover.push_back({out.passOver, ticks + 2000}); // about 3 minutes
		if (devenv("OPENC2E_WATCH_CREATURES"))
			fmt::print("[homeostat] creature {} passes over {} {} {} at ({:.0f}, {:.0f})\n", p.creatureId, (int)out.passOver->family,
				(int)out.passOver->genus, out.passOver->species, out.passOver->x, out.passOver->y);
	}

	// (developer aid: what one told to "look" has its eyes on, each time that
	// changes while the call lasts)
	if (static const bool watch = devenv("OPENC2E_WATCH_SPEECH") != nullptr; watch && calledTick != 0 && world.tickcount - calledTick < 140) {
		Agent* it = attention.get();
		if (it != eyesOn || world.tickcount - calledTick < 4)
			fmt::print("* EYES unid {} {} ticks after the call to {}: on {}, decision {}{}\n", parentagent->getUNID(), world.tickcount - calledTick, calledCategory,
				it ? fmt::format("{} {} {} (category {})", (int)it->family, (int)it->genus, it->species, it->category) : std::string("nothing"), getDecisionId(), lookAt ? "" : ", not held");
		eyesOn = it;
	}

	tickReply(parentagent, this);
	Language::tick(parentagent, this); // (the experimental language system: fading, sleep)
	for (auto& m : out.moments)
		Dreams::noteOutcome(this, m), Quirks::luck(this, m.decision, m.category, m.reward, m.surprise);
	Hive::lessons(parentagent, this, out.lessons); // (its hive learns them too)
	Dreams::tick(parentagent, this);
	// (a quiet one keeps most things to itself; not a cry of pain)
	if (!out.say.empty() && out.say != "ow" && Quirks::has(this, Quirks::QUIET_ONE) && rand_float(0, 1) < 0.9f)
		out.say.clear();
	if (!out.say.empty()) {
		creatureSays(parentagent, (int)stage, phraseFor(out.say, parentagent, this));
		if (out.say.rfind("need:", 0) == 0)
			noteNeedRemark(atoi(out.say.c_str() + 5)); // (so "then ..." can answer it)
	}
	if (!out.thought.empty())
		Thoughts::think(parentagent, out.thought, out.thoughtKey);

	if (out.expression >= 0 && out.expression < 6 && !Dancing::isDancing(parentagent)) {
		if (SkeletalCreature* sc = dynamic_cast<SkeletalCreature*>(parentagent)) {
			sc->setFacialExpression((unsigned int)out.expression);
			if (out.expression > 0 && sc->c1Faces && world.selectedcreature.get() == parentagent && world.history)
				Achievements::noteItem("written_all_over", std::to_string(out.expression), world.history->findMoniker(genome));
			if (out.expression >= 1 && out.expression <= 4 && world.selectedcreature.get() == parentagent && world.history)
				if (auto head = sc->headSourceSprite(); head && MadeArt::grendelFacesIn(head->getName()))
					Achievements::noteItem("resting_grouch_face", std::to_string(out.expression), world.history->findMoniker(genome));
		}
	}

	resistsleep = out.resistSleep;
	holdTongue = out.holdTongue;
	// Asleep with no sleep going on (2026-11-22): a sleep script cut short
	// by another script (a shiver, a walk) never gets to its ASLP 0, and the
	// creature slept on with no sleep stimuli, its Sleepiness never falling,
	// for up to 20 minutes (a copy of the owner's world). Asleep for 5 s with
	// neither of the sleep scripts (41, 69) running: it wakes.
	if (asleep && engine.version == 2) {
		int sc = parentagent->getLastScript();
		bool sleeping = !parentagent->vmStopped() && (sc == 41 || sc == 69);
		strayAsleepTicks = sleeping ? 0 : strayAsleepTicks + 1;
		if (strayAsleepTicks >= 13) { // (mind ticks, every 4 world ticks: about 5 s)
			strayAsleepTicks = 0;
			setAsleep(false);
			if (devenv("OPENC2E_WATCH_SLEEP"))
				fmt::print("* WATCH SLEEP unid {}: asleep with no sleep script running (script {}): woken\n", parentagent->getUNID(), sc);
		}
	} else
		strayAsleepTicks = 0;
	if (out.sleep == 1 && !asleep)
		setAsleep(true);
	else if (out.sleep == 0 && asleep)
		setAsleep(false);

	AgentRef oldattn = attention;
	int olddecn = decn;
	if (out.attentionCategory >= 0 && out.attentionCategory < (int)chosenagents.size())
		attn = out.attentionCategory;
	// a particular creature chosen: attend to that one
	if (out.attentionAgent && out.attentionAgent->category >= 0 && out.attentionAgent->category < (int)chosenagents.size() &&
		agentInSight(out.attentionAgent)) {
		chosenagents[out.attentionAgent->category] = out.attentionAgent;
		attn = out.attentionAgent->category;
	}
	if (out.decision >= 0)
		decn = out.decision;
	// waved at: whatever the mind chose, its attention is the hand (or
	// what the hand holds), and nothing is done to another thing (looking
	// at it instead)
	if (const int held = wavedAt ? waveCategory() : -1; held >= 0 && held < (int)chosenagents.size() && chosenagents[held]) {
		if (attn != held && std::any_of(mindactions.begin(), mindactions.end(), [&](const MindAction& a) { return a.decision == decn && a.needsObject; }))
			decn = 0;
		attn = held;
	}
	if (attn >= 0 && attn < (int)chosenagents.size())
		attention = chosenagents[attn];

	if (zombie)
		return;
	// (led by the hand, or dancing: it starts nothing till that is over)
	if (auto* sk = dynamic_cast<SkeletalCreature*>(parentagent); HandHolding::startsNothing(parentagent) || Dancing::isDancing(parentagent) || (sk && sk->directed()))
		return;

	// Run the world's script for the chosen action when the choice changes,
	// or when the mind asks again after the previous action finished.
	if (decn >= 0 && (oldattn != attention || olddecn != decn || (out.decision >= 0 && p.actionFinished))) {
		static const bool watch = devenv("OPENC2E_WATCH_CREATURES") != nullptr;
		if (watch && attention) {
			float dx = (attention->x + attention->getWidth() / 2.0f) - (parentagent->x + parentagent->getWidth() / 2.0f);
			float dy = (attention->y + attention->getHeight() / 2.0f) - (parentagent->y + parentagent->getHeight() / 2.0f);
			fmt::print("* WATCH ACT unid {} decision {} on {} {} {} (category {}) dx {:.0f} dy {:.0f}\n", parentagent->getUNID(), decn,
				(int)attention->family, (int)attention->genus, attention->species, attn, dx, dy);
		}
		// developer aid: OPENC2E_WATCH_LIFT_USE prints each action a creature
		// starts on a lift: the lift's place, OBV0 (1 while it is moving: its
		// activate scripts then do nothing) and YVEC
		static const bool watchLift = devenv("OPENC2E_WATCH_LIFT_USE") != nullptr;
		if (watchLift && attention)
			if (Lift* lift = dynamic_cast<Lift*>(attention.get()))
				fmt::print("* WATCH LIFT USE t{} unid {} decision {} on lift {} {} {} at {:.0f},{:.0f} obv0 {} yvec {} creature at {:.0f},{:.0f}\n", world.tickcount,
					parentagent->getUNID(), decn, (int)lift->family, (int)lift->genus, lift->species, lift->x, lift->y, lift->var[0].hasInt() ? lift->var[0].getInt() : -1,
					lift->yvec, parentagent->x, parentagent->y);
		// called to look at it: it turns to face it (the world's pose for
		// watching, 12, faces the way the creature does)
		if (engine.version == 2 && decn == 0 && attention && attn == p.calledCategory && p.calledAge >= 0) {
			float dx = (attention->x + attention->getWidth() / 2.0f) - (parentagent->x + parentagent->getWidth() / 2.0f);
			if (p.wrapWidth > 0 && std::fabs(dx) > p.wrapWidth / 2.0f)
				dx -= dx > 0 ? p.wrapWidth : -p.wrapWidth;
			if (auto* ca = dynamic_cast<CreatureAgent*>(parentagent); ca && std::fabs(dx) > 14.0f)
				ca->setDirection(dx > 0 ? 2 : 3);
		}
		parentagent->queueScript(decn + 16);
		Quirks::acted(this, decn, attention.get());
	}
}

void oldCreature::notifyMindOfDeath() {
	if (!mind || !mindborn || minddied)
		return;
	minddied = true;
	Quirks::died(this);
	Dancing::died(this);
	mind->died(buildPerception());
}

void c2eCreature::handleStimulus(c2eStim& stim) {
	// TODO: handle out-of-range verb_amount/noun_amount

	if (stim.verb_id >= 0) {
		c2eLobe* verblobe = brain->getLobeById("verb");
		if (verblobe) {
			if ((unsigned int)stim.verb_id < verblobe->getNoNeurons())
				verblobe->setNeuronInput(stim.verb_id, stim.verb_amount);
		}
	}

	if (stim.noun_id >= 0) {
		c2eLobe* nounlobe = brain->getLobeById("noun");
		if (nounlobe) {
			if ((unsigned int)stim.noun_id < nounlobe->getNoNeurons())
				nounlobe->setNeuronInput(stim.noun_id, stim.noun_amount);
		}
	}

	for (unsigned int i = 0; i < 4; i++) {
		if (stim.drive_id[i] >= 0) {
			unsigned char chemno = stim.drive_id[i] + 148;
			adjustChemical(chemno, stim.drive_amount[i]);
			if (!stim.drive_silent[i]) {
				c2eLobe* resplobe = brain->getLobeById("resp");
				if (resplobe) {
					if ((unsigned int)stim.drive_id[i] < resplobe->getNoNeurons())
						resplobe->setNeuronInput(stim.drive_id[i], stim.drive_amount[i]);
				}
			}
		}
	}
}

// TODO: this needs to be passed noun details, it seems, judging by documentation
void c2eCreature::handleStimulus(unsigned int id, float strength) {
	// note that g->addoffset does not seem to exist in c2e

	c2eStim stim;
	creatureStimulusGene* g = 0;

	// TODO: generate the damn c2eStims in addGene, thus zapping a whole bunch of bugs
	for (auto& gene : genome->genes) {
		if (creatureStimulusGene* x = dynamic_cast<creatureStimulusGene*>(gene.get())) {
			if (x->stim == id) {
				g = x;
				break;
			}
		}
	}
	if (!g)
		return;

	// if we're asleep and the stimulus isn't to be processed when asleep, return
	if (!g->whenasleep && isAsleep())
		return;

	// TODO: g->modulate

	// TODO: is multipler usage below okay?
	float multiplier = (strength == 0.0f ? 1.0f : strength);

	/*
	 * TODO: what the heck does g->intensity do? it seems to almost entirely be 0
	 * in the standard genomes (apart from a 255?) and it doesn't seem to change
	 * anything - fuzzie
	 */
	// TODO: grmph, g->sensoryneuron and g->significance make no sense to me right now
	// either, so commenting the verb_id setting out until someone works it out - fuzzie
	/*if (stim.verb_id != 0) // TODO: this is a guess to stop stuff from resting seemingly forever
		stim.verb_id = reverseMapVerbToNeuron(g->sensoryneuron); */
	// TODO: huh? gene kit has it in 255-ish steps
	stim.verb_amount = g->significance * (1.0f / 124.0f); /* multiply by 0.5? */
	for (unsigned int i = 0; i < 4; i++) {
		// TODO: ack, amount should be bound to range
		// TODO: fuzzie is suspicious about multiply/dividing on g->amounts here
		if (g->drives[i] != 255)
			stim.setupDriveStim(i, g->drives[i], ((g->amounts[i] * (1.0f / 124.0f)) - 1.0f) * multiplier, g->silent[i]);

		if (strength == 0.0f)
			stim.drive_silent[i] = true;
	}

	handleStimulus(stim);
}

/* vim: set noet: */
