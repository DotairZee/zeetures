// a{sex}{stage}{slot}, picture and body data, for the C1 norns (slots a, b,
// c, e, f, g; sexes 0 and 4; stages 0, 1, 3 and 5): the owner's faces for
// every feeling, from the side and toward the camera, at every age (owner,
// 2026-12-02 for the first fronts, 2026-12-25 for the rest). The game drew
// these heads for Creatures 1 and has no sad, angry, surprised or sleepy
// face from the side for them, only copies of the normal one.
//
// Nothing of the game's is in here. art/c1_faces_embed.py wrote down only
// what is new (c1_faces_data.inc), and the pictures are made from the
// player's own copy:
//
// - Adult: each new frame is pieces of the game's own frames, or of new ones
//   made before it, plus the pixels newly painted.
// - Baby and child: the adult's new face shrunk as the game shrank its own
//   heads (younger(), below), over the younger head's own pixels wherever
//   the feeling changes nothing.
// - Old: the younger head (the adult's for the Brown Mouse, the White Haired
//   Pixie and the Horse, the child's for the others, whose old are that
//   size), in every frame, its hair gray and nothing else changed
//   (c1_faces_hair.cpp), lying where the game's own old head lies.
//   SkeletalCreature leaves out the old-age tint for them (c1FacesMade),
//   except the senile one every creature gets.
//
// Ears that rise or spread with a feeling reach past the game's frame. Every
// frame of such a view gets the same margin, and that view's points in the
// body data move with it, so the head stays where it was.
//
// A file that is not the one the faces were made on (another copy of the
// game, or heads replaced) is left as it is.

#include "MadeArt.h"
#include "c1_faces_hair.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace MadeArt {

std::vector<Rgba> unboxedHead(const std::string& name); // head_box.cpp

namespace {

using namespace C1;

#include "c1_faces_data.inc"

enum Age { BABY,
	CHILD,
	ADULT,
	OLD };
constexpr char kStage[] = "0135";

std::string fileOf(const char* head, int age) { // "e4" at an age: "a41e"
	return std::string("a") + head[1] + kStage[age] + head[0];
}

// which head and age a picture is of, or null
const C1Head* headOf(const std::string& name, int& age) {
	for (const C1Head& h : kC1Heads)
		for (age = BABY; age <= OLD; age++)
			if (name == fileOf(h.head, age))
				return &h;
	return nullptr;
}

uint16_t to565(const uint8_t* c) {
	return c[3] ? uint16_t(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)) : 0;
}

uint32_t fingerprint(const std::vector<Rgba>& frames) {
	uint32_t h = 2166136261u;
	auto add = [&](int v) {
		for (int byte : {v & 255, (v >> 8) & 255})
			h = (h ^ uint32_t(byte)) * 16777619u;
	};
	for (const Rgba& f : frames) {
		add(f.w), add(f.h);
		for (int y = 0; y < f.h; y++)
			for (int x = 0; x < f.w; x++)
				add(to565(f.at(x, y)));
	}
	return h;
}

// whether the player's file is the one the faces were made on
bool known(const C1Head& h, int age) {
	static std::map<std::string, bool> asked;
	const std::string name = fileOf(h.head, age);
	auto it = asked.find(name);
	if (it == asked.end()) {
		const auto frames = gameSprite(name);
		it = asked.emplace(name, frames.size() == 120 && fingerprint(frames) == h.fnv[age]).first;
	}
	return it->second;
}

struct Head {
	std::vector<Canvas> frames; // 120
	std::vector<std::pair<int, int>> size; // the game's
};

Head gameHead(const C1Head& h, int age) {
	Head out;
	// (the angry male Brown Mouse stood in a dark box: head_box.cpp)
	for (const Rgba& f : unboxedHead(fileOf(h.head, age))) {
		Canvas c(N);
		for (int y = 0; y < std::min(f.h, H - P); y++)
			for (int x = 0; x < std::min(f.w, W - P); x++)
				if (f.at(x, y)[3]) {
					const uint16_t v = to565(f.at(x, y));
					c[(y + P) * W + x + P] = v ? v : 32;
				}
		out.frames.push_back(std::move(c));
		out.size.push_back({f.w, f.h});
	}
	return out;
}

