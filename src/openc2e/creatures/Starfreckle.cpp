/*
 * Starfreckle.cpp
 * openc2e (Zeetures)
 *
 * The starfreckle gene's look: see Starfreckle.h.
 */

#include "Starfreckle.h"

#include "common/backend/Backend.h"
#include "common/creaturesImage.h"
#include "common/devenv.h"
#include "imageManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <tuple>
#include <string>

namespace Starfreckle {

namespace {

bool readable(const Image& im) {
	return im && (im.format == if_rgb565 || im.format == if_rgb555 || im.format == if_rgba32);
}

// one pixel as 0-255 channels (false: see-through)
bool readPx(const Image& im, size_t i, float& r, float& g, float& b) {
	if (im.format == if_rgba32) {
		const uint8_t* p = im.data.data() + i * 4;
		if (p[3] == 0)
			return false;
		r = p[0], g = p[1], b = p[2];
		return true;
	}
	uint16_t v;
	std::memcpy(&v, im.data.data() + i * 2, 2);
	if (v == 0)
		return false;
	if (im.format == if_rgb565)
		r = ((v >> 11) & 31) * 255 / 31.f, g = ((v >> 5) & 63) * 255 / 63.f;
	else
		r = ((v >> 10) & 31) * 255 / 31.f, g = ((v >> 5) & 31) * 255 / 31.f;
	b = (v & 31) * 255 / 31.f;
	return true;
}

void writePx(Image& im, size_t i, float r, float g, float b) {
	const unsigned int R = (unsigned int)std::clamp(r, 0.f, 255.f), G = (unsigned int)std::clamp(g, 0.f, 255.f), B = (unsigned int)std::clamp(b, 0.f, 255.f);
	if (im.format == if_rgba32) {
		uint8_t* p = im.data.data() + i * 4;
		p[0] = (uint8_t)R, p[1] = (uint8_t)G, p[2] = (uint8_t)B;
		return;
	}
	uint16_t v = im.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
	if (v == 0)
		v = 1 << 5; // opaque black must not turn transparent
	std::memcpy(im.data.data() + i * 2, &v, 2);
}

float lumOf(float r, float g, float b) {
	return 0.299f * r + 0.587f * g + 0.114f * b;
}

float smooth01(float t) {
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3 - 2 * t);
}

// a number 0-1 from a seed and three counters (the same on every system)
float hash01(uint32_t seed, int a, int b) {
	uint32_t h = seed ^ (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u;
	h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
	return (h & 0xffff) / 65536.0f;
}

Image rgbaOf(int W, int H) {
	Image out;
	out.width = W, out.height = H, out.format = if_rgba32;
	out.data = shared_array<uint8_t>((size_t)W * H * 4);
	std::memset(out.data.data(), 0, (size_t)W * H * 4);
	return out;
}

using Path = std::vector<std::array<float, 2>>;

} // namespace

// ---- the marks ---------------------------------------------------------------

Marks marksOf(const Image& src, char part, int jx, int jy) {
	Marks m;
	if (!readable(src) || std::string("abcdefghijklmn").find(part) == std::string::npos)
		return m;
	const int W = (int)src.width, H = (int)src.height;
	m.W = W, m.H = H;
	m.mark.assign((size_t)W * H, 0.0f);
	std::vector<uint8_t> op((size_t)W * H, 0);
	double sx = 0, sy = 0, n = 0;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			float r, g, b;
			if (readPx(src, (size_t)y * W + x, r, g, b))
				op[(size_t)y * W + x] = 1, sx += x, sy += y, n++;
		}
	if (n < 12)
		return m; // (too small for any)
	auto opaque = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < H && op[(size_t)y * W + x]; };
	const float cx = (float)(sx / n), cy = (float)(sy / n);

	// The rosettes along a path (owner, 2026-12-19, after the first in-game
	// look: "small open rings made of tiny separate dots, like a lanternfish
	// or a firefly"): each a ring of 3-6 single-pixel dots (radius 1.6-2.3,
	// so about 4-5 px across, the middle dark), no two dots touching, so a
	// ring still reads as a ring at 100%; about one every 4.5 px along the path,
	// most in pairs either side of it, never touching another; and lone dots
	// scattered between them. The left and right limbs share a layout (their
	// seed).
	const char mirror = part == 'f' ? 'c' : part == 'g' ? 'd' : part == 'h' ? 'e' : part == 'k' ? 'i' : part == 'l' ? 'j' : part;
	const uint32_t seed = 0x9E3779B9u * (uint32_t)(mirror + 1);
	std::vector<std::array<float, 3>> centres; // (x, y, radius)
	// a dot, if it is on the creature and touches no other dot
	auto dot = [&](int x, int y, float v) {
		if (!opaque(x, y))
			return false;
		for (int ky = -1; ky <= 1; ky++)
			for (int kx = -1; kx <= 1; kx++)
				if (x + kx >= 0 && y + ky >= 0 && x + kx < W && y + ky < H && m.mark[(size_t)(y + ky) * W + x + kx] > 0)
					return false;
		m.mark[(size_t)y * W + x] = v;
		return true;
	};
	auto ring = [&](float mx, float my, float r, int n, float turn, float v, uint32_t salt) {
		for (int k = 0; k < n; k++) {
			const float a = turn + 6.2832f * k / n + (hash01(seed ^ salt, k, 1) - 0.5f) * 0.5f;
			dot((int)std::floor(mx + r * std::cos(a)), (int)std::floor(my + r * std::sin(a)), v * (0.8f + 0.2f * hash01(seed ^ salt, k, 2)));
		}
	};
	auto rosettes = [&](const Path& pts, float endShare) {
		if (pts.size() < 2)
			return;
		std::vector<float> cum(pts.size(), 0);
		for (size_t k = 1; k < pts.size(); k++)
			cum[k] = cum[k - 1] + std::hypot(pts[k][0] - pts[k - 1][0], pts[k][1] - pts[k - 1][1]);
		const float total = cum.back() * endShare;
		if (total < 3)
			return;
		auto at = [&](float t, float& px, float& py, float& tx, float& ty) {
			t = std::clamp(t, 0.0f, cum.back());
			size_t k = 1;
			while (k < pts.size() - 1 && cum[k] < t)
				k++;
			const float seg = std::max(1e-3f, cum[k] - cum[k - 1]), f = (t - cum[k - 1]) / seg;
			tx = (pts[k][0] - pts[k - 1][0]) / seg, ty = (pts[k][1] - pts[k - 1][1]) / seg;
			px = pts[k - 1][0] + (pts[k][0] - pts[k - 1][0]) * f, py = pts[k - 1][1] + (pts[k][1] - pts[k - 1][1]) * f;
		};
		auto h = [&](int i, int k) { return hash01(seed, i, k); };
		const float step = 4.5f;
		const int count = (int)(total / step) + 1;
		for (int i = 0; i < count; i++) {
			if (h(i, 0) > 0.88f)
				continue;
			float px, py, tx, ty;
			at((i + 0.5f) * step + (h(i, 1) - 0.5f) * step * 0.4f, px, py, tx, ty);
			const float nx = -ty, ny = tx;
			const bool pair = h(i, 2) < 0.8f;
			for (int side = 0; side < (pair ? 2 : 1); side++) {
				const float sg = pair ? (side ? -1.0f : 1.0f) : (h(i, 3) < 0.5f ? -1.0f : 1.0f);
				// (densest on the path: a lone one sits on it, a pair either side)
				const float off = pair ? (2.4f + 1.4f * h(i, 4 + side)) * sg : (h(i, 4) - 0.5f) * 1.5f;
				const float along = (h(i, 6 + side) - 0.5f) * 2.0f;
				const float mx = px + nx * off + tx * along, my = py + ny * off + ty * along;
				if (!opaque((int)mx, (int)my))
					continue;
				const float r = 1.6f + 0.7f * h(i, 8 + side);
				bool clear = true;
				for (auto& c : centres)
					if (std::hypot(c[0] - mx, c[1] - my) < r + c[2] + 1.0f)
						clear = false;
				if (!clear)
					continue;
				centres.push_back({mx, my, r});
				const int n = 3 + std::min(3, (int)(h(i, 14 + side) * 4)); // (3-6 dots)
				ring(mx, my, r, n, h(i, 10 + side) * 6.2832f, 0.8f + 0.2f * h(i, 12 + side), (uint32_t)(i * 2 + side + 1) * 2654435761u);
			}
		}
		// the lone dots between them, dimmer, a little farther out
		for (int i = 0; i < count; i++) {
			if (h(i, 20) > 0.85f)
				continue;
			float px, py, tx, ty;
			at((i + h(i, 21)) * step, px, py, tx, ty);
			const float off = (h(i, 22) - 0.5f) * 11.0f;
			const float mx = px - ty * off, my = py + tx * off;
			bool clear = true;
			for (auto& c : centres)
				if (std::hypot(c[0] - mx, c[1] - my) < c[2] + 1.2f)
					clear = false; // (never inside a ring)
			if (clear)
				dot((int)std::floor(mx), (int)std::floor(my), 0.55f + 0.25f * h(i, 23));
		}
	};

	if (part == 'a') {
		// the eyes: blue or green irises, and the whites and pupils round them
		m.eye.assign((size_t)W * H, 0);
		std::vector<int> stack;
		double ex = 0, ey = 0, en = 0;
		for (int y = 0; y < H; y++)
			for (int x = 0; x < W; x++) {
				float r, g, b;
				if (readPx(src, (size_t)y * W + x, r, g, b) && (b - std::max(r, g) > 25 || g - std::max(r, b) > 30))
					m.eye[(size_t)y * W + x] = 2, stack.push_back(y * W + x), ex += x, ey += y, en++;
			}
		if (en > 0) {
			ex /= en, ey /= en;
			while (!stack.empty()) {
				const int p = stack.back();
				stack.pop_back();
				const int x = p % W, y = p / W;
				const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
				for (auto& o : nb) {
					const int x2 = x + o[0], y2 = y + o[1];
					if (x2 < 0 || y2 < 0 || x2 >= W || y2 >= H || m.eye[(size_t)y2 * W + x2] || std::hypot(x2 - ex, y2 - ey) > 9)
						continue;
					float r, g, b;
					if (!readPx(src, (size_t)y2 * W + x2, r, g, b))
						continue;
					const float l = lumOf(r, g, b), ch = std::max({r, g, b}) - std::min({r, g, b});
					if ((l > 180 && ch < 50) || (l < 60 && ch < 40))
						m.eye[(size_t)y2 * W + x2] = 1, stack.push_back(y2 * W + x2);
				}
			}
		} else
			m.eye.clear();
		int eyeTop = H;
		for (size_t i = 0; i < m.eye.size(); i++)
			if (m.eye[i])
				eyeTop = std::min(eyeTop, (int)(i / W));
		// the top of the head, smoothed (hair sticks up from it)
		std::vector<float> top(W, -1), st(W, -1);
		for (int x = 0; x < W; x++)
			for (int y = 0; y < H; y++)
				if (opaque(x, y)) {
					top[x] = (float)y;
					break;
				}
		int x0 = W, x1 = -1;
		for (int x = 0; x < W; x++) {
			if (top[x] < 0)
				continue;
			float s = 0, c = 0;
			for (int k = -3; k <= 3; k++)
				if (x + k >= 0 && x + k < W && top[x + k] >= 0)
					s += top[x + k], c++;
			st[x] = s / c, x0 = std::min(x0, x), x1 = std::max(x1, x);
		}
		const float inset = 3.5f;
		if (en == 0 && x1 > x0) { // (no eyes to see: the face is the side away from the neck)
			const float side = jx < 0 ? 0 : (jx < cx - 0.1f * (x1 - x0) ? 1 : jx > cx + 0.1f * (x1 - x0) ? -1 : 0);
			ex = side == 0 ? cx : side > 0 ? x0 + 0.72f * (x1 - x0) : x1 - 0.72f * (x1 - x0);
			const int fx = std::clamp((int)std::lround(ex), 0, W - 1);
			eyeTop = st[fx] >= 0 ? (int)(st[fx] + inset + 7) : H;
		}
		if (x1 > x0) {
			// from the back of the head over the top to the middle of the
			// forehead, then down it to the brow (seen from the front: the
			// forehead alone)
			const int fx = std::clamp((int)std::lround(ex), 0, W - 1);
			const bool front = std::fabs(ex - cx) < 0.12f * (x1 - x0);
			Path pts;
			if (!front) {
				const int back = ex > cx ? x0 + (x1 - x0) / 8 : x1 - (x1 - x0) / 8, stp = ex > cx ? 2 : -2;
				for (int x = back; ex > cx ? x < fx : x > fx; x += stp)
					if (st[x] >= 0)
						pts.push_back({x + 0.5f, st[x] + inset});
			}
			if (st[fx] >= 0) {
				const float by = st[fx] + inset;
				pts.push_back({fx + 0.5f, by});
				pts.push_back({fx + 0.5f, by + std::clamp((eyeTop - 2.0f) - by, 2.0f, 6.0f)});
				// (from the forehead backwards, so the rosettes start there)
				std::reverse(pts.begin(), pts.end());
				rosettes(pts, 1.0f);
			}
		}
		// never on the eyes themselves
		for (size_t i = 0; i < m.eye.size(); i++)
			if (m.eye[i])
				m.mark[i] = 0;
		return m;
	}
	if (part == 'b') {
		// the spine: along the back, inset from the top edge
		std::vector<float> top(W, -1);
		int x0 = W, x1 = -1;
		for (int x = 0; x < W; x++)
			for (int y = 0; y < H; y++)
				if (opaque(x, y)) {
					top[x] = (float)y, x0 = std::min(x0, x), x1 = std::max(x1, x);
					break;
				}
		Path pts;
		for (int x = x0 + 1; x <= x1 - 1; x += 2) {
			float s = 0, c = 0;
			for (int k = -3; k <= 3; k++)
				if (x + k >= 0 && x + k < W && top[x + k] >= 0)
					s += top[x + k], c++;
			if (c > 0)
				pts.push_back({x + 0.5f, s / c + 3.5f});
		}
		rosettes(pts, 1.0f);
		return m;
	}
	// a limb or the tail: from its joint down the middle to its far end (the
	// hands, feet and tail tip to most of the way: the back of the hand, the
	// top of the foot)
	double xx = 0, yy = 0, xy = 0;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			if (opaque(x, y))
				xx += (x - cx) * (x - cx), yy += (y - cy) * (y - cy), xy += (x - cx) * (y - cy);
	const float ang = 0.5f * (float)std::atan2(2 * xy, xx - yy), ux = std::cos(ang), uy = std::sin(ang);
	float lo = 1e9f;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			if (opaque(x, y))
				lo = std::min(lo, (x - cx) * ux + (y - cy) * uy);
	const float ox = jx >= 0 ? jx + 0.5f : cx + ux * lo, oy = jy >= 0 ? jy + 0.5f : cy + uy * lo;
	float fx = ox, fy = oy, dmax = 0;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			if (opaque(x, y) && std::hypot(x + 0.5f - ox, y + 0.5f - oy) > dmax)
				dmax = std::hypot(x + 0.5f - ox, y + 0.5f - oy), fx = x + 0.5f, fy = y + 0.5f;
	if (dmax < 4)
		return m;
	const float dx = (fx - ox) / dmax, dy = (fy - oy) / dmax, nx = -dy, ny = dx;
	Path pts;
	for (float t = 0; t <= dmax - 1; t += 1.5f) {
		const float px = ox + dx * t, py = oy + dy * t;
		float a = 0, b = 0;
		while (a > -12 && opaque((int)(px + nx * (a - 1)), (int)(py + ny * (a - 1))))
			a -= 1;
		while (b < 12 && opaque((int)(px + nx * (b + 1)), (int)(py + ny * (b + 1))))
			b += 1;
		const float mid = opaque((int)px, (int)py) ? (a + b) / 2 : 0;
		pts.push_back({px + nx * mid, py + ny * mid});
	}
	const bool end = std::string("ehjln").find(part) != std::string::npos;
	rosettes(pts, end ? 0.85f : 1.0f);
	return m;
}

