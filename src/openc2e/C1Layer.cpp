#include "C1Layer.h"

#include <cstdio>

#include "Additions.h"
#include "Camera.h"
#include "EmbeddedFiles.h"
#include "Engine.h"
#include "GameFolder.h"
#include "HandMovable.h"
#include "Map.h"
#include "MetaRoom.h"
#include "Room.h"
#include "World.h"
#include "Agent.h"
#include "PathResolver.h"
#include "PointerAgent.h"
#include "SpritePart.h"
#include "CompoundAgent.h"
#include "caosValue.h"
#include "common/creaturesImage.h"
#include "creatures/Kinds.h"
#include "common/devenv.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/paletteFile.h"
#include "fileformats/sprImage.h"
#include "madeart/MadeArt.h"
#include "common/io/FileReader.h"
#include "common/io/SpanReader.h"
#include "fileformats/pngImage.h"

#include <fmt/core.h>
#include <ostream>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;

namespace C1Layer {

static bool s_found = false, s_open = false, s_grendelMother = true, s_edenMap = false;
// (the way down opening or closing from Preferences, and which: setOpen)
static bool s_changing = false, s_changingTo = false;
static unsigned int s_changingSince = 0;
static bool s_roomsAdded = false; // (this world load's)
static bool s_swept = false;       // (pushUpFromBelow done in this world; saved)
// the TOP the world was saved with (C1Layer.h: 2400 before 2026-12-08,
// when no line said), and whether its layer's objects are being put back
// from a save made with another
static int s_savedTop = 2400;
static bool s_restoreMoved = false;
static fs::path s_folder;         // (found at each world load)
static bool s_folderKnown = false;

static void runWayDown(bool wayDown = true);
static void apply();
static void pushUpFromBelow();

// C1's map as C2-style rooms (additions/c1-rooms.txt: our own layout,
// measured from C1's room boxes and ground line; C1 coordinates): C1's own
// rooms as walkways, open air down to its ground line, the sea, and Eden-
// style lift shafts (a room from each stop's floor to the next, doors of
// 120 between), each with its ecology ("eco" lines: C2's room values, by
// region). Added once a world load, the first time the layer is open;
// they stay while the world runs (closing hides the layer and its way down).
static void addRooms(MetaRoom* m) {
	std::istringstream in(Additions::text("c1-rooms.txt"));
	std::map<int, std::shared_ptr<Room>> byId;
	std::string line;
	int rooms = 0, doors = 0, ecologies = 0;
	while (std::getline(in, line)) {
		std::istringstream l(line);
		std::string key;
		if (!(l >> key))
			continue;
		if (key == "room") {
			int id, type, xl, xr, tl, tr, bl, br;
			if (!(l >> id >> type >> xl >> xr >> tl >> tr >> bl >> br))
				continue;
			auto r = std::make_shared<Room>(xl, xr, tl + TOP, tr + TOP, bl + TOP, br + TOP);
			r->type = type;
			// (until its "eco" line: open air and outdoor walkways bright,
			// rooms inside dimmer, the sea pressed)
			r->temp = type == 2 ? 100 : 112;
			r->lite = type == 3 ? 255 : type == 1 ? 230 : type == 2 ? 120 : 150;
			r->pres = type == 2 ? 230 : 150;
			r->ontr = r->intr = 60;
			// where the hand may put things down (C2's drop status: 1 above
			// the floor, 0 never, as in lift shafts). Left at the Room's 0,
			// the hand could put nothing down anywhere in Old Albia (owner,
			// 2026-12-05: "can't put the creature down in Old Albia")
			int drop = 1;
			if (l >> drop)
				r->dropstatus = drop;
			else
				r->dropstatus = 1;
			m->addRoom(r);
			// (numbered from FIRST_ROOM: the world's additions make and
			// resize rooms by number, 300 and 310-313 among them, and
			// would take ours; the same number at every load, for saves)
			r->id = FIRST_ROOM + id;
			if (world.map->room_base <= r->id)
				world.map->room_base = r->id + 1;
			byId[id] = r;
			rooms++;
		} else if (key == "door") {
			int a, b, perm;
			if (!(l >> a >> b >> perm) || !byId.count(a) || !byId.count(b))
				continue;
			world.map->setDoorPerm(byId[a], byId[b], perm);
			doors++;
		} else if (key == "eco") {
			// a room's ecology (owner, 2026-12-05: "do an audit of all the
			// ecology traits in Old Albia"; C1 kept only indoors/outdoors, so
			// these are our own, after C2's rooms of the same kind):
			// TEMP LITE LSRC OUT HSRC PRES ONTR INTR, radiation 0
			int id, temp, lite, lsrc, out, hsrc, pres, ontr, intr;
			if (!(l >> id >> temp >> lite >> lsrc >> out >> hsrc >> pres >> ontr >> intr) || !byId.count(id))
				continue;
			Room& r = *byId[id];
			r.temp = temp;
			r.lite = lite;
			r.lsrc = lsrc;
			r.hsrc = hsrc;
			r.pres = pres;
			r.ontr = ontr;
			r.intr = intr;
			r.radn = r.rsrc = r.psrc = 0;
			// how far under the open sky, for night (World::tickDaylight):
			// the engine reckons it from C2's painted sky, which does not
			// reach down here, so every room of the layer stayed as bright
			// at night as by day
			r.outdoors = std::clamp(out, 0, 100) / 100.0f;
			ecologies++;
		}
	}
	m->setBelow(m->belowBackground(), GAP + HEIGHT); // (the room grid is made again)
	fmt::print("* C1 layer: {} rooms ({} with their ecology) and {} doors\n", rooms, ecologies, doors);
}

const std::vector<LitBox>& litPlaces() {
	// (owner, 2026-12-05: "I want you to do a lighting audit in Old Albia so
	// that you can mark all the places that stay light during the night")
	static std::vector<LitBox> boxes;
	static bool read = false;
	if (!read) {
		read = true;
		std::istringstream in(Additions::text("c1-rooms.txt"));
		std::string line;
		while (std::getline(in, line)) {
			std::istringstream l(line);
			std::string key;
			LitBox b;
			if ((l >> key) && key == "lit" && (l >> b.left >> b.right >> b.top >> b.bottom))
				boxes.push_back(b);
		}
	}
	return boxes;
}

// a file or folder in dir, whatever the case of its name (C1's files are
// named in mixed case: "Images", "Palettes", "back.spr")
static fs::path inFolder(const fs::path& dir, const std::string& name) {
	std::error_code ec;
	if (dir.empty() || !fs::is_directory(dir, ec))
		return {};
	if (fs::exists(dir / name, ec))
		return dir / name;
	auto lower = [](std::string s) {
		for (auto& ch : s)
			ch = (char)std::tolower((unsigned char)ch);
		return s;
	};
	std::string want = lower(name);
	for (auto& e : fs::directory_iterator(dir, ec))
		if (lower(e.path().filename().string()) == want)
			return e.path();
	return {};
}

static bool isC1Folder(const fs::path& dir) {
	return !inFolder(dir, "Eden.sfc").empty() && !inFolder(inFolder(dir, "Images"), "back.spr").empty() &&
		   !inFolder(inFolder(dir, "Palettes"), "palette.dta").empty();
}

static fs::path findFolder() {
	if (const char* e = devenv("OPENC2E_C1_DIR"))
		return isC1Folder(e) ? fs::path(e) : fs::path();
	const fs::path& c2 = GameFolder::currentFolder();
	if (c2.empty())
		return {};
	fs::path c1 = inFolder(c2.parent_path(), "Creatures 1");
	return isC1Folder(c1) ? c1 : fs::path();
}

fs::path folder() {
	if (!s_folderKnown) {
		s_folder = findFolder();
		s_folderKnown = true;
	}
	return s_folder;
}

int state() {
	if (!s_edenMap || folder().empty())
		return 0;
	if (!s_found)
		return 1;
	return s_open ? 3 : 2;
}

// Owner, 2026-12-04: "when the shaft is opened (i.e., when a norn activates
// the root), the camera should immediately focus on it": the view, no longer
// following anyone, jumps to centre on the way down, a little above the
// bank so the frame and pulley show as they go up.
void lookAtWayDown() {
	if (state() == 0 || !engine.camera)
		return;
	engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
	engine.camera->moveToGlobal(4312 - (int)engine.camera->getWidth() / 2, 2150 - (int)engine.camera->getHeight() / 2, jump);
}

void openFromScript() {
	if (state() == 0)
		return;
	s_found = true;
	s_changing = false;
	if (!s_open) {
		s_open = true;
		apply();
		runWayDown(false);
	}
}

bool found() {
	return s_found;
}

bool open() {
	return s_open;
}

// Old Albia's own objects (its scripts' classes), which belong down there
static bool layerClass(const Agent* a) {
	if (a->family == 2 && a->genus == 21 && a->species >= 150 && a->species <= 249)
		return true;
	if (a->family == 2 && a->genus == 2 && a->species >= 160 && a->species <= 169)
		return true;
	if (a->family == 3 && a->species >= 160 && a->species <= 169)
		return true;
	// (Old Albia's working objects, batch 3 on: C1's own family and genus,
	// species 400-499)
	return (a->family == 2 || a->family == 3) && a->species >= 400 && a->species <= 499;
}

// Owner, 2026-12-04: whatever lay under Zeetures' ground before Old Albia
// opened ("the ball and the critter: must've been under the ground in
// Zeetures before Old Albia": C2's own world has a beach ball with a critter
// on it at its bottom edge, x 0, y 2400) is pushed up as Old Albia opens: an
// object (or creature) wholly below C2's map (its top at y 2399 or lower) is
// set on the lowest floor of C2's rooms at its place. Not what is carried or
// riding, nor Old Albia's own objects. Once in a world, the first time Old
// Albia is there (opened by the root nub or Preferences, or a world loading
// with it open), and saved ("c1layer-swept"): C2's own rescue of things
// fallen out of its rooms (World.cpp) moves them up within 100 ticks while
// Old Albia is closed, but once it is open they lie in its rooms; and what
// creatures later carry down there must stay. (Things C2 keeps under its floors on
// purpose, the stream bed's earth and what lives in the water pocket, reach
// up into C2's map and stay: a first try that moved everything below the
// lowest floor moved them too.)
static void pushUpFromBelow() {
	if (!world.map)
		return;
	for (auto& a : world.agents) {
		if (!a || a->isDying() || a->carriedby || a->invehicle || a.get() == (Agent*)world.hand() || layerClass(a.get()))
			continue;
		if (a->y < MAP_FOOT - 1)
			continue;
		float w = (float)a->getWidth(), h = (float)a->getHeight(), cx = a->x + w / 2.0f;
		// (the nearest place sideways with C2's rooms over it: at the map's
		// east-west seam no room reaches x 0)
		float lowest = -1, at = cx;
		for (int d = 0; d <= 600 && lowest < 0; d += 8)
			for (float x : {cx - d, cx + d}) {
				float xw = std::fmod(x + 8352.0f, 8352.0f);
				float l = -1;
				for (auto& r : world.map->getRooms())
					if (r->id < 1000 && xw >= r->x_left && xw <= r->x_right)
						l = std::max(l, r->floorYatX(xw));
				if (l >= 0 && lowest < 0)
					lowest = l, at = xw;
			}
		if (lowest < 0)
			continue;
		a->velx = a->vely = 0;
		a->moveTo(at - w / 2.0f, lowest - h - 1, true);
		fmt::print("* C1 layer: {} {} {} pushed up from under the ground to y {:.0f} (x {:.0f})\n", (int)a->family, (int)a->genus, a->species, a->y, a->x);
	}
}

// Owner, 2026-12-07: Preferences closing the way down plays its opening
// backwards (the lift going back down the shaft first, if it is up at the
// bank), and opening it again plays the opening, as a norn pressing the nub
// does; neither moves the view. While closed, the nub cannot open it. The
// way down's script (additions/c1-waydown.txt) plays both: the nub's
// deactivate script, the closing (OV02 1 asks for it), and its activate
// script, the opening (OV01 1: from Preferences, no norn needed and the
// view left alone). Old Albia itself goes as the closing starts (its
// creatures brought up) and comes as the opening ends (C1LY 1). Preferences
// waits for each to finish (changing()); a world saved meanwhile is saved as
// Preferences last asked.

static bool wayDownNub() {
	for (auto& a : world.agents)
		if (a && !a->isDying() && a->family == 2 && a->genus == 21 && a->species == 150)
			return true;
	return false;
}

static void runText(const char* name, const std::string& text) {
	bool was = engine.creatingAdditions;
	engine.creatingAdditions = true;
	world.executeInitScriptText(name, text);
	engine.creatingAdditions = was;
}

bool changing() {
	// (in case a script was cut short: not for ever)
	if (s_changing && world.tickcount - s_changingSince > 1200)
		s_changing = false;
	return s_changing;
}

bool wanted() {
	return changing() ? s_changingTo : s_open;
}

void closedFromScript() {
	s_changing = false;
}

void setOpen(bool o) {
	if (changing())
		return;
	if (o)
		s_found = true;
	if (o == s_open)
		return;
	if (state() != 0 && wayDownNub()) {
		s_changing = true;
		s_changingTo = o;
		s_changingSince = world.tickcount;
		if (o) {
			// (the opening, from its start: Old Albia comes at its end)
			runText("c1-waydown (opening)", "enum 2 21 150 setv ov01 1 mesg writ targ 0 next");
		} else {
			s_open = false;
			apply();
			runWayDown(false); // (the layer's other objects go; the way down stays, to close)
			runText("c1-waydown (closing)", "enum 2 21 150 setv ov02 1 mesg writ targ 2 next");
		}
		return;
	}
	s_open = o;
	apply();
	runWayDown();
}

bool grendelMother() {
	// off for now (owner, 2026-12-04: "let's just disable it for now"): she
	// hangs there as scenery whatever the world's setting says
	return false;
}

void setGrendelMother(bool on) {
	s_grendelMother = on;
}

// C1's background (Images/back.spr: 464 tiles of 144 by 150, 58 across and
// 8 down, in C1's palette) as one 8352 by 1200 picture
#include "C1LayerCeiling.inc"

// The rock ceiling where the two maps meet (owner, 2026-12-03: C2's own
// earth ending in a ragged edge, a lighter weathered band above the edge and
// a soft misty rim under it, over C1's own sky): world rows CEILING_Y0 to
// CEILING_Y1, made on the player's machine from their own two backgrounds
// and our measured numbers (C1LayerCeiling.inc), as the mockup was
// (~/src/zt-c1-underworld/ceiling/proto.py, which this follows step by
// step). Drawn over both backgrounds, under everything else. The edge was
// measured against C1's top; it moved down with Old Albia (C1Layer.h GAP).
static const int CEILING_Y0 = 2340, CEILING_Y1 = (int)TOP + 50;

// the world y of the rock's edge at x (the measured line every 8 px, a
// straight line between, round the wrap)
static int edgeY(int x) {
	const int N = (int)(sizeof(CEILING_EDGE) / sizeof(CEILING_EDGE[0]));
	x = ((x % 8352) + 8352) % 8352;
	int i = x / 8, j = (i + 1) % N;
	float t = (x % 8) / 8.0f;
	return (int)TOP + (int)std::lround(CEILING_EDGE[i] * (1 - t) + CEILING_EDGE[j] * t);
}

static std::shared_ptr<creaturesImage> s_ceiling; // (made by apply(); null until then)
static bool s_ceilingShown = false; // (apply(): Old Albia drawn under the map with its ceiling)

int ceilingEdge(int x) {
	if (!s_ceilingShown)
		return -1;
	return edgeY(x);
}

// The earth under C2's map, from its foot (MAP_FOOT) down to the ceiling's
// bottom (owner, 2026-12-08: with Old Albia 100 px lower, "fill in with more
// texture like the earth currently in place--but not mirrored"). Before, the
// few rows under C2's foot were C2's own earth mirrored; 100 px of mirror
// showed the stream bed's pools and the like upside down. Now it is quilted
// (Efros & Freeman 2001) from C2's own bottom earth, rows 2336-2399, as the
// mockup was (~/src/zt-c1-underworld/ceiling/earth-fill/quilt2.py, which this
// follows step by step, and which chose the patches):
// - each source row's mean (over 301 px of plain earth) brought to that of
//   the bottom 16 rows, so the texture is the same top to bottom;
// - patches 140 x 64, overlapping 24 px at the sides and 16 at the top,
//   rows of them staggered by half a step, 72 to a row so the map's wrap
//   joins too, each from the C2 column C1LayerEarth.inc gives;
// - each joined to what is there along the seam of least difference (a
//   dynamic-programming cut), softened a little; the first row joins C2's
//   own bottom 16 rows the same way, so there is no line at its foot, except
//   under the stream bed's pools, whose bottoms it leaves whole;
// - then each column's colour (mean and spread, over 301 px) brought to the
//   earth just above, fading in over the first 48 rows.
// Returns RGB rows from world y EARTH_Y (MAP_FOOT less the 16 joined rows)
// to CEILING_Y1; c2 holds C2's background rows C2_Y to MAP_FOOT.
#include "C1LayerEarth.inc"
static const int EARTH_Y = (int)MAP_FOOT - 16, C2_Y = 2280;
static std::vector<float> s_earth; // (the last made, for zc1w)
static std::vector<float> makeEarth(const MadeArt::Rgba& c2) {
	const int W = 8352, PH = 64, PW = 140, OVX = 24, OVY = 16, STX = 116, STY = PH - OVY;
	const int FH = CEILING_Y1 - (int)MAP_FOOT, ROWS = OVY + FH, H = ROWS + PH, S0 = (int)MAP_FOOT - PH;
	static_assert(sizeof(EARTH_PATCHES[0]) / sizeof(EARTH_PATCHES[0][0]) == 72, "72 patches a row");
	const int NROWS = (int)(sizeof(EARTH_PATCHES) / sizeof(EARTH_PATCHES[0]));
	if ((NROWS - 1) * STY + PH < ROWS)
		return {};
	auto at = [&](int x, int y) { return c2.at(x, y - C2_Y); }; // (world rows)
	// the source, and where it is plain earth
	std::vector<float> src((size_t)PH * W * 3);
	std::vector<uint8_t> bad((size_t)PH * W);
	for (int r = 0; r < PH; r++)
		for (int x = 0; x < W; x++) {
			const uint8_t* p = at(x, S0 + r);
			float R = p[0], G = p[1], B = p[2], lum = (R + G + B) / 3;
			for (int ch = 0; ch < 3; ch++)
				src[((size_t)r * W + x) * 3 + ch] = p[ch];
			// (water, grass, light, lava; and the roots and the waterwheel's
			// pulley that reach the bottom rows)
			bool b = B > R + 4 || G > R + 8 || lum > 105 || (R > 120 && R > 2.2f * G);
			b = b || (x >= 3285 && x < 3360) || (x >= 3470 && x < 3540) || (x >= 3690 && x < 3880);
			bad[(size_t)r * W + x] = b;
		}
	// a weighted mean over 301 px round the wrap
	auto smooth = [&](const std::vector<double>& v, const std::vector<double>& w) {
		const int K = 150;
		std::vector<double> cv(W + 1, 0), cw(W + 1, 0), out(W);
		for (int x = 0; x < W; x++)
			cv[x + 1] = cv[x] + v[x] * w[x], cw[x + 1] = cw[x] + w[x];
		auto sum = [&](const std::vector<double>& c, int lo, int hi) { // (x lo..hi inclusive, round the wrap)
			double s = 0;
			while (lo < 0)
				s += c[W] - c[W + lo], lo = 0; // (wraps at most once)
			if (hi >= W)
				s += c[hi - W + 1], hi = W - 1;
			return s + c[hi + 1] - c[lo];
		};
		for (int x = 0; x < W; x++)
			out[x] = sum(cv, x - K, x + K) / std::max(sum(cw, x - K, x + K), 1e-6);
		return out;
	};
	std::vector<double> v(W), w(W);
	// each row's mean brought to the bottom 16 rows'
	std::vector<double> refm[3];
	for (int ch = 0; ch < 3; ch++) {
		for (int x = 0; x < W; x++) {
			double s = 0, n = 0;
			for (int r = PH - 16; r < PH; r++)
				if (!bad[(size_t)r * W + x])
					s += src[((size_t)r * W + x) * 3 + ch], n++;
			v[x] = s / std::max(n, 1.0), w[x] = n;
		}
		auto m = smooth(v, w);
		refm[ch] = m;
	}
	for (int r = 0; r < PH; r++)
		for (int ch = 0; ch < 3; ch++) {
			for (int x = 0; x < W; x++)
				v[x] = src[((size_t)r * W + x) * 3 + ch], w[x] = !bad[(size_t)r * W + x];
			auto m = smooth(v, w);
			for (int x = 0; x < W; x++) {
				float& p = src[((size_t)r * W + x) * 3 + ch];
				p = std::clamp((float)(p + refm[ch][x] - m[x]), 0.0f, 255.0f);
			}
		}
	std::vector<uint8_t> protect(W, 0); // (the pools' bottoms in C2's last rows)
	for (int x = 0; x < W; x++)
		for (int r = PH - OVY; r < PH; r++)
			protect[x] |= bad[(size_t)r * W + x];
	// the quilt: C2's own last 16 rows, then the patches
	std::vector<float> out((size_t)H * W * 3, 0.0f);
	std::vector<uint8_t> have((size_t)H * W, 0);
	for (int r = 0; r < OVY; r++)
		for (int x = 0; x < W; x++) {
			const uint8_t* p = at(x, EARTH_Y + r);
			for (int ch = 0; ch < 3; ch++)
				out[((size_t)r * W + x) * 3 + ch] = p[ch];
			have[(size_t)r * W + x] = 1;
		}
	// the cut of least difference down an overlap h tall and w wide (err[i][j]):
	// for each row, the first column the new patch keeps
	auto seam = [](const std::vector<float>& err, int h, int w) {
		std::vector<float> cost(err);
		std::vector<int> back((size_t)h * w, 0), cut(h);
		for (int i = 1; i < h; i++)
			for (int j = 0; j < w; j++) {
				int lo = std::max(0, j - 1), hi = std::min(w, j + 2), k = lo;
				for (int q = lo + 1; q < hi; q++)
					if (cost[(size_t)(i - 1) * w + q] < cost[(size_t)(i - 1) * w + k])
						k = q;
				back[(size_t)i * w + j] = k;
				cost[(size_t)i * w + j] += cost[(size_t)(i - 1) * w + k];
			}
		int k = 0;
		for (int q = 1; q < w; q++)
			if (cost[(size_t)(h - 1) * w + q] < cost[(size_t)(h - 1) * w + k])
				k = q;
		cut[h - 1] = k;
		for (int i = h - 1; i > 0; i--)
			cut[i - 1] = back[(size_t)i * w + cut[i]];
		return cut;
	};
	std::vector<float> err((size_t)PH * PW), mf((size_t)PH * PW), tmp((size_t)PH * PW), e2;
	for (int k = 0; k < NROWS; k++) {
		const int ty = k * STY, x0 = (k % 2) * (STX / 2);
		for (int n = 0; n < 72; n++) {
			const int tx = x0 + n * STX, sx = EARTH_PATCHES[k][n];
			if (sx < 0 || sx + PW > W)
				return {};
			auto col = [&](int i) { return (tx + i) % W; };
			bool hvAll = true, left = true, right = true, top = true;
			for (int r = 0; r < PH; r++)
				for (int i = 0; i < PW; i++) {
					size_t ci = (size_t)(ty + r) * W + col(i);
					float d = 0;
					for (int ch = 0; ch < 3; ch++) {
						float q = out[ci * 3 + ch] - src[((size_t)r * W + sx + i) * 3 + ch];
						d += q * q;
					}
					err[(size_t)r * PW + i] = d;
					bool hv = have[ci];
					hvAll = hvAll && hv;
					if (i < OVX && !hv)
						left = false;
					if (i >= PW - OVX && !hv)
						right = false;
					if (r < OVY && !hv)
						top = false;
				}
			(void)hvAll;
			std::vector<uint8_t> m((size_t)PH * PW, 1);
			if (left) {
				e2.assign((size_t)PH * OVX, 0);
				for (int r = 0; r < PH; r++)
					for (int i = 0; i < OVX; i++)
						e2[(size_t)r * OVX + i] = err[(size_t)r * PW + i];
				auto c = seam(e2, PH, OVX);
				for (int r = 0; r < PH; r++)
					for (int i = 0; i < c[r]; i++)
						m[(size_t)r * PW + i] = 0;
			}
			if (right) { // (the wrap: from the right)
				e2.assign((size_t)PH * OVX, 0);
				for (int r = 0; r < PH; r++)
					for (int i = 0; i < OVX; i++)
						e2[(size_t)r * OVX + i] = err[(size_t)r * PW + PW - 1 - i];
				auto c = seam(e2, PH, OVX);
				for (int r = 0; r < PH; r++)
					for (int i = PW - c[r]; i < PW; i++)
						m[(size_t)r * PW + i] = 0;
			}
			if (top) {
				e2.assign((size_t)PW * OVY, 0);
				for (int i = 0; i < PW; i++)
					for (int r = 0; r < OVY; r++)
						e2[(size_t)i * OVY + r] = err[(size_t)r * PW + i];
				auto c = seam(e2, PW, OVY);
				for (int i = 0; i < PW; i++) {
					int cut = ty == 0 && protect[col(i)] ? OVY : c[i];
					for (int r = 0; r < cut; r++)
						m[(size_t)r * PW + i] = 0;
				}
			}
			// (the cut softened: twice, each pixel as half itself and an eighth
			// of each neighbour, the patch's own edge held)
			for (size_t q = 0; q < mf.size(); q++)
				mf[q] = m[q];
			for (int it = 0; it < 2; it++) {
				for (int r = 0; r < PH; r++)
					for (int i = 0; i < PW; i++) {
						auto g = [&](int rr, int ii) { return mf[(size_t)std::clamp(rr, 0, PH - 1) * PW + std::clamp(ii, 0, PW - 1)]; };
						tmp[(size_t)r * PW + i] = (g(r - 1, i) + g(r + 1, i) + g(r, i - 1) + g(r, i + 1) + g(r, i) * 4) / 8;
					}
				mf.swap(tmp);
			}
			for (int r = 0; r < PH; r++)
				for (int i = 0; i < PW; i++) {
					size_t ci = (size_t)(ty + r) * W + col(i);
					float a = have[ci] ? mf[(size_t)r * PW + i] : 1.0f;
					for (int ch = 0; ch < 3; ch++) {
						float& o = out[ci * 3 + ch];
						o = o * (1 - a) + src[((size_t)r * W + sx + i) * 3 + ch] * a;
					}
					have[ci] = 1;
				}
		}
	}
	out.resize((size_t)ROWS * W * 3);
	// each column's colour brought to the earth just above (C2's last 32
	// rows, plain earth only), fading in from the foot over 48 rows
	std::vector<double> tm[3], ts[3], fm[3], fs[3];
	for (int ch = 0; ch < 3; ch++) {
		std::vector<double> m1(W), m2(W), cnt(W), ones(W, 1.0), f1(W), f2(W);
		for (int x = 0; x < W; x++) {
			double s = 0, s2 = 0, n = 0;
			for (int r = PH - 32; r < PH; r++)
				if (!bad[(size_t)r * W + x]) {
					double q = src[((size_t)r * W + x) * 3 + ch];
					s += q, s2 += q * q, n++;
				}
			m1[x] = s / std::max(n, 1.0), m2[x] = s2 / std::max(n, 1.0), cnt[x] = n;
			double a = 0, a2 = 0;
			for (int r = OVY; r < OVY + 40; r++) {
				double q = out[((size_t)r * W + x) * 3 + ch];
				a += q, a2 += q * q;
			}
			f1[x] = a / 40, f2[x] = a2 / 40;
		}
		tm[ch] = smooth(m1, cnt);
		ts[ch] = smooth(m2, cnt);
		fm[ch] = smooth(f1, ones);
		fs[ch] = smooth(f2, ones);
		for (int x = 0; x < W; x++) {
			ts[ch][x] = std::sqrt(std::max(ts[ch][x] - tm[ch][x] * tm[ch][x], 1.0));
			fs[ch][x] = std::sqrt(std::max(fs[ch][x] - fm[ch][x] * fm[ch][x], 1.0));
		}
	}
	for (int r = 0; r < ROWS; r++) {
		float t = std::clamp((r - OVY) / 48.0f, 0.0f, 1.0f);
		t = t * t * (3 - 2 * t);
		if (t <= 0)
			continue;
		for (int x = 0; x < W; x++)
			for (int ch = 0; ch < 3; ch++) {
				float& o = out[((size_t)r * W + x) * 3 + ch];
				double gain = std::clamp(ts[ch][x] / fs[ch][x], 0.6, 1.6);
				double corr = (o - fm[ch][x]) * gain + tm[ch][x];
				o = std::clamp((float)(o * (1 - t) + corr * t), 0.0f, 255.0f);
			}
	}
	// (developer aid: OPENC2E_DUMP_EARTH=file writes it, raw RGB 8352 wide
	// from EARTH_Y, to compare with the mockup's)
	if (const char* f = devenv("OPENC2E_DUMP_EARTH")) {
		std::vector<uint8_t> bytes(out.size());
		for (size_t q = 0; q < out.size(); q++)
			bytes[q] = (uint8_t)out[q];
		if (FILE* fp = fopen(f, "wb")) {
			fwrite(bytes.data(), 1, bytes.size(), fp);
			fclose(fp);
		}
	}
	return out;
}

// The tree's roots carried on down through the earth under C2's map (owner,
// 2026-12-08: the two roots C2's background cuts flat at its foot, row 2398,
// "looked sliced off by the dirt"; carried down along the owner's guide
// lines, as the mockup was, tools/mockups/roots). Made here from the player's
// own bark, as ~/src/zt-c1-underworld/ceiling/roots/proto.py was, which this
// follows step by step; only our numbers below, no pixels:
// - each root's two edges above the cut, as measured: straight lines
//   (x at the cut, and px per row);
// - each prong of it a span row by row (its centre and half width at
//   keypoints, straight between; the last stretch to its tip rounded);
// - each pixel in a prong the bark at the same place across the root, some
//   rows up it (P), going back down again when it reaches the cut, so the
//   grain runs on along the root; the first rows below the cut its mirror
//   fading to that, so there is no line at the cut;
// - as a prong narrows, it takes less of the root's width (more and more
//   from its own side, BIAS), its edges darkened in place of the rims it
//   leaves out; its own edges softened over a pixel; where two prongs meet,
//   the one the pixel is deeper in.
// First, C2's own last rows within each root are put back: the earth's
// first seam (makeEarth) cut into root A's right-hand corner.
namespace {
struct RootKey { float y, cx, hw; };
struct RootProng { float bias; std::vector<RootKey> keys; };
struct TreeRoot { float L0, sL, R0, sR; int P; std::vector<RootProng> prongs; };
}
static const int ROOT_CUT = 2398; // (C2's last row of root)
static const TreeRoot TREE_ROOTS[] = {
	{3325, -0.31f, 3399, -0.36f, 72, { // A: two prongs, nearly straight down
		{-0.2f, {{2398, 3362, 37.5f}, {2412, 3345, 22}, {2435, 3326, 12}, {2458, 3311, 0}}},
		{0.2f, {{2398, 3362, 37.5f}, {2412, 3375, 22}, {2440, 3368, 11}, {2464, 3359, 0}}},
	}},
	{3804, 0.66f, 3891, 1.1f, 60, { // B: on down to the right, a lobe and two tips
		{-0.25f, {{2398, 3847.5f, 43.5f}, {2430, 3862, 31}, {2455, 3869, 14}, {2474, 3872, 0}}},
		{0.1f, {{2398, 3847.5f, 43.5f}, {2427, 3885, 38}, {2453, 3910, 20}, {2472, 3928, 9}, {2490, 3946, 0}}},
		{0.25f, {{2398, 3847.5f, 43.5f}, {2427, 3885, 38}, {2453, 3913, 18}, {2470, 3933, 7}, {2484, 3955, 3}, {2495, 3972, 0}}},
	}},
	{3752, -0.75f, 3760, -0.75f, 20, { // B's thin pale rootlet, on its left
		{0.0f, {{2398, 3756, 4}, {2412, 3746, 2.5f}, {2426, 3737, 0}}},
	}},
};
static void paintRoots(std::vector<float>& fill, const MadeArt::Rgba& c2) {
	const int W = 8352, ROWS = (int)(fill.size() / ((size_t)W * 3));
	const float FK = 1.5f, FMIN = 0.4f, RIM = 0.8f, BLEND = 10;
	auto put = [&](int x, int y, const float* c, float a) {
		if (y < EARTH_Y || y >= EARTH_Y + ROWS || a <= 0)
			return;
		float* o = &fill[((size_t)(y - EARTH_Y) * W + ((x % W) + W) % W) * 3];
		for (int ch = 0; ch < 3; ch++)
			o[ch] = std::clamp(o[ch] * (1 - a) + c[ch] * a, 0.0f, 255.0f);
	};
	auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); };
	for (const TreeRoot& root : TREE_ROOTS) {
		auto edges = [&](float y, float& l, float& r) { l = root.L0 + root.sL * (y - ROOT_CUT), r = root.R0 + root.sR * (y - ROOT_CUT); };
		// (C2's own last rows within the root)
		for (int y = EARTH_Y; y <= ROOT_CUT; y++) {
			float l, r;
			edges((float)y, l, r);
			for (int x = (int)l - 1; x <= (int)r + 1; x++) {
				const uint8_t* p = c2.at(x, y - C2_Y);
				float c[3] = {(float)p[0], (float)p[1], (float)p[2]};
				put(x, y, c, std::clamp(std::min(x - l, r - x) + 0.5f, 0.0f, 1.0f));
			}
		}
		// the bark at place q (0 left edge, 1 right) across the root, row ys
		auto bark = [&](float q, float ys, float* c) {
			float l, r;
			edges(ys, l, r);
			float sx = l + q * (r - l);
			int x0 = (int)std::floor(sx), y0 = (int)std::floor(ys);
			float fx = sx - x0, fy = ys - y0;
			y0 = std::clamp(y0, C2_Y, ROOT_CUT);
			int y1 = std::min(y0 + 1, ROOT_CUT);
			const uint8_t *a = c2.at(x0, y0 - C2_Y), *b = c2.at(x0 + 1, y0 - C2_Y), *d = c2.at(x0, y1 - C2_Y), *e = c2.at(x0 + 1, y1 - C2_Y);
			for (int ch = 0; ch < 3; ch++)
				c[ch] = (a[ch] * (1 - fx) + b[ch] * fx) * (1 - fy) + (d[ch] * (1 - fx) + e[ch] * fx) * fy;
		};
		for (int y = ROOT_CUT + 1; y < EARTH_Y + ROWS; y++) {
			// each column's prong: the one it is deepest in
			struct Hit { float depth, u, a, rel, bias; };
			std::map<int, Hit> best;
			for (const RootProng& pr : root.prongs) {
				const auto& k = pr.keys;
				if (y < k.front().y || y > k.back().y)
					continue;
				float cx = 0, hw = 0;
				for (size_t i = 0; i + 1 < k.size(); i++)
					if (y >= k[i].y && y <= k[i + 1].y) {
						float t = (y - k[i].y) / (k[i + 1].y - k[i].y);
						cx = k[i].cx + (k[i + 1].cx - k[i].cx) * t;
						hw = k[i + 1].hw == 0 ? k[i].hw * std::sqrt(std::max(1 - t, 0.0f)) : k[i].hw + (k[i + 1].hw - k[i].hw) * t;
						break;
					}
				if (hw <= 0.05f)
					continue;
				for (int x = (int)std::floor(cx - hw - 2); x <= (int)std::ceil(cx + hw + 2); x++) {
					float u = (x - cx) / hw, a = std::clamp(hw - std::fabs(x - cx) + 0.5f, 0.0f, 1.0f);
					if (a <= 0)
						continue;
					float depth = 1 - std::fabs(u);
					auto it = best.find(x);
					if (it != best.end() && it->second.depth >= depth)
						continue;
					best[x] = {depth, u, a, hw / k.front().hw, pr.bias};
				}
			}
			const int d = y - (ROOT_CUT + 1), P = root.P;
			float ym = (float)(ROOT_CUT - 1 - d), yt = (float)(y - P); // (the mirror; the copy from up the root)
			while (ym < ROOT_CUT - P)
				ym = 2.0f * (ROOT_CUT - P) - ym;
			while (yt > ROOT_CUT || yt < ROOT_CUT - P)
				yt = yt > ROOT_CUT ? 2.0f * ROOT_CUT - yt : 2.0f * (ROOT_CUT - P) - yt;
			const float t = smooth(d / BLEND);
			for (const auto& [x, h] : best) {
				float u = std::clamp(h.u, -1.0f, 1.0f), f = std::clamp(h.rel * FK, FMIN, 1.0f);
				float q = std::clamp(0.5f + h.bias * (1 - h.rel) + u * 0.5f * f, 0.0f, 1.0f);
				float shade = 1 - RIM * (1 - f) * std::fabs(u * u * u);
				float m[3], c[3];
				bark(q, ym, m);
				bark(q, yt, c);
				for (int ch = 0; ch < 3; ch++)
					c[ch] = (m[ch] * (1 - t) + c[ch] * t) * shade;
				put(x, y, c, h.a);
			}
		}
	}
}

