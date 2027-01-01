#include "ImageUtils.h"
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <cstring>
#include <tuple>
#include "blkImage.h"
#include "bmpImage.h"
#include "c16Image.h"
#include "charsetdta.h"
#include "common/Ascii.h"
#include "common/Exception.h"
#include "common/io/SpanReader.h"
#include "common/mappedfile.h"
#include "s16Image.h"
#include "sprImage.h"
#include "pngImage.h"

#include <filesystem>

namespace fs = std::filesystem;

namespace ImageUtils {

MultiImage ReadImage(const fs::path& path) {
	if (!fs::exists(path)) {
		throw_exception("File {:?} doesn't exist", path.string());
	}

	auto ext = to_ascii_lowercase(path.extension());

	mappedfile m(path);
	SpanReader in(m);
	if (ext == ".spr") {
		return ReadSprFile(in);
	}
	if (ext == ".s16" || ext == ".photo") {
		return ReadS16File(in);
	}
	if (ext == ".c16") {
		return ReadC16File(in);
	}
	if (ext == ".blk") {
		return {ReadBlkFile(in)};
	}
	if (ext == ".bmp") {
		return {ReadBmpFile(in)};
	}
	if (ext == ".png") {
		return ReadPngFile(in);
	}

	auto filename = path.filename();
	filename = to_ascii_lowercase(filename);

	if (filename == "charset.dta" || filename == "eurocharset.dta") {
		return ReadCharsetDtaFile(in);
	}

	throw_exception("Don't know how to read image {:?}", path.string());
}

bool IsBackground(const MultiImage& images) {
	if (images.size() == 464 || images.size() == 928) {
		for (const auto& image : images) {
			if (image.width != 144 || image.height != 150) {
				return false;
			}
		}
		return true;
	}
	return false;
}

Image StitchBackground(const MultiImage& images) {
	if (!IsBackground(images)) {
		throw Exception("Stitching non-background images not implemented");
	}

	const int sprwidth = 144;
	const int sprheight = 150;
	const int widthinsprites = 58;
	const unsigned int heightinsprites = [&] {
		if (images.size() == 464)
			return 8;
		if (images.size() == 928)
			return 16;
		throw Exception("Number of frames should be 464 or 928");
	}();
	const int bytes_per_pixel = [&] {
		if (images[0].format == if_index8)
			return 1;
		if (images[0].format == if_rgb555 || images[0].format == if_rgb565)
			return 2;
		throw Exception("Format should be 8-bit, RGB555, or RGB565");
	}();
	const int totalwidth = sprwidth * widthinsprites;
	const int totalheight = sprheight * heightinsprites;

	Image newimage;
	newimage.width = totalwidth;
	newimage.height = totalheight;
	newimage.format = images[0].format;
	newimage.palette = images[0].palette;
	newimage.data = shared_array<uint8_t>(totalwidth * totalheight * bytes_per_pixel);

	for (unsigned int i = 0; i < heightinsprites; i++) {
		for (int j = 0; j < widthinsprites; j++) {
			const unsigned int whereweare = j * heightinsprites + i;
			uint8_t* sprite = (uint8_t*)images[whereweare].data.data();
			for (int blocky = 0; blocky < sprheight; blocky++) {
				uint8_t* start = &newimage.data[(i * sprheight + blocky) * totalwidth * bytes_per_pixel + j * sprwidth * bytes_per_pixel];
				std::copy(&sprite[blocky * sprwidth * bytes_per_pixel], &sprite[blocky * sprwidth * bytes_per_pixel + sprwidth * bytes_per_pixel], start);
			}
		}
	}

	return newimage;
}

Image Stipple(const Image& oldimage) {
	Image newimage = oldimage;
	newimage.data = shared_array<uint8_t>(oldimage.data.size());
	std::memcpy(newimage.data.data(), oldimage.data.data(), oldimage.data.size());
	int bpp = oldimage.format == if_index8 ? 1 : oldimage.format == if_rgba32 ? 4 : (oldimage.format == if_bgr24 || oldimage.format == if_rgb24) ? 3 : 2;
	for (int y = 0; y < oldimage.height; y++)
		for (int x = (y + 1) % 2; x < oldimage.width; x += 2)
			std::memset(newimage.data.data() + ((size_t)y * oldimage.width + x) * bpp, 0, bpp); // 0 is transparent in each format
	return newimage;
}

void MuteColour(float& r, float& g, float& b, float grey, float lift) {
	float l = 0.299f * r + 0.587f * g + 0.114f * b;
	r += (l - r) * grey, g += (l - g) * grey, b += (l - b) * grey;
	r += (255 - r) * lift, g += (255 - g) * lift, b += (255 - b) * lift;
}

void TingeColour(float& r, float& g, float& b, int tr, int tg, int tb, float amount) {
	// the target colour at this pixel's lightness, mixed in
	const float tl = std::max(1.0f, 0.299f * tr + 0.587f * tg + 0.114f * tb);
	float l = 0.299f * r + 0.587f * g + 0.114f * b;
	float k = l / tl;
	r += (tr * k - r) * amount, g += (tg * k - g) * amount, b += (tb * k - b) * amount;
}

Image QuarterTurn(const Image& src, int quarters) {
	quarters = ((quarters % 4) + 4) % 4;
	if (quarters == 0 || !src)
		return src;
	const int bpp = src.format == if_index8 ? 1 : src.format == if_rgba32 ? 4 : (src.format == if_bgr24 || src.format == if_rgb24) ? 3 : 2;
	const int w = src.width, h = src.height;
	Image out = src;
	out.width = quarters == 2 ? w : h;
	out.height = quarters == 2 ? h : w;
	out.data = shared_array<uint8_t>((size_t)w * h * bpp);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			// where (x, y) goes: a quarter clockwise is (h-1-y, x)
			int nx, ny;
			if (quarters == 1)
				nx = h - 1 - y, ny = x;
			else if (quarters == 2)
				nx = w - 1 - x, ny = h - 1 - y;
			else
				nx = y, ny = w - 1 - x;
			std::memcpy(out.data.data() + ((size_t)ny * out.width + nx) * bpp, src.data.data() + ((size_t)y * w + x) * bpp, bpp);
		}
	return out;
}

// What each 16-bit color becomes, kept while pictures are colored the same way
// (a creature's few hundred frames one after another): each color is worked
// out once, not at every pixel (performance, 2026-12-24). 0, see-through,
// never comes out, so it stands for one not worked out yet.
namespace {
template <typename Key>
struct ColorMemo {
	Key key{};
	std::vector<uint16_t> to;
	uint16_t* forKey(const Key& k) {
		if (to.empty() || !(k == key)) {
			to.assign(65536, 0);
			key = k;
		}
		return to.data();
	}
};
} // namespace

Image Mute(const Image& src, float grey, float lift) {
	const bool sixteen = src.format == if_rgb565 || src.format == if_rgb555;
	const bool rgba = src.format == if_rgba32;
	if (!sixteen && !rgba)
		return src;
	Image out = src;
	const size_t n = (size_t)src.width * src.height;
	const int bpp = rgba ? 4 : 2;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	auto mute = [&](float& r, float& g, float& b) { MuteColour(r, g, b, grey, lift); };
	static thread_local ColorMemo<std::tuple<imageformat, float, float>> memo;
	uint16_t* const known = sixteen ? memo.forKey({src.format, grey, lift}) : nullptr;
	for (size_t i = 0; i < n; i++) {
		uint8_t* p = out.data.data() + i * bpp;
		if (rgba) {
			if (p[3] == 0)
				continue;
			float r = p[0], g = p[1], b = p[2];
			mute(r, g, b);
			p[0] = (uint8_t)std::clamp(r, 0.f, 255.f), p[1] = (uint8_t)std::clamp(g, 0.f, 255.f), p[2] = (uint8_t)std::clamp(b, 0.f, 255.f);
			continue;
		}
		uint16_t v;
		std::memcpy(&v, p, 2);
		if (v == 0)
			continue; // transparent
		if (known[v]) {
			std::memcpy(p, &known[v], 2);
			continue;
		}
		const uint16_t was = v;
		float r, g, b;
		if (src.format == if_rgb565)
			r = ((v >> 11) & 31) * 255 / 31.f, g = ((v >> 5) & 63) * 255 / 63.f;
		else
			r = ((v >> 10) & 31) * 255 / 31.f, g = ((v >> 5) & 31) * 255 / 31.f;
		b = (v & 31) * 255 / 31.f;
		mute(r, g, b);
		unsigned int R = (unsigned int)std::clamp(r, 0.f, 255.f), G = (unsigned int)std::clamp(g, 0.f, 255.f), B = (unsigned int)std::clamp(b, 0.f, 255.f);
		v = src.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
		if (v == 0)
			v = 1 << 5; // opaque black must not turn transparent
		known[was] = v;
		std::memcpy(p, &v, 2);
	}
	return out;
}

