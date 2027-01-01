#pragma once

// The small signs over creatures' heads: a hivemind's honeycomb cell
// (HiveSign.h), the heart of two who have just mated (HeartSign.h), and
// whatever comes after them. Thoughts.cpp draws those on this list, and only
// those, and File > Preferences > Creatures makes its boxes from the same
// list: so every new sign has a box of its own there, under "Signs over
// creatures" (the owner, 2027-01-01: "make sure that any future similar icons
// that hover over creatures get an option there").
//
// To add one: a Kind in HeadSigns.cpp.

#include <memory>
#include <vector>

class Agent;
class creaturesImage;

namespace HeadSigns {

struct Kind {
	const char *label, *tip; // its box in Preferences (player text: British)
	bool (*on)();
	void (*setOn)(bool on);
	// whether its box is there at all (null: always): a sign that nobody in
	// this game could have needs none
	bool (*offered)();
	bool overBubbles; // drawn after the thought bubbles, over them (one that is soon gone)
	// the sign to draw over this creature now: its picture and frame (its
	// middle in their middle), and how far to nudge it up; false for none
	bool (*shown)(Agent* creature, std::shared_ptr<creaturesImage>& picture, unsigned int& frame, float& up);
};
// a creature has one sign at a time: the first of these it has
const std::vector<Kind>& kinds();

// all of them at once: "Signs over creatures" (on by default)
bool on();
void setOn(bool on);
void reset(); // at each world load

// the one over this creature now; null for none
const Kind* over(Agent* creature, std::shared_ptr<creaturesImage>& picture, unsigned int& frame, float& up);

} // namespace HeadSigns

/* vim: set noet: */