Image dayLook(const Image& src, const Marks& m, float amount) {
	if (!readable(src) || m.mark.empty() || amount <= 0)
		return src;
	Image out = src;
	const size_t bytes = (size_t)src.width * src.height * (src.format == if_rgba32 ? 4 : 2);
	out.data = shared_array<uint8_t>(bytes);
	std::memcpy(out.data.data(), src.data.data(), bytes);
	// pale: most of the way to white, a little of the glow's color
	const float pr = 255 * 0.6f + R * 0.4f, pg = 255 * 0.6f + G * 0.4f, pb = 255 * 0.6f + B * 0.4f;
	for (size_t i = 0; i < m.mark.size(); i++) {
		const float k = m.mark[i] * amount;
		float r, g, b;
		if (k <= 0 || !readPx(src, i, r, g, b))
			continue;
		writePx(out, i, r + (pr - r) * k, g + (pg - g) * k, b + (pb - b) * k);
	}
	return out;
}

Image glowPicture(const Marks& m) {
	if (m.mark.empty())
		return rgbaOf(1, 1); // (nothing: one see-through pixel)
	const int W = m.W, H = m.H;
	Image out = rgbaOf(W, H);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const size_t i = (size_t)y * W + x;
			// a little bloom: the 3 x 3 round each dot, faint, so the dots stay
			// apart and a ring's middle stays darker than the ring
			float s = 0;
			for (int ky = -1; ky <= 1; ky++)
				for (int kx = -1; kx <= 1; kx++)
					if ((kx || ky) && x + kx >= 0 && y + ky >= 0 && x + kx < W && y + ky < H)
						s += m.mark[(size_t)(y + ky) * W + x + kx] * (kx && ky ? 0.5f : 1.0f);
			const float v = m.mark[i], bloom = std::min(1.0f, s / 2.0f);
			const float a = std::clamp(v * 0.95f + bloom * 0.35f, 0.0f, 1.0f);
			if (a <= 0)
				continue;
			const float core = smooth01((v - 0.5f) * 2.0f) * 0.7f; // (the ring itself white-hot)
			uint8_t* p = out.data.data() + i * 4;
			p[0] = (uint8_t)(R + (255 - R) * core), p[1] = (uint8_t)(G + (255 - G) * core), p[2] = (uint8_t)(B + (255 - B) * core);
			p[3] = (uint8_t)std::lround(a * 255);
		}
	return out;
}