static std::shared_ptr<creaturesImage> makeCeiling(const Image& c1) {
	const int W = 8352, H = CEILING_Y1 - CEILING_Y0, T = (int)TOP;
	MadeArt::Rgba c2 = MadeArt::backgroundRegion(0, C2_Y, W, MAP_FOOT); // (rows 2280-2399)
	if (!c2.w || c1.width != (unsigned)W || c1.height != GAP + HEIGHT || c1.format != if_index8 || !c1.palette)
		return {};
	// (C1's picture comes GAP rows down: loadBackground)
	auto C1px = [&](int x, int y, float* out) {
		const Color& c = c1.palette[c1.data[(size_t)(y + GAP) * W + x]];
		out[0] = c.r, out[1] = c.g, out[2] = c.b;
	};
	std::vector<float> fill = makeEarth(c2);
	if (fill.empty())
		return {};
	paintRoots(fill, c2);
	// (developer aid: OPENC2E_DUMP_ROOTS=file writes the earth with the
	// roots, as OPENC2E_DUMP_EARTH)
	if (const char* f = devenv("OPENC2E_DUMP_ROOTS"))
		if (FILE* fp = fopen(f, "wb")) {
			std::vector<uint8_t> bytes(fill.size());
			for (size_t q = 0; q < fill.size(); q++)
				bytes[q] = (uint8_t)fill[q];
			fwrite(bytes.data(), 1, bytes.size(), fp);
			fclose(fp);
		}
	s_earth = fill;
	std::vector<float> earth((size_t)H * W * 3), out, c1rows((size_t)H * W * 3);
	std::vector<int> edge(W);
	// C1's sky (blue, or pale cloud)
	auto isSky = [](const float* c) {
		int R = (int)c[0], G = (int)c[1], B = (int)c[2];
		float mean = (R + G + B) / 3.0f;
		int spread = std::max({R, G, B}) - std::min({R, G, B});
		return (B > R + 18 && mean > 90) || (mean > 165 && spread < 70);
	};
	// the columns where C1's own scenery reaches the top of its map (the
	// jungle tree's top leaf, x 6081-6133: its tenth row not sky, three
	// running): there its own top rows, not the tenth's colour carried up and
	// taken for sky, which smeared the leaf's top into a blur (owner,
	// 2026-12-05: "the top of the tree is blurred out for some reason")
	std::vector<uint8_t> topScenery(W, 0);
	{
		std::vector<uint8_t> ns(W);
		for (int x = 0; x < W; x++) {
			float c[3];
			C1px(x, 10, c);
			ns[x] = !isSky(c);
		}
		for (int x = 0; x < W; x++)
			if (ns[x] && ns[(x + 1) % W] && ns[(x + W - 1) % W])
				for (int d = -1; d <= 1; d++)
					topScenery[(x + d + W) % W] = 1;
	}
	for (int x = 0; x < W; x++)
		edge[x] = edgeY(x);
	for (int r = 0; r < H; r++) {
		int y = CEILING_Y0 + r;
		int cy = std::max(10, y - T); // (C1's rows; its top ten, stray bits, as its tenth)
		for (int x = 0; x < W; x++) {
			float* e = &earth[((size_t)r * W + x) * 3];
			if (y < EARTH_Y) {
				const uint8_t* p = c2.at(x, y - C2_Y);
				e[0] = p[0], e[1] = p[1], e[2] = p[2];
			} else {
				const float* p = &fill[((size_t)(y - EARTH_Y) * W + x) * 3];
				e[0] = p[0], e[1] = p[1], e[2] = p[2];
			}
			C1px(x, topScenery[x] ? std::max(0, y - T) : cy, &c1rows[((size_t)r * W + x) * 3]);
		}
	}
	// the earth's fine texture: itself less a 5 x 5 box blur of it
	auto boxBlur = [&](const std::vector<float>& in) {
		std::vector<float> tmp(in.size()), res(in.size());
		for (int r = 0; r < H; r++)
			for (int x = 0; x < W; x++)
				for (int ch = 0; ch < 3; ch++) {
					float s = 0;
					for (int d = -2; d <= 2; d++)
						s += in[((size_t)r * W + std::clamp(x + d, 0, W - 1)) * 3 + ch];
					tmp[((size_t)r * W + x) * 3 + ch] = s / 5;
				}
		for (int r = 0; r < H; r++)
			for (int x = 0; x < W; x++)
				for (int ch = 0; ch < 3; ch++) {
					float s = 0;
					for (int d = -2; d <= 2; d++)
						s += tmp[((size_t)std::clamp(r + d, 0, H - 1) * W + x) * 3 + ch];
					res[((size_t)r * W + x) * 3 + ch] = s / 5;
				}
		return res;
	};
	std::vector<float> blur = boxBlur(earth);
	// specks in C1's sky just under the ceiling (dithered dots in its clouds):
	// a pixel far from its 5 x 5 median (and its neighbours) takes the median
	{
		std::vector<float> med(c1rows);
		std::vector<uint8_t> speck((size_t)H * W, 0);
		float v[25];
		for (int r = 0; r < H; r++) {
			if (CEILING_Y0 + r < T)
				continue;
			for (int x = 0; x < W; x++) {
				float diff = 0;
				for (int ch = 0; ch < 3; ch++) {
					int n = 0;
					for (int dr = -2; dr <= 2; dr++)
						for (int dx = -2; dx <= 2; dx++)
							v[n++] = c1rows[((size_t)std::clamp(r + dr, 0, H - 1) * W + std::clamp(x + dx, 0, W - 1)) * 3 + ch];
					std::nth_element(v, v + 12, v + 25);
					med[((size_t)r * W + x) * 3 + ch] = v[12];
					diff += std::fabs(c1rows[((size_t)r * W + x) * 3 + ch] - v[12]);
				}
				// (only a speck in the sky, with few pixels round it not sky:
				// along the jungle tree's leaves the dots of their own
				// shading were taken for specks and blurred, owner 2026-12-05)
				int notSky = 0;
				for (int dr = -2; dr <= 2; dr++)
					for (int dx = -2; dx <= 2; dx++)
						notSky += !isSky(&c1rows[((size_t)std::clamp(r + dr, 0, H - 1) * W + std::clamp(x + dx, 0, W - 1)) * 3]);
				speck[(size_t)r * W + x] = diff > 24 && notSky <= 4;
			}
		}
		for (int r = 0; r < H; r++)
			for (int x = 0; x < W; x++) {
				bool any = false;
				for (int dr = -1; dr <= 1 && !any; dr++)
					for (int dx = -1; dx <= 1 && !any; dx++) {
						int rr = r + dr, xx = x + dx;
						any = rr >= 0 && rr < H && xx >= 0 && xx < W && speck[(size_t)rr * W + xx];
					}
				if (any)
					for (int ch = 0; ch < 3; ch++)
						c1rows[((size_t)r * W + x) * 3 + ch] = med[((size_t)r * W + x) * 3 + ch];
			}
	}
	// a smoothed sky colour for each column: C1's row 44, its bright clouds
	// taken down to the row's median, averaged over 121 px round the wrap
	float soft[W][3];
	{
		std::vector<float> row((size_t)W * 3);
		for (int x = 0; x < W; x++)
			C1px(x, 44, &row[(size_t)x * 3]);
		float med[3];
		for (int ch = 0; ch < 3; ch++) {
			std::vector<float> v(W);
			for (int x = 0; x < W; x++)
				v[x] = row[(size_t)x * 3 + ch];
			std::nth_element(v.begin(), v.begin() + W / 2, v.end());
			med[ch] = v[W / 2];
		}
		for (int x = 0; x < W; x++) {
			float* c = &row[(size_t)x * 3];
			if ((c[0] + c[1] + c[2]) / 3 > 200)
				c[0] = med[0], c[1] = med[1], c[2] = med[2];
		}
		for (int x = 0; x < W; x++)
			for (int ch = 0; ch < 3; ch++) {
				float s = 0;
				for (int d = -60; d <= 60; d++)
					s += row[(size_t)((x + d + W) % W) * 3 + ch];
				soft[x][ch] = s / 121;
			}
	}
	std::vector<uint8_t> sky((size_t)H * W);
	for (int r = 0; r < H; r++)
		for (int x = 0; x < W; x++) {
			int y = CEILING_Y0 + r;
			sky[(size_t)r * W + x] = isSky(&c1rows[((size_t)r * W + x) * 3]) || (y < T + 10 && !topScenery[x]);
		}
	auto interp = [](float v, std::initializer_list<float> xs, std::initializer_list<float> ys) {
		auto xi = xs.begin(), yi = ys.begin();
		if (v <= *xi)
			return *yi;
		for (; xi + 1 != xs.end(); ++xi, ++yi)
			if (v <= *(xi + 1))
				return *yi + (*(yi + 1) - *yi) * (v - *xi) / (*(xi + 1) - *xi);
		return *yi;
	};
	out = earth;
	for (int r = 0; r < H; r++) {
		int y = CEILING_Y0 + r;
		for (int x = 0; x < W; x++) {
			size_t i = ((size_t)r * W + x) * 3;
			int ex = edge[x];
			int up = ex - y; // rows above the edge
			if (up >= 1 && up <= 24) {
				float a = interp((float)up, {1, 4, 8, 12, 18, 24}, {0.95f, 0.9f, 0.75f, 0.5f, 0.25f, 0.0f});
				for (int ch = 0; ch < 3; ch++)
					out[i + ch] = out[i + ch] * (1 - a) + (CEILING_BAND[24 - up][ch] + (earth[i + ch] - blur[i + ch]) * 0.8f) * a;
			}
			if (y >= ex) {
				if (y >= T && !sky[(size_t)r * W + x]) {
					// C1's own scenery reaching the top (trees): as it is
					for (int ch = 0; ch < 3; ch++)
						out[i + ch] = c1rows[i + ch];
					continue;
				}
				float wv = std::clamp((float)(y - (ex + 8)) / std::max(1, (T + 44) - (ex + 8)), 0.0f, 1.0f);
				wv = wv * wv * (3 - 2 * wv);
				int o = y - ex;
				float ar = o < 8 ? interp((float)o, {0, 3, 7}, {1.0f, 0.8f, 0.3f}) : 0.0f;
				for (int ch = 0; ch < 3; ch++) {
					float s = soft[x][ch] * (1 - wv) + c1rows[i + ch] * wv;
					out[i + ch] = CEILING_RIM[std::min(o, 7)][ch] * ar + s * (1 - ar);
				}
			}
		}
	}
	// a touch of softening along the edge itself (a 3 x 3 blur, rows -2 to +4 of it)
	std::vector<float> sm(out);
	const float k[3] = {0.21f, 0.58f, 0.21f};
	for (int r = 1; r < H - 1; r++)
		for (int x = 0; x < W; x++) {
			int o = CEILING_Y0 + r - edge[x];
			if (o < -2 || o >= 5)
				continue;
			for (int ch = 0; ch < 3; ch++) {
				float s = 0;
				for (int dr = -1; dr <= 1; dr++)
					for (int dx = -1; dx <= 1; dx++)
						s += k[dr + 1] * k[dx + 1] * out[((size_t)(r + dr) * W + std::clamp(x + dx, 0, W - 1)) * 3 + ch];
				sm[((size_t)r * W + x) * 3 + ch] = s;
			}
		}
	Image img;
	img.width = W;
	img.height = H;
	img.format = if_rgba32;
	img.data = shared_array<uint8_t>((size_t)W * H * 4);
	for (size_t p = 0; p < (size_t)W * H; p++) {
		for (int ch = 0; ch < 3; ch++)
			img.data[p * 4 + ch] = (uint8_t)std::clamp(std::lround(sm[p * 3 + ch]), 0L, 255L);
		img.data[p * 4 + 3] = 255;
	}
	auto ci = std::make_shared<creaturesImage>("c1-ceiling");
	ci->images = {img};
	return ci;
}