// one written frame laid over c (codes: c1_faces_data.inc)
void apply(const C1Frame& f, Canvas& c, const std::vector<Canvas>* game, const std::vector<Canvas>* made) {
	Canvas from[8];
	for (int k = 0; k < f.npieces; k++) {
		const C1Piece& p = f.pieces[k];
		const Canvas& ref = (p.kind == 0 ? *game : *made)[p.frame];
		from[k] = shifted(p.kind == 2 ? turned(ref) : ref, p.dy, p.dx);
	}
	int color = f.color0, i = 0;
	for (int r = 0; r < f.nruns; r++)
		for (int n = kC1Runs[(f.run0 + r) * 2 + 1], code = kC1Runs[(f.run0 + r) * 2]; n > 0 && i < f.w * f.h; n--, i++) {
			uint16_t& v = c[(f.y + i / f.w) * W + f.x + i % f.w];
			if (code == 15)
				v = kC1Colors[color++];
			else if (code == 14)
				v = 0;
			else if (code >= 1 && code <= f.npieces)
				v = from[code - 1][(f.y + i / f.w) * W + f.x + i % f.w];
		}
}

// the adult's head with the owner's faces; made: which frames are new
Head adultHead(const C1Head& h, std::vector<int>* made = nullptr) {
	Head out = gameHead(h, ADULT);
	const std::vector<Canvas> game = out.frames;
	for (int k = h.frame0; k < h.frame0 + h.nframes; k++) {
		const C1Frame& f = kC1Frames[k];
		if (f.stage != 3)
			continue;
		Canvas c(N);
		apply(f, c, &game, &out.frames);
		out.frames[f.frame] = std::move(c);
		if (made)
			made->push_back(f.frame);
	}
	return out;
}

// a picture shrunk by k about (P, P), its corner lying off by some pixels:
// each output pixel a weighted sum of the ones under it (Catmull-Rom,
// widened by the shrink), as the game's own younger heads look
struct Weights {
	struct Row {
		int first = 0;
		std::vector<double> w;
	};
	std::vector<Row> rows;
	Weights(int n, double k, double off) {
		for (int i = 0; i < n; i++) {
			const double c = (i + 0.5 - P) / k + P + off;
			Row r;
			double sum = 0;
			for (int j = 0; j < n; j++) {
				const double x = std::fabs(c - (j + 0.5)) * k, a = -0.5;
				if (x >= 2)
					continue;
				if (r.w.empty())
					r.first = j;
				r.w.push_back(x < 1 ? (a + 2) * x * x * x - (a + 3) * x * x + 1 : a * x * x * x - 5 * a * x * x + 8 * a * x - 4 * a);
				sum += r.w.back();
			}
			for (double& w : r.w)
				w /= std::max(sum, 1e-6);
			rows.push_back(std::move(r));
		}
	}
};

using Planes = std::vector<double>; // N times its channels

struct Part { // of the canvas; the ends are not in it
	int x0 = 0, y0 = 0, x1 = W, y1 = H;
};

// only the pixels of that part (the rest 0)
Planes shrink(const Planes& a, int channels, const Weights& down, const Weights& across, const Part& part) {
	Planes t(size_t(N) * channels), out(size_t(N) * channels);
	for (int y = part.y0; y < part.y1; y++)
		for (size_t j = 0; j < down.rows[y].w.size(); j++) {
			const double w = down.rows[y].w[j];
			const double* from = &a[size_t(down.rows[y].first + j) * W * channels];
			double* to = &t[size_t(y) * W * channels];
			for (int i = 0; i < W * channels; i++)
				to[i] += w * from[i];
		}
	for (int y = part.y0; y < part.y1; y++)
		for (int x = part.x0; x < part.x1; x++) {
			double* to = &out[(size_t(y) * W + x) * channels];
			const Weights::Row& row = across.rows[x];
			const double* from = &t[(size_t(y) * W + row.first) * channels];
			for (size_t j = 0; j < row.w.size(); j++)
				for (int c = 0; c < channels; c++)
					to[c] += row.w[j] * *from++;
		}
	return out;
}