// ---- the eyes ------------------------------------------------------------------
// (Separate, as the owner asked, 2026-12-19: "I'm not totally sold on them
// glowing under any condition". To drop glowing eyes: eyeGlow always
// EYES_NORMAL, or remove eyePicture, eyeStrength and their two callers in
// SkeletalCreature, freckleEyes.)

namespace {
int s_eyeGlow = -1; // -1: not chosen in this run
constexpr EyeGlow DEFAULT_EYES = EYES_HALO; // (the owner's choice, 2026-12-19: the soft halo)
} // namespace

EyeGlow eyeGlow() {
	if (s_eyeGlow < 0) {
		const char* e = devenv("OPENC2E_STARFRECKLE_EYES");
		s_eyeGlow = e ? std::clamp(std::atoi(e), 0, 3) : (int)DEFAULT_EYES;
	}
	return (EyeGlow)s_eyeGlow;
}

void setEyeGlow(int mode) {
	s_eyeGlow = std::clamp(mode, 0, 3);
}

Image eyePicture(const Image& src, const Marks& m, EyeGlow how) {
	if (how == EYES_NORMAL || m.eye.empty() || !readable(src))
		return rgbaOf(1, 1); // (nothing: one see-through pixel)
	const int W = m.W, H = m.H;
	Image out = rgbaOf(W, H);
	auto put = [&](size_t i, int r, int g, int b, float a) {
		uint8_t* p = out.data.data() + i * 4;
		if (a * 255 <= p[3])
			return;
		p[0] = (uint8_t)r, p[1] = (uint8_t)g, p[2] = (uint8_t)b, p[3] = (uint8_t)std::lround(std::clamp(a, 0.0f, 1.0f) * 255);
	};
	auto opaque = [&](int x, int y) {
		float r, g, b;
		return x >= 0 && y >= 0 && x < W && y < H && readPx(src, (size_t)y * W + x, r, g, b);
	};
	double ex = 0, ey = 0, en = 0;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			if (m.eye[(size_t)y * W + x])
				ex += x, ey += y, en++;
	if (en == 0)
		return rgbaOf(1, 1);
	ex /= en, ey /= en;
	const float re = (float)std::sqrt(en / 3.1416);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const size_t i = (size_t)y * W + x;
			const int e = m.eye[i];
			if (how == EYES_WHITE) {
				if (e)
					put(i, 236, 244, 255, 1.0f); // (white, the pupil gone)
				else if (opaque(x, y))
					for (int k = 0; k < 4; k++) { // (a pixel of bloom round it)
						const int x2 = x + (k == 0) - (k == 1), y2 = y + (k == 2) - (k == 3);
						if (x2 >= 0 && y2 >= 0 && x2 < W && y2 < H && m.eye[(size_t)y2 * W + x2]) {
							put(i, 236, 244, 255, 0.35f);
							break;
						}
					}
			} else if (how == EYES_IRIS) {
				if (e == 2)
					put(i, R, G, B, 0.85f); // (the iris lit, the pupil and white as they are)
			} else if (how == EYES_HALO) {
				if (e || !opaque(x, y))
					continue; // (the eye itself unchanged)
				const float d = std::hypot(x + 0.5f - (float)ex, y + 0.5f - (float)ey) - re;
				if (d > 0 && d < 6)
					put(i, R, G, B, 0.5f * (1 - d / 6) * (1 - d / 6));
			}
		}
	return out;
}