// The treehouse deck, extended (owner, 2026-12-04, storyboard v5): the way
// down lands at the west end of C1's treehouse deck (x 4250-4374), where
// C1's cable car had its station, a wheel on a bar out from the tree with
// fish lanterns hanging under it. So the deck goes on west to x 4075, the
// station moves to its new end (a bamboo post with a pulley on it, the
// wires ending there), and the lanterns go.
//
// Owner, 2026-12-04 ("just copy and paste the image that we already have"):
// it is the storyboard's own picture, pasted onto the player's C1
// background: data/c1layer/c1-deck.png holds only the storyboard's new
// paint (no pixel of C1's own), RGBA at world x 4030-4390, y 2790-3080
// (C1's y 290-580),
// with the storyboard's blend as its alpha. Each pixel, blended with C1's
// own under it, becomes the nearest of C1's colours (so the background
// stays in C1's palette). Made by ~/src/zt-c1-underworld/deck/patch.py.
static void rebuildDeck(Image& c1) {
	const int W = 8352, X0 = 4030, Y0 = (int)TOP + 290;
	if (c1.width != W || c1.height != (int)HEIGHT || c1.format != if_index8 || !c1.palette)
		return;
	auto bytes = EmbeddedFile("c1-deck.png");
	if (bytes.empty())
		return;
	try {
		SpanReader r(bytes);
		auto ims = ReadPngFile(r);
		if (ims.empty() || ims[0].format != if_rgba32)
			return;
		const Image& p = ims[0];
		std::map<uint32_t, uint8_t> nearest;
		for (int j = 0; j < (int)p.height; j++)
			for (int i = 0; i < (int)p.width; i++) {
				const uint8_t* q = &p.data[(size_t(j) * p.width + i) * 4];
				if (q[3] == 0)
					continue;
				uint8_t& px = c1.data[size_t(Y0 + j - (int)TOP) * W + X0 + i];
				const Color& u = c1.palette[px];
				float a = q[3] / 255.0f;
				int rr = (int)std::lround(u.r + (q[0] - u.r) * a), gg = (int)std::lround(u.g + (q[1] - u.g) * a), bb = (int)std::lround(u.b + (q[2] - u.b) * a);
				uint32_t key = (uint32_t)rr << 16 | (uint32_t)gg << 8 | (uint32_t)bb;
				auto it = nearest.find(key);
				if (it == nearest.end()) {
					int best = 0, bd = 1 << 30;
					for (int k = 0; k < 256; k++) {
						const Color& c = c1.palette[k];
						int d = (c.r - rr) * (c.r - rr) + (c.g - gg) * (c.g - gg) + (c.b - bb) * (c.b - bb);
						if (d < bd)
							bd = d, best = k;
					}
					it = nearest.emplace(key, (uint8_t)best).first;
				}
				px = it->second;
			}
	} catch (std::exception& e) {
		fmt::print("* C1 layer: c1-deck.png: {}\n", e.what());
	}
}

