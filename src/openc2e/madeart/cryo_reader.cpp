// zcrt: art/cryo_reader.py. The cryo cabinet's reader on the domed lab's
// green monitor: the outline of a real creature facing the viewer (Hebe for
// norns, Worker for ettins, Bulbous for grendels; owner, 2026-12-11), put
// together from the game's own body parts as the engine draws a creature
// facing the camera, shrunk to the screen and drawn in green phosphor over
// the reader's screen and heart monitor (zcrb, Zeetures's own art in
// zeetures-art), with the change effects (scan line, a part flashing,
// static, ripple, flash). Integer arithmetic as in the recipe, so the
// pictures are the same to the pixel. cryo-chamber.cos places it (2 3 302)
// at 4448, 1361.

#include "MadeArt.h"

#include "PathResolver.h"
#include "fileformats/ImageUtils.h"

#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <sstream>
#include <string>
#include <vector>

namespace MadeArt {

namespace {

const int W1 = 59, H1 = 51;
const int BOX_X0 = 4, BOX_X1 = 55, BOX_Y1 = 37, BOX_W = 51, BOX_H = 34;
const int STAGE = 4, FRAME = 8;

struct Kind {
	int genus;
	char slot;
};
const Kind KINDS[3] = {{0, 'h'}, {2, 'a'}, {1, 'a'}}; // norn, ettin, grendel

struct PartDef {
	char letter;
	int parent, order;
};
const PartDef PARTS[14] = {{'b', -1, -1}, {'a', 0, 0}, {'c', 0, 1}, {'f', 0, 2}, {'i', 0, 3}, {'k', 0, 4}, {'m', 0, 5},
	{'d', 2, 1}, {'g', 3, 1}, {'j', 4, 1}, {'l', 5, 1}, {'e', 7, 1}, {'h', 8, 1}, {'n', 6, 1}};
const int FRONT[14] = {6, 13, 2, 4, 9, 5, 3, 7, 8, 10, 0, 11, 12, 1};
const int GROUP[14] = {3, 0, 2, 2, 1, 1, 3, 2, 2, 1, 1, 2, 2, 3};
const int BREATH[8] = {241, 255, 261, 255, 241, 226, 220, 226};
const int WAVE[11] = {0, 35, 58, 63, 48, 18, -18, -48, -63, -58, -35};
const int TEARS[4] = {-4, -3, 3, 4};

long long floordiv(long long a, long long b) {
	long long q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0)))
		q--;
	return q;
}

struct Rng {
	unsigned long long s;
	explicit Rng(unsigned long long seed)
		: s(seed) {}
	int operator()() {
		s = (s * 1103515245ULL + 12345ULL) % 2147483648ULL;
		return int(s >> 16);
	}
};

std::vector<std::vector<int>> readAtt(const std::string& text) {
	std::vector<std::vector<int>> rows;
	std::string line;
	std::istringstream in(text);
	while (std::getline(in, line)) {
		std::istringstream ls(line);
		std::vector<int> nums;
		int v;
		while (ls >> v)
			nums.push_back(v);
		if (!nums.empty())
			rows.push_back(nums);
	}
	return rows;
}

struct Shrunk {
	int tw = 0, th = 0;
	std::vector<uint8_t> inside;
	std::vector<int> group, shade;
};