// one pixel of a 16-bit or 32-bit picture, read and written as 0-255
// channels (false: see-through)
static bool readPixel(const Image& src, const uint8_t* p, float& r, float& g, float& b) {
	if (src.format == if_rgba32) {
		if (p[3] == 0)
			return false;
		r = p[0], g = p[1], b = p[2];
		return true;
	}
	uint16_t v;
	std::memcpy(&v, p, 2);
	if (v == 0)
		return false;
	if (src.format == if_rgb565)
		r = ((v >> 11) & 31) * 255 / 31.f, g = ((v >> 5) & 63) * 255 / 63.f;
	else
		r = ((v >> 10) & 31) * 255 / 31.f, g = ((v >> 5) & 31) * 255 / 31.f;
	b = (v & 31) * 255 / 31.f;
	return true;
}

void AddColours(const Image& src, double& r, double& g, double& b, double& n) {
	const bool rgba = src.format == if_rgba32;
	if (!rgba && src.format != if_rgb565 && src.format != if_rgb555)
		return;
	const int bpp = rgba ? 4 : 2;
	for (size_t i = 0, count = (size_t)src.width * src.height; i < count; i++) {
		float pr, pg, pb;
		if (readPixel(src, src.data.data() + i * bpp, pr, pg, pb))
			r += pr, g += pg, b += pb, n++;
	}
}

Image ScaleChannels(const Image& src, float kr, float kg, float kb) {
	const bool rgba = src.format == if_rgba32;
	if (!rgba && src.format != if_rgb565 && src.format != if_rgb555)
		return src;
	Image out = src;
	const size_t n = (size_t)src.width * src.height;
	const int bpp = rgba ? 4 : 2;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	for (size_t i = 0; i < n; i++) {
		uint8_t* p = out.data.data() + i * bpp;
		float r, g, b;
		if (!readPixel(src, p, r, g, b))
			continue;
		const unsigned int R = (unsigned int)std::clamp(r * kr, 0.f, 255.f), G = (unsigned int)std::clamp(g * kg, 0.f, 255.f), B = (unsigned int)std::clamp(b * kb, 0.f, 255.f);
		if (rgba) {
			p[0] = (uint8_t)R, p[1] = (uint8_t)G, p[2] = (uint8_t)B;
			continue;
		}
		uint16_t v = src.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
		if (v == 0)
			v = 1 << 5; // opaque black must not turn transparent
		std::memcpy(p, &v, 2);
	}
	return out;
}

void PigmentColour(float& r, float& g, float& b, int dr, int dg, int db, int turn, int swap) {
	auto shift = [](float v, int d) {
		const float x = std::clamp(v / 255.0f, 0.0f, 1.0f);
		return std::clamp(v + (float)d * 4 * x * (1 - x), 0.0f, 255.0f);
	};
	r = shift(r, dr), g = shift(g, dg), b = shift(b, db);
	const float t = (float)std::abs(turn) / 128.0f, s = (float)swap / 128.0f;
	const bool on = turn > 0; // (the direction: see the header)
	const float r1 = (on ? g : b) * t + r * (1 - t), g1 = (on ? b : r) * t + g * (1 - t), b1 = (on ? r : g) * t + b * (1 - t);
	r = b1 * s + r1 * (1 - s), g = g1, b = r1 * s + b1 * (1 - s);
}

Image Pigment(const Image& src, int dr, int dg, int db, int turn, int swap) {
	const bool rgba = src.format == if_rgba32;
	if (!rgba && src.format != if_rgb565 && src.format != if_rgb555)
		return src;
	Image out = src;
	const size_t n = (size_t)src.width * src.height;
	const int bpp = rgba ? 4 : 2;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	static thread_local ColorMemo<std::tuple<imageformat, int, int, int, int, int>> memo;
	uint16_t* const known = rgba ? nullptr : memo.forKey({src.format, dr, dg, db, turn, swap});
	for (size_t i = 0; i < n; i++) {
		uint8_t* p = out.data.data() + i * bpp;
		uint16_t was = 0;
		if (!rgba) {
			std::memcpy(&was, p, 2);
			if (known[was]) {
				std::memcpy(p, &known[was], 2);
				continue;
			}
		}
		float r, g, b;
		if (!readPixel(src, p, r, g, b))
			continue;
		PigmentColour(r, g, b, dr, dg, db, turn, swap);
		const unsigned int R = (unsigned int)std::lround(r), G = (unsigned int)std::lround(g), B = (unsigned int)std::lround(b);
		if (rgba) {
			p[0] = (uint8_t)R, p[1] = (uint8_t)G, p[2] = (uint8_t)B;
			continue;
		}
		uint16_t now = src.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
		if (now == 0)
			now = 1 << 5; // opaque black must not turn transparent
		known[was] = now;
		std::memcpy(p, &now, 2);
	}
	return out;
}

Image Tinge(const Image& src, int tr, int tg, int tb, float amount) {
	const bool sixteen = src.format == if_rgb565 || src.format == if_rgb555;
	const bool rgba = src.format == if_rgba32;
	if (!sixteen && !rgba)
		return src;
	Image out = src;
	const size_t n = (size_t)src.width * src.height;
	const int bpp = rgba ? 4 : 2;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	auto tinge = [&](float& r, float& g, float& b) { TingeColour(r, g, b, tr, tg, tb, amount); };
	static thread_local ColorMemo<std::tuple<imageformat, int, int, int, float>> memo;
	uint16_t* const known = sixteen ? memo.forKey({src.format, tr, tg, tb, amount}) : nullptr;
	for (size_t i = 0; i < n; i++) {
		uint8_t* p = out.data.data() + i * bpp;
		if (rgba) {
			if (p[3] == 0)
				continue;
			float r = p[0], g = p[1], b = p[2];
			tinge(r, g, b);
			p[0] = (uint8_t)std::clamp(r, 0.f, 255.f), p[1] = (uint8_t)std::clamp(g, 0.f, 255.f), p[2] = (uint8_t)std::clamp(b, 0.f, 255.f);
			continue;
		}
		uint16_t v;
		std::memcpy(&v, p, 2);
		if (v == 0)
			continue; // transparent
		if (known[v]) {
			std::memcpy(p, &known[v], 2);
			continue;
		}
		const uint16_t was = v;
		float r, g, b;
		if (src.format == if_rgb565)
			r = ((v >> 11) & 31) * 255 / 31.f, g = ((v >> 5) & 63) * 255 / 63.f;
		else
			r = ((v >> 10) & 31) * 255 / 31.f, g = ((v >> 5) & 31) * 255 / 31.f;
		b = (v & 31) * 255 / 31.f;
		tinge(r, g, b);
		unsigned int R = (unsigned int)std::clamp(r, 0.f, 255.f), G = (unsigned int)std::clamp(g, 0.f, 255.f), B = (unsigned int)std::clamp(b, 0.f, 255.f);
		v = src.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
		if (v == 0)
			v = 1 << 5; // opaque black must not turn transparent
		known[was] = v;
		std::memcpy(p, &v, 2);
	}
	return out;
}

