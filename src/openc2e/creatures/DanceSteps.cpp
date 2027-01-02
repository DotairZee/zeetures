/*
 * DanceSteps.cpp
 * openc2e (Zeetures)
 *
 * The dances, and who does them: see DanceSteps.h.
 */

#include "DanceSteps.h"

#include <algorithm>
#include <cmath>

namespace DanceSteps {

namespace {

//                     bo he  th sh fo  th sh fo  ar fo ar fo
// (as: "2" "2"  "122" "122"  "11" "11")
const char *const STAND = "321221221111", *const DIP = "212122121202", *const DIP_BACK = "222122120212";
const char *const GATHER = "222122122222", *const KICK = "321223333233", *const KICK_BACK = "323331223332";
const char *const SPIN = "321222113312", *const SPIN_BACK = "322111223312";
const char *const CROUCH = "223023020000", *const LEAP = "331101103332";
const char *const SWAY = "321222122222", *const SWAY_BACK = "212121222222";
const char *const WALK = "222220112222", *const WALK_BACK = "320112222222", *const WALK_KICK = "321223332222";
const char *const PLANT = "212122121111", *const LIFT = "321223123301", *const LIFT_BACK = "323121220133";
const char* const WORKS[4] = {"221221222311", "211221221123", "122122122222", "231222220032"};
const char *const REACH = "331223123332", *const REACH_BACK = "333121223233";
const char *const TOE_UP = "221221231111", *const TOE_DOWN = "221221221111";

constexpr float CONGA_STEP = 40.0f / 3.0f;

const Steps DANCE[ALL] = {
	{"bop", "the bop", 2 * BEAT, false, 1, {{0, 3, DIP}, {3, 3, STAND}, {6, 3, DIP_BACK}, {9, 3, STAND}}},
	{"kicks", "the high kicks", 4 * BEAT, false, 1,
		{{0, 3, GATHER}, {3, 3, KICK}, {6, 3, GATHER}, {9, 3, KICK_BACK}, {12, 3, GATHER, TURNED}, {15, 3, KICK, TURNED}, {18, 3, GATHER, TURNED}, {21, 3, KICK_BACK, TURNED}}},
	{"twirl", "the twirl", 4 * BEAT, false, 1,
		{{0, 3, STAND}, {3, 3, DIP}, {6, 3, STAND}, {9, 3, DIP_BACK}, {12, 2, SPIN}, {14, 1, SPIN, TO_US}, {15, 2, SPIN_BACK, TURNED}, {17, 1, SPIN_BACK, FROM_US}, {18, 2, SPIN}, {20, 1, SPIN, TO_US}, {21, 2, SPIN_BACK, TURNED}, {23, 1, SPIN_BACK, FROM_US}}},
	{"joy", "the jump for joy", 4 * BEAT, false, 1, {{0, 3, CROUCH}, {3, 2, LEAP, AHEAD, 14, 6}, {9, 2, CROUCH}, {12, 3, STAND}, {15, 3, DIP}, {18, 3, STAND}}},
	{"slow", "the slow dance", 4 * BEAT, true, 1, {{0, 8, SWAY}, {12, 8, SWAY_BACK}}},
	{"conga", "the conga", 4 * BEAT, false, 1,
		{{0, 6, WALK, AHEAD, 0, 0, CONGA_STEP}, {6, 6, WALK_BACK, AHEAD, 0, 0, CONGA_STEP}, {12, 4, WALK, AHEAD, 0, 0, CONGA_STEP}, {16, 2, STAND}, {18, 3, WALK_KICK}, {21, 3, STAND}}},
	{"stomp", "the stomp", 3 * BEAT, false, 3, {{0, 1, PLANT, AHEAD, 0, 0, 0, true}, {3, 5, LIFT}, {9, 1, PLANT, AHEAD, 0, 0, 0, true}, {12, 5, LIFT_BACK}}},
	{"clockwork", "the clockwork", 4 * BEAT, false, 0,
		{{0, 1, WORKS[0]}, {3, 1, WORKS[1]}, {6, 1, WORKS[2]}, {9, 1, WORKS[3]}, {12, 1, WORKS[0], TURNED}, {15, 1, WORKS[1], TURNED}, {18, 1, WORKS[2], TURNED}, {21, 1, WORKS[3], TURNED}}},
	{"rain", "the rain dance", 4 * BEAT, true, 1, {{0, 6, REACH}, {6, 6, REACH_BACK}, {12, 6, REACH, TURNED}, {18, 6, REACH_BACK, TURNED}}},
	{"tap", "", BEAT, false, 1, {{0, 2, TOE_UP}, {3, 2, TOE_DOWN}}},
};

// 1 up to `from`, falling to 0 at `to`
float easing(float v, float from, float to) {
	return 1.0f - std::clamp((v - from) / (to - from), 0.0f, 1.0f);
}

} // namespace

const Steps& steps(int dance) {
	return DANCE[dance >= 0 && dance < ALL ? dance : BOP];
}

int fromKey(const std::string& key) {
	for (int d = 0; d < ALL; d++)
		if (key == DANCE[d].key)
			return d;
	return -1;
}

int keyAt(int dance, unsigned int tick) {
	const Steps& s = steps(dance);
	const int t = (int)(tick % (unsigned int)s.length);
	int k = (int)s.keys.size() - 1;
	while (k > 0 && s.keys[(size_t)k].at > t)
		k--;
	return k;
}

std::string poseFor(const Key& k, bool east) {
	const bool side = k.way == AHEAD || k.way == TURNED;
	const bool looksEast = (k.way == AHEAD) == east;
	std::string s(1, k.way == TO_US ? '1' : k.way == FROM_US ? '0' : looksEast ? '2' : '3');
	const char* p = k.pose;
	s += p[1], s += p[0];
	// (the left limbs are the far ones facing east, the near ones facing west)
	const bool swap = side && !looksEast;
	s.append(p + (swap ? 5 : 2), 3).append(p + (swap ? 2 : 5), 3);
	s.append(p + (swap ? 10 : 8), 2).append(p + (swap ? 8 : 10), 2);
	return s + "XX";
}

float fit(const Mood& m) {
	if (m.grieving)
		return 0;
	return easing(m.pain, 0.15f, 0.5f) * easing(m.fear, 0.25f, 0.6f) * easing(m.hunger, 0.6f, 0.95f) * easing(m.tired, 0.5f, 0.9f) * easing(m.sleepy, 0.6f, 0.95f) * easing(m.anger, 0.4f, 0.8f);
}

float wish(const Mood& m, const Scene& s) {
	float w = 0.55f * s.music * (s.handPlays ? 1.0f + 0.5f * std::clamp(s.handBond, -1.0f, 1.0f) : 1.0f);
	w += std::min(0.6f, 0.4f * s.others) * (m.stage <= 1 ? 1.3f : 1.0f); // (the young copy)
	w += 0.9f * s.news;
	if (s.rain)
		w += s.rainLover ? 0.6f : 0.15f;
	if (s.courting)
		w += s.evening ? 0.4f : 0.15f;
	if (m.boredom > 0.5f)
		w += 0.25f * (m.boredom - 0.5f) * easing(m.tired, 0.2f, 0.5f); // (at a loose end, and full of energy)
	if (m.dancer)
		w = 1.5f * w + 0.1f;
	w *= m.love * std::exp(0.15f * m.energy + 0.1f * m.sociability);
	if (m.stage >= 5)
		w *= 0.7f;
	return std::clamp(w, 0.0f, 1.0f) * fit(m);
}

float chance(float wish) {
	// (0.1, a bored one with nothing else about: once in some minutes; 0.6,
	// music it likes: in about five seconds)
	return wish < 0.05f ? 0.0f : std::min(0.5f, 0.55f * wish * wish);
}

float shy(const Mood& m, const Scene& s) {
	if (m.stage <= 1 || s.news > 0)
		return 0;
	// (easier among others who do)
	return std::clamp(0.25f - 0.35f * m.boldness - 0.2f * s.others, 0.0f, 0.9f);
}

int choose(const Choice& c) {
	if (c.news)
		return JUMP_FOR_JOY;
	if (c.romance)
		return SLOW_DANCE;
	if (c.rain)
		return RAIN_DANCE;
	if (everyday(c.seen))
		return c.seen;
	return c.shows ? TWIRL : c.favourite;
}

bool everyday(int dance) {
	return dance == BOP || dance == HIGH_KICKS || dance == TWIRL || dance == STOMP || dance == CLOCKWORK;
}

int inborn(int genus, float luck) {
	if (genus == 2)
		return STOMP;
	if (genus == 3)
		return CLOCKWORK;
	return luck < 0.6f ? BOP : luck < 0.85f ? HIGH_KICKS : TWIRL;
}

int favouriteOf(const Known& known, int own) {
	int best = own;
	float most = (own >= 0 && own < DANCES ? known[(size_t)own] : 0.0f) + 0.2f;
	for (int d = 0; d < DANCES; d++)
		if (everyday(d) && known[(size_t)d] > most)
			best = d, most = known[(size_t)d];
	return best;
}

void practise(Known& known, int dance, float seconds) {
	if (dance < 0 || dance >= DANCES)
		return;
	float& k = known[(size_t)dance];
	k += (1.0f - k) * (1.0f - std::exp(-0.006f * seconds)); // (half way in about two minutes of it)
}

void watch(Known& known, int dance, float seconds, int stage) {
	if (dance < 0 || dance >= DANCES)
		return;
	// (most while young, and never more than half of it)
	const float pace = stage <= 1 ? 0.012f : stage <= 3 ? 0.005f : 0.0015f;
	float& k = known[(size_t)dance];
	if (k < 0.5f)
		k += (0.5f - k) * (1.0f - std::exp(-pace * seconds));
}

int late(int stage, float skill) {
	return stage == 0 ? 3 : skill < 0.15f ? 1 : 0;
}

} // namespace DanceSteps
