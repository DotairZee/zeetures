// The old C1 norns' hair (owner, 2026-12-25: "don't do anything except make
// the hair of the norns gray"). Four breeds' hair is told from their fur by
// its color; the male Horse's mane and the Rons' crest and tuft are the color
// of their fur, so those were outlined by hand (c1_faces_data.inc). The Brown
// Mouse has no hair on its head.

#include "c1_faces_hair.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace MadeArt::C1 {

namespace {

using Where = std::function<bool(int x, int y, int i)>;

Bits where(const Where& f) {
	Bits m(N);
	for (int y = 0, i = 0; y < H; y++)
		for (int x = 0; x < W; x++, i++)
			m[i] = f(x, y, i);
	return m;
}

Bits shrunk(const Bits& m) { // by one pixel, corners too; the edge counts as clear
	return where([&](int x, int y, int) {
		for (int dy = -1; dy <= 1; dy++)
			for (int dx = -1; dx <= 1; dx++)
				if (x + dx < 0 || y + dy < 0 || x + dx >= W || y + dy >= H || !m[(y + dy) * W + x + dx])
					return false;
		return true;
	});
}

Bits spread(Bits m, const Bits& ok, int steps) { // through ok only
	for (int s = 0; s < steps; s++) {
		const Bits g = grown(m);
		for (int i = 0; i < N; i++)
			m[i] = m[i] || (g[i] && ok[i]);
	}
	return m;
}

// each touching piece of m (corners too, unless four) as its pixels
std::vector<std::vector<int>> piecesOf(const Bits& m, bool corners = true) {
	std::vector<std::vector<int>> out;
	Bits seen(N);
	for (int s = 0; s < N; s++) {
		if (!m[s] || seen[s])
			continue;
		std::vector<int> piece{s};
		seen[s] = 1;
		for (size_t k = 0; k < piece.size(); k++) {
			const int x = piece[k] % W, y = piece[k] / W;
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++) {
					if (!corners && dx && dy)
						continue;
					const int u = x + dx, v = y + dy, j = v * W + u;
					if (u >= 0 && v >= 0 && u < W && v < H && m[j] && !seen[j])
						seen[j] = 1, piece.push_back(j);
				}
		}
		out.push_back(std::move(piece));
	}
	return out;
}

Bits keep(const Bits& m, size_t least) {
	Bits out(N);
	for (auto& p : piecesOf(m))
		if (p.size() >= least)
			for (int i : p)
				out[i] = 1;
	return out;
}

Bits filled(const Bits& m, const Bits& on) { // one-pixel gaps closed
	const Bits c = shrunk(grown(m));
	return where([&](int, int, int i) { return (c[i] || m[i]) && on[i]; });
}

Bits holesFilled(const Bits& m) {
	const Bits clear = where([&](int, int, int i) { return !m[i]; });
	Bits out(N, 1);
	for (auto& p : piecesOf(clear, false))
		if (std::any_of(p.begin(), p.end(), [](int i) { return i % W == 0 || i % W == W - 1 || i / W == 0 || i / W == H - 1; }))
			for (int i : p)
				out[i] = 0;
	return out;
}

struct Pixels {
	std::vector<int> r, g, b, high;
	std::vector<double> sat;
	Bits on;
	explicit Pixels(const Canvas& c)
		: r(N), g(N), b(N), high(N), sat(N), on(N) {
		for (int i = 0; i < N; i++) {
			r[i] = ((c[i] >> 11) & 31) << 3, g[i] = ((c[i] >> 5) & 63) << 2, b[i] = (c[i] & 31) << 3;
			high[i] = std::max({r[i], g[i], b[i]}), on[i] = c[i] != 0;
			sat[i] = 1 - std::min({r[i], g[i], b[i]}) / (double)std::max(high[i], 1);
		}
	}
	double light(int i) const { return r[i] * 0.3 + g[i] * 0.59 + b[i] * 0.11; }
};

struct Box {
	int x0 = W, y0 = H, x1 = -1, y1 = -1; // inclusive
	explicit Box(const Bits& m) {
		for (int i = 0; i < N; i++)
			if (m[i])
				x0 = std::min(x0, i % W), x1 = std::max(x1, i % W), y0 = std::min(y0, i / W), y1 = std::max(y1, i / W);
	}
	bool any() const { return x1 >= 0; }
};

} // namespace

Bits grown(const Bits& m) {
	Bits out(N);
	for (int i = 0; i < N; i++)
		if (m[i])
			for (int y = std::max(0, i / W - 1); y <= std::min(H - 1, i / W + 1); y++)
				for (int x = std::max(0, i % W - 1); x <= std::min(W - 1, i % W + 1); x++)
					out[y * W + x] = 1;
	return out;
}

