// zdwp: art/dome_wall_patch.py. Plain copper wall painted over the domed
// lab's back-wall clutter (a gauge, papers, a glass tube and flask, a wooden
// stand and their shadows) behind the cryo cabinet, from the wall's own
// color beside them and its grain; integer arithmetic as in the recipe, so
// the picture is the same to the pixel. cryo-chamber.cos places it at
// 4348, 1352.

#include "MadeArt.h"

#include <algorithm>

namespace MadeArt {

namespace {

const int X0 = 4348, Y0 = 1352, X1 = 4441, Y1 = 1543;
const int RX0 = 4320, TOP = 1347;
const int ANCHOR0 = 4340, ANCHOR1 = 4348;
const int GRAIN0 = 4322, GRAIN1 = 4338, HP = 2;
const int FADE = 48;
const int EDGE[][2] = {{1328, 4382}, {1332, 4384}, {1350, 4394}, {1370, 4403}, {1390, 4413},
	{1410, 4420}, {1430, 4426}, {1450, 4431}, {1470, 4435}, {1490, 4438}, {1510, 4440}, {1543, 4440}};

// Python's // (rounds toward minus infinity)
long long floordiv(long long a, long long b) {
	long long q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0)))
		q--;
	return q;
}

int edge(int y) {
	const int n = sizeof(EDGE) / sizeof(EDGE[0]);
	for (int i = 0; i + 1 < n; i++) {
		const int ya = EDGE[i][0], xa = EDGE[i][1], yb = EDGE[i + 1][0], xb = EDGE[i + 1][1];
		if (ya <= y && y <= yb)
			return xa + (int)floordiv((long long)(xb - xa) * (y - ya), yb - ya);
	}
	return EDGE[n - 1][1];
}

} // namespace

static Register zdwp("zdwp", [] {
	const Rgba P = backgroundRegion(RX0, TOP, X1, Y1);
	if (!P.w)
		return std::vector<Rgba>();
	auto px = [&](int x, int y, int c) -> long long { return P.at(x - RX0, y - TOP)[c]; };
	auto anchor8 = [&](int y, int c) {
		long long s = 0;
		for (int x = ANCHOR0; x < ANCHOR1; x++)
			s += px(x, y, c);
		return s;
	};
	const int W = X1 - X0, H = Y1 - Y0;
	Rgba out(W, H);

	long long TA[3] = {0, 0, 0};
	for (int c = 0; c < 3; c++) {
		for (int y = TOP; y < Y0; y++)
			TA[c] += anchor8(y, c);
		TA[c] = std::max(TA[c], 1LL);
	}
	const int last = edge(Y0 - 1) - 1;
	std::vector<long long> R(size_t(W) * 3);
	for (int x = X0; x < X1; x++) {
		const int xs = std::min(x, last);
		for (int c = 0; c < 3; c++) {
			long long T = 0;
			for (int y = TOP; y < Y0; y++)
				T += px(xs, y, c);
			R[size_t(x - X0) * 3 + c] = floordiv(T * 8 * 1024, TA[c]);
		}
	}
	const int gn = GRAIN1 - GRAIN0, k = 2 * HP + 1;
	for (int y = Y0; y < Y1; y++) {
		long long A8[3];
		for (int c = 0; c < 3; c++)
			A8[c] = anchor8(y, c);
		const int w = std::max(0, FADE - (y - Y0));
		const int e = edge(y);
		for (int x = X0; x < std::min(X1, e); x++) {
			const int d = e - x;
			const long long f = 1024 - std::max(0, 16 - d) * 8;
			const int t = (x - X0) % (2 * gn);
			const int gx = GRAIN0 + (t < gn ? t : 2 * gn - 1 - t);
			uint8_t* o = out.at(x - X0, y - Y0);
			for (int c = 0; c < 3; c++) {
				const long long Rmix = floordiv(R[size_t(x - X0) * 3 + c] * w + 1024LL * (FADE - w), FADE);
				long long tex = px(gx, y, c) * k;
				for (int i = -HP; i <= HP; i++)
					tex -= px(gx + i, y, c);
				long long v = floordiv(floordiv(A8[c] * Rmix, 1024) * f, 8 * 1024) + floordiv(tex * 2, 3 * k);
				o[c] = (uint8_t)std::clamp(v, 0LL, 255LL);
			}
			o[3] = 255;
		}
	}
	return std::vector<Rgba>{out};
});

} // namespace MadeArt
