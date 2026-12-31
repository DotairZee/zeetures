#include "UnderwaterSound.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float TAU = 6.2831853f;

// a second-order low pass (the usual bilinear one)
struct LowPass {
	float b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
	LowPass(float hz, float q, float rate) {
		const float w = TAU * std::min(hz, rate * 0.45f) / rate, c = std::cos(w), a = std::sin(w) / (2 * q), n = 1 + a;
		b1 = (1 - c) / n, b0 = b2 = b1 / 2, a1 = -2 * c / n, a2 = (1 - a) / n;
	}
	float operator()(float x) {
		const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
		x2 = x1, x1 = x, y2 = y1, y1 = y;
		return y;
	}
};

float loudness(const std::vector<float>& v) {
	double sum = 0;
	for (float s : v)
		sum += (double)s * s;
	return v.empty() ? 0.0f : (float)std::sqrt(sum / (double)v.size());
}

} // namespace

std::vector<float> UnderwaterSound(const std::vector<float>& in, float rate) {
	if (in.empty() || rate < 1000)
		return in;
	constexpr float HUM = 520, HUM_Q = 1.3f, BODY = 850; // Hz
	constexpr float WOBBLE_HZ = 4.3f, WOBBLE = 0.0016f, DELAY = 0.004f; // (seconds)
	constexpr float TAIL = 0.09f;
	std::vector<float> out(in.size() + (size_t)(TAIL * rate));
	LowPass hum(HUM, HUM_Q, rate), body(BODY, 0.7f, rate);
	for (size_t i = 0; i < out.size(); i++) {
		// (read from a place that drifts back and forth)
		const float t = (float)i / rate;
		const float at = (float)i - rate * (DELAY + WOBBLE * std::sin(TAU * WOBBLE_HZ * t));
		float s = 0;
		if (at >= 0) {
			const size_t a = (size_t)at;
			const float f = at - (float)a;
			s = (a < in.size() ? in[a] : 0) * (1 - f) + (a + 1 < in.size() ? in[a + 1] : 0) * f;
		}
		out[i] = body(hum(s));
	}
	// as loud as before (what is left is lower, and sounds quieter), but
	// never past the top
	float peak = 0;
	for (float s : out)
		peak = std::max(peak, std::fabs(s));
	const float was = loudness(in), is = loudness(out);
	if (peak > 0 && is > 0) {
		const float gain = std::min({was / is, 0.9f / peak, 6.0f});
		for (float& s : out)
			s *= gain;
	}
	return out;
}
