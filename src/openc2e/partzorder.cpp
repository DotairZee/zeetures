#include "partzorder.h"

#include "Agent.h"
#include "CompoundPart.h"
#include "Engine.h"

bool partzorder::operator()(const CompoundPart* s1, const CompoundPart* s2) const {
	// C1/C2: a click goes to what is drawn on top, so each part counts at its
	// own plane, as when drawn (renderablezorder.cpp), not at its object's. The
	// gene splicer's pods stand at plane 0 with their buttons at 1001, and a
	// creature inside at 1: by the objects' planes the creature was in front of
	// the button drawn over it, and the click on the button smacked it
	// (reported by late, 2026-12-29).
	if (engine.version < 3 && !engine.bmprenderer) {
		const int64_t p1 = c2PlaneKey(s1->getZOrder()), p2 = c2PlaneKey(s2->getZOrder());
		if (p1 != p2)
			return p1 > p2;
		if (s1->getParent() == s2->getParent())
			return s1->part_sequence_number > s2->part_sequence_number;
		return c2PlaneKey(s1->getParent()->getZOrder()) > c2PlaneKey(s2->getParent()->getZOrder());
	}
	// TODO: unsure about all of this, needs a check (but seems to work)
	if (s1->getParent() == s2->getParent()) {
		return s1->part_sequence_number > s2->part_sequence_number;
	}
	if (s1->getParent()->getZOrder() == s2->getParent()->getZOrder()) {
		return s1->getZOrder() > s2->getZOrder();
	}
	// TODO: we shouldn't be checking engine.bmprenderer for this, but it's a cheap/easy way to check for seamonkeys
	if (engine.bmprenderer)
		return (int)s1->getParent()->getZOrder() > (int)s2->getParent()->getZOrder();
	return s1->getParent()->getZOrder() > s2->getParent()->getZOrder();
}