PartPictures picturesFor(const std::shared_ptr<creaturesImage>& src, char part, const std::vector<std::array<int, 2>>& joints, float dayAmount) {
	// keyed by the picture itself, checked against a weak reference (as
	// imageManager's); the results kept while a creature holds them
	struct Entry {
		std::weak_ptr<creaturesImage> source, day, glow, eyes;
		bool hasEyes = false;
	};
	static std::map<std::tuple<const creaturesImage*, char, int, int>, Entry> cache;
	const EyeGlow how = eyeGlow();
	auto key = std::make_tuple(src.get(), part, (int)std::lround(dayAmount * 100), (int)how);
	if (auto& e = cache[key]; e.source.lock() == src) {
		PartPictures hit{e.day.lock(), e.glow.lock(), e.eyes.lock()};
		if (hit.day && hit.glow && (hit.eyes || !e.hasEyes))
			return hit;
	}
	if (cache.size() > 4096)
		for (auto it = cache.begin(); it != cache.end();)
			it = it->second.source.expired() ? cache.erase(it) : std::next(it);
	std::vector<Image> day, glow, eyes;
	bool anyEyes = false;
	for (unsigned int f = 0; f < src->numframes(); f++) {
		const Image& im = src->getImageForFrame(f);
		const int jx = f < joints.size() ? joints[f][0] : -1, jy = f < joints.size() ? joints[f][1] : -1;
		const Marks m = marksOf(im, part, jx, jy);
		day.push_back(dayLook(im, m, dayAmount));
		glow.push_back(glowPicture(m));
		if (part == 'a') {
			eyes.push_back(eyePicture(im, m, how));
			anyEyes |= eyes.back().width > 1;
		}
	}
	PartPictures out;
	out.day = imageManager::fromFrames(src->getName(), std::move(day));
	out.glow = imageManager::fromFrames(src->getName() + "-starfreckle", std::move(glow));
	if (anyEyes)
		out.eyes = imageManager::fromFrames(src->getName() + "-starfreckle-eyes", std::move(eyes));
	cache[key] = Entry{src, out.day, out.glow, out.eyes, anyEyes};
	return out;
}