Planes planes(const Canvas& c) { // red, green, blue, and whether drawn
	Planes p(size_t(N) * 4);
	for (int i = 0; i < N; i++)
		if (c[i])
			p[i * 4] = ((c[i] >> 11) & 31) << 3, p[i * 4 + 1] = ((c[i] >> 5) & 63) << 2, p[i * 4 + 2] = (c[i] & 31) << 3, p[i * 4 + 3] = 1;
	return p;
}

// the child's or the baby's head with the adult's faces
Head youngerHead(const C1Head& h, int age) {
	std::vector<int> made;
	const Head game = gameHead(h, ADULT), adult = adultHead(h, &made);
	Head out = gameHead(h, age);
	const double k = age == CHILD ? 0.85 : 0.70;
	const auto& seats = kC1Seats[(&h - kC1Heads) * 2 + (age == CHILD ? 0 : 1)];
	const std::vector<Canvas> small(out.frames.begin(), out.frames.begin() + 20);
	std::sort(made.begin(), made.end(), [](int a, int b) { return std::make_pair(a % 20, a) < std::make_pair(b % 20, b); });
	int rest = -1;
	Planes was;
	for (int f : made) {
		const int r = f % 20;
		const Weights down(H, k, seats[r][0]), across(W, k, seats[r][1]);
		if (r != rest)
			rest = r, was = shrink(planes(game.frames[r]), 4, down, across, Part());
		Canvas& c = out.frames[f];
		c = small[r];
		const Canvas &now = adult.frames[f], &before = game.frames[r];
		Planes change(N);
		bool any = false;
		for (int i = 0; i < N; i++)
			if (now[i] != before[i])
				change[i] = 1, any = true;
		if (!any)
			continue;
		change = shrink(change, 1, down, across, Part());
		Part part{W, H, 0, 0}; // (only there is anything to work out)
		for (int i = 0; i < N; i++)
			if (change[i] >= 0.04)
				part = {std::min(part.x0, i % W), std::min(part.y0, i / W), std::max(part.x1, i % W + 1), std::max(part.y1, i / W + 1)};
		const Planes face = shrink(planes(now), 4, down, across, part), own = planes(small[r]);
		for (int i = 0; i < N; i++) {
			const double d = std::clamp(change[i], 0.0, 1.0);
			if (d < 0.04)
				continue;
			const double w = (1 - d) * (1 - d);
			double e[4];
			for (int j = 0; j < 4; j++)
				e[j] = face[i * 4 + j] + (own[i * 4 + j] - was[i * 4 + j]) * w;
			auto step = [&](int j) { return (int)std::nearbyint(std::clamp(e[j] / std::max(e[3], 0.5), 0.0, 255.0)); };
			const uint16_t v = uint16_t(((step(0) >> 3) << 11) | ((step(1) >> 2) << 5) | (step(2) >> 3));
			c[i] = e[3] < 0.5 ? 0 : v ? v
									  : 32;
		}
	}
	for (int n = h.frame0; n < h.frame0 + h.nframes; n++) // (tidied by hand rules)
		if (kC1Frames[n].stage == (age == CHILD ? 1 : 0))
			apply(kC1Frames[n], out.frames[kC1Frames[n].frame], nullptr, nullptr);
	return out;
}