static std::shared_ptr<creaturesImage> loadBackground(const fs::path& c1, std::string& why) {
	fs::path spr = inFolder(inFolder(c1, "Images"), "back.spr");
	fs::path pal = inFolder(inFolder(c1, "Palettes"), "palette.dta");
	try {
		auto palette = ReadPaletteFile(pal);
		MultiImage tiles = ImageUtils::ReadImage(spr);
		if (tiles.size() != 464) {
			why = fmt::format("back.spr has {} pictures, not 464", tiles.size());
			return {};
		}
		for (auto& t : tiles) {
			if (t.width != 144 || t.height != 150) {
				why = fmt::format("a back.spr picture is {} by {}, not 144 by 150", t.width, t.height);
				return {};
			}
			if (t.format == if_index8)
				t.palette = palette;
		}
		Image c1 = ImageUtils::StitchBackground(tiles);
		rebuildDeck(c1);
		// (the picture under C2's map starts at its foot: C1's own GAP rows
		// down, the earth between drawn by the rock ceiling over the top
		// rows, which repeat C1's tenth row, its sky, for whatever traces it)
		Image padded;
		padded.width = c1.width;
		padded.height = GAP + c1.height;
		padded.format = c1.format;
		padded.palette = c1.palette;
		padded.data = shared_array<uint8_t>((size_t)padded.width * padded.height);
		for (int r = 0; r < (int)padded.height; r++) {
			int from = r < (int)GAP ? 10 : r - (int)GAP;
			std::copy(&c1.data[(size_t)from * c1.width], &c1.data[(size_t)from * c1.width] + c1.width, &padded.data[(size_t)r * c1.width]);
		}
		auto img = std::make_shared<creaturesImage>("c1-back");
		img->images = {padded};
		return img;
	} catch (std::exception& e) {
		why = e.what();
		return {};
	}
}