Image Overlay(const Image& src, const Image& over) {
	auto bytes = [](const Image& im) { return im.format == if_rgba32 ? 4 : im.format == if_rgb565 || im.format == if_rgb555 ? 2 : 0; };
	const int bpp = bytes(src), obpp = bytes(over);
	if (!bpp || !obpp || src.width != over.width || src.height != over.height)
		return src;
	Image out = src;
	const size_t n = (size_t)src.width * src.height;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	for (size_t i = 0; i < n; i++) {
		const uint8_t* q = over.data.data() + i * obpp;
		unsigned int r, g, b;
		if (obpp == 4) {
			if (q[3] == 0)
				continue;
			r = q[0], g = q[1], b = q[2];
		} else {
			uint16_t v;
			std::memcpy(&v, q, 2);
			if (v == 0)
				continue;
			const bool six = over.format == if_rgb565;
			r = ((v >> (six ? 11 : 10)) & 31) * 255 / 31, g = six ? ((v >> 5) & 63) * 255 / 63 : ((v >> 5) & 31) * 255 / 31, b = (v & 31) * 255 / 31;
		}
		uint8_t* p = out.data.data() + i * bpp;
		if (bpp == 4) {
			p[0] = (uint8_t)r, p[1] = (uint8_t)g, p[2] = (uint8_t)b, p[3] = 255;
			continue;
		}
		uint16_t v = src.format == if_rgb565 ? (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)) : (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
		if (v == 0)
			v = 1 << 5; // opaque black must not turn transparent
		std::memcpy(p, &v, 2);
	}
	return out;
}

// The speckled morph's jaguar print (owner, 2026-12-18, from a picture of
// one): thick, uneven dark rings open on one side (C and horseshoe shapes,
// some broken in two) round a rust-brown middle that shows through the gap,
// with a few solid blobs between, over the picture's opaque pixels only.
// The rust is shaded by the picture's own light and dark, so the print
// follows its modelling. opacity (0-1) is how strongly both cover its own
// colours. The same seed gives the same print, in place, in every frame.
Image Rosettes(const Image& src, float opacity, uint32_t seed) {
	const bool sixteen = src.format == if_rgb565 || src.format == if_rgb555;
	const bool rgba = src.format == if_rgba32;
	if ((!sixteen && !rgba) || opacity <= 0)
		return src;
	const int W = (int)src.width, H = (int)src.height, bpp = rgba ? 4 : 2;
	auto opaque = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= W || y >= H)
			return false;
		const uint8_t* p = src.data.data() + ((size_t)y * W + x) * bpp;
		if (rgba)
			return p[3] != 0;
		uint16_t v;
		std::memcpy(&v, p, 2);
		return v != 0;
	};
	auto hash = [&](int a, int b, int k) {
		uint32_t h = seed ^ (uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ (uint32_t)k * 83492791u;
		h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
		return (h & 0xffff) / 65536.0f;
	};
	std::vector<float> dark((size_t)W * H, 0.0f), rust((size_t)W * H, 0.0f);
	auto put = [&](std::vector<float>& v, int x, int y) {
		if (opaque(x, y))
			v[(size_t)y * W + x] = 1.0f;
	};
	auto angleApart = [](float a, float b) { return std::fabs(std::remainder(a - b, 6.2832f)); };
	// one rosette or blob a cell, the rows staggered
	const int cell = 14;
	for (int cy = -1; cy <= H / cell + 1; cy++)
		for (int cx = -1; cx <= W / cell + 1; cx++) {
			const float mx = (cx + 0.35f + 0.3f * hash(cx, cy, 2) + 0.5f * (((cy % 2) + 2) % 2)) * cell;
			const float my = (cy + 0.35f + 0.3f * hash(cx, cy, 3)) * cell;
			if (hash(cx, cy, 1) > 0.8f) { // a solid blob
				const float r = 1.6f + hash(cx, cy, 4) * 1.0f, sx = 0.8f + hash(cx, cy, 5) * 0.5f;
				for (int y = (int)(my - r - 2); y <= (int)(my + r + 2); y++)
					for (int x = (int)(mx - r * 1.4f - 2); x <= (int)(mx + r * 1.4f + 2); x++)
						if (std::hypot((x + 0.5f - mx) / sx, y + 0.5f - my) <= r)
							put(dark, x, y);
				continue;
			}
			// a ring: its radius and thickness uneven round it, open at a
			// gap (and sometimes broken across), its middle rust-brown,
			// set a little toward the gap
			const float R = 4.2f + hash(cx, cy, 6) * 1.4f, T = R * (0.55f + hash(cx, cy, 7) * 0.2f);
			const float p1 = hash(cx, cy, 8) * 6.2832f, p2 = hash(cx, cy, 9) * 6.2832f, p3 = hash(cx, cy, 10) * 6.2832f;
			const float gap = hash(cx, cy, 11) * 6.2832f, gapHalf = 0.35f + hash(cx, cy, 12) * 0.45f;
			const bool broken = hash(cx, cy, 13) < 0.35f;
			const float gap2 = gap + 3.1416f + (hash(cx, cy, 14) - 0.5f) * 1.4f;
			const float fx = mx + std::cos(gap) * R * 0.2f, fy = my + std::sin(gap) * R * 0.2f;
			for (int y = (int)(my - R - T - 2); y <= (int)(my + R + T + 2); y++)
				for (int x = (int)(mx - R - T - 2); x <= (int)(mx + R + T + 2); x++) {
					const float dx = x + 0.5f - mx, dy = y + 0.5f - my, d = std::hypot(dx, dy), th = std::atan2(dy, dx);
					const float r = R * (1 + 0.1f * std::sin(3 * th + p1) + 0.05f * std::sin(5 * th + p2));
					const float t = T * (0.6f + 0.55f * (0.5f + 0.5f * std::sin(th + p3)));
					const bool open = angleApart(th, gap) < gapHalf || (broken && angleApart(th, gap2) < 0.25f);
					if (!open && d >= r - t * 0.65f && d <= r + t * 0.35f)
						put(dark, x, y);
					else if ((d < r - t * 0.5f || (open && d < r)) && std::hypot(x + 0.5f - fx, y + 0.5f - fy) < r * 0.78f)
						put(rust, x, y);
				}
		}
	Image out = src;
	out.data = shared_array<uint8_t>((size_t)W * H * bpp);
	std::memcpy(out.data.data(), src.data.data(), (size_t)W * H * bpp);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const float a = dark[(size_t)y * W + x] * opacity, f = rust[(size_t)y * W + x] * opacity;
			if (a <= 0 && f <= 0)
				continue;
			uint8_t* p = out.data.data() + ((size_t)y * W + x) * bpp;
			float r, g, b;
			uint16_t v = 0;
			if (rgba)
				r = p[0], g = p[1], b = p[2];
			else {
				std::memcpy(&v, p, 2);
				if (src.format == if_rgb565)
					r = ((v >> 11) & 31) * 255 / 31.f, g = ((v >> 5) & 63) * 255 / 63.f;
				else
					r = ((v >> 10) & 31) * 255 / 31.f, g = ((v >> 5) & 31) * 255 / 31.f;
				b = (v & 31) * 255 / 31.f;
			}
			const float lum = (r * 0.3f + g * 0.59f + b * 0.11f) / 160.0f;
			r += (std::min(255.f, 190 * lum) - r) * f, g += (std::min(255.f, 95 * lum) - g) * f, b += (std::min(255.f, 35 * lum) - b) * f;
			r += (28 - r) * a, g += (18 - g) * a, b += (16 - b) * a;
			r = std::clamp(r, 0.f, 255.f), g = std::clamp(g, 0.f, 255.f), b = std::clamp(b, 0.f, 255.f);
			if (rgba) {
				p[0] = (uint8_t)r, p[1] = (uint8_t)g, p[2] = (uint8_t)b;
				continue;
			}
			const unsigned int R = (unsigned int)r, G = (unsigned int)g, B = (unsigned int)b;
			v = src.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
			if (v == 0)
				v = 1 << 5; // opaque black must not turn transparent
			std::memcpy(p, &v, 2);
		}
	return out;
}

static float lumaOf(float r, float g, float b) {
	return 0.299f * r + 0.587f * g + 0.114f * b;
}

static void writePixel(const Image& src, uint8_t* p, float r, float g, float b) {
	const unsigned int R = (unsigned int)std::clamp(r, 0.f, 255.f), G = (unsigned int)std::clamp(g, 0.f, 255.f), B = (unsigned int)std::clamp(b, 0.f, 255.f);
	if (src.format == if_rgba32) {
		p[0] = (uint8_t)R, p[1] = (uint8_t)G, p[2] = (uint8_t)B;
		return;
	}
	uint16_t v = src.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
	if (v == 0)
		v = 1 << 5; // opaque black must not turn transparent
	std::memcpy(p, &v, 2);
}

