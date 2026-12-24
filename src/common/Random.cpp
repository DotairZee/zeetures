#include "Random.h"

#include <algorithm>
#include <random>

static std::mt19937& default_rng() {
	// TODO: is this correct? meh, C++ random number generation is whack
	thread_local static std::mt19937 rng([] {
		std::random_device dev;
		std::seed_seq seed{dev(), dev(), dev(), dev()};
		return std::mt19937(seed);
	}());
	return rng;
}

// (min above max, as a mutated gene can have it, is the same range the other
// way round: the standard's distributions give anything at all for it)
template <typename T>
static T between(T min, T max) {
	return std::uniform_int_distribution<T>(std::min(min, max), std::max(min, max))(default_rng());
}

bool rand_bool() {
	return std::uniform_int_distribution<int>(0, 1)(default_rng()) == 1;
}

uint8_t rand_uint8(uint8_t min, uint8_t max) {
	// uniform_int_distribution is not defined for uint8_t
	// compiles on some platforms but has undefined behavior, fails to compile on windows
	return static_cast<uint8_t>(between<int>(min, max));
}

int32_t rand_int32(int32_t min, int32_t max) {
	return between<int32_t>(min, max);
}

uint32_t rand_uint32() {
	return std::uniform_int_distribution<uint32_t>()(default_rng());
}

uint32_t rand_uint32(uint32_t min, uint32_t max) {
	return between<uint32_t>(min, max);
}

size_t rand_size_t(size_t min, size_t max) {
	return between<size_t>(min, max);
}

float rand_float(float min, float max) {
	return std::uniform_real_distribution<float>(min, max)(default_rng());
}