#pragma once

class Agent;
class Creature;
class oldCreature;
struct StimulusEvent;

// Developer aid: OPENC2E_WATCH_MEALS. For every meal (a stimulus a creature
// feels from an object running its eat script, event 12) it prints the
// eater's Hunger drive and the food chemicals before the bite, what the bite
// gave, and the same readings after set delays (world ticks; by default
// 1, 10, 30, 50, 100, 200, 400 and 800; OPENC2E_WATCH_MEALS="5,50,500"
// names others). Bites that gave nothing are printed too. Lines start "* MEAL". Each genome eaten with is also
// described once ("* MEAL GENOME"): the receptors that set the Hunger
// drive, the reactions, emitters and half-lives of Hunger and of what food
// carries, so what a bite should do can be read beside what it did.
namespace MealWatch {

bool on();
// a creature asked an object to be eaten (its eat script fired, or was
// refused); an attempt that gives the eater nothing within a few ticks is
// printed as "* MEAL ... futile", with the food's pose and OV00
void attempt(Agent* food, Agent* eater);
// before the chemistry of a stimulus is applied (source: the stimulus's own)
void before(oldCreature* c, Agent* eater, const StimulusEvent& s);
// after it was applied (what it gave)
void after(oldCreature* c, const StimulusEvent& felt);
// each creature tick
void tick(oldCreature* c);
// a creature is gone
void forget(const Creature* c);

} // namespace MealWatch