std::shared_ptr<creaturesImage> mapBackground(MetaRoom* m) {
	MetaRoom* m0 = world.map && world.map->getMetaRoomCount() ? world.map->getMetaRoom(0) : nullptr;
	if (!s_found || !s_edenMap || !m || m != m0 || m->width() != 8352 || m->height() != MAP_FOOT)
		return {};
	if (m->belowBackground())
		return m->belowBackground();
	// (closed: read once a game folder, failing or not)
	static std::shared_ptr<creaturesImage> back;
	static fs::path backFor;
	static bool tried = false;
	fs::path c1 = folder();
	if (c1.empty())
		return {};
	if (!tried || backFor != c1) {
		tried = true;
		backFor = c1;
		std::string why;
		back = loadBackground(c1, why);
	}
	return back;
}

unsigned int mapHeight() {
	return GAP + HEIGHT;
}

std::shared_ptr<creaturesImage> mapCeiling(int& ceilingY) {
	ceilingY = CEILING_Y0;
	if (!s_ceiling) {
		static bool tried = false;
		if (!tried && world.map && world.map->getMetaRoomCount())
			if (auto back = mapBackground(world.map->getMetaRoom(0))) {
				tried = true;
				s_ceiling = makeCeiling(back->images[0]);
			}
	}
	return s_ceiling;
}