// the kind's body facing the camera, shrunk to fit the box; empty if the
// game lacks its body or head
Shrunk creature(const Kind& k) {
	Rgba pics[14];
	std::vector<int> atts[14];
	bool have[14] = {};
	for (int i = 0; i < 14; i++)
		for (int st = STAGE; st >= 0; st--) {
			std::string stem = fmt::format("{}{}{}{}", PARTS[i].letter, k.genus, st, k.slot);
			std::vector<Rgba> fr = gameSprite(stem);
			if (fr.empty())
				continue;
			std::string att = gameFile("Body Data", stem + ".att");
			if (att.empty())
				continue;
			auto rows = readAtt(att);
			if ((int)fr.size() > FRAME && (int)rows.size() > FRAME && rows[FRAME].size() >= 2) {
				pics[i] = fr[FRAME];
				atts[i] = rows[FRAME];
				have[i] = true;
				break;
			}
		}
	if (!have[0] || !have[1])
		return {};
	int x[14] = {}, y[14] = {};
	for (int i = 0; i < 14; i++) {
		const int parent = PARTS[i].parent, order = PARTS[i].order;
		if (parent < 0 || !have[i])
			continue;
		const auto& pa = atts[parent];
		if (!have[parent] || (int)pa.size() < order * 2 + 2) {
			have[i] = false;
			continue;
		}
		x[i] = x[parent] + pa[order * 2] - atts[i][0];
		y[i] = y[parent] + pa[order * 2 + 1] - atts[i][1];
	}
	int lx = 1 << 30, ly = 1 << 30, hx = -(1 << 30), hy = -(1 << 30);
	for (int i = 0; i < 14; i++)
		if (have[i]) {
			lx = std::min(lx, x[i]);
			ly = std::min(ly, y[i]);
			hx = std::max(hx, x[i] + pics[i].w);
			hy = std::max(hy, y[i] + pics[i].h);
		}
	const int W = hx - lx, H = hy - ly;
	std::vector<int> part(size_t(W) * H, 0), lum(size_t(W) * H, 0);
	for (int i : FRONT) {
		if (!have[i])
			continue;
		for (int py = 0; py < pics[i].h; py++)
			for (int px = 0; px < pics[i].w; px++) {
				const uint8_t* p = pics[i].at(px, py);
				if (!p[3])
					continue;
				const size_t at = size_t(py + y[i] - ly) * W + (px + x[i] - lx);
				part[at] = i + 1;
				lum[at] = (77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8;
			}
	}

	Shrunk s;
	s.th = BOX_H;
	s.tw = W * s.th / H;
	if (s.tw > BOX_W) {
		s.tw = BOX_W;
		s.th = H * s.tw / W;
	}
	const int tw = s.tw, th = s.th;
	s.inside.assign(size_t(tw) * th, 0);
	s.group.assign(size_t(tw) * th, 0);
	s.shade.assign(size_t(tw) * th, 0);
	std::vector<int> L(size_t(tw) * th, 0);
	int rank[14];
	for (int r = 0; r < 14; r++)
		rank[FRONT[r]] = r;
	for (int ty = 0; ty < th; ty++) {
		const int y0 = ty * H / th, y1 = std::max(y0 + 1, (ty + 1) * H / th);
		for (int tx = 0; tx < tw; tx++) {
			const int x0 = tx * W / tw, x1 = std::max(x0 + 1, (tx + 1) * W / tw);
			int counts[15] = {};
			long long sum = 0;
			int n = 0;
			for (int sy = y0; sy < y1; sy++)
				for (int sx = x0; sx < x1; sx++) {
					const int p = part[size_t(sy) * W + sx];
					counts[p]++;
					if (p) {
						n++;
						sum += lum[size_t(sy) * W + sx];
					}
				}
			const int area = (y1 - y0) * (x1 - x0);
			if (n == 0 || 2 * n < area)
				continue;
			int best = -1;
			for (int p = 0; p < 14; p++) {
				const int c = counts[p + 1];
				if (c && (best < 0 || c > counts[best + 1] || (c == counts[best + 1] && rank[p] > rank[best])))
					best = p;
			}
			const size_t at = size_t(ty) * tw + tx;
			s.inside[at] = 1;
			s.group[at] = GROUP[best];
			L[at] = int(sum / n);
		}
	}
	std::vector<int> v;
	for (size_t i = 0; i < L.size(); i++)
		if (s.inside[i])
			v.push_back(L[i]);
	std::sort(v.begin(), v.end());
	int lo = v[v.size() * 5 / 100], hi = v[v.size() * 95 / 100];
	if (hi <= lo)
		hi = lo + 1;
	for (size_t i = 0; i < L.size(); i++)
		s.shade[i] = L[i] <= lo ? 0 : L[i] >= hi ? 256 : (L[i] - lo) * 256 / (hi - lo);
	return s;
}

// the creature's light on the screen (256 = full) for picture j (0-7
// steady, 8-19 a change) of kind kidx
std::vector<long long> phosphor(const Shrunk& c, int kidx, int j) {
	const int cx0 = BOX_X0 + (BOX_X1 - BOX_X0 - c.tw) / 2;
	const int cy0 = BOX_Y1 - c.th;
	int boost = 256, scan = -1, flash = -1, staticThr = -1;
	int shift[H1] = {};
	Rng rng(0);
	if (j < 8) {
		boost = BREATH[j];
	} else {
		const int sub = j - 8;
		rng = Rng(7000 + kidx * 100 + sub);
		if (sub <= 3) {
			scan = std::array<int, 4>{7, 16, 26, 34}[sub];
			flash = sub;
		} else if (sub <= 6) {
			for (int b = 0; b < 5; b++) {
				const int by0 = 3 + rng() % 32;
				const int bh = 1 + rng() % 3;
				const int dx = TEARS[rng() % 4];
				for (int yy = by0; yy < std::min(H1, by0 + bh); yy++)
					shift[yy] = dx;
			}
			staticThr = sub == 5 ? 920 : 945;
			boost = sub == 5 ? 225 : 269;
			scan = std::array<int, 3>{28, 18, 10}[sub - 4];
		} else if (sub <= 9) {
			const int amp = std::array<int, 3>{2, 3, 2}[sub - 7];
			for (int yy = 0; yy < H1; yy++)
				shift[yy] = (int)floordiv(amp * WAVE[(yy + 4 * (sub - 7)) % 11] + 32, 64);
			scan = std::array<int, 3>{12, 22, 30}[sub - 7];
			flash = sub - 7;
		} else if (sub == 10) {
			boost = 379;
			scan = 20;
		} else {
			boost = 294;
		}
	}
	std::vector<uint8_t> IN(size_t(W1) * H1, 0);
	std::vector<int> G(size_t(W1) * H1, 0), S(size_t(W1) * H1, 0);
	for (int yy = 0; yy < H1; yy++) {
		const int ly = yy - cy0;
		if (ly < 0 || ly >= c.th)
			continue;
		for (int xx = 0; xx < W1; xx++) {
			const int lx = xx - cx0 - shift[yy];
			if (lx >= 0 && lx < c.tw && c.inside[size_t(ly) * c.tw + lx]) {
				const size_t at = size_t(yy) * W1 + xx;
				IN[at] = 1;
				G[at] = c.group[size_t(ly) * c.tw + lx];
				S[at] = c.shade[size_t(ly) * c.tw + lx];
			}
		}
	}
	auto in = [&](int xx, int yy) { return xx >= 0 && xx < W1 && yy >= 0 && yy < H1 && IN[size_t(yy) * W1 + xx]; };
	std::vector<uint8_t> OL(size_t(W1) * H1, 0);
	for (int yy = 0; yy < H1; yy++)
		for (int xx = 0; xx < W1; xx++)
			OL[size_t(yy) * W1 + xx] = in(xx, yy) && (!in(xx, yy - 1) || !in(xx, yy + 1) || !in(xx - 1, yy) || !in(xx + 1, yy));
	std::vector<long long> P(size_t(W1) * H1, 0);
	for (size_t at = 0; at < P.size(); at++) {
		long long p = 0;
		if (IN[at])
			p = 16 + S[at] * 150 / 256;
		if (OL[at])
			p = 243;
		if (flash >= 0 && IN[at] && G[at] == flash)
			p = OL[at] ? 360 : p + 56;
		P[at] = p * boost / 256;
	}
	if (flash >= 0) {
		auto edge = [&](int xx, int yy) {
			if (xx < 0 || xx >= W1 || yy < 0 || yy >= H1)
				return false;
			const size_t at = size_t(yy) * W1 + xx;
			return OL[at] && G[at] == flash;
		};
		for (int yy = 0; yy < H1; yy++)
			for (int xx = 0; xx < W1; xx++)
				if (!IN[size_t(yy) * W1 + xx] && (edge(xx, yy - 1) || edge(xx, yy + 1) || edge(xx - 1, yy) || edge(xx + 1, yy)))
					P[size_t(yy) * W1 + xx] = 180LL * boost / 256;
	}
	if (scan >= 0) {
		const int rows[3][2] = {{scan - 1, 64}, {scan, 256}, {scan + 1, 64}};
		for (auto& r : rows)
			if (r[0] >= 0 && r[0] < H1)
				for (int xx = 3; xx < 56; xx++)
					P[size_t(r[0]) * W1 + xx] += r[1] * (123 + (IN[size_t(r[0]) * W1 + xx] ? 200 : 0)) / 256;
	}
	if (staticThr >= 0)
		for (int yy = 0; yy < BOX_Y1; yy++)
			for (int xx = 0; xx < W1; xx++)
				if (rng() % 1000 >= staticThr)
					P[size_t(yy) * W1 + xx] += 154 + rng() % 103;
	return P;
}

// the creature's light added to a base frame
Rgba lay(const Rgba& base, const std::vector<long long>& P) {
	auto pc256 = [&](int xx, int yy) -> long long {
		if (xx < 0 || xx >= W1 || yy < 0 || yy >= H1)
			return 0;
		return std::min(P[size_t(yy) * W1 + xx], 256LL);
	};
	Rgba out = base;
	const int k3[3] = {1, 2, 1};
	for (int yy = 0; yy < H1; yy++)
		for (int xx = 0; xx < W1; xx++) {
			uint8_t* o = out.at(xx, yy);
			if (!base.at(xx, yy)[3])
				continue;
			long long bt = 0, bw = 0;
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++)
					bt += k3[dy + 1] * k3[dx + 1] * pc256(xx + dx, yy + dy);
			bt /= 16;
			for (int dy = -2; dy <= 2; dy++)
				for (int dx = -2; dx <= 2; dx++)
					bw += pc256(xx + dx, yy + dy);
			bw /= 25;
			const long long pc = std::min(P[size_t(yy) * W1 + xx], 384LL);
			const long long hot = pc <= 218 ? 0 : std::min(256LL, (pc - 218) * 256 / 153);
			const long long d[3] = {(56 * pc + 36 * bt + 15 * bw + 115 * hot) / 256,
				(184 * pc + 87 * bt + 41 * bw + 56 * hot) / 256,
				(51 * pc + 31 * bt + 13 * bw + 102 * hot) / 256};
			const long long rowf = yy % 2 == 0 ? 261 : 223;
			for (int ch = 0; ch < 3; ch++)
				o[ch] = (uint8_t)std::min(255LL, base.at(xx, yy)[ch] + d[ch] * rowf / 256);
		}
	return out;
}

} // namespace

static Register zcrt("zcrt", [] {
	std::vector<Rgba> base;
	auto file = findZeeturesArtFile("zcrb.png");
	if (file.empty())
		return std::vector<Rgba>();
	for (auto& im : ImageUtils::ReadImage(file)) {
		if (im.format != if_rgba32 || im.width != W1 || im.height != H1)
			return std::vector<Rgba>();
		Rgba f(W1, H1);
		std::copy(im.data.data(), im.data.data() + f.px.size(), f.px.begin());
		base.push_back(std::move(f));
	}
	if (base.size() != 24)
		return std::vector<Rgba>();
	std::vector<Rgba> frames(base.begin(), base.begin() + 4);
	for (int kidx = 0; kidx < 3; kidx++) {
		const Shrunk c = creature(KINDS[kidx]);
		for (int j = 0; j < 20; j++)
			frames.push_back(c.tw ? lay(base[4 + j], phosphor(c, kidx, j)) : base[4 + j]);
	}
	return frames;
});

} // namespace MadeArt