// ---- the surge -------------------------------------------------------------------

float arousal(int adrenaline, int fear) {
	return std::clamp(std::max(adrenaline / 255.0f, 0.85f * fear / 255.0f), 0.0f, 1.0f);
}

float surgeFor(float a) {
	return smooth01((a - 0.3f) / 0.25f);
}

float surgeStep(float surge, float a, float seconds) {
	const float want = surgeFor(a);
	if (want > surge)
		return std::min(want, surge + seconds / 0.5f);
	return std::max(want, surge - seconds / 4.0f);
}

float glowStrength(float strength, float surge, bool asleep) {
	if (strength <= 0)
		return 0;
	const bool two = strength >= 1.0f;
	const float calm = (two ? 0.45f : 0.3f) * (asleep ? 0.35f : 1.0f), full = two ? 1.0f : 0.75f;
	return calm + (full - calm) * std::clamp(surge, 0.0f, 1.0f);
}

float haloStrength(float strength, float surge) {
	if (strength <= 0)
		return 0;
	return std::clamp(surge, 0.0f, 1.0f) * (strength >= 1.0f ? 0.2f : 0.13f);
}

float eyeStrength(float strength, float surge) {
	return strength >= 1.0f && eyeGlow() != EYES_NORMAL ? smooth01((surge - 0.85f) / 0.15f) : 0.0f;
}