static void moveDown(int oldTop); // (below)

void afterWorldLoad(bool edenMap) {
	if (const char* e = devenv("OPENC2E_C1_OPEN")) {
		s_open = std::string(e) == "1";
		s_found = s_found || s_open;
	}
	if (s_found && s_savedTop != (int)TOP)
		moveDown(s_savedTop);
	s_savedTop = (int)TOP;
	s_edenMap = edenMap;
	s_folderKnown = false; // (looked for again: the game folder may have changed)
	s_roomsAdded = false; // (the map is new: its rooms come again when open)
	apply();
}

// Smell through the way down (owner, 2026-12-04: "fix the smell through the
// shaft"). The shaft from the swamp's left bank to the treehouse deck has no
// rooms (its lift is scripted and ignores them), so no smell passed between
// the two maps there, and norns on either side knew nothing of food on the
// other. While the layer is open, a door joins the room norns stand in on the
// bank to the open air over the deck (C1's room 109, x 4255-4527, its top at
// y 2501, under the bank room's foot and the earth below it): the two rooms don't touch, so
// nothing can go through it (a door counts for movement only where the room
// beyond holds the next point), but smells spread through it (food, C2's
// chemical airs, creatures' own scents), and creatures sense the deck's below
// the bank and the bank's above the deck, as through a lift shaft. Perm 224:
// a C2 creature's size (SkeletalCreature), the least their senses of
// direction count (CreatureAI: a door narrower than the creature passes smell
// they don't follow). Closed: 0.
static void shaftSmell(bool on) {
	if (!world.map)
		return;
	std::shared_ptr<Room> bank = world.map->roomAt(4312, 2245), deck = world.map->roomAt(4312, (float)TOP + 200);
	if (!bank || !deck || bank == deck)
		return;
	if (on) {
		world.map->setDoorPerm(bank, deck, 224);
		fmt::print("* C1 layer: smell through the way down, room {} (the bank, x {}-{}, floor {}/{}) to room {} (over the deck, x {}-{}, top {}/{})\n",
			bank->id, bank->x_left, bank->x_right, bank->y_left_floor, bank->y_right_floor, deck->id, deck->x_left, deck->x_right, deck->y_left_ceiling, deck->y_right_ceiling);
	} else if (world.map->hasDoor(bank, deck))
		world.map->setDoorPerm(bank, deck, 0);
}

// Owner, 2026-12-04: creatures down in Old Albia when it closes (or when a
// world loads without it: closed, or Creatures 1 no longer installed) are
// returned to the swamp's left bank, where the way down starts (room 50,
// walking line y 2255), spread along it either side of the shaft. Down there:
// in one of the layer's rooms (1000 on), below C2's map, or in the shaft
// itself (riders in the lift or the cable car are let out first).
static void bringCreaturesUp() {
	if (!world.map || !s_found)
		return;
	int n = 0;
	for (auto& a : world.agents) {
		if (!a || a->family != 4 || a->isDying())
			continue;
		if (a->carriedby && a->carriedby == AgentRef(world.hand()))
			continue;
		float cx = a->x + a->getWidth() / 2.0f, cy = a->y + a->getHeight() / 2.0f;
		auto r = world.map->roomAt(cx, cy);
		bool down = cy >= TOP || (r && r->id >= 1000) || (cx >= 4230 && cx <= 4400 && cy > 2262 && cy < TOP + 600);
		if (!down)
			continue;
		if (a->invehicle)
			a->invehicle->dropCarried(AgentRef(a));
		if (a->carriedby)
			a->carriedby->dropCarried(AgentRef(a));
		static const float SPOTS[] = {4130, 4200, 4420, 4490, 4160, 4460};
		float x = SPOTS[n % 6] - a->getWidth() / 2.0f;
		a->velx = a->vely = 0;
		a->moveTo(x, 2255 - a->getHeight());
		n++;
	}
	if (n)
		fmt::print("* C1 layer: {} creature{} brought up from Old Albia to the swamp\n", n, n == 1 ? "" : "s");
}

// draws C1's map under C2's, or takes it away, as the layer is open or not
static void apply() {
	MetaRoom* m = world.map && world.map->getMetaRoomCount() ? world.map->getMetaRoom(0) : nullptr;
	if (!m)
		return;
	m->setBelow(nullptr, 0);
	m->setSeam(nullptr, 0);
	s_ceilingShown = false;
	shaftSmell(false);
	if (engine.camera)
		engine.camera->checkBounds(); // (a view left below the map comes back up)
	if (!s_edenMap || m->width() != 8352 || m->height() != MAP_FOOT)
		return;
	if (!s_open) {
		bringCreaturesUp();
		return;
	}
	fs::path c1 = folder();
	if (c1.empty()) {
		fmt::print("* C1 layer: open in this world, but Creatures 1 is not installed beside Creatures 2\n");
		bringCreaturesUp();
		return;
	}
	std::string why;
	auto back = loadBackground(c1, why);
	if (!back) {
		fmt::print("* C1 layer: Creatures 1's background could not be read ({})\n", why);
		bringCreaturesUp();
		return;
	}
	m->setBelow(back, GAP + HEIGHT);
	// the rock ceiling where the two maps meet (made once a world load)
	static fs::path ceilingFor;
	if (!s_ceiling || ceilingFor != c1) {
		s_ceiling = makeCeiling(back->images[0]);
		ceilingFor = c1;
	}
	m->setSeam(s_ceiling, CEILING_Y0);
	s_ceilingShown = (bool)s_ceiling;
	if (!s_ceiling)
		fmt::print("* C1 layer: the rock ceiling could not be made\n");
	if (!s_roomsAdded) {
		s_roomsAdded = true;
		addRooms(m);
	}
	shaftSmell(true);
	if (!s_swept) {
		s_swept = true;
		pushUpFromBelow();
	}
	fmt::print("* C1 layer: Creatures 1's background under the map, from {}\n", c1.string());
}

// The layer's scripts (additions/c1-*.txt), made anew at each load, not
// saved: the way down, and the cable car. The way down's own opening (the
// root nub's script) builds its pieces itself, so then only the others run.
// The layer's objects (made by its scripts), in the order they were made.
// Like every addition's they stay out of the world file (a world loads
// whole without Creatures 1, with nothing of it left behind), so the layer
// saves their state itself (owner, 2026-12-04: the cable car was made anew
// at each load, at its west station): each one's place, attributes, its
// parts' poses and OV00-OV09, put back after the scripts make them again at
// load, by class and order. One of a class beyond the saved count (food
// eaten, say) is taken away. OV09 is then 1 ("just loaded"), for the
// scripts: a vehicle saved moving gathers its riders again.
static std::vector<AgentRef> s_made;
struct SavedAgent {
	float x = 0, y = 0;
	unsigned int attr = 0;
	std::vector<std::pair<int, int>> poses; // (part, pose)
	std::vector<std::pair<int, caosValue>> vars;
};
using ClassKey = std::tuple<int, int, int>;
static std::map<ClassKey, std::vector<SavedAgent>> s_saved;

static void runScript(const char* name) {
	std::string text = Additions::text(name);
	if (text.empty())
		return;
	std::set<Agent*> before;
	for (auto& a : world.agents)
		if (a)
			before.insert(a.get());
	bool was = engine.creatingAdditions;
	engine.creatingAdditions = true;
	world.executeInitScriptText(name, text);
	engine.creatingAdditions = was;
	s_made.erase(std::remove_if(s_made.begin(), s_made.end(), [](const AgentRef& r) { return !r || r->isDying(); }), s_made.end());
	for (auto& a : world.agents)
		if (a && !a->isDying() && !before.count(a.get()))
			s_made.push_back(AgentRef(a));
}

static void saveMade(std::ostream& out) {
	for (auto& r : s_made) {
		if (!r || r->isDying())
			continue;
		Agent* a = r.get();
		out << "c1layer-agent " << (int)a->family << " " << (int)a->genus << " " << a->species << " " << a->x << " " << a->y << " " << a->getAttributes();
		std::vector<std::pair<int, int>> poses;
		// (a simple object's part() answers its one part for any number)
		const unsigned int parts = dynamic_cast<CompoundAgent*>(a) ? 16 : 1;
		for (unsigned int i = 0; i < parts; i++)
			if (auto* sp = dynamic_cast<SpritePart*>(a->part(i)))
				poses.push_back({(int)i, (int)sp->getPose()});
		out << " " << poses.size();
		for (auto& [i, pose] : poses)
			out << " " << i << " " << pose;
		std::ostringstream vars;
		int n = 0;
		for (int i = 0; i < 10; i++) {
			if (a->var[i].hasInt())
				vars << " " << i << " i " << a->var[i].getInt(), n++;
			else if (a->var[i].hasFloat())
				vars << " " << i << " f " << a->var[i].getFloat(), n++;
		}
		out << " " << n << vars.str() << "\n";
	}
}

static void readMade(std::istringstream& line) {
	int f = 0, g = 0, sp = 0;
	SavedAgent s;
	size_t np = 0, nv = 0;
	if (!(line >> f >> g >> sp >> s.x >> s.y >> s.attr >> np))
		return;
	for (size_t i = 0; i < np && i < 16; i++) {
		int part = 0, pose = 0;
		line >> part >> pose;
		s.poses.push_back({part, pose});
	}
	line >> nv;
	for (size_t i = 0; i < nv && i < 10; i++) {
		int n = 0;
		std::string t;
		line >> n >> t;
		if (t == "i") {
			int v = 0;
			line >> v;
			s.vars.push_back({n, caosValue(v)});
		} else {
			float v = 0;
			line >> v;
			s.vars.push_back({n, caosValue(v)});
		}
	}
	// (food of another kind since 2026-12-29: carrots and potatoes are roots,
	// 2 23, and lemons, pears and the fern's fruit are fruit, 2 25)
	if (f == 2 && g == 6) {
		if (sp == 403 || sp == 461 || sp == 464)
			g = 23;
		else if (sp == 404 || sp == 459 || sp == 463)
			g = 25;
	}
	if (line)
		s_saved[{f, g, sp}].push_back(s);
}

// (once a load: after the scripts first make the objects)
static void restoreMade() {
	if (s_saved.empty())
		return;
	std::map<ClassKey, size_t> seen;
	int restored = 0, removed = 0;
	for (auto& r : s_made) {
		if (!r || r->isDying())
			continue;
		Agent* a = r.get();
		ClassKey k{(int)a->family, (int)a->genus, (int)a->species};
		auto it = s_saved.find(k);
		if (it == s_saved.end())
			continue;
		size_t i = seen[k]++;
		if (i >= it->second.size()) {
			a->kill();
			removed++;
			continue;
		}
		const SavedAgent& s = it->second[i];
		a->moveTo(s.x, s.y, true);
		a->setAttributes(s.attr);
		for (auto& [part, pose] : s.poses)
			if (auto* sp = dynamic_cast<SpritePart*>(a->part(part)))
				sp->setPose(pose);
		for (auto& [n, v] : s.vars) {
			// (a save from before Old Albia went lower: a number the script
			// now sets just that much more, a lift's stops or a food's home,
			// stays as the script set it)
			if (s_restoreMoved && v.hasInt() && a->var[n].hasInt() && a->var[n].getInt() == v.getInt() + (int)GAP && v.getInt() >= (int)MAP_FOOT)
				continue;
			a->var[n] = v;
		}
		a->var[9] = caosValue(1);
		restored++;
	}
	s_saved.clear();
	s_restoreMoved = false;
	fmt::print("* C1 layer: {} objects as they were saved{}\n", restored, removed ? fmt::format(", {} gone", removed) : "");
}