template <typename T>
static std::vector<T> turnedRound(const std::vector<T>& m) {
	std::vector<T> out(N);
	for (int i = 0; i < N; i++)
		out[i] = m[i / W * W + W - 1 - i % W];
	return out;
}
template <typename T>
static std::vector<T> moved(const std::vector<T>& m, int down, int right) {
	std::vector<T> out(N);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			if (const int u = x - right, v = y - down; u >= 0 && v >= 0 && u < W && v < H)
				out[y * W + x] = m[v * W + u];
	return out;
}
Bits turned(const Bits& m) {
	return turnedRound(m);
}
Canvas turned(const Canvas& c) {
	return turnedRound(c);
}
Bits shifted(const Bits& m, int down, int right) {
	return moved(m, down, right);
}
Canvas shifted(const Canvas& c, int down, int right) {
	return moved(c, down, right);
}

Bits eyeOf(const Canvas& open, const Canvas& shut) {
	const Pixels a(open), b(shut);
	const Bits d = where([&](int, int, int i) {
		return std::max({std::abs(a.r[i] - b.r[i]), std::abs(a.g[i] - b.g[i]), std::abs(a.b[i] - b.b[i])}) > 24 || a.on[i] != b.on[i];
	});
	Bits two(N); // only what fills a square of two
	for (int y = 0; y + 1 < H; y++)
		for (int x = 0; x + 1 < W; x++)
			if (const int i = y * W + x; d[i] && d[i + 1] && d[i + W] && d[i + W + 1])
				two[i] = two[i + 1] = two[i + W] = two[i + W + 1] = 1;
	const auto pieces = piecesOf(two);
	size_t most = 0;
	for (auto& p : pieces)
		most = std::max(most, p.size());
	Bits eye(N);
	for (auto& p : pieces)
		if (p.size() * 2 >= most)
			for (int i : p)
				eye[i] = 1;
	return grown(eye);
}

Bits hairByColor(const std::string& head, int view, const Canvas& c, const Bits& eye) {
	const char slot = head[0];
	const Pixels p(c);
	const auto &r = p.r, &g = p.g, &b = p.b, &hi = p.high;
	const auto& sat = p.sat;
	const Bits &full = p.on, core = shrunk(eye);
	const Box e(eye);
	// toward the camera: never the muzzle, below the eyes' middle and between their outer ends
	const bool front = view == 8 && e.any();
	const Bits face = where([&](int x, int y, int) { return front && y * 2 > e.y0 + e.y1 && x >= e.x0 && x <= e.x1; });
	const Bits on = where([&](int, int, int i) { return full[i] && !eye[i] && !face[i]; });
	auto red = [&](int i) { return sat[i] > 0.5 && r[i] > b[i] + 40; };
	const Bits soft = where([&](int, int, int i) { return on[i] && !red(i); });
	Bits m;
	auto add = [&](const Bits& also) {
		for (int i = 0; i < N; i++)
			m[i] = m[i] || also[i];
	};
	size_t least = 25;
	if (slot == 'b' && view == 9) {
		const Box f(full);
		m = where([&](int x, int, int i) { return full[i] && sat[i] < 0.56 && x > f.x0 + 4 && x < f.x1 - 4; });
		return filled(keep(m, 25), where([&](int, int, int i) { return full[i] && sat[i] < 0.62; }));
	}
	if (head == "b0") {
		m = keep(where([&](int, int, int i) { return on[i] && b[i] >= r[i] - 26 && sat[i] < 0.3 && hi[i] > 80; }), 25);
		m = spread(m, where([&](int, int, int i) { return on[i] && sat[i] < 0.4 && b[i] >= g[i] - 8; }), 2);
		if (view == 8)
			add(spread(m, where([&](int, int, int i) { return on[i] && sat[i] < 0.3 && hi[i] > 120; }), 4));
	} else if (head == "b4") {
		const bool f = view == 8;
		m = keep(where([&](int, int, int i) { return on[i] && sat[i] < (f ? 0.36 : 0.27) && hi[i] > 110 && (b[i] >= g[i] - 14 || f); }), 25);
		m = spread(m, where([&](int, int, int i) { return on[i] && sat[i] < 0.47 && (b[i] >= g[i] - 14 || (f && hi[i] > 150)) && hi[i] > 70; }), 3);
	} else if (head == "c4") {
		const Bits gold = where([&](int, int, int i) { return full[i] && r[i] > 180 && g[i] > 76 && (r[i] - b[i] > 84 || hi[i] > 240) && (!core[i] || r[i] > 205) && !face[i]; });
		m = keep(where([&](int, int, int i) { return on[i] && r[i] > 200 && g[i] > 100 && r[i] - b[i] > 70; }), 14);
		m = spread(m, gold, 6);
		const Bits f = filled(m, on);
		add(f);
		return keep(m, 12);
	} else if (slot == 'e') {
		m = keep(where([&](int, int, int i) { return on[i] && b[i] >= g[i] - 6 && b[i] >= r[i] - 16 && hi[i] > 60; }), 7);
		m = spread(m, where([&](int, int, int i) { return soft[i] && b[i] >= g[i] - 4 && sat[i] < 0.45; }), 2);
		m = spread(m, where([&](int, int, int i) { return full[i] && !core[i] && !face[i] && b[i] >= r[i] - 6 && hi[i] > 120 && !red(i); }), 2);
		if (view == 8)
			m = spread(m, where([&](int, int, int i) { return full[i] && !face[i] && b[i] > r[i] && hi[i] > 185 && sat[i] < 0.33; }), 2);
		least = 7;
	} else if (slot == 'f') {
		m = filled(where([&](int, int, int i) { return on[i] && r[i] > g[i] + 12 && b[i] > g[i] + 12 && b[i] > r[i] - 45 && hi[i] < 190; }), on);
		const Bits whole = holesFilled(m);
		Bits holes = where([&](int, int, int i) { return whole[i] && !m[i]; });
		const Bits big = keep(holes, 20);
		for (int i = 0; i < N; i++)
			m[i] = m[i] || (holes[i] && !big[i] && on[i]);
		// only pieces at the head's own outline (freckles are not)
		const Bits rim = grown(where([&](int, int, int i) { return !full[i]; }));
		Bits out(N);
		for (auto& q : piecesOf(m))
			if (q.size() >= 3 && std::any_of(q.begin(), q.end(), [&](int i) { return rim[i]; }))
				for (int i : q)
					out[i] = 1;
		return out;
	} else
		return Bits(N);
	if (slot == 'b' && view < 4 && e.any()) // the cream patch between her ear and brow
		m = spread(m, where([&](int x, int y, int i) { return on[i] && hi[i] > 190 && sat[i] < 0.32 && y < e.y0 + 8 && x < e.x0; }), 5);
	if (slot == 'b' && front) // the lit locks right of the eyes, cream in the game
		m = spread(m, where([&](int x, int y, int i) {
			return full[i] && !core[i] && hi[i] > 165 && sat[i] < 0.45 && y <= e.y1 - 2 && (x >= e.x1 - 1 || (y <= e.y0 + 2 && x * 2 > e.x0 + e.x1 && !eye[i]));
		}),
			7);
	const Bits f = filled(m, soft);
	add(f);
	return keep(m, least);
}