void AddMidLuminance(const Image& src, double& sum, double& n) {
	const bool rgba = src.format == if_rgba32;
	if (!rgba && src.format != if_rgb565 && src.format != if_rgb555)
		return;
	const int bpp = rgba ? 4 : 2;
	for (size_t i = 0, count = (size_t)src.width * src.height; i < count; i++) {
		float r, g, b;
		if (!readPixel(src, src.data.data() + i * bpp, r, g, b))
			continue;
		const float l = lumaOf(r, g, b);
		if (l > 50 && l < 230) // (not the outlines or the brightest highlights)
			sum += l, n++;
	}
}

// The monochrome coat (owner, 2026-12-19: look B of the mock-ups, "shaded
// by region"). Each opaque pixel takes the tone at a lightness from its
// own: v = (its lightness / the part's middle lightness)^0.6, times the
// part's value, and on the body times up to 1 + belly toward the lowest
// rows. v under 1 darkens the tone toward black; over 1 lightens it toward
// white (white at 2.2). Kept as they were: near-black pixels (pupils, the
// mouth, outlines), on the head the irises (clearly blue or green) and
// the whites within 6 pixels of them, and with keepSkin pink bare skin,
// mostly (60%).
Image Monochrome(const Image& src, int tr, int tg, int tb, float value, float belly, bool keepSkin, bool keepEyes, float mean) {
	const bool rgba = src.format == if_rgba32;
	if (!rgba && src.format != if_rgb565 && src.format != if_rgb555)
		return src;
	const int W = (int)src.width, H = (int)src.height, bpp = rgba ? 4 : 2;
	const size_t n = (size_t)W * H;
	std::vector<float> R(n), G(n), B(n), L(n, -1.0f);
	int top = H, bottom = -1;
	double sum = 0, count = 0;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const size_t i = (size_t)y * W + x;
			if (!readPixel(src, src.data.data() + i * bpp, R[i], G[i], B[i]))
				continue;
			L[i] = lumaOf(R[i], G[i], B[i]);
			top = std::min(top, y), bottom = std::max(bottom, y);
		}
	if (bottom < 0)
		return src;
	if (mean <= 0) {
		AddMidLuminance(src, sum, count);
		mean = count > 0 ? (float)(sum / count) : 128.0f;
	}
	auto smooth01 = [](float t) {
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3 - 2 * t);
	};
	std::vector<uint8_t> iris(keepEyes ? n : 0, 0);
	if (keepEyes)
		for (size_t i = 0; i < n; i++)
			if (L[i] >= 0 && (B[i] - std::max(R[i], G[i]) > 25 || G[i] - std::max(R[i], B[i]) > 30))
				iris[i] = 1;
	Image out = src;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	for (int y = 0; y < H; y++) {
		// the body's belly: lighter over the lower part of the picture
		const float t = bottom > top ? (float)(y - top) / (bottom - top) : 0.5f;
		const float rowValue = value * (1.0f + belly * smooth01((t - 0.5f) / 0.4f));
		for (int x = 0; x < W; x++) {
			const size_t i = (size_t)y * W + x;
			if (L[i] < 0)
				continue;
			const float chroma = std::max({R[i], G[i], B[i]}) - std::min({R[i], G[i], B[i]});
			float keep = smooth01((50 - L[i]) / 18) * smooth01((40 - chroma) / 20);
			if (keepEyes) {
				if (iris[i])
					keep = 1;
				else if (L[i] > 205 && chroma < 40) // (an eye's white, next to its iris)
					for (int dy = -6; dy <= 6 && keep < 1; dy++)
						for (int dx = -6; dx <= 6; dx++) {
							const int xx = x + dx, yy = y + dy;
							if (xx >= 0 && yy >= 0 && xx < W && yy < H && iris[(size_t)yy * W + xx]) {
								keep = 1;
								break;
							}
						}
			}
			if (keepSkin && R[i] - B[i] > 25 && L[i] > 120 && R[i] - G[i] < 90) // (pink bare skin)
				keep = std::max(keep, 0.6f);
			if (keep >= 1)
				continue; // (as it was)
			const float v = std::pow(L[i] / mean, 0.6f) * rowValue;
			float r, g, b;
			if (v <= 1)
				r = tr * v, g = tg * v, b = tb * v;
			else {
				const float k = std::min(1.0f, (v - 1) / 1.2f);
				r = tr + (255 - tr) * k, g = tg + (255 - tg) * k, b = tb + (255 - tb) * k;
			}
			r += (R[i] - r) * keep, g += (G[i] - g) * keep, b += (B[i] - b) * keep;
			writePixel(src, out.data.data() + i * bpp, r, g, b);
		}
	}
	return out;
}

Image FillSpecks(const Image& src, int most) {
	const bool rgba = src.format == if_rgba32;
	if (!rgba && src.format != if_rgb565 && src.format != if_rgb555)
		return src;
	const int W = (int)src.width, H = (int)src.height, bpp = rgba ? 4 : 2;
	const size_t n = (size_t)W * H;
	std::vector<uint8_t> open(n); // see-through, not looked at yet
	for (size_t i = 0; i < n; i++) {
		float r, g, b;
		open[i] = !readPixel(src, src.data.data() + i * bpp, r, g, b);
	}
	std::vector<int> fill, group;
	for (size_t from = 0; from < n; from++) {
		if (!open[from])
			continue;
		group.assign(1, (int)from);
		open[from] = 0;
		bool shut = true;
		for (size_t k = 0; k < group.size(); k++) {
			const int x = group[k] % W, y = group[k] / W;
			if (x == 0 || y == 0 || x == W - 1 || y == H - 1)
				shut = false;
			for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
				const int xx = x + dx, yy = y + dy;
				if (xx < 0 || yy < 0 || xx >= W || yy >= H || !open[(size_t)yy * W + xx])
					continue;
				open[(size_t)yy * W + xx] = 0;
				group.push_back(yy * W + xx);
			}
		}
		if (shut && (int)group.size() <= most)
			fill.insert(fill.end(), group.begin(), group.end());
	}
	if (fill.empty())
		return src;
	Image out = src;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	for (int i : fill) {
		uint8_t* p = out.data.data() + (size_t)i * bpp;
		if (rgba)
			p[3] = 255;
		writePixel(src, p, 10, 10, 10);
	}
	return out;
}

// 0 at black, 1 at the middle, 2 at white, each a cool white's shade
void SnowColour(float& r, float& g, float& b, float middle) {
	static constexpr float shadow[3] = {78, 80, 92}, mid[3] = {212, 213, 218}, light[3] = {255, 255, 255}, contrast = 1.15f;
	const float l = lumaOf(r, g, b);
	const float v = l <= middle ? std::pow(std::max(l, 0.0f) / middle, contrast) : 1 + std::pow((l - middle) / std::max(60.0f, 255 - middle), 1 / contrast);
	float* const out[3] = {&r, &g, &b};
	for (int k = 0; k < 3; k++)
		*out[k] = v <= 1 ? shadow[k] + (mid[k] - shadow[k]) * v : mid[k] + (light[k] - mid[k]) * (v - 1);
}