// A world saved before Old Albia went 100 px lower (C1Layer.h; its save
// says no "c1layer-top", or another): what was in it moves down with it,
// once, as the world loads. Creatures and objects at or below C2's foot
// (the old TOP), but not what is carried or riding (it goes with what
// carries it); the layer's own objects as saved; the ettins' hoards; the
// favourite places; and what the hand moved (HandMovable).
static void moveDown(int oldTop) {
	const float y0 = (float)oldTop, dy = (float)TOP - oldTop;
	int n = 0;
	for (auto& a : world.agents) {
		if (!a || a->isDying() || a->carriedby || a->invehicle || a.get() == (Agent*)world.hand())
			continue;
		if (a->y >= y0) {
			a->moveTo(a->x, a->y + dy, true);
			n++;
		}
	}
	int saved = 0;
	for (auto& [k, list] : s_saved)
		for (auto& s : list)
			if (s.y >= y0)
				s.y += dy, saved++;
	s_restoreMoved = !s_saved.empty();
	Kinds::shiftBelow(y0, dy);
	HandMovable::shiftBelow(y0, dy);
	for (auto& f : world.favoriteplaces)
		if (f.y >= oldTop)
			f.y += (int)dy;
	fmt::print("* C1 layer: a world saved with Old Albia at y {}: moved down {} px ({} objects in the world, {} of its own)\n", oldTop, (int)dy, n, saved);
}

static void runWayDown(bool wayDown) {
	if (state() == 0)
		return;
	if (wayDown)
		runScript("c1-waydown.txt");
	runScript("c1-cablecar.txt");
	runScript("c1-lifts.txt");
	runScript("c1-food.txt");
	runScript("c1-toys.txt");
	runScript("c1-machines.txt");
	runScript("c1-streambed.txt");
	runScript("c1-incubator.txt");
	runScript("c1-objects.txt");
	runScript("c1-eemfoo.txt");
	restoreMade();
}

void afterAdditions() {
	runWayDown();
}

// Pictures made on the player's machine (MadeArt.h), never shipped:
// zc1l, Creatures 1's lift from its own lift.spr in its own palette: 0 the
// cabin (C1's picture 1), 1 the bamboo door frame in front (C1's 0, the
// same origin), 2-4 the indicator light (at +81,+71), 5-6 the caller, off
// and lit (36 x 88);
// zc1c, Creatures 1's cable car from its own cabl.spr, its frames as C1 has
// them: 0 the car (116 x 206, the wheels on top, the window open), 1 the
// cabin's far wall (+15,+75, behind the riders), 2-4 the lever (+46,+129:
// east, west, still), 5-6 the west arrow on and off (+15,+56), 7-8 the east
// arrow on and off (+81,+56);
// zc1e, a piece of C2's own background, the bank's earth under the caller
// (x 4180-4232, y 2258-2350), drawn in front of the caller so that it rises
// out of the ground.
// (order: C1's frame numbers in our order; empty, every frame in its own)
static std::vector<MadeArt::Rgba> c1Frames(const char* file, std::vector<int> order) {
	std::vector<MadeArt::Rgba> out;
	fs::path c1 = folder();
	if (c1.empty())
		return out;
	try {
		auto palette = ReadPaletteFile(inFolder(inFolder(c1, "Palettes"), "palette.dta"));
		// (third-party objects' own pictures, which the player's Creatures 1
		// has not, ship beside the program: zeetures-art/eemfoo)
		fs::path where = inFolder(inFolder(c1, "Images"), file);
		if (where.empty())
			where = findZeeturesArtFile(fs::path("eemfoo") / file);
		FileReader in(where);
		MultiImage frames = ReadSprFile(in);
		if (order.empty())
			for (int k = 0; k < (int)frames.size(); k++)
				order.push_back(k);
		for (int k : order)
			if (k >= (int)frames.size())
				return out;
		for (int k : order) {
			const Image& f = frames[k];
			MadeArt::Rgba r(f.width, f.height);
			for (int y = 0; y < (int)f.height; y++)
				for (int x = 0; x < (int)f.width; x++) {
					uint8_t i = f.data[y * f.width + x];
					uint8_t* p = r.at(x, y);
					if (i == 0)
						continue;
					p[0] = palette[i].r;
					p[1] = palette[i].g;
					p[2] = palette[i].b;
					p[3] = 255;
				}
			out.push_back(std::move(r));
		}
	} catch (std::exception& e) {
		fmt::print("* C1 layer: Creatures 1's {} could not be read ({})\n", file, e.what());
		out.clear();
	}
	return out;
}
// Old Albia's objects' pictures (additions/c1-objects.txt): each of
// Creatures 1's sprite files they use, every frame, under our own name
static const struct OldAlbiaArt {
	std::vector<std::unique_ptr<MadeArt::Register>> made;
	OldAlbiaArt() {
		static const char* const table[][2] = {
#include "C1LayerSprites.inc"
		};
		for (auto& [name, file] : table)
			made.push_back(std::make_unique<MadeArt::Register>(name, [file = file] { return c1Frames(file, {}); }));
	}
} s_oldAlbiaArt;
// Old Albia's third-party objects (additions/c1-eemfoo.txt; their makers'
// own pictures, shipped in zeetures-art/eemfoo, see its CREDITS.txt). The
// water pump is Creatures 1's own pump and water (pump.spr, wata.spr, in
// the player's Creatures 1, never shipped) with its maker's last stream
// frame and two glasses: frames as its pour.spr had them.
static const struct EemFooArt {
	std::vector<std::unique_ptr<MadeArt::Register>> made;
	EemFooArt() {
		static const char* const table[][2] = {
			{"yf00", "ef-joke.spr"},
			{"yf01", "ef-saxo.spr"},
			{"yf02", "ef-pnch.spr"},
			{"yf03", "ef-chtr.spr"},
			{"yf04", "ef-umsh.spr"},
			{"yf06", "ef-petr.spr"},
			{"yf07", "ef-tato.spr"},
			{"yf08", "ef-fern.spr"},
			{"yf10", "ef-shrm.spr"},
			{"yf11", "ef-bats.spr"},
			{"yf12", "ef-orna.spr"},
			{"yf13", "ef-gfsh.spr"},
		};
		for (auto& [name, file] : table)
			made.push_back(std::make_unique<MadeArt::Register>(name, [file = file] { return c1Frames(file, {}); }));
		made.push_back(std::make_unique<MadeArt::Register>("yf05", [] {
			auto pump = c1Frames("pump.spr", {0, 1, 2, 3}), water = c1Frames("wata.spr", {0, 1, 2, 3, 4}), own = c1Frames("ef-pour.spr", {});
			if (pump.empty() || water.empty() || own.size() < 3)
				return std::vector<MadeArt::Rgba>();
			for (auto& f : water)
				pump.push_back(std::move(f));
			for (auto& f : own)
				pump.push_back(std::move(f));
			return pump;
		}));
	}
} s_eemFooArt;
static MadeArt::Register s_liftArt("zc1l", [] { return c1Frames("lift.spr", {1, 0, 2, 3, 4, 5, 6}); });
static MadeArt::Register s_carArt("zc1c", [] { return c1Frames("cabl.spr", {0, 1, 2, 3, 4, 5, 6, 7, 8}); });

// zsbc: the stream bed's earth (zsbd, additions/water-pocket.cos: drawn in
// front of creatures, x 2200-3080 from y 2340, carried 70 px on below the
// foot of C2's picture so creatures swept along the bed don't poke out into
// the void) as it must be with the layer open (owner, 2026-12-04: it hung
// below the rock ceiling into C1's sky). Wherever zsbd is earth, the rock
// ceiling's own pixels down to 4 px into its misty rim, so it looks just as
// the ceiling does there and still hides what is behind; below that,
// nothing. c1-streambed.txt swaps it in while the layer is open. Made only
// once the ceiling is (the layer open).
static MadeArt::Register s_bedArt("zsbc", [] {
	std::vector<MadeArt::Rgba> out;
	auto bed = MadeArt::frames("zsbd");
	if (bed.empty() || !s_ceiling || s_ceiling->images.empty())
		return out;
	const Image& ceil = s_ceiling->images[0];
	const int BX = 2200, BY = 2340, W = 8352;
	MadeArt::Rgba f = bed[0];
	for (int i = 0; i < f.w; i++) {
		int x = BX + i;
		int edge = edgeY(x);
		for (int r = 0; r < f.h; r++) {
			int y = BY + r;
			uint8_t* q = f.at(i, r);
			if (q[3] == 0)
				continue;
			if (y >= edge + 4 || y >= CEILING_Y1 || x >= W) { // (under the rock: nothing)
				q[0] = q[1] = q[2] = q[3] = 0;
				continue;
			}
			if (y < CEILING_Y0)
				continue;
			const uint8_t* c = &ceil.data[((size_t)(y - CEILING_Y0) * ceil.width + x) * 4];
			q[0] = c[0], q[1] = c[1], q[2] = c[2];
			if (y >= (int)MAP_FOOT)
				q[3] = 255;
		}
	}
	out.push_back(f);
	return out;
});

