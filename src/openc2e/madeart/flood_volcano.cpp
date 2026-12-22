// Flood Volcano v2.0 (a COB by Jay Dino) in Zeetures: the water it pours
// into the volcano, drawn again in the cavern's shape, and the water of the
// two airlocks Zeetures adds at the volcano's hatches while it is there
// (additions/volcano-waterlocks.cos; owner, 2026-12-16).
//
// The COB fills the volcano with six stippled water panels (flod.s16, 300 x
// 500 from x 6600 + 290k, y 1900), rectangles that covered the rock walls
// and the hatches' surroundings too. zfvw is the same water, pixel for
// pixel where it shows, but only inside the cavern as the owner outlined it
// (along its walls, at the hatch doors and over the lava). Its pixels are
// read from the player's own copy of the COB's flod.s16 (installed with the
// COB in their Images folder), so nothing of the COB ships with Zeetures;
// without it the water is a plain stipple of the same dark teal.
//
// zfaw and zfae are the west and east airlocks' water, ten pictures each
// as the sea airlock's (C2's wacv): 0 full, 8 the last of it on the floor,
// a wavy surface on top; the same water as the cavern's. 9, drained, is
// empty (owner, 2026-12-17: "I don't like the little blue lines you have in
// the airlocks when they are not flooded"; it was a film on the floor).
//
// The addition draws zfvw at plane 9000, in front of the volcano's
// foreground vents (8999), and moves the COB's waves to 9001 above it.

#include "MadeArt.h"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <cmath>