std::vector<uint8_t> EyeArea(const Image& open, const Image& shut) {
	struct Px {
		std::vector<float> v[3];
		std::vector<uint8_t> solid;
	};
	auto read = [](const Image& im, Px& out) {
		const bool rgba = im.format == if_rgba32;
		if (!rgba && im.format != if_rgb565 && im.format != if_rgb555)
			return false;
		const size_t n = (size_t)im.width * im.height, bpp = rgba ? 4 : 2;
		for (auto& c : out.v)
			c.assign(n, 0.0f);
		out.solid.assign(n, 0);
		for (size_t i = 0; i < n; i++)
			out.solid[i] = readPixel(im, im.data.data() + i * bpp, out.v[0][i], out.v[1][i], out.v[2][i]);
		return true;
	};
	Px a, b;
	if (!read(open, a) || !read(shut, b))
		return {};
	const int w = (int)open.width, h = (int)open.height, sw = (int)shut.width, sh = (int)shut.height;
	auto apart = [&](size_t i, size_t j) { return std::fabs(a.v[0][i] - b.v[0][j]) + std::fabs(a.v[1][i] - b.v[1][j]) + std::fabs(a.v[2][i] - b.v[2][j]); };
	// (many are drawn a pixel or two off: C2EyeView.cpp)
	double best = -1;
	int offX = 0, offY = 0, solid = 0;
	for (size_t i = 0; i < a.solid.size(); i++)
		solid += a.solid[i];
	for (int step = 0; step < 49; step++) {
		// (square first, kept unless another is strictly better)
		const int k = (step + 24) % 49, dx = k % 7 - 3, dy = k / 7 - 3;
		double total = 0;
		int count = 0;
		for (int y = std::max(0, -dy); y < std::min(h, sh - dy); y++)
			for (int x = std::max(0, -dx); x < std::min(w, sw - dx); x++) {
				const size_t i = (size_t)y * w + x, j = (size_t)(y + dy) * sw + x + dx;
				if (a.solid[i] && b.solid[j])
					total += apart(i, j), count++;
			}
		if (count * 2 >= solid && count > 0 && (best < 0 || total / count < best))
			best = total / count, offX = dx, offY = dy;
	}
	if (best < 0)
		return {};
	std::vector<uint8_t> area((size_t)w * h, 0);
	int differs = 0;
	for (int y = std::max(0, -offY); y < std::min(h, sh - offY); y++)
		for (int x = std::max(0, -offX); x < std::min(w, sw - offX); x++) {
			const size_t i = (size_t)y * w + x, j = (size_t)(y + offY) * sw + x + offX;
			if (a.solid[i] && b.solid[j] && apart(i, j) > 60)
				area[i] = 1, differs++;
		}
	if (differs < 6 || differs * 2 > solid) // (no eyes shut, or another face altogether)
		return {};
	return area;
}

Image Snow(const Image& src, SnowEyes eyes, float mean, const std::vector<uint8_t>* eyeArea) {
	const bool head = eyes != NO_EYES;
	const bool rgba = src.format == if_rgba32;
	if (!rgba && src.format != if_rgb565 && src.format != if_rgb555)
		return src;
	const int W = (int)src.width, H = (int)src.height, bpp = rgba ? 4 : 2;
	const size_t n = (size_t)W * H;
	std::vector<float> R(n), G(n), B(n), L(n, -1.0f);
	for (size_t i = 0; i < n; i++)
		if (readPixel(src, src.data.data() + i * bpp, R[i], G[i], B[i]))
			L[i] = lumaOf(R[i], G[i], B[i]);
	auto chromaAt = [&](size_t i) { return std::max({R[i], G[i], B[i]}) - std::min({R[i], G[i], B[i]}); };
	// an iris: clearly blue or green (a grendel's: red, as its green lips by its
	// teeth were taken for one), with the white of an eye and its pupil near by
	// (a blue or green creature's fur has neither)
	const bool known = eyeArea && eyeArea->size() == n; // (where its eyes are)
	// all of an eye but its white: of any color, brown and gray too
	auto inEye = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= W || y >= H)
			return false;
		const size_t i = (size_t)y * W + x;
		return (*eyeArea)[i] && L[i] >= 0 && !(L[i] > 150 && chromaAt(i) < 45);
	};
	auto atEdge = [&](int x, int y) {
		for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
			if (x + dx < 0 || y + dy < 0 || x + dx >= W || y + dy >= H || !(*eyeArea)[(size_t)(y + dy) * W + x + dx])
				return true;
		return false;
	};
	auto isRed = [&](size_t i) { return R[i] > 100 && std::max(G[i], B[i]) < R[i] * 0.4f; };
	auto isIris = [&](int x, int y) {
		const size_t i = (size_t)y * W + x;
		if (known) {
			if (eyes == RED_EYES && isRed(i))
				return true;
			if (!inEye(x, y))
				return false;
			if (!(L[i] < 45 && chromaAt(i) < 60) && atEdge(x, y)) {
				// (the lid's edge has the fur's color; the eye's own edge is
				// like the eye beside it)
				int like = 0;
				for (int dy = -1; dy <= 1; dy++)
					for (int dx = -1; dx <= 1; dx++) {
						const size_t j = (size_t)(y + dy) * W + x + dx;
						like += (inEye(x + dx, y + dy) && !atEdge(x + dx, y + dy) && L[j] >= 45 && std::fabs(R[i] - R[j]) + std::fabs(G[i] - G[j]) + std::fabs(B[i] - B[j]) < 60);
					}
				if (like < 3)
					return false;
			}
			for (int dy = -4; dy <= 4; dy++)
				for (int dx = -4; dx <= 4; dx++) {
					const int xx = x + dx, yy = y + dy;
					if (xx < 0 || yy < 0 || xx >= W || yy >= H)
						continue;
					const size_t j = (size_t)yy * W + xx;
					if ((*eyeArea)[j] && L[j] >= 0 && L[j] < 70)
						return true; // (its pupil by it)
				}
			return false;
		}
		if (eyes == RED_EYES)
			return isRed(i); // (its orange markings are not)
		if (!(B[i] - std::max(R[i], G[i]) > 25 || G[i] - std::max(R[i], B[i]) > 30))
			return false;
		bool white = false, black = false;
		for (int dy = -5; dy <= 5; dy++)
			for (int dx = -5; dx <= 5; dx++) {
				const int xx = x + dx, yy = y + dy;
				if (xx < 0 || yy < 0 || xx >= W || yy >= H || L[(size_t)yy * W + xx] < 0)
					continue;
				const size_t j = (size_t)yy * W + xx;
				white = white || (L[j] > 200 && chromaAt(j) < 45);
				black = black || L[j] < 45;
			}
		return white && black;
	};
	// the mean lightness of the opaque pixels round one, from running sums
	const int reach = std::max(3, std::min(W, H) / 7);
	std::vector<double> sums((size_t)(W + 1) * (H + 1), 0), counts((size_t)(W + 1) * (H + 1), 0);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const size_t at = (size_t)(y + 1) * (W + 1) + x + 1, up = at - (W + 1);
			const float l = L[(size_t)y * W + x];
			sums[at] = sums[at - 1] + sums[up] - sums[up - 1] + std::max(l, 0.0f);
			counts[at] = counts[at - 1] + counts[up] - counts[up - 1] + (l >= 0);
		}
	auto around = [&](int x, int y) {
		const int x0 = std::max(0, x - reach), y0 = std::max(0, y - reach), x1 = std::min(W, x + reach + 1), y1 = std::min(H, y + reach + 1);
		auto over = [&](const std::vector<double>& v) {
			return v[(size_t)y1 * (W + 1) + x1] - v[(size_t)y0 * (W + 1) + x1] - v[(size_t)y1 * (W + 1) + x0] + v[(size_t)y0 * (W + 1) + x0];
		};
		return (float)(over(sums) / std::max(1.0, over(counts)));
	};
	// (an eye's white by it)
	auto nearWhite = [&](int x, int y) {
		int whites = 0;
		for (int dy = -4; dy <= 4; dy++)
			for (int dx = -4; dx <= 4; dx++) {
				const int xx = x + dx, yy = y + dy;
				if (xx < 0 || yy < 0 || xx >= W || yy >= H)
					continue;
				const size_t j = (size_t)yy * W + xx;
				whites += L[j] > 195 && chromaAt(j) < 45;
			}
		return whites >= 5;
	};
	auto smooth01 = [](float t) {
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3 - 2 * t);
	};
	Image out = src;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const size_t i = (size_t)y * W + x;
			if (L[i] < 0)
				continue;
			uint8_t* p = out.data.data() + i * bpp;
			if (head && isIris(x, y))
				continue;
			// the middle of its shading, mostly that of the
			// fur around it, so a dark patch or spot turns white too and only
			// its shading stays
			const float middle = std::max(18.0f, mean + (around(x, y) - mean) * 0.72f);
			const float own[3] = {R[i], G[i], B[i]};
			float col[3] = {R[i], G[i], B[i]};
			SnowColour(col[0], col[1], col[2], middle);
			// pupils, and the lines round the eyes
			const float keep = head && nearWhite(x, y) ? smooth01((70 - L[i]) / 35) * smooth01((60 - chromaAt(i)) / 25) : 0;
			for (int k = 0; k < 3; k++)
				col[k] += (own[k] - col[k]) * keep;
			writePixel(src, p, col[0], col[1], col[2]);
		}
	return out;
}

