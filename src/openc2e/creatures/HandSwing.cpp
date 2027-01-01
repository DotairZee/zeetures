/*
 *  HandSwing.cpp
 *  openc2e (Zeetures)
 *
 *  Walking hand in hand: see HandSwing.h.
 */

#include "HandSwing.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace HandSwing {

namespace {

constexpr float FLEX = 5.0f; // the one led falls back or catches up by up to this for the hands to meet
constexpr float FURTHEST = 14.0f; // hands further apart than this do not hold
constexpr size_t KEEP = 24; // the best pairs of arms looked at for each beat
constexpr float PI = 3.14159265f;

// what a pair of arms costs by itself: hands low, forearms not folded, and
// not over a face
float awkward(int ledArm, int leaderArm) {
	const int lu = ledArm / 4, lf = ledArm % 4, u = leaderArm / 4, f = leaderArm % 4;
	return (lf >= 2 ? 5.0f : 0.0f) + (f >= 2 ? 5.0f : 0.0f) + (lf == 3 ? 6.0f : 0.0f) + (f == 3 ? 6.0f : 0.0f) + (lu == 3 ? 6.0f : 0.0f) + (u == 3 ? 40.0f : 0.0f);
}

struct Pair {
	float cost = 0;
	int led = 0, leader = 0;
	float give = 0, apart = 0;
};

float change(const Pair& a, const Pair& b) {
	auto d = [](int p, int q) { return (float)(std::abs(p / 4 - q / 4) + std::abs(p % 4 - q % 4)); };
	return d(a.led, b.led) + d(a.leader, b.leader);
}

} // namespace

void stepsEach(float ledStride, float leaderStride, int& led, int& leader) {
	led = leader = 1;
	if (ledStride <= 0 || leaderStride <= 0)
		return;
	const float r = leaderStride / ledStride;
	if (r > 2.5f)
		led = 3;
	else if (r > 1.5f)
		led = 2;
	else if (r < 0.6f)
		leader = 2;
}

Plan find(const Walk& led, const Walk& leader, bool young) {
	Plan best;
	const int nf = (int)led.steps.size(), nl = (int)leader.steps.size();
	if (nf < 1 || nl < 1 || led.length <= 0 || leader.length <= 0)
		return best;
	int rf, rl;
	stepsEach(led.stride(), leader.stride(), rf, rl);
	// the turn after which both walks are where they began
	int turns = 1;
	while (turns < 25 && (turns * rf % nf || turns * rl % nl))
		turns++;
	if (turns > 24)
		return best;
	const int perTurn = std::max(rf, rl), T = turns * perTurn;
	// (a small one walks at the other's side, not under its chin)
	const float swing = young ? 7.8f : 13.0f, want = 17.0f + std::clamp(0.6f * (leader.height - led.height), 0.0f, 18.0f);
	const int nearest = std::max(12, (int)want - 11), furthest = (int)want + 7;
	const int swings = std::max(1, (int)std::lround(turns * rl / 4.0f));
	best.perStep = std::max(1, rf / rl);

	std::vector<int> li(T);
	for (int t = 0; t < T; t++)
		li[t] = (t * rl / perTurn) % nl;
	float bestCost = 1e18f;
	for (int half = 0; half < (nf > 1 ? 2 : 1); half++) {
		std::vector<int> fi(T);
		for (int t = 0; t < T; t++)
			fi[t] = (t * rf / perTurn + half * (nf / 2)) % nf;
		for (int gap = nearest; gap <= furthest; gap += 2) {
			// (the swing's place in the walk, by quarters)
			for (int quarter = 0; quarter < 4; quarter++) {
				std::vector<std::vector<Pair>> cand(T);
				bool all = true;
				for (int t = 0; t < T && all; t++) {
					const Step &f = led.steps[fi[t]], &l = leader.steps[li[t]];
					const float to = 4.0f + swing * std::sin(2 * PI * ((float)t * swings / T + quarter / 4.0f));
					auto& c = cand[t];
					for (int a = 0; a < ARMS; a++)
						for (int b = 0; b < ARMS; b++) {
							// (forward of the leader's neck, the led one `gap` back)
							float ex = f.hand[a].forward - (float)gap - l.hand[b].forward;
							const float ey = f.hand[a].y - l.hand[b].y;
							const float give = std::clamp(ex, -FLEX, FLEX);
							ex -= give;
							const float m = std::hypot(ex, ey);
							if (m > FURTHEST)
								continue;
							const float s = (f.hand[a].swing + l.hand[b].swing) / 2 - to;
							// (behind the led one's own head, nobody would see them held)
							const float cost = 0.3f * m * m + awkward(a, b) + (l.hand[b].face ? 20.0f : 0.0f) + (f.hand[a].face ? 20.0f : 0.0f) + 0.06f * s * s + 0.15f * give * give;
							c.push_back({cost, a, b, give, m});
						}
					all = !c.empty();
					const size_t keep = std::min(KEEP, c.size());
					std::partial_sort(c.begin(), c.begin() + (std::ptrdiff_t)keep, c.end(), [](const Pair& p, const Pair& q) { return p.cost < q.cost; });
					c.resize(keep);
				}
				if (!all)
					continue;
				// the cheapest way round, back to where it began
				for (size_t s = 0; s < std::min<size_t>(6, cand[0].size()); s++) {
					const Pair& start = cand[0][s];
					std::vector<float> cost(1, start.cost), next;
					std::vector<std::vector<int>> from(T);
					std::vector<Pair> last(1, start);
					for (int t = 1; t < T; t++) {
						next.assign(cand[t].size(), 1e18f);
						from[t].assign(cand[t].size(), 0);
						for (size_t q = 0; q < cand[t].size(); q++) {
							for (size_t p = 0; p < last.size(); p++)
								if (const float c = cost[p] + change(last[p], cand[t][q]) + cand[t][q].cost; c < next[q])
									next[q] = c, from[t][q] = (int)p;
						}
						cost = next, last = cand[t];
					}
					int end = 0;
					float whole = 1e18f;
					for (size_t p = 0; p < last.size(); p++)
						if (const float c = cost[p] + change(last[p], start); c < whole)
							whole = c, end = (int)p;
					whole = whole / T + 0.12f * std::fabs((float)gap - want);
					if (whole >= bestCost)
						continue;
					bestCost = whole;
					best.gap = (float)gap, best.cost = whole, best.worst = 0;
					best.beats.assign(T, Beat());
					for (int t = T - 1, p = end; t >= 0; t--) {
						const Pair& q = t ? cand[t][p] : start;
						best.beats[t] = {fi[t], li[t], q.led, q.leader, q.give, q.apart};
						best.worst = std::max(best.worst, q.apart);
						if (t)
							p = from[t][p];
					}
				}
			}
		}
	}
	return best;
}

