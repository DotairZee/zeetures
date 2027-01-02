#pragma once

// How many creatures hold the same superstition (MindView::Belief): one count
// for the Mind Kit and for the achievement Common Knowledge, which did not
// agree (late, 2027-01-02: "it says 5 creatures share a superstition but it
// says nobody else seems to think so on the norns beliefs").

#include "World.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureMind.h"
#include "creatures/oldCreature.h"

#include <algorithm>
#include <vector>

namespace Believers {

constexpr float HELD = 0.25f; // less, and they only wonder if it works

inline bool same(const MindView::Belief& a, const MindView::Belief& b) {
	return a.happening == b.happening && a.comes == b.comes && a.category == b.category && a.decision == b.decision;
}

struct Count {
	int n = 0;
	oldCreature* surest = nullptr;
};
// among the living, leaving this one out
inline Count count(const MindView::Belief& belief, const Agent* except = nullptr) {
	Count c;
	float most = 0;
	for (Agent* a : world.creaturesNow()) {
		auto* ca = a && a != except && !a->isDying() ? dynamic_cast<CreatureAgent*>(a) : nullptr;
		auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!oc || !oc->isAlive() || !oc->getMind())
			continue;
		float strength = 0;
		for (auto& b : oc->getMind()->beliefs())
			if (same(b, belief))
				strength = std::max(strength, b.strength);
		if (strength < HELD)
			continue;
		c.n++;
		if (strength > most)
			most = strength, c.surest = oc;
	}
	return c;
}

} // namespace Believers

/* vim: set noet: */