Bits outlined(const C1Head& h, bool sad, int view, bool& any) {
	Bits m(N);
	any = false;
	for (const auto& o : kC1Hair)
		if (!std::strcmp(o.head, h.head) && o.sad == int(sad) && o.view == view) {
			any = true;
			for (int r = 0, i = 0; r < o.nruns; r++)
				for (int n = kC1HairRuns[o.run0 + r]; n > 0 && i < N; n--, i++)
					m[i] = r & 1;
		}
	return m;
}

// the old head: a younger one's frames, gray-haired, where the old lie
Head oldHead(const C1Head& h) {
	const C1Old& o = kC1Olds[&h - kC1Heads];
	const Head young = h.oldFromChild ? youngerHead(h, CHILD) : adultHead(h), grown = h.oldFromChild ? Head() : gameHead(h, ADULT);
	const std::vector<Canvas>& rest = h.oldFromChild ? young.frames : grown.frames; // (the resting frames are the game's)
	const std::string head = h.head;
	Bits eyes[10];
	for (int v = 0; v < 9; v++)
		eyes[v] = eyeOf(rest[v], shifted(rest[v + 10], o.shut[v][0], o.shut[v][1]));
	eyes[9] = Bits(N);
	// c, a younger frame of a view, shifted from the resting one by at
	auto gray = [&](int view, const Canvas& c, const int16_t* at, bool sad) {
		if (head[0] == 'a')
			return c;
		const bool left = view >= 4 && view < 8;
		const int w = left ? view - 4 : view;
		const Canvas q = left ? turned(c) : c;
		const Bits eye = shifted(left ? turned(eyes[view]) : eyes[view], at[0], left ? -at[1] : at[1]);
		bool drawn, lock;
		Bits line = outlined(h, false, w, drawn), more = outlined(h, true, w, lock);
		Bits hair;
		if (drawn) {
			// (the outlines are of the views looking right)
			const int down = at[0] + (left ? o.turned[view - 4][0] : 0), right = left ? o.turned[view - 4][1] - at[1] : at[1];
			line = shifted(line, down, right), more = shifted(more, down, right);
			hair = hairInOutline(head, q, eye, &line, sad && lock ? &more : nullptr);
		} else
			hair = hairByColor(head, w, q, eye);
		const Canvas g = grayed(head, view, q, hair, o.dark, o.light);
		return left ? turned(g) : g;
	};
	Head out = gameHead(h, OLD);
	const int16_t none[2] = {0, 0};
	for (int f = 0; f < 120; f++) {
		const int16_t* lie = o.lie[f % 20];
		const int q = lie[0], view = q % 10, g = f / 20 * 20 + q;
		if (f < 20) {
			out.frames[f] = shifted(gray(view, rest[q], none, false), lie[1], lie[2]);
			continue;
		}
		const int16_t* own = nullptr; // the game's own happy, sad and angry toward the camera, and the backs
		for (auto& w : o.own)
			if (w[0] == f)
				own = w;
		if (own) {
			out.frames[f] = shifted(gray(view, young.frames[f], own + 3, false), own[1], own[2]);
			continue;
		}
		const int16_t* at = none;
		if (view > 7)
			at = o.front[f == 88 ? 0 : f == 98 ? 1
								   : f == 108  ? 2
											   : 3];
		out.frames[f] = shifted(gray(view, young.frames[g], at, f / 20 == 2), lie[1], lie[2]);
	}
	return out;
}

// whether the pictures can have their margins: not if the player has body
// data of their own for this head (the ears are cut at the game's frame)
bool marginsFit(const std::string& name) {
	return !hasOwnBodyData(name + ".att");
}