// Lichtenberg figures over a picture (owner, 2026-12-18: the glowing look,
// "the Lichtenberg figures--but in violet"): fern-like branching lines, as
// lightning leaves on skin, with a bright core and a coloured edge, drawn
// only on its opaque pixels. The same seed gives the same figures, in
// proportion to the picture's size, in every frame; as frames differ in shape
// the figures shift with each pose, so a creature moving seems to crackle.
Image Lichtenberg(const Image& src, uint32_t seed, int cr, int cg, int cb, int er, int eg, int eb) {
	const bool sixteen = src.format == if_rgb565 || src.format == if_rgb555;
	const bool rgba = src.format == if_rgba32;
	if (!sixteen && !rgba)
		return src;
	const int W = (int)src.width, H = (int)src.height, bpp = rgba ? 4 : 2;
	auto opaque = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= W || y >= H)
			return false;
		const uint8_t* p = src.data.data() + ((size_t)y * W + x) * bpp;
		if (rgba)
			return p[3] != 0;
		uint16_t v;
		std::memcpy(&v, p, 2);
		return v != 0;
	};
	int n = 0;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			n += opaque(x, y);
	if (n < 30)
		return src; // (too small to carry a figure)
	uint32_t st = seed * 2654435761u + 12345u;
	auto rnd = [&]() {
		st ^= st << 13, st ^= st >> 17, st ^= st << 5;
		return (st & 0xffffff) / 16777216.0f;
	};
	// how much of the core's colour and of the edge's each pixel takes
	std::vector<float> core((size_t)W * H, 0.0f), edge((size_t)W * H, 0.0f);
	auto plot = [&](int x, int y, float a) {
		if (!opaque(x, y))
			return;
		float& c = core[(size_t)y * W + x];
		c = std::max(c, a);
		for (int dy = -2; dy <= 2; dy++)
			for (int dx = -2; dx <= 2; dx++) {
				const int d2 = dx * dx + dy * dy;
				if (d2 == 0 || d2 > 5 || !opaque(x + dx, y + dy))
					continue;
				float& e = edge[(size_t)(y + dy) * W + (x + dx)];
				e = std::max(e, a * (d2 <= 2 ? 0.85f : 0.45f));
			}
	};
	auto line = [&](float x0, float y0, float x1, float y1, float a) {
		const int steps = (int)std::ceil(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)));
		for (int i = 0; i <= steps; i++) {
			const float t = steps ? (float)i / steps : 0;
			plot((int)std::lround(x0 + (x1 - x0) * t), (int)std::lround(y0 + (y1 - y0) * t), a);
		}
	};
	// each figure a trunk whose branches branch again, finer each time
	struct Branch {
		float x, y, angle, length;
		int depth;
	};
	std::vector<Branch> branches;
	const int count = std::clamp(n / 450, 1, 3);
	const float size = (float)std::max(W, H);
	for (int i = 0; i < count; i++)
		for (int t = 0; t < 60; t++) { // (a start on the picture itself)
			const float x = rnd() * W, y = rnd() * H;
			if (opaque((int)x, (int)y)) {
				branches.push_back({x, y, rnd() * 6.2832f, size * (0.45f + rnd() * 0.2f), 0});
				break;
			}
		}
	for (size_t i = 0; i < branches.size(); i++) { // (branches are added as it goes)
		Branch b = branches[i];
		const float step = 2.2f, a = b.depth == 0 ? 1.0f : b.depth == 1 ? 0.8f : 0.6f;
		for (float d = 0; d < b.length; d += step) {
			const float turn = b.angle + (rnd() - 0.5f) * 1.1f;
			const float nx = b.x + std::cos(turn) * step, ny = b.y + std::sin(turn) * step;
			line(b.x, b.y, nx, ny, a);
			b.x = nx, b.y = ny;
			if (b.x < -2 || b.y < -2 || b.x > W + 2 || b.y > H + 2)
				break;
			if (b.depth < 3 && rnd() < 0.28f)
				branches.push_back({b.x, b.y, b.angle + (rnd() < 0.5f ? -1 : 1) * (0.5f + rnd() * 0.6f), (b.length - d) * 0.55f, b.depth + 1});
		}
	}
	Image out = src;
	out.data = shared_array<uint8_t>((size_t)W * H * bpp);
	std::memcpy(out.data.data(), src.data.data(), (size_t)W * H * bpp);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			const float c = core[(size_t)y * W + x], e = edge[(size_t)y * W + x];
			if (c <= 0 && e <= 0)
				continue;
			uint8_t* p = out.data.data() + ((size_t)y * W + x) * bpp;
			float r, g, b;
			uint16_t v = 0;
			if (rgba)
				r = p[0], g = p[1], b = p[2];
			else {
				std::memcpy(&v, p, 2);
				if (src.format == if_rgb565)
					r = ((v >> 11) & 31) * 255 / 31.f, g = ((v >> 5) & 63) * 255 / 63.f;
				else
					r = ((v >> 10) & 31) * 255 / 31.f, g = ((v >> 5) & 31) * 255 / 31.f;
				b = (v & 31) * 255 / 31.f;
			}
			r += (er - r) * e, g += (eg - g) * e, b += (eb - b) * e; // the edge
			r += (cr - r) * c, g += (cg - g) * c, b += (cb - b) * c; // the core
			if (rgba) {
				p[0] = (uint8_t)r, p[1] = (uint8_t)g, p[2] = (uint8_t)b;
				continue;
			}
			const unsigned int R = (unsigned int)r, G = (unsigned int)g, B = (unsigned int)b;
			v = src.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
			if (v == 0)
				v = 1 << 5; // opaque black must not turn transparent
			std::memcpy(p, &v, 2);
		}
	return out;
}