// ---- drawing ----------------------------------------------------------------------

namespace {
struct Drawn {
	std::shared_ptr<creaturesImage> image;
	unsigned int frame;
	int x, y;
	float alpha;
	size_t coverFrom; // (the covers drawn after it: s_covers from here on)
};
struct Cover {
	std::shared_ptr<creaturesImage> image;
	unsigned int frame;
	int x, y, w, h;
	bool mirror;
};
struct Halo {
	float x, y, r, k;
};
std::vector<Drawn> s_drawn;
std::vector<Halo> s_halos;
std::vector<Cover> s_covers;

// the glow's picture with the pixels under later pictures left out, or
// false if none of them covers it
bool uncovered(const Drawn& d, Image& out) {
	const Image& src = d.image->images[d.frame];
	if (src.format != if_rgba32 || !src.data)
		return false;
	const int W = (int)src.width, H = (int)src.height;
	std::vector<const Cover*> over;
	for (size_t j = d.coverFrom; j < s_covers.size(); j++) {
		const Cover& c = s_covers[j];
		if (c.x < d.x + W && d.x < c.x + c.w && c.y < d.y + H && d.y < c.y + c.h)
			over.push_back(&c);
	}
	if (over.empty())
		return false;
	out = rgbaOf(W, H);
	std::memcpy(out.data.data(), src.data.data(), (size_t)W * H * 4);
	bool any = false;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			uint8_t* p = out.data.data() + ((size_t)y * W + x) * 4;
			if (p[3] == 0)
				continue;
			const int sx = d.x + x, sy = d.y + y;
			for (const Cover* c : over) {
				if (sx < c->x || sy < c->y || sx >= c->x + c->w || sy >= c->y + c->h)
					continue;
				const int cw = (int)c->image->width(c->frame), ch = (int)c->image->height(c->frame);
				int u = (int)((long)(sx - c->x) * cw / c->w), v = (int)((long)(sy - c->y) * ch / c->h);
				if (c->mirror)
					u = cw - 1 - u;
				if (u >= 0 && v >= 0 && u < cw && v < ch && !c->image->transparentAt(c->frame, u, v)) {
					p[3] = 0, any = true;
					break;
				}
			}
		}
	return any;
}
} // namespace