Bits hairInOutline(const std::string& head, const Canvas& c, const Bits& eye, const Bits* outline, const Bits* sad) {
	const Pixels p(c);
	return where([&](int, int, int i) {
		if (!p.on[i] || eye[i])
			return false;
		const bool horn = head[0] == 'c' && p.high[i] > 150 && p.sat[i] < 0.33;
		return (outline && (*outline)[i] && !horn) || (sad && (*sad)[i] && p.r[i] - p.g[i] < 42 && p.r[i] > 60);
	});
}

Canvas grayed(const std::string& head, int view, const Canvas& c, const Bits& hair, double dark, double light) {
	double lo = 72, hi = 208; // how dark and how light the gray goes
	switch (head[0]) {
		case 'b': lo = 70, hi = 196; break;
		case 'c': lo = 70, hi = 214; break;
		case 'e': lo = 78; break;
		case 'f': lo = 92; break;
		default: break;
	}
	const Pixels p(c);
	if (head == "g0" && view == 9) { // the back of Ron's head shows his tuft as one dark patch
		std::vector<double> v;
		for (int i = 0; i < N; i++)
			if (hair[i])
				v.push_back(p.light(i));
		if (v.empty())
			return c;
		std::sort(v.begin(), v.end());
		auto at = [&](double q) {
			const double k = q * (v.size() - 1);
			const size_t n = (size_t)k;
			return v[n] + (v[std::min(n + 1, v.size() - 1)] - v[n]) * (k - n);
		};
		dark = at(0.04), light = at(0.96), lo = 88, hi = 140;
	}
	Canvas out = c;
	for (int i = 0; i < N; i++) {
		if (!hair[i])
			continue;
		const double v = lo + std::clamp((p.light(i) - dark) / std::max(light - dark, 1.0), -0.1, 1.08) * (hi - lo);
		auto step = [](double x) { return (int)std::nearbyint(std::clamp(x, 0.0, 255.0)); };
		const uint16_t q = uint16_t(((step(v * 0.985) >> 3) << 11) | ((step(v) >> 2) << 5) | (step(v * 1.03) >> 3));
		out[i] = q ? q : 32;
	}
	return out;
}

} // namespace MadeArt::C1