namespace MadeArt {

namespace {

// The COB's water, as its panels show it: every other pixel (world x + y
// even: the panels' origins are even and they stipple their even pixels), a
// dark teal speckled with a dozen near shades, as measured from the panel
// (its share of each, out of 66): made here, not read from the COB.
struct FloodPixels {
	static uint32_t hash(int x, int y) {
		uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return h ^ (h >> 16);
	}
	// a pixel of the water at world x, y (alpha 0 between the stipple's dots)
	void at(int x, int y, uint8_t* out) const {
		static const uint8_t shade[][4] = {
			{16, 44, 48, 23}, {16, 40, 40, 9}, {16, 48, 48, 9}, {16, 44, 40, 5}, {16, 48, 56, 4}, {24, 48, 56, 4},
			{24, 48, 48, 4}, {16, 36, 32, 2}, {16, 28, 24, 2}, {16, 32, 24, 1}, {8, 44, 48, 1}, {16, 40, 48, 1},
			{16, 44, 48, 1}};
		if (((x + y) & 1) != 0) {
			out[0] = out[1] = out[2] = out[3] = 0;
			return;
		}
		// speckles in small clumps, as the panel's: a coarse pick, broken up
		uint32_t h = (hash(x >> 1, y >> 1) % 66 + hash(x, y) % 66) / 2;
		if (hash(x + 7, y + 3) % 3 == 0)
			h = hash(x, y) % 66;
		for (auto& c : shade) {
			if (h < c[3]) {
				out[0] = c[0], out[1] = c[1], out[2] = c[2], out[3] = 255;
				return;
			}
			h -= c[3];
		}
		out[0] = 16, out[1] = 44, out[2] = 48, out[3] = 255;
	}
	void deep(int x, int y, uint8_t* out) const {
		at(x, y, out);
	}
};

// a shape as a list of (x, top, bottom) in world terms, joined by straight
// lines; outside it, nothing
struct Column {
	int x, top, bottom;
};

static void span(const std::vector<Column>& c, float x, float& top, float& bottom) {
	if (x <= c.front().x) {
		top = c.front().top, bottom = c.front().bottom;
		return;
	}
	for (size_t i = 1; i < c.size(); i++)
		if (x <= c[i].x) {
			float t = (x - c[i - 1].x) / float(c[i].x - c[i - 1].x);
			top = c[i - 1].top + t * (c[i].top - c[i - 1].top);
			bottom = c[i - 1].bottom + t * (c[i].bottom - c[i - 1].bottom);
			return;
		}
	top = c.back().top, bottom = c.back().bottom;
}

// The cavern, from the owner's outline (2026-12-16, drawn twice on
// pictures of the flood; the second, here, a little wider): from where the
// west airlock's water stops (its chamber ends at 6582) to where the east
// one's starts (8228), past it at the top as far as the surface runs
// (8265); its top the water line (1900, under the COB's waves), except at
// the west end, where the cavern's wall slants down to the hatch; its
// bottom along the rock below the walking line and the lava's lower edge.
// At the east end the owner's line goes round the copper pipe there (x
// 8215-8240, y 1934-1975), so those columns are water in two parts.
// Columns {x, top, bottom, top 2, bottom 2} (0 for none), one every 4 px
// where there is one part (joined by straight lines) and every pixel where
// there are two.
struct Spans {
	int x, t1, b1, t2, b2;
};
static const Spans cavern[] = {
	{6583, 2085, 2239, 0, 0}, {6587, 2085, 2239, 0, 0}, {6591, 2085, 2239, 0, 0}, {6595, 2085, 2239, 0, 0}, {6599, 2084, 2236, 0, 0}, {6603, 2083, 2236, 0, 0},
	{6607, 2082, 2236, 0, 0}, {6611, 2081, 2236, 0, 0}, {6615, 2079, 2236, 0, 0}, {6619, 2077, 2236, 0, 0}, {6623, 2075, 2236, 0, 0}, {6627, 2072, 2236, 0, 0},
	{6631, 2069, 2237, 0, 0}, {6635, 2067, 2238, 0, 0}, {6639, 2066, 2238, 0, 0}, {6643, 2064, 2237, 0, 0}, {6647, 2064, 2236, 0, 0}, {6651, 2063, 2235, 0, 0},
	{6655, 2061, 2235, 0, 0}, {6659, 2059, 2235, 0, 0}, {6663, 2057, 2234, 0, 0}, {6667, 2054, 2233, 0, 0}, {6671, 2052, 2233, 0, 0}, {6675, 2051, 2232, 0, 0},
	{6679, 2048, 2231, 0, 0}, {6683, 2045, 2231, 0, 0}, {6687, 2039, 2230, 0, 0}, {6691, 2034, 2230, 0, 0}, {6695, 2029, 2230, 0, 0}, {6699, 2024, 2229, 0, 0},
	{6703, 2019, 2228, 0, 0}, {6707, 2011, 2228, 0, 0}, {6711, 2004, 2228, 0, 0}, {6715, 1997, 2227, 0, 0}, {6719, 1991, 2227, 0, 0}, {6723, 1989, 2227, 0, 0},
	{6727, 1987, 2226, 0, 0}, {6731, 1985, 2225, 0, 0}, {6735, 1983, 2225, 0, 0}, {6739, 1983, 2225, 0, 0}, {6743, 1982, 2224, 0, 0}, {6747, 1982, 2223, 0, 0},
	{6751, 1981, 2223, 0, 0}, {6755, 1979, 2222, 0, 0}, {6759, 1976, 2222, 0, 0}, {6763, 1970, 2222, 0, 0}, {6767, 1965, 2222, 0, 0}, {6771, 1960, 2221, 0, 0},
	{6775, 1956, 2220, 0, 0}, {6779, 1952, 2220, 0, 0}, {6783, 1947, 2220, 0, 0}, {6787, 1943, 2220, 0, 0}, {6791, 1939, 2220, 0, 0}, {6795, 1937, 2220, 0, 0},
	{6799, 1934, 2220, 0, 0}, {6803, 1930, 2220, 0, 0}, {6807, 1926, 2220, 0, 0}, {6811, 1919, 2220, 0, 0}, {6815, 1914, 2221, 0, 0}, {6819, 1907, 2224, 0, 0},
	{6823, 1900, 2227, 0, 0}, {6827, 1900, 2230, 0, 0}, {6831, 1900, 2232, 0, 0}, {6835, 1900, 2235, 0, 0}, {6839, 1900, 2237, 0, 0}, {6843, 1900, 2240, 0, 0},
	{6847, 1900, 2243, 0, 0}, {6851, 1900, 2246, 0, 0}, {6855, 1900, 2250, 0, 0}, {6859, 1900, 2253, 0, 0}, {6863, 1900, 2256, 0, 0}, {6867, 1900, 2259, 0, 0},
	{6871, 1900, 2262, 0, 0}, {6875, 1900, 2264, 0, 0}, {6879, 1900, 2267, 0, 0}, {6883, 1900, 2269, 0, 0}, {6887, 1900, 2272, 0, 0}, {6891, 1900, 2272, 0, 0},
	{6895, 1900, 2270, 0, 0}, {6899, 1900, 2269, 0, 0}, {6903, 1900, 2267, 0, 0}, {6907, 1900, 2265, 0, 0}, {6911, 1900, 2264, 0, 0}, {6915, 1900, 2262, 0, 0},
	{6919, 1900, 2260, 0, 0}, {6923, 1900, 2259, 0, 0}, {6927, 1900, 2257, 0, 0}, {6931, 1900, 2255, 0, 0}, {6935, 1900, 2254, 0, 0}, {6939, 1900, 2253, 0, 0},
	{6943, 1900, 2252, 0, 0}, {6947, 1900, 2251, 0, 0}, {6951, 1900, 2251, 0, 0}, {6955, 1900, 2251, 0, 0}, {6959, 1900, 2250, 0, 0}, {6963, 1900, 2251, 0, 0},
	{6967, 1900, 2251, 0, 0}, {6971, 1900, 2252, 0, 0}, {6975, 1900, 2253, 0, 0}, {6979, 1900, 2256, 0, 0}, {6983, 1900, 2259, 0, 0}, {6987, 1900, 2262, 0, 0},
	{6991, 1900, 2266, 0, 0}, {6995, 1900, 2270, 0, 0}, {6999, 1900, 2273, 0, 0}, {7003, 1900, 2277, 0, 0}, {7007, 1900, 2280, 0, 0}, {7011, 1900, 2284, 0, 0},
	{7015, 1900, 2288, 0, 0}, {7019, 1900, 2292, 0, 0}, {7023, 1900, 2296, 0, 0}, {7027, 1900, 2298, 0, 0}, {7031, 1900, 2301, 0, 0}, {7035, 1900, 2302, 0, 0},
	{7039, 1900, 2303, 0, 0}, {7043, 1900, 2306, 0, 0}, {7047, 1900, 2308, 0, 0}, {7051, 1900, 2310, 0, 0}, {7055, 1900, 2312, 0, 0}, {7059, 1900, 2313, 0, 0},
	{7063, 1900, 2316, 0, 0}, {7067, 1900, 2318, 0, 0}, {7071, 1900, 2320, 0, 0}, {7075, 1900, 2322, 0, 0}, {7079, 1900, 2323, 0, 0}, {7083, 1900, 2326, 0, 0},
	{7087, 1900, 2328, 0, 0}, {7091, 1900, 2329, 0, 0}, {7095, 1900, 2330, 0, 0}, {7099, 1900, 2331, 0, 0}, {7103, 1900, 2331, 0, 0}, {7107, 1900, 2331, 0, 0},
	{7111, 1900, 2331, 0, 0}, {7115, 1900, 2332, 0, 0}, {7119, 1900, 2332, 0, 0}, {7123, 1900, 2333, 0, 0}, {7127, 1900, 2333, 0, 0}, {7131, 1900, 2334, 0, 0},
	{7135, 1900, 2334, 0, 0}, {7139, 1900, 2335, 0, 0}, {7143, 1900, 2336, 0, 0}, {7147, 1900, 2336, 0, 0}, {7151, 1900, 2336, 0, 0}, {7155, 1900, 2336, 0, 0},
	{7159, 1900, 2337, 0, 0}, {7163, 1900, 2337, 0, 0}, {7167, 1900, 2337, 0, 0}, {7171, 1900, 2337, 0, 0}, {7175, 1900, 2337, 0, 0}, {7179, 1900, 2337, 0, 0},
	{7183, 1900, 2337, 0, 0}, {7187, 1900, 2336, 0, 0}, {7191, 1900, 2336, 0, 0}, {7195, 1900, 2336, 0, 0}, {7199, 1900, 2336, 0, 0}, {7203, 1900, 2336, 0, 0},
	{7207, 1900, 2336, 0, 0}, {7211, 1900, 2336, 0, 0}, {7215, 1900, 2336, 0, 0}, {7219, 1900, 2336, 0, 0}, {7223, 1900, 2335, 0, 0}, {7227, 1900, 2333, 0, 0},
	{7231, 1900, 2332, 0, 0}, {7235, 1900, 2331, 0, 0}, {7239, 1900, 2330, 0, 0}, {7243, 1900, 2329, 0, 0}, {7247, 1900, 2328, 0, 0}, {7251, 1900, 2326, 0, 0},
	{7255, 1900, 2325, 0, 0}, {7259, 1900, 2325, 0, 0}, {7263, 1900, 2323, 0, 0}, {7267, 1900, 2322, 0, 0}, {7271, 1900, 2321, 0, 0}, {7275, 1900, 2320, 0, 0},
	{7279, 1900, 2318, 0, 0}, {7283, 1900, 2317, 0, 0}, {7287, 1900, 2316, 0, 0}, {7291, 1900, 2315, 0, 0}, {7295, 1900, 2314, 0, 0}, {7299, 1900, 2313, 0, 0},
	{7303, 1900, 2312, 0, 0}, {7307, 1900, 2310, 0, 0}, {7311, 1900, 2309, 0, 0}, {7315, 1900, 2309, 0, 0}, {7319, 1900, 2309, 0, 0}, {7323, 1900, 2309, 0, 0},
	{7327, 1900, 2308, 0, 0}, {7331, 1900, 2308, 0, 0}, {7335, 1900, 2309, 0, 0}, {7339, 1900, 2309, 0, 0}, {7343, 1900, 2309, 0, 0}, {7347, 1900, 2309, 0, 0},
	{7351, 1900, 2309, 0, 0}, {7355, 1900, 2310, 0, 0}, {7359, 1900, 2311, 0, 0}, {7363, 1900, 2311, 0, 0}, {7367, 1900, 2311, 0, 0}, {7371, 1900, 2311, 0, 0},
	{7375, 1900, 2311, 0, 0}, {7379, 1900, 2312, 0, 0}, {7383, 1900, 2313, 0, 0}, {7387, 1900, 2313, 0, 0}, {7391, 1900, 2313, 0, 0}, {7395, 1900, 2314, 0, 0},
	{7399, 1900, 2315, 0, 0}, {7403, 1900, 2316, 0, 0}, {7407, 1900, 2317, 0, 0}, {7411, 1900, 2318, 0, 0}, {7415, 1900, 2319, 0, 0}, {7419, 1900, 2319, 0, 0},
	{7423, 1900, 2320, 0, 0}, {7427, 1900, 2321, 0, 0}, {7431, 1900, 2321, 0, 0}, {7435, 1900, 2322, 0, 0}, {7439, 1900, 2323, 0, 0}, {7443, 1900, 2323, 0, 0},
	{7447, 1900, 2324, 0, 0}, {7451, 1900, 2324, 0, 0}, {7455, 1900, 2325, 0, 0}, {7459, 1900, 2326, 0, 0}, {7463, 1900, 2326, 0, 0}, {7467, 1900, 2326, 0, 0},
	{7471, 1900, 2327, 0, 0}, {7475, 1900, 2327, 0, 0}, {7479, 1900, 2328, 0, 0}, {7483, 1900, 2329, 0, 0}, {7487, 1900, 2330, 0, 0}, {7491, 1900, 2331, 0, 0},
	{7495, 1900, 2332, 0, 0}, {7499, 1900, 2333, 0, 0}, {7503, 1900, 2334, 0, 0}, {7507, 1900, 2335, 0, 0}, {7511, 1900, 2336, 0, 0}, {7515, 1900, 2337, 0, 0},
	{7519, 1900, 2338, 0, 0}, {7523, 1900, 2340, 0, 0}, {7527, 1900, 2341, 0, 0}, {7531, 1900, 2341, 0, 0}, {7535, 1900, 2343, 0, 0}, {7539, 1900, 2343, 0, 0},
	{7543, 1900, 2344, 0, 0}, {7547, 1900, 2344, 0, 0}, {7551, 1900, 2344, 0, 0}, {7555, 1900, 2344, 0, 0}, {7559, 1900, 2344, 0, 0}, {7563, 1900, 2344, 0, 0},
	{7567, 1900, 2344, 0, 0}, {7571, 1900, 2344, 0, 0}, {7575, 1900, 2344, 0, 0}, {7579, 1900, 2344, 0, 0}, {7583, 1900, 2344, 0, 0}, {7587, 1900, 2344, 0, 0},
	{7591, 1900, 2344, 0, 0}, {7595, 1900, 2344, 0, 0}, {7599, 1900, 2344, 0, 0}, {7603, 1900, 2344, 0, 0}, {7607, 1900, 2344, 0, 0}, {7611, 1900, 2344, 0, 0},
	{7615, 1900, 2344, 0, 0}, {7619, 1900, 2344, 0, 0}, {7623, 1900, 2344, 0, 0}, {7627, 1900, 2344, 0, 0}, {7631, 1900, 2344, 0, 0}, {7635, 1900, 2347, 0, 0},
	{7639, 1900, 2351, 0, 0}, {7643, 1900, 2355, 0, 0}, {7647, 1900, 2359, 0, 0}, {7651, 1900, 2359, 0, 0}, {7655, 1900, 2359, 0, 0}, {7659, 1900, 2359, 0, 0},
	{7663, 1900, 2359, 0, 0}, {7667, 1900, 2358, 0, 0}, {7671, 1900, 2354, 0, 0}, {7675, 1900, 2350, 0, 0}, {7679, 1900, 2346, 0, 0}, {7683, 1900, 2344, 0, 0},
	{7687, 1900, 2344, 0, 0}, {7691, 1900, 2344, 0, 0}, {7695, 1900, 2344, 0, 0}, {7699, 1900, 2343, 0, 0}, {7703, 1900, 2342, 0, 0}, {7707, 1900, 2342, 0, 0},
	{7711, 1900, 2341, 0, 0}, {7715, 1900, 2341, 0, 0}, {7719, 1900, 2341, 0, 0}, {7723, 1900, 2341, 0, 0}, {7727, 1900, 2340, 0, 0}, {7731, 1900, 2339, 0, 0},
	{7735, 1900, 2339, 0, 0}, {7739, 1900, 2339, 0, 0}, {7743, 1900, 2338, 0, 0}, {7747, 1900, 2336, 0, 0}, {7751, 1900, 2336, 0, 0}, {7755, 1900, 2335, 0, 0},
	{7759, 1900, 2334, 0, 0}, {7763, 1900, 2333, 0, 0}, {7767, 1900, 2331, 0, 0}, {7771, 1900, 2330, 0, 0}, {7775, 1900, 2330, 0, 0}, {7779, 1900, 2328, 0, 0},
	{7783, 1900, 2327, 0, 0}, {7787, 1900, 2326, 0, 0}, {7791, 1900, 2325, 0, 0}, {7795, 1900, 2325, 0, 0}, {7799, 1900, 2323, 0, 0}, {7803, 1900, 2323, 0, 0},
	{7807, 1900, 2322, 0, 0}, {7811, 1900, 2320, 0, 0}, {7815, 1900, 2320, 0, 0}, {7819, 1900, 2319, 0, 0}, {7823, 1900, 2318, 0, 0}, {7827, 1900, 2318, 0, 0},
	{7831, 1900, 2317, 0, 0}, {7835, 1900, 2315, 0, 0}, {7839, 1900, 2315, 0, 0}, {7843, 1900, 2314, 0, 0}, {7847, 1900, 2313, 0, 0}, {7851, 1900, 2312, 0, 0},
	{7855, 1900, 2311, 0, 0}, {7859, 1900, 2310, 0, 0}, {7863, 1900, 2309, 0, 0}, {7867, 1900, 2308, 0, 0}, {7871, 1900, 2308, 0, 0}, {7875, 1900, 2307, 0, 0},
	{7879, 1900, 2306, 0, 0}, {7883, 1900, 2305, 0, 0}, {7887, 1900, 2305, 0, 0}, {7891, 1900, 2304, 0, 0}, {7895, 1900, 2303, 0, 0}, {7899, 1900, 2303, 0, 0},
	{7903, 1900, 2302, 0, 0}, {7907, 1900, 2301, 0, 0}, {7911, 1900, 2301, 0, 0}, {7915, 1900, 2300, 0, 0}, {7919, 1900, 2299, 0, 0}, {7923, 1900, 2299, 0, 0},
	{7927, 1900, 2298, 0, 0}, {7931, 1900, 2298, 0, 0}, {7935, 1900, 2297, 0, 0}, {7939, 1900, 2296, 0, 0}, {7943, 1900, 2296, 0, 0}, {7947, 1900, 2295, 0, 0},
	{7951, 1900, 2294, 0, 0}, {7955, 1900, 2295, 0, 0}, {7959, 1900, 2295, 0, 0}, {7963, 1900, 2296, 0, 0}, {7967, 1900, 2296, 0, 0}, {7971, 1900, 2296, 0, 0},
	{7975, 1900, 2296, 0, 0}, {7979, 1900, 2296, 0, 0}, {7983, 1900, 2296, 0, 0}, {7987, 1900, 2296, 0, 0}, {7991, 1900, 2296, 0, 0}, {7995, 1900, 2297, 0, 0},
	{7999, 1900, 2298, 0, 0}, {8003, 1900, 2298, 0, 0}, {8007, 1900, 2298, 0, 0}, {8011, 1900, 2298, 0, 0}, {8015, 1900, 2298, 0, 0}, {8019, 1900, 2298, 0, 0},
	{8023, 1900, 2298, 0, 0}, {8027, 1900, 2299, 0, 0}, {8031, 1900, 2299, 0, 0}, {8035, 1900, 2299, 0, 0}, {8039, 1900, 2299, 0, 0}, {8043, 1900, 2300, 0, 0},
	{8047, 1900, 2301, 0, 0}, {8051, 1900, 2301, 0, 0}, {8055, 1900, 2301, 0, 0}, {8059, 1900, 2301, 0, 0}, {8063, 1900, 2301, 0, 0}, {8067, 1900, 2301, 0, 0},
	{8071, 1900, 2301, 0, 0}, {8075, 1900, 2301, 0, 0}, {8079, 1900, 2301, 0, 0}, {8083, 1900, 2300, 0, 0}, {8087, 1900, 2300, 0, 0}, {8091, 1900, 2299, 0, 0},
	{8095, 1900, 2299, 0, 0}, {8099, 1900, 2299, 0, 0}, {8103, 1900, 2299, 0, 0}, {8107, 1900, 2298, 0, 0}, {8111, 1900, 2298, 0, 0}, {8115, 1900, 2298, 0, 0},
	{8119, 1900, 2298, 0, 0}, {8123, 1900, 2298, 0, 0}, {8127, 1900, 2297, 0, 0}, {8131, 1900, 2296, 0, 0}, {8135, 1900, 2296, 0, 0}, {8139, 1900, 2295, 0, 0},
	{8143, 1900, 2293, 0, 0}, {8147, 1900, 2292, 0, 0}, {8151, 1900, 2290, 0, 0}, {8155, 1900, 2288, 0, 0}, {8159, 1900, 2287, 0, 0}, {8163, 1900, 2285, 0, 0},
	{8167, 1900, 2283, 0, 0}, {8171, 1900, 2282, 0, 0}, {8175, 1900, 2280, 0, 0}, {8179, 1900, 2278, 0, 0}, {8183, 1900, 2277, 0, 0}, {8187, 1900, 2275, 0, 0},
	{8191, 1900, 2271, 0, 0}, {8195, 1900, 2267, 0, 0}, {8199, 1900, 2264, 0, 0}, {8203, 1900, 2261, 0, 0}, {8207, 1900, 2257, 0, 0}, {8211, 1900, 2253, 0, 0},
	{8214, 1900, 2251, 0, 0}, {8215, 1900, 1946, 1958, 2250}, {8216, 1900, 1943, 1961, 2249}, {8217, 1900, 1939, 1962, 2248}, {8218, 1900, 1938, 1964, 2247}, {8219, 1900, 1936, 1965, 2246},
	{8220, 1900, 1935, 1966, 2245}, {8221, 1900, 1934, 1968, 2244}, {8222, 1900, 1934, 1969, 2243}, {8223, 1900, 1934, 1970, 2242}, {8224, 1900, 1934, 1971, 2241}, {8225, 1900, 1933, 1972, 2239},
	{8226, 1900, 1933, 1973, 2237}, {8227, 1900, 1933, 1974, 2236}, {8228, 1900, 1932, 1975, 2034}, {8229, 1900, 1932, 1975, 2033}, {8230, 1900, 1931, 1975, 2032}, {8231, 1900, 1931, 1976, 2031},
	{8232, 1900, 1930, 1976, 2029}, {8233, 1900, 1929, 1977, 2028}, {8234, 1900, 1929, 1979, 2026}, {8235, 1900, 1929, 1980, 2024}, {8236, 1900, 1928, 1984, 2022}, {8237, 1900, 1928, 1991, 2019},
	{8238, 1900, 1928, 1997, 2018}, {8239, 1900, 1928, 2002, 2016}, {8240, 1900, 1927, 2008, 2014}, {8241, 1900, 1926, 0, 0}, {8243, 1900, 1926, 0, 0}, {8247, 1900, 1924, 0, 0},
	{8251, 1900, 1922, 0, 0}, {8255, 1900, 1918, 0, 0}, {8259, 1900, 1914, 0, 0}, {8263, 1900, 1908, 0, 0}, {8264, 1900, 1905, 0, 0}, {8265, 0, 0, 0, 0},
};

// where zfvw's top-left goes (the addition puts it there)
const int CAVERN_X = 6583, CAVERN_Y = 1900;

// The airlocks' chambers, between their two doors' posts: the west one in
// room 212 (x 6430-6600), from the new outer door's post (6430-6463) to the
// volcano hatch's (6582-6615), under the pipes (2085) down to a little
// below the walking line (2228 to 2219); the east one is the tunnel to the
// potion room, room 213, from the volcano hatch's post (8195-8228) to the
// new outer door's at the world's seam (8352), from the line the owner drew
// for it full (2068 to 2134, sloping down eastward under the passage's
// carved ceiling) to a little below its ramp (2202 to 2281,
// volcano-passage.cos).
static const std::vector<Column> westChamber = {
	{6463, 2085, 2240}, {6515, 2085, 2231}, {6582, 2085, 2239}};
static const std::vector<Column> eastChamber = {
	{8228, 2068, 2214}, {8244, 2077, 2223}, {8276, 2096, 2243}, {8308, 2114, 2264}, {8340, 2128, 2286}, {8352, 2134, 2293}};

// ten pictures of a chamber's water, all the size of the chamber's box:
// 0 full to its top, then lower, 9 none (drained)
static std::vector<Rgba> chamberWater(const std::vector<Column>& c) {
	FloodPixels water;
	int x0 = c.front().x, x1 = c.back().x;
	int y0 = 100000, y1 = 0, deepest = 0;
	for (auto& k : c)
		y0 = std::min(y0, k.top), y1 = std::max(y1, k.bottom), deepest = std::max(deepest, k.bottom);
	int shallowest = 100000;
	for (auto& k : c)
		shallowest = std::min(shallowest, k.bottom);
	const int W = x1 - x0 + 1, H = y1 - y0 + 1;
	std::vector<Rgba> out;
	for (int f = 0; f < 10; f++) {
		Rgba im(W, H);
		if (f == 9) { // (drained: nothing left)
			out.push_back(std::move(im));
			continue;
		}
		// the surface: the chamber's top when full, then down in nine steps
		// to the shallowest part of its floor (9: only a film)
		// (a level surface: where the ceiling slopes, as the east one's does,
		// its low end is filled first and the water rises on to the high end)
		const float level = f == 0 ? (float)y0 - 4 : y0 + (shallowest - 6 - y0) * (f / 9.0f);
		for (int x = x0; x <= x1; x++) {
			float top, bottom;
			span(c, (float)x, top, bottom);
			// the surface's ripple (a pixel or two either way)
			const float wave = 1.2f * std::sin(x * 0.21f + f * 0.9f) + 0.8f * std::sin(x * 0.07f + 1.3f);
			float surf = std::max(top, level + wave);
			for (int y = (int)std::ceil(surf); y <= (int)bottom; y++) {
				uint8_t* p = im.at(x - x0, y - y0);
				const float d = y - surf;
				if (d < 3 && surf > top + 0.5f) {
					// the surface line, lit as the sea airlock's and the flood's
					// waves are: a pale blue crest over a darker band
					static const uint8_t crest[3][3] = {{86, 104, 196}, {118, 140, 222}, {64, 82, 160}};
					const uint8_t* col = crest[std::clamp((int)d, 0, 2)];
					p[0] = col[0], p[1] = col[1], p[2] = col[2], p[3] = 255;
				} else
					water.deep(x, y, p);
			}
		}
		out.push_back(std::move(im));
	}
	return out;
}

static std::vector<Rgba> cavernWater() {
	FloodPixels water;
	const int n = sizeof(cavern) / sizeof(cavern[0]);
	int y1 = 0;
	for (auto& k : cavern)
		y1 = std::max({y1, k.b1, k.b2});
	const int W = cavern[n - 1].x - CAVERN_X + 1, H = y1 - CAVERN_Y + 1;
	Rgba im(W, H);
	int i = 0;
	for (int x = CAVERN_X; x < CAVERN_X + W; x++) {
		while (i + 1 < n && cavern[i + 1].x <= x)
			i++;
		Spans k = cavern[i];
		// between two one-part columns: in a straight line
		if (k.x != x && i + 1 < n && k.t2 == 0 && cavern[i + 1].t2 == 0 && cavern[i + 1].t1 != 0) {
			const Spans& r = cavern[i + 1];
			const float t = float(x - k.x) / float(r.x - k.x);
			k.t1 = (int)std::lround(k.t1 + t * (r.t1 - k.t1));
			k.b1 = (int)std::lround(k.b1 + t * (r.b1 - k.b1));
		}
		for (auto [top, bottom] : {std::pair{k.t1, k.b1}, std::pair{k.t2, k.b2}}) {
			if (top == 0)
				continue;
			for (int y = std::max(CAVERN_Y, top); y <= bottom; y++)
				water.at(x, y, im.at(x - CAVERN_X, y - CAVERN_Y));
		}
	}
	return std::vector<Rgba>{im};
}

static Register zfvw("zfvw", cavernWater);

// zvgw: the same water over the part of Volcano Garden's lake that the
// cavern's does not reach (its western end, and slivers along its bed), so
// with both in a world the whole lake is under it; owner, 2026-12-21. A
// picture of its own, shown only with the garden (volcano-garden.cos): zfvw
// keeps the shape it has. The lake's outline is read from the player's own
// copy of the garden's picture (vsmp.s16, at 6484, 1943): frame 1 is the
// stipple the COB lays over its lake, and the blue around that in frame 0 is
// the lake's edge.
static Register zvgw("zvgw", [] {
	const std::vector<Rgba> garden = playerSprite("vsmp");
	const int GX = 6484, GY = 1943;
	if (garden.size() < 2 || garden[1].w != garden[0].w || garden[1].h != garden[0].h)
		return std::vector<Rgba>{Rgba(1, 1)};
	const Rgba cavernIm = cavernWater()[0];
	const Rgba &land = garden[0], &lake = garden[1];
	FloodPixels water;
	Rgba im(land.w, land.h);
	for (int x = 0; x < land.w; x++) {
		// the lake's column, its edge a pixel or two past the stipple
		int top = -1, bottom = -1;
		for (int cx = std::max(0, x - 2); cx <= std::min(land.w - 1, x + 2); cx++)
			for (int y = 0; y < lake.h; y++)
				if (lake.at(cx, y)[3]) {
					top = top < 0 ? y : std::min(top, y);
					bottom = std::max(bottom, y);
				}
		if (top < 0)
			continue;
		for (int y = std::max(0, top - 4); y <= std::min(land.h - 1, bottom + 4); y++) {
			const uint8_t* p = land.at(x, y);
			if (!p[3] || p[2] <= p[0] + 60 || p[2] <= 90)
				continue; // (sand, rock)
			const int wx = x + GX, wy = y + GY, cx = wx - CAVERN_X, cy = wy - CAVERN_Y;
			if (cx >= 0 && cy >= 0 && cx < cavernIm.w && cy < cavernIm.h && cavernIm.at(cx, cy)[3])
				continue; // (under the cavern's water already)
			water.at(wx, wy, im.at(x, y));
		}
	}
	return std::vector<Rgba>{im};
});

// the COB's waves (C2's own wav5, 128 px pieces from x 6840) end at 8248;
// the surface runs on to the cavern's corner at 8265 (owner, 2026-12-16):
// the first 18 px of the same nine pictures, which go on where the last
// piece stops (the pieces join end to start)
static Register zfvs("zfvs", [] {
	std::vector<Rgba> out;
	for (auto& f : gameSprite("wav5")) {
		Rgba im(18, f.h);
		for (int y = 0; y < f.h; y++)
			for (int x = 0; x < 18 && x < f.w; x++)
				std::copy(f.at(x, y), f.at(x, y) + 4, im.at(x, y));
		out.push_back(std::move(im));
	}
	return out;
});

static Register zfaw("zfaw", [] {
	return chamberWater(westChamber);
});

static Register zfae("zfae", [] {
	return chamberWater(eastChamber);
});

} // namespace

} // namespace MadeArt