// zcsf: the waterwheel's front scenery (C2's own, class 1 0 0, plane 9000:
// wwct frame 0 at 2102,2331 and wwel frame 10 at 2594,2143) reaches down
// into the rock ceiling's lighter band and rim, where it is still the
// earth's plain colour (owner, 2026-12-04, the stream bed's fix: "yes, fix
// it"). This goes just in front of them, over their pixels in that band:
// the ceiling there plus what the scenery adds to the background, fading as
// the band does (the ceiling's own blend, done over the scenery), and below
// the rock's edge the ceiling itself. x 2102-2994, y 2340-2395.
// c1-streambed.txt places it while the layer is open.
static MadeArt::Register s_wheelArt("zcsf", [] {
	std::vector<MadeArt::Rgba> out;
	auto ct = MadeArt::gameSprite("wwct");
	auto el = MadeArt::gameSprite("wwel");
	if (ct.empty() || el.size() < 11 || !s_ceiling || s_ceiling->images.empty())
		return out;
	const Image& ceil = s_ceiling->images[0];
	const int X0 = 2102, Y0 = 2340, X1 = 2994, Y1 = 2396;
	MadeArt::Rgba bg = MadeArt::backgroundRegion(X0, Y0, X1, Y1);
	if (!bg.w)
		return out;
	struct Piece {
		const MadeArt::Rgba& f;
		int x, y;
	} pieces[] = {{ct[0], 2102, 2331}, {el[10], 2594, 2143}};
	auto interp = [](float v, std::initializer_list<float> xs, std::initializer_list<float> ys) {
		auto xi = xs.begin(), yi = ys.begin();
		if (v <= *xi)
			return *yi;
		for (; xi + 1 != xs.end(); ++xi, ++yi)
			if (v <= *(xi + 1))
				return *yi + (*(yi + 1) - *yi) * (v - *xi) / (*(xi + 1) - *xi);
		return *yi;
	};
	MadeArt::Rgba f(X1 - X0, Y1 - Y0);
	for (int i = 0; i < f.w; i++) {
		int x = X0 + i;
		int edge = edgeY(x);
		for (int r = 0; r < f.h; r++) {
			int y = Y0 + r, up = edge - y;
			if (up > 24)
				continue;
			const uint8_t* sc = nullptr; // the scenery's pixel here (the later piece wins: drawn later)
			for (auto& p : pieces) {
				int px = x - p.x, py = y - p.y;
				if (px >= 0 && py >= 0 && px < p.f.w && py < p.f.h && p.f.at(px, py)[3])
					sc = p.f.at(px, py);
			}
			if (!sc)
				continue;
			const uint8_t* c = &ceil.data[((size_t)(y - CEILING_Y0) * ceil.width + x) * 4];
			float keep = up >= 1 ? 1 - interp((float)up, {1, 4, 8, 12, 18, 24}, {0.95f, 0.9f, 0.75f, 0.5f, 0.25f, 0.0f}) : 0.0f;
			uint8_t* q = f.at(i, r);
			for (int ch = 0; ch < 3; ch++)
				q[ch] = (uint8_t)std::clamp(std::lround(c[ch] + (sc[ch] - (float)bg.at(i, r)[ch]) * keep), 0L, 255L);
			q[3] = 255;
		}
	}
	out.push_back(f);
	return out;
});
// zvpu: the volcano passage's pictures (zvps, zvpc, zvpr: additions/
// volcano-passage.cos, behind creatures) reach down to the map's bottom row
// across the world's east-west seam, over the rock ceiling's lighter band
// and rim, so the ceiling's glow stopped short there in a dark block (owner,
// 2026-12-05: "the ceiling area below the eastern side of the volcano is
// abrupt and cuts into the glow on the ceiling"). As zcsf does for the
// waterwheel: over x 8205-8458 (across the seam), y 2340-2400, the ceiling
// there plus what the pictures add to the background, fading as the band
// does, and below the rock's edge the ceiling itself. c1-streambed.txt
// places it just in front of them (plane 5) while the layer is open.
static MadeArt::Register s_passageFootArt("zvpu", [] {
	std::vector<MadeArt::Rgba> out;
	auto ps = MadeArt::frames("zvps"), pc = MadeArt::frames("zvpc"), pr = MadeArt::frames("zvpr");
	if (ps.empty() || pc.empty() || pr.empty() || !s_ceiling || s_ceiling->images.empty())
		return out;
	const Image& ceil = s_ceiling->images[0];
	const int W = 8352, X0 = 8205, Y0 = 2340, X1 = 8458, Y1 = 2400;
	MadeArt::Rgba bgL = MadeArt::backgroundRegion(X0, Y0, W, Y1), bgR = MadeArt::backgroundRegion(0, Y0, X1 - W, Y1);
	if (!bgL.w || !bgR.w)
		return out;
	struct Piece {
		const MadeArt::Rgba& f;
		int x, y;
	} pieces[] = {{ps[0], 8272, 1700}, {pc[0], 8215, 2010}, {pr[0], 8205, 2188}};
	auto interp = [](float v, std::initializer_list<float> xs, std::initializer_list<float> ys) {
		auto xi = xs.begin(), yi = ys.begin();
		if (v <= *xi)
			return *yi;
		for (; xi + 1 != xs.end(); ++xi, ++yi)
			if (v <= *(xi + 1))
				return *yi + (*(yi + 1) - *yi) * (v - *xi) / (*(xi + 1) - *xi);
		return *yi;
	};
	MadeArt::Rgba f(X1 - X0, Y1 - Y0);
	for (int i = 0; i < f.w; i++) {
		int x = X0 + i, cx = x % W;
		int edge = edgeY(x);
		for (int r = 0; r < f.h; r++) {
			int y = Y0 + r, up = edge - y;
			if (up > 24)
				continue;
			const uint8_t* sc = nullptr; // (the later picture wins: drawn in front)
			for (auto& p : pieces) {
				int px = x - p.x, py = y - p.y;
				if (px >= 0 && py >= 0 && px < p.f.w && py < p.f.h && p.f.at(px, py)[3])
					sc = p.f.at(px, py);
			}
			if (!sc)
				continue;
			const uint8_t* bg = x < W ? bgL.at(i, r) : bgR.at(x - W, r);
			const uint8_t* c = &ceil.data[((size_t)(y - CEILING_Y0) * ceil.width + cx) * 4];
			float keep = up >= 1 ? 1 - interp((float)up, {1, 4, 8, 12, 18, 24}, {0.95f, 0.9f, 0.75f, 0.5f, 0.25f, 0.0f}) : 0.0f;
			uint8_t* q = f.at(i, r);
			for (int ch = 0; ch < 3; ch++)
				q[ch] = (uint8_t)std::clamp(std::lround(c[ch] + (sc[ch] - (float)bg[ch]) * keep), 0L, 255L);
			q[3] = 255;
		}
	}
	out.push_back(f);
	return out;
});
static MadeArt::Register s_earthArt("zc1e", [] {
	std::vector<MadeArt::Rgba> out;
	MadeArt::Rgba r = MadeArt::backgroundRegion(4180, 2258, 4232, 2350);
	if (r.w)
		out.push_back(std::move(r));
	return out;
});

// zc1w: the rock ceiling's bottom over the shaft (owner, 2026-12-04: the
// shaft reached down below the rest of the ceiling, without the glow the
// ceiling has along its bottom). Over x 4237-4387 (the shaft's picture),
// in front of the shaft and its braces: the ceiling's lighter band, with
// the band's own fade (the colour the ceiling blends over the earth, here
// over the shaft's dark), and from 2 px above the rock's edge down, the
// ceiling itself (its rim and C1's sky). c1-waydown.txt places it (2 21
// 161, plane 5) while the layer is open. Made only once the ceiling is.
// Never missing (owner, 2026-12-05: "my elevator to Old Albia disappeared"):
// once in the owner's game it could not be made, and c1-waydown.txt, which
// places it, stopped there, before it made the way down's lift and callers.
// Whatever stops it now, it comes out clear (the shaft shows as it is) and
// says why.
static MadeArt::Register s_shaftFootArt("zc1w", [] {
	std::vector<MadeArt::Rgba> out;
	const int X0 = 4237, X1 = 4387, Y0 = CEILING_Y0, Y1 = CEILING_Y1, FOOT = (int)MAP_FOOT;
	auto clear = [&](const char* why) {
		fmt::print("* C1 layer: zc1w made clear ({})\n", why);
		out.push_back(MadeArt::Rgba(X1 - X0, Y1 - Y0));
		return out;
	};
	if (!s_ceiling || s_ceiling->images.empty())
		return clear("no rock ceiling yet");
	const Image& ceil = s_ceiling->images[0];
	if (!ceil || ceil.width < X1 || ceil.height < Y1 - Y0)
		return clear("the rock ceiling is not the size it should be");
	MadeArt::Rgba bg = MadeArt::backgroundRegion(X0, Y0, X1, FOOT);
	if (!bg.w)
		return clear("C2's background could not be read there");
	auto interp = [](float v, std::initializer_list<float> xs, std::initializer_list<float> ys) {
		auto xi = xs.begin(), yi = ys.begin();
		if (v <= *xi)
			return *yi;
		for (; xi + 1 != xs.end(); ++xi, ++yi)
			if (v <= *(xi + 1))
				return *yi + (*(yi + 1) - *yi) * (v - *xi) / (*(xi + 1) - *xi);
		return *yi;
	};
	MadeArt::Rgba f(X1 - X0, Y1 - Y0);
	for (int i = 0; i < f.w; i++) {
		int x = X0 + i;
		int edge = edgeY(x);
		for (int r = 0; r < f.h; r++) {
			int y = Y0 + r, up = edge - y;
			if (up > 24)
				continue;
			const uint8_t* c = &ceil.data[((size_t)r * ceil.width + x) * 4];
			uint8_t* q = f.at(i, r);
			if (up <= 2) {
				q[0] = c[0], q[1] = c[1], q[2] = c[2], q[3] = 255;
				continue;
			}
			// the ceiling here is earth x (1 - a) + band x a: the band alone, at a
			float a = interp((float)up, {1, 4, 8, 12, 18, 24}, {0.95f, 0.9f, 0.75f, 0.5f, 0.25f, 0.0f});
			if (a <= 0.01f)
				continue;
			// (the earth under it: C2's own, or under C2's foot the quilt)
			float e[3];
			for (int ch = 0; ch < 3; ch++)
				e[ch] = y < EARTH_Y || s_earth.empty() ? bg.at(i, std::min(r, bg.h - 1))[ch] : s_earth[((size_t)(y - EARTH_Y) * 8352 + x) * 3 + ch];
			for (int ch = 0; ch < 3; ch++)
				q[ch] = (uint8_t)std::clamp(std::lround((c[ch] - e[ch] * (1 - a)) / a), 0L, 255L);
			q[3] = (uint8_t)std::lround(a * 255);
		}
	}
	out.push_back(f);
	return out;
});

void reset() {
	s_found = s_open = s_roomsAdded = s_swept = false;
	s_changing = false;
	s_grendelMother = true;
	s_made.clear();
	s_saved.clear();
	s_savedTop = 2400; // (a save that does not say: from before TOP moved)
	s_restoreMoved = false;
}

void save(std::ostream& out) {
	if (!s_found)
		return;
	out << "c1layer-found 1\n";
	out << "c1layer-open " << (wanted() ? 1 : 0) << "\n"; // (as Preferences last asked, while the way down opens or closes)
	out << "c1layer-grendel-mother " << (s_grendelMother ? 1 : 0) << "\n";
	out << "c1layer-swept " << (s_swept ? 1 : 0) << "\n";
	out << "c1layer-top " << TOP << "\n"; // (where Old Albia was: C1Layer.h)
	if (s_open)
		saveMade(out);
}

bool readLine(const std::string& key, std::istringstream& line) {
	int v = 0;
	if (key == "c1layer-found") {
		line >> v;
		s_found = v == 1;
		return true;
	}
	if (key == "c1layer-open") {
		line >> v;
		s_open = v == 1;
		return true;
	}
	if (key == "c1layer-swept") {
		line >> v;
		s_swept = v == 1;
		return true;
	}
	if (key == "c1layer-top") {
		line >> v;
		s_savedTop = v;
		return true;
	}
	if (key == "c1layer-agent") {
		readMade(line);
		return true;
	}
	if (key == "c1layer-grendel-mother") {
		line >> v;
		s_grendelMother = v == 1;
		return true;
	}
	return false;
}

} // namespace C1Layer