std::vector<Rgba> withFaces(const std::string& name) {
	int age;
	const C1Head* h = headOf(name, age);
	if (!h || !c1FacesMade(name))
		return name == "a03a" ? unboxedHead(name) : std::vector<Rgba>{};
	const Head head = age == ADULT ? adultHead(*h) : age == OLD ? oldHead(*h)
																: youngerHead(*h, age);
	const bool fit = marginsFit(name);
	std::vector<Rgba> out;
	for (int f = 0; f < 120; f++) {
		const auto* m = kC1Margins[(h - kC1Heads) * 4 + age][f % 10];
		const int left = fit ? m[0] : 0, up = fit ? m[1] : 0, x0 = P - left, y0 = P - up;
		const Canvas& c = head.frames[f];
		int w = head.size[f].first + left, t = head.size[f].second + up;
		for (int i = 0; i < N; i++)
			if (c[i])
				w = std::max(w, i % W - x0 + 1), t = std::max(t, i / W - y0 + 1);
		Rgba a(w, t);
		for (int y = 0; y < t; y++)
			for (int x = 0; x < w; x++)
				if (const uint16_t v = c[(y + y0) * W + x + x0]) {
					uint8_t* p = a.at(x, y);
					p[0] = uint8_t(((v >> 11) & 31) << 3), p[1] = uint8_t(((v >> 5) & 63) << 2), p[2] = uint8_t((v & 31) << 3), p[3] = 255;
				}
		out.push_back(std::move(a));
	}
	return out;
}

// the numbers of a body data file, line by line
std::vector<std::vector<int>> pointsIn(const std::string& text) {
	std::vector<std::vector<int>> rows(1);
	for (size_t i = 0; i < text.size(); i++) {
		if (text[i] >= '0' && text[i] <= '9') {
			int v = 0;
			for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; i++)
				v = v * 10 + text[i] - '0';
			rows.back().push_back(v);
			i--;
		} else if ((text[i] == '\n' || text[i] == '\r') && !rows.back().empty())
			rows.emplace_back();
	}
	return rows;
}

// the game's body data for the head, each view's points moved by its margin;
// none (the game's own is used) if no view has one
std::string withMargins(const std::string& name) {
	int age;
	const C1Head* h = headOf(name, age);
	if (!h || !c1FacesMade(name) || !replacesGame(name))
		return {};
	const auto& margins = kC1Margins[(h - kC1Heads) * 4 + age];
	auto rows = pointsIn(gameFile("Body Data", name + ".att"));
	bool any = false;
	if (rows.size() < 10 && age == OLD) {
		// (the game has none for the old female Pixie and Horse: the younger
		// head's own, where that head lies on the old one's place)
		const auto younger = pointsIn(gameFile("Body Data", fileOf(h->head, h->oldFromChild ? CHILD : ADULT) + ".att"));
		if (younger.size() < 10)
			return {};
		rows.clear();
		for (int v = 0; v < 10; v++) {
			const int16_t* lie = kC1Olds[h - kC1Heads].lie[v];
			rows.push_back(younger[lie[0] % 10]);
			for (size_t i = 0; i < rows[v].size(); i++)
				rows[v][i] = std::max(0, rows[v][i] + (i % 2 ? lie[1] : lie[2]));
		}
		any = true;
	}
	for (auto& m : margins)
		any = any || m[0] || m[1];
	if (!any || rows.size() < 10)
		return {};
	std::string out;
	for (int v = 0; v < 10; v++) {
		for (size_t i = 0; i < rows[v].size(); i++)
			out += (i ? " " : "") + std::to_string(rows[v][i] + margins[v][i % 2]);
		out += "\r\n";
	}
	return out;
}

struct RegisterAll {
	RegisterAll() {
		for (const C1Head& h : kC1Heads)
			for (int age = BABY; age <= OLD; age++) {
				const std::string name = fileOf(h.head, age);
				Register(name, [name] { return withFaces(name); }, true);
				RegisterBodyData(name + ".att", [name] { return withMargins(name); });
			}
	}
} registerAll;

} // namespace

bool c1FacesMade(const std::string& name) {
	int age;
	const C1Head* h = headOf(name, age);
	if (!h || !known(*h, age) || !known(*h, ADULT))
		return false;
	return age != OLD || !h->oldFromChild || known(*h, CHILD);
}

} // namespace MadeArt