void beginDraw() {
	s_drawn.clear();
	s_halos.clear();
	s_covers.clear();
}

bool noting() {
	static const bool off = devenv("OPENC2E_FRECKLE_NO_COVER") != nullptr; // (developer aid: as before, to compare)
	return !off && !s_drawn.empty();
}

void noteCover(const std::shared_ptr<creaturesImage>& image, unsigned int frame, int x, int y, bool mirror, int drawW, int drawH) {
	if (!s_drawn.empty() && image && frame < image->numframes() && drawW > 0 && drawH > 0)
		s_covers.push_back({image, frame, x, y, drawW, drawH, mirror});
}

void noteGlow(const std::shared_ptr<creaturesImage>& image, unsigned int frame, int x, int y, float alpha) {
	if (image && alpha > 0.01f && frame < image->numframes() && image->width(frame) > 1)
		s_drawn.push_back({image, frame, x, y, alpha, s_covers.size()});
}

void noteHalo(float x, float y, float radius, float strength) {
	if (strength > 0.01f)
		s_halos.push_back({x, y, radius, strength});
}

void drawAfterNight(RenderTarget* surface, float dark) {
	if (dark > 0.01f) {
		// the soft light first, then the marks over it
		static creaturesImage halo;
		if (halo.images.empty()) {
			const int N = 64;
			Image im = rgbaOf(N, N);
			for (int y = 0; y < N; y++)
				for (int x = 0; x < N; x++) {
					const float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1, d2 = std::min(1.0f, dx * dx + dy * dy);
					uint8_t* o = im.data.data() + ((size_t)y * N + x) * 4;
					o[0] = (uint8_t)R, o[1] = (uint8_t)G, o[2] = (uint8_t)B;
					o[3] = (uint8_t)std::lround((1 - d2) * (1 - d2) * (1 - d2) * 255);
				}
			halo.images = {im};
			halo.textures.resize(1);
		}
		for (auto& h : s_halos) {
			RenderOptions opt;
			opt.additive = true;
			opt.smooth = true;
			opt.alpha = (uint8_t)std::lround(std::clamp(h.k * dark, 0.0f, 1.0f) * 255);
			opt.override_drawsize = true;
			opt.overridden_drawwidth = opt.overridden_drawheight = (int)(h.r * 2);
			surface->renderCreaturesImage(halo, 0, (int)(h.x - h.r), (int)(h.y - h.r), opt);
		}
		for (auto& d : s_drawn) {
			RenderOptions opt;
			opt.additive = true;
			opt.alpha = (uint8_t)std::lround(std::clamp(d.alpha * dark, 0.0f, 1.0f) * 255);
			if (opt.alpha <= 2)
				continue;
			Image part;
			if (uncovered(d, part)) {
				creaturesImage shown;
				shown.images = {part};
				shown.textures.resize(1);
				surface->renderCreaturesImage(shown, 0, d.x, d.y, opt);
			} else
				surface->renderCreaturesImage(d.image, d.frame, d.x, d.y, opt);
		}
	}
	s_drawn.clear();
	s_halos.clear();
	s_covers.clear();
}

} // namespace Starfreckle