float meet(const Hand led[ARMS], const Hand leader[ARMS], int& ledArm, int& leaderArm) {
	float best = 1e9f, apart = 1e9f;
	int bf = 0, bl = 0;
	for (int a = 0; a < ARMS; a++)
		for (int b = 0; b < ARMS; b++) {
			const float m = std::hypot(led[a].forward - leader[b].forward, led[a].y - leader[b].y);
			float c = 0.3f * m * m + awkward(a, b) + (leader[b].face ? 20.0f : 0.0f) + (led[a].face ? 20.0f : 0.0f);
			if (a == ledArm && b == leaderArm)
				c -= 5.0f;
			if (c < best)
				best = c, apart = m, bf = a, bl = b;
		}
	ledArm = bf, leaderArm = bl;
	return apart;
}

static float facing(const Hand a[ARMS], const Hand b[ARMS], float height, float shift, int& armA, int& armB, float& apart) {
	float best = 1e9f;
	int ba = 0, bb = 0;
	for (int i = 0; i < ARMS; i++)
		for (int j = 0; j < ARMS; j++) {
			const float m = std::hypot(a[i].forward - b[j].forward - shift, a[i].y - b[j].y);
			const float up = (a[i].y + b[j].y) / 2 - height;
			float c = 0.3f * m * m + awkward(i, j) + 0.02f * up * up + (a[i].face ? 20.0f : 0.0f) + (b[j].face ? 20.0f : 0.0f);
			// (reaching forward, both alike)
			c += 0.2f * (std::max(0.0f, 4.0f - a[i].swing) + std::max(0.0f, 4.0f - b[j].swing)) + 0.1f * std::fabs(a[i].swing - b[j].swing);
			if (i == armA && j == armB)
				c -= 3.0f;
			if (c < best)
				best = c, apart = m, ba = i, bb = j;
		}
	armA = ba, armB = bb;
	return best;
}

float meetFacing(const Hand a[ARMS], const Hand b[ARMS], float height, int& armA, int& armB) {
	float apart = 1e9f;
	facing(a, b, height, 0, armA, armB, apart);
	return apart;
}

float stepToMeet(const Hand a[ARMS], const Hand b[ARMS], float height) {
	float best = 1e9f, at = 0;
	for (int s = -24; s <= 24; s++) {
		int x = -1, y = -1;
		float apart;
		if (const float c = facing(a, b, height, (float)s, x, y, apart) + 0.02f * (float)(s * s); c < best)
			best = c, at = (float)s;
	}
	return at;
}

float stepBack(const Hand a[ARMS], const Hand b[ARMS], float height, int way) {
	for (int s = 24; s > 0; s--) {
		int x = -1, y = -1;
		float apart;
		facing(a, b, height, (float)(s * way), x, y, apart);
		if (apart <= 6.0f && !a[x].face && !b[y].face)
			return (float)(s * way);
	}
	return 0;
}

int tucked(const Hand hands[ARMS]) {
	float best = 1e9f;
	int arm = 0;
	for (int k = 0; k < ARMS; k++) {
		const float s = hands[k].swing;
		const float c = (s > -5 ? 2.0f : 1.0f) * std::fabs(s + 5) + (k % 4 >= 2 ? 6.0f : 0.0f) + (k / 4 == 3 ? 6.0f : 0.0f) + (hands[k].face ? 20.0f : 0.0f);
		if (c < best)
			best = c, arm = k;
	}
	return arm;
}

} // namespace HandSwing
