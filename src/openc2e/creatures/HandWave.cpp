#include "HandWave.h"

#include "common/devenv.h"
#include "SkeletalCreature.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>

namespace HandWave {

namespace {

struct Sample {
	uint64_t t;
	float x, y;
};

// a turn counts once the pointer has come this far back (px), so a shaky
// hand going one way is not a wave
constexpr float TURN = 8.0f;
// waving: at least TURNS turns within the last RECENT ms, and a move within
// the last STILL ms (the pointer sends nothing while it is still)
constexpr int TURNS = 2;
constexpr uint64_t RECENT = 800;
constexpr uint64_t STILL = 300;

std::deque<Sample> samples; // the last RECENT ms of moves
std::deque<uint64_t> turns; // when it turned back, within RECENT ms
bool started = false;
float extremeX = 0, extremeY = 0; // the furthest it has gone each way since its last turn
int dirX = 0, dirY = 0; // which way it is going, each axis: 1, -1, or 0 not yet

void track(float v, float& extreme, int& dir, uint64_t t) {
	if (dir == 0) {
		if (std::fabs(v - extreme) >= TURN)
			dir = v > extreme ? 1 : -1, extreme = v;
	} else if (dir > 0) {
		if (v > extreme)
			extreme = v;
		else if (extreme - v >= TURN)
			turns.push_back(t), dir = -1, extreme = v;
	} else {
		if (v < extreme)
			extreme = v;
		else if (v - extreme >= TURN)
			turns.push_back(t), dir = 1, extreme = v;
	}
}

void forget(uint64_t now) {
	while (!samples.empty() && now - samples.front().t > RECENT)
		samples.pop_front();
	while (!turns.empty() && now - turns.front() > RECENT)
		turns.pop_front();
}

float envFloat(const char* name, float fallback) {
	const char* e = devenv(name);
	return e ? (float)std::atof(e) : fallback;
}

} // namespace

void headOf(Agent* a, float& x, float& y) {
	x = a->x + a->getWidth() / 2.0f, y = a->y + a->getHeight() / 4.0f;
	if (auto* sk = dynamic_cast<SkeletalCreature*>(a))
		x = sk->x + sk->attachmentX(1, 0), y = sk->y + sk->attachmentY(1, 0);
}

uint64_t nowMs() {
	using namespace std::chrono;
	return (uint64_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void sample(float x, float y) {
	const uint64_t t = nowMs();
	if (!started) {
		started = true, extremeX = x, extremeY = y;
	} else {
		track(x, extremeX, dirX, t);
		track(y, extremeY, dirY, t);
	}
	samples.push_back({t, x, y});
	forget(t);
}

bool waving() {
	const uint64_t now = nowMs();
	forget(now);
	return (int)turns.size() >= TURNS && !samples.empty() && now - samples.back().t <= STILL;
}

float distanceTo(float x, float y) {
	if (!waving())
		return 1e9f;
	float x0 = samples.front().x, x1 = x0, y0 = samples.front().y, y1 = y0;
	for (auto& s : samples)
		x0 = std::min(x0, s.x), x1 = std::max(x1, s.x), y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
	const float dx = std::max({x0 - x, 0.0f, x - x1}), dy = std::max({y0 - y, 0.0f, y - y1});
	return std::hypot(dx, dy);
}

float range() {
	static const float r = envFloat("OPENC2E_WAVE_RANGE", 75.0f);
	return r;
}

uint64_t holdMs() {
	static const uint64_t ms = (uint64_t)envFloat("OPENC2E_WAVE_MS", 3000.0f);
	return ms;
}

float releaseRange() {
	// (wide enough for a group: waved at together, then spoken to with the
	// hand resting by one of them)
	return std::max(range() * 3.0f, 250.0f);
}

} // namespace HandWave