Image Scale(const Image& src, float k) {
	const int w = std::max(1, (int)std::lround(src.width * k));
	const int h = std::max(1, (int)std::lround(src.height * k));
	const int bpp = src.format == if_index8 ? 1 : src.format == if_rgba32 ? 4 : (src.format == if_bgr24 || src.format == if_rgb24) ? 3 : 2;
	Image out = src;
	out.width = w;
	out.height = h;
	out.data = shared_array<uint8_t>((size_t)w * h * bpp);
	std::memset(out.data.data(), 0, (size_t)w * h * bpp);
	const uint8_t* in = src.data.data();
	const bool sixteen = src.format == if_rgb565 || src.format == if_rgb555;
	const bool rgba = src.format == if_rgba32;
	const int N = 4; // samples per side of each new pixel
	// the source column and row of each sample, worked out once (a world's
	// load spends a third of its time here)
	std::vector<int> sampleX((size_t)w * N), sampleY((size_t)h * N);
	for (int ox = 0; ox < w; ox++)
		for (int sx = 0; sx < N; sx++)
			sampleX[(size_t)ox * N + sx] = std::clamp((int)((ox + (sx + 0.5f) / N) / k), 0, src.width - 1);
	for (int oy = 0; oy < h; oy++)
		for (int sy = 0; sy < N; sy++)
			sampleY[(size_t)oy * N + sy] = std::clamp((int)((oy + (sy + 0.5f) / N) / k), 0, src.height - 1);
	for (int oy = 0; oy < h; oy++) {
		for (int ox = 0; ox < w; ox++) {
			uint8_t* dst = out.data.data() + ((size_t)oy * w + ox) * bpp;
			if (!sixteen && !rgba) { // nearest
				int px = std::clamp((int)((ox + 0.5f) / k), 0, src.width - 1);
				int py = std::clamp((int)((oy + 0.5f) / k), 0, src.height - 1);
				std::memcpy(dst, in + ((size_t)py * src.width + px) * bpp, bpp);
				continue;
			}
			int count = 0;
			unsigned int sr = 0, sg = 0, sb = 0;
			for (int sy = 0; sy < N; sy++) {
				const uint8_t* row = in + (size_t)sampleY[(size_t)oy * N + sy] * src.width * bpp;
				for (int sx = 0; sx < N; sx++) {
					const uint8_t* p = row + (size_t)sampleX[(size_t)ox * N + sx] * bpp;
					if (sixteen) {
						uint16_t v;
						std::memcpy(&v, p, 2);
						if (v == 0)
							continue; // transparent
						if (src.format == if_rgb565) {
							sr += ((v >> 11) & 31) * 255 / 31;
							sg += ((v >> 5) & 63) * 255 / 63;
						} else {
							sr += ((v >> 10) & 31) * 255 / 31;
							sg += ((v >> 5) & 31) * 255 / 31;
						}
						sb += (v & 31) * 255 / 31;
					} else {
						if (p[3] < 128)
							continue;
						sr += p[0];
						sg += p[1];
						sb += p[2];
					}
					count++;
				}
			}
			if (count * 2 < N * N)
				continue; // mostly transparent: transparent
			unsigned int r = sr / count, g = sg / count, b = sb / count;
			if (sixteen) {
				uint16_t v = src.format == if_rgb565 ? (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
													 : (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
				if (v == 0)
					v = 1 << 5; // opaque black must not turn transparent
				std::memcpy(dst, &v, 2);
			} else {
				dst[0] = (uint8_t)r;
				dst[1] = (uint8_t)g;
				dst[2] = (uint8_t)b;
				dst[3] = 255;
			}
		}
	}
	return out;
}

// Scale2x: the picture twice the size, each pixel E split in four; a
// corner takes the colour of its two neighbours (above or below, left or
// right) when they match each other and not the other two
static Image Scale2x(const Image& src, int bpp) {
	const int w = src.width, h = src.height;
	Image out = src;
	out.width = w * 2;
	out.height = h * 2;
	out.data = shared_array<uint8_t>((size_t)w * h * 4 * bpp);
	const uint8_t* in = src.data.data();
	auto at = [&](int x, int y) {
		x = std::clamp(x, 0, w - 1), y = std::clamp(y, 0, h - 1);
		return in + ((size_t)y * w + x) * bpp;
	};
	auto same = [&](const uint8_t* a, const uint8_t* b) { return std::memcmp(a, b, bpp) == 0; };
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			const uint8_t *E = at(x, y), *B = at(x, y - 1), *D = at(x - 1, y), *F = at(x + 1, y), *H = at(x, y + 1);
			const uint8_t* c[4] = {E, E, E, E};
			if (!same(B, H) && !same(D, F)) {
				if (same(D, B)) c[0] = D;
				if (same(B, F)) c[1] = F;
				if (same(D, H)) c[2] = D;
				if (same(H, F)) c[3] = F;
			}
			for (int k = 0; k < 4; k++)
				std::memcpy(out.data.data() + ((size_t)(2 * y + k / 2) * out.width + 2 * x + k % 2) * bpp, c[k], bpp);
		}
	return out;
}

Image PixelTurn(const Image& src, int cx, int cy, float angle, int& radius) {
	const int dx = std::max(cx, src.width - 1 - cx), dy = std::max(cy, src.height - 1 - cy);
	const int R = (int)std::ceil(std::hypot((float)dx, (float)dy)) + 1;
	radius = R;
	const int side = 2 * R + 1;
	const int bpp = src.format == if_index8 ? 1 : src.format == if_rgba32 ? 4 : (src.format == if_bgr24 || src.format == if_rgb24) ? 3 : 2;
	Image out = src;
	out.width = out.height = side;
	out.data = shared_array<uint8_t>((size_t)side * side * bpp);
	std::memset(out.data.data(), 0, (size_t)side * side * bpp);
	if (!src)
		return out;
	const Image big = Scale2x(Scale2x(Scale2x(src, bpp), bpp), bpp); // (eight times)
	const float c = std::cos(angle), s = std::sin(angle);
	for (int oy = 0; oy < side; oy++)
		for (int ox = 0; ox < side; ox++) {
			// the new pixel's middle, from the pivot pixel's middle, turned back
			const float u = (float)(ox - R), v = (float)(oy - R);
			const float px = c * u + s * v + cx + 0.5f, py = -s * u + c * v + cy + 0.5f;
			const int bx = (int)std::floor(px * 8), by = (int)std::floor(py * 8);
			if (bx < 0 || by < 0 || bx >= big.width || by >= big.height)
				continue;
			std::memcpy(out.data.data() + ((size_t)oy * side + ox) * bpp, big.data.data() + ((size_t)by * big.width + bx) * bpp, bpp);
		}
	return out;
}

Image Turn(const Image& src, int cx, int cy, float angle, int& radius) {
	const int dx = std::max(cx, src.width - 1 - cx), dy = std::max(cy, src.height - 1 - cy);
	const int R = (int)std::ceil(std::hypot((float)dx, (float)dy)) + 1;
	radius = R;
	const int side = 2 * R + 1;
	const int bpp = src.format == if_index8 ? 1 : src.format == if_rgba32 ? 4 : (src.format == if_bgr24 || src.format == if_rgb24) ? 3 : 2;
	Image out = src;
	out.width = out.height = side;
	out.data = shared_array<uint8_t>((size_t)side * side * bpp);
	std::memset(out.data.data(), 0, (size_t)side * side * bpp);
	const uint8_t* in = src.data.data();
	const bool sixteen = src.format == if_rgb565 || src.format == if_rgb555;
	const bool rgba = src.format == if_rgba32;
	const int N = sixteen || rgba ? 4 : 1; // samples per side of each new pixel (others: nearest)
	const float c = std::cos(angle), s = std::sin(angle);
	// (performance, 2026-12-24: every creature drawn between poses has its
	// own turned pictures made, a twentieth of the game's time. Each sample's
	// share of the turn worked out once a column and once a row; the pixels
	// whose samples all miss the picture, most of them, passed over; and the
	// numbers rounded down here, not by a call each.)
	auto down = [](float f) {
		const int i = (int)f;
		return i - (f < (float)i ? 1 : 0);
	};
	std::vector<float> cu((size_t)side * N), su((size_t)side * N);
	for (int ox = 0; ox < side; ox++)
		for (int sx = 0; sx < N; sx++) {
			const float u = ox + (sx + 0.5f) / N - R - 0.5f;
			cu[(size_t)ox * N + sx] = c * u;
			su[(size_t)ox * N + sx] = -s * u;
		}
	float sv[4], cv[4];
	for (int oy = 0; oy < side; oy++) {
		for (int sy = 0; sy < N; sy++) {
			const float v = oy + (sy + 0.5f) / N - R - 0.5f;
			sv[sy] = s * v;
			cv[sy] = c * v;
		}
		for (int ox = 0; ox < side; ox++) {
			// (the pixel's samples are all within a pixel of its first)
			const float* const cuo = &cu[(size_t)ox * N];
			const float* const suo = &su[(size_t)ox * N];
			const float fx = cuo[0] + sv[0] + cx, fy = suo[0] + cv[0] + cy;
			if (fx < -3 || fy < -3 || fx > src.width + 3 || fy > src.height + 3)
				continue;
			uint8_t* dst = out.data.data() + ((size_t)oy * side + ox) * bpp;
			int count = 0;
			unsigned int sr = 0, sg = 0, sb = 0;
			for (int sy = 0; sy < N; sy++) {
				for (int sx = 0; sx < N; sx++) {
					// the sample, from the pivot pixel's middle, turned back
					const int px = down(cuo[sx] + sv[sy] + cx + 0.5f), py = down(suo[sx] + cv[sy] + cy + 0.5f);
					if (px < 0 || py < 0 || px >= src.width || py >= src.height)
						continue;
					const uint8_t* q = in + ((size_t)py * src.width + px) * bpp;
					if (sixteen) {
						uint16_t w;
						std::memcpy(&w, q, 2);
						if (w == 0)
							continue; // transparent
						if (src.format == if_rgb565) {
							sr += ((w >> 11) & 31) * 255 / 31;
							sg += ((w >> 5) & 63) * 255 / 63;
						} else {
							sr += ((w >> 10) & 31) * 255 / 31;
							sg += ((w >> 5) & 31) * 255 / 31;
						}
						sb += (w & 31) * 255 / 31;
					} else if (rgba) {
						if (q[3] < 128)
							continue;
						sr += q[0];
						sg += q[1];
						sb += q[2];
					} else {
						std::memcpy(dst, q, bpp);
					}
					count++;
				}
			}
			if ((!sixteen && !rgba) || count * 2 < N * N)
				continue;
			const unsigned int r = sr / count, g = sg / count, b = sb / count;
			if (sixteen) {
				uint16_t w = src.format == if_rgb565 ? (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
													 : (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
				if (w == 0)
					w = 1 << 5; // opaque black must not turn transparent
				std::memcpy(dst, &w, 2);
			} else {
				dst[0] = (uint8_t)r;
				dst[1] = (uint8_t)g;
				dst[2] = (uint8_t)b;
				dst[3] = 255;
			}
		}
	}
	return out;
}

Image Tint(const Image& oldimage, unsigned char r, unsigned char g, unsigned char b,
	unsigned char rotation, unsigned char swap) {
	if (!(oldimage.format == if_rgb565 || oldimage.format == if_rgb555)) {
		throw Exception("Tried to tint a sprite in an unsupported format");
	}

	if (128 == r && 128 == g && 128 == b && 128 == rotation && 128 == swap)
		return oldimage; // duh

	/*
   * CDN:
   * if rotation >= 128
   * absRot = rotation-128
   * else
   * absRot = 128 - rotation
   * endif
   * invRot = 127-absRot
   */
	int absRot;
	if (rotation >= 128)
		absRot = (int)rotation - 128;
	else
		absRot = 128 - (int)rotation;
	int invRot = 127 - absRot;

	/*
   * CDN:
   * if swap >= 128
   * absSwap = swap - 128
   * else
   * absSwap = 128 - swap
   * endif
   * invSwap = 127-absSwap
   */
	int absSwap;
	if (swap >= 128)
		absSwap = (int)swap - 128;
	else
		absSwap = 128 - (int)swap;
	int invSwap = 127 - absSwap;

	/*
   * CDN:
   * redTint = red-128
   * greenTint = green-128
   * blueTint = blue-128
   */

	int redTint = (int)r - 128;
	int greenTint = (int)g - 128;
	int blueTint = (int)b - 128;

	Image newimage;
	newimage.width = oldimage.width;
	newimage.height = oldimage.height;
	newimage.format = oldimage.format;
	newimage.data = shared_array<uint8_t>(oldimage.data.size());

	for (int j = 0; j < oldimage.height; j++) {
		for (int k = 0; k < oldimage.width; k++) {
			unsigned short v = ((unsigned short*)oldimage.data.data())[(j * oldimage.width) + k];
			if (v == 0) {
				((unsigned short*)newimage.data.data())[(j * newimage.width) + k] = 0;
				continue;
			};

			/*
			 * CDN:
			 * tempRed = RedValue + redTint;
			 * tempGreen = GreenValue + greenTint;
			 * tempBlue = BlueValue + blueTint;
			 */
			// TODO: should this work differently for 565 vs 555 color?
			int red = (((uint32_t)(v)&0xf800) >> 8) + redTint;
			if (red < 0)
				red = 0;
			else if (red > 255)
				red = 255;
			int green = (((uint32_t)(v)&0x07e0) >> 3) + greenTint;
			if (green < 0)
				green = 0;
			else if (green > 255)
				green = 255;
			int blue = (((uint32_t)(v)&0x001f) << 3) + blueTint;
			if (blue < 0)
				blue = 0;
			else if (blue > 255)
				blue = 255;

			/*
			 * CDN:
			 * if (rotation < 128)
			 * rotRed = ((absRot * tempBlue) + (invRot * tempRed)) / 256
			 * rotGreen = ((absRot * tempRed) + (invRot * tempGreen)) / 256
			 * rotBlue = ((absRot * tempGreen) + (invRot * tempBlue)) / 256
			 * endif
			 */

			int rotRed, rotGreen, rotBlue;
			rotRed = ((blue * absRot) + (red * invRot)) / 128;
			rotGreen = ((red * absRot) + (green * invRot)) / 128;
			rotBlue = ((green * absRot) + (blue * invRot)) / 128;


			/*
			 * CDN:
			 * swappedRed = ((absSwap * rotBlue) + (invSwap * rotRed))/256
			 * swappedBlue = ((absSwap * rotRed) + (invSwap * rotBlue))/256
			 *
			 * fuzzie notes that this doesn't seem to be a no-op for swap=128..
			 */
			int swappedRed = ((absSwap * rotBlue) + (invSwap * rotRed)) / 128;
			int swappedBlue = ((absSwap * rotRed) + (invSwap * rotBlue)) / 128;

			/*
			 * SetColour(definedcolour to (swappedRed,rotGreen,swappedBlue))
			 */
			swappedRed = (swappedRed << 8) & 0xf800;
			rotGreen = (rotGreen << 3) & 0x7e0;
			swappedBlue = (swappedBlue >> 3) & 0x1f;
			v = (swappedRed | rotGreen | swappedBlue);
			/*
			 * if definedcolour ==0 SetColour(definedcolour to (1,1,1))
			 */
			if (v == 0)
				v = (1 << 11 | 1 << 5 | 1);
			((unsigned short*)newimage.data.data())[(j * newimage.width) + k] = v;
		}
	}

	return newimage;
}

Color GetPixelColor(const Image& image, unsigned int x, unsigned int y) {
	if (image.format == if_index8) {
		uint8_t palette_index = image.data[y * image.width + x];
		return image.palette[palette_index];

	} else if (image.format == if_rgb555) {
		uint16_t pixel = ((uint16_t*)image.data.data())[y * image.width + x];
		uint8_t r = (pixel & 0x7C00) >> 10;
		uint8_t g = (pixel & 0x03E0) >> 5;
		uint8_t b = (pixel & 0x001F);
		r = r * 255 / 31;
		g = g * 255 / 31;
		b = b * 255 / 31;
		return Color{r, g, b, 255};

	} else if (image.format == if_rgb565) {
		uint16_t pixel = ((uint16_t*)image.data.data())[y * image.width + x];
		uint8_t r = (pixel & 0xF800) >> 11;
		uint8_t g = (pixel & 0x07E0) >> 5;
		uint8_t b = (pixel & 0x001F);
		r = r * 255 / 31;
		g = g * 255 / 63;
		b = b * 255 / 31;
		return Color{r, g, b, 255};

	} else if (image.format == if_rgba32) {
		const uint8_t* p = &image.data[(y * image.width + x) * 4];
		return Color{p[0], p[1], p[2], p[3]};

	} else if (image.format == if_bgr24) {
		uint8_t b = image.data[(y * image.width + x) * 3];
		uint8_t g = image.data[(y * image.width + x) * 3 + 1];
		uint8_t r = image.data[(y * image.width + x) * 3 + 2];
		return Color{r, g, b, 255};

	} else if (image.format == if_rgb24) {
		const uint8_t* p = &image.data[(y * image.width + x) * 3];
		return Color{p[0], p[1], p[2], 255};

	} else {
		throw Exception("GetPixelColor unimplemented for format " + std::to_string(image.format));
	}
}

Image ToRGB24(const Image& oldimage) {
	if (oldimage.format == if_rgb24)
		return oldimage;

	Image newimage = oldimage;
	newimage.data = shared_array<uint8_t>(newimage.width * newimage.height * 3);
	newimage.format = if_rgb24;

	for (int j = 0; j < oldimage.width * oldimage.height; ++j) {
		uint8_t r, g, b;
		if (oldimage.format == if_rgb565) {
			uint16_t pixel = *(((uint16_t*)oldimage.data.data()) + j);
			r = ((pixel & 0xF800) >> 11) * 255 / 31;
			g = ((pixel & 0x07E0) >> 5) * 255 / 63;
			b = ((pixel & 0x001F)) * 255 / 31;

		} else if (oldimage.format == if_rgb555) {
			uint16_t pixel = *(((uint16_t*)oldimage.data.data()) + j);
			r = ((pixel & 0x7C00) >> 10) * 255 / 31;
			g = ((pixel & 0x03E0) >> 5) * 255 / 31;
			b = ((pixel & 0x001F)) * 255 / 31;

		} else if (oldimage.format == if_bgr24) {
			r = oldimage.data[j * 3 + 2];
			g = oldimage.data[j * 3 + 1];
			b = oldimage.data[j * 3];

		} else if (oldimage.format == if_index8) {
			r = oldimage.palette[oldimage.data[j]].r;
			g = oldimage.palette[oldimage.data[j]].g;
			b = oldimage.palette[oldimage.data[j]].b;

		} else {
			throw Exception("Expected format RGB565, RGB555, BGR24, or INDEX8");
		}
		newimage.data[j * 3] = r;
		newimage.data[j * 3 + 1] = g;
		newimage.data[j * 3 + 2] = b;
	}
	return newimage;
}

} // namespace ImageUtils