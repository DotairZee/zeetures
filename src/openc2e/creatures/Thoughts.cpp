// Thought bubbles: see Thoughts.h.

#include "Thoughts.h"
#include "common/devenv.h"
#include "caosValue.h"
#include "creatures/CreatureMind.h"

#include "Agent.h"
#include "EmbeddedFiles.h"
#include "Engine.h"
#include "Camera.h"
#include "SpritePart.h"
#include "World.h"
#include "Bubble.h"
#include "imageManager.h"
#include "historyManager.h"
#include "common/backend/Backend.h"
#include "common/creaturesImage.h"
#include "common/io/SpanReader.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/HeartSign.h"
#include "creatures/HiveSign.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/oldCreature.h"
#include "fileformats/pngImage.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>
#include <cstring>
#include <map>

namespace Thoughts {

namespace {

// the symbols, in the order data/thoughts/make_art.py draws them
const char* const SYMBOLS[] = {"hunger", "nose", "question", "heart", "feet", "sun", "snow", "zzz", "home", "people", "cross", "bang",
	"fear", "arrow_w", "arrow_e", "arrow_up", "arrow_down", "pain", "injury", "breath", "tired"};
const int CELL = 64;

const unsigned int SHOW_TICKS = 35; // 3.5 s, as a speech bubble
const unsigned int Z_TICKS = 2; // a sleeper's Z: 0.2 s a frame
const unsigned int SAME_AGAIN_TICKS = 300; // the same thought within 30 s: not shown again
const int PIC = 19; // a picture's size in the bubble
const int GAP = 3;

struct Item {
	int symbol = -1;
	AgentRef thing; // a thing or creature to picture
	bool face = false; // a creature: its face
};
struct Showing {
	AgentRef creature;
	std::vector<Item> items;
	std::string key;
	unsigned int start = 0;
	// a dream (Dreams.h): paler, and drifting; a nightmare: dark, and shaking
	bool dream = false, nightmare = false;
};
const unsigned int DREAM_TICKS = 38; // a dream's picture: 3.8 s
std::map<unsigned int, Showing> s_showing; // by creature UNID
int s_mode = -1;

// A game picture (syst, star, zzzz), kept while the world's gallery lasts
// (2026-12-12, performance: the gallery holds pictures only while something
// else does, and nothing kept these, so each was found on disk, read and
// made into a texture again every frame a bubble, a Z or stars were shown;
// a missing one was looked for every frame)
std::shared_ptr<creaturesImage> galleryImage(const std::string& name) {
	static imageManager* from = nullptr;
	static std::map<std::string, std::shared_ptr<creaturesImage>> kept;
	if (!world.gallery)
		return nullptr;
	if (world.gallery.get() != from) {
		kept.clear();
		from = world.gallery.get();
	}
	if (auto it = kept.find(name); it != kept.end())
		return it->second;
	return kept[name] = world.gallery->getImage(name);
}

// our symbols as a game picture, one frame each (64 x 64)
std::shared_ptr<creaturesImage> symbols() {
	static std::shared_ptr<creaturesImage> img;
	static bool tried = false;
	if (!tried) {
		tried = true;
		auto bytes = EmbeddedFile("icons.png");
		if (!bytes.empty()) {
			try {
				SpanReader r(bytes);
				auto ims = ReadPngFile(r);
				if (!ims.empty() && ims[0].format == if_rgba32) {
					const Image& strip = ims[0];
					std::vector<Image> frames;
					for (int i = 0; i * CELL + CELL <= (int)strip.width; i++) {
						Image f;
						f.width = CELL;
						f.height = CELL;
						f.format = if_rgba32;
						f.data = shared_array<uint8_t>(size_t(CELL) * CELL * 4);
						for (int y = 0; y < CELL; y++)
							std::memcpy(&f.data[size_t(y) * CELL * 4], &strip.data[(size_t(y) * strip.width + size_t(i) * CELL) * 4], CELL * 4);
						frames.push_back(f);
					}
					img = imageManager::fromFrames("thought symbols", std::move(frames));
				}
			} catch (std::exception& e) {
				fmt::print("* Thoughts: icons.png: {}\n", e.what());
			}
		}
	}
	return img;
}

std::string monikerOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	if (!ca || !ca->getCreature() || !world.history)
		return "";
	return world.history->findMoniker(ca->getCreature()->getGenome());
}

// a thing of a category to picture: the nearest one to the creature
AgentRef thingOf(Agent* creature, int category) {
	AgentRef best;
	float bestd = 1e18f;
	for (auto& a : world.agents) {
		// (the mind's own healing fruit: the volcanic bushes' fruit, 2 25 x OV02 2)
		bool match = category == MIND_HEALING_FRUIT
			? (a && a->family == 2 && a->genus == 25 && a->var[2].hasInt() && a->var[2].getInt() == 2)
			: category == MIND_ROTTEN_FRUIT ? (a && a->family == 2 && a->genus == 25 && a->species == 149)
			: (a && a->category == category);
		if (!a || !match || a->isDying() || dynamic_cast<CreatureAgent*>(a.get()))
			continue;
		if (!dynamic_cast<SpritePart*>(a->part(0)))
			continue;
		float d = std::hypot(a->x - creature->x, a->y - creature->y);
		if (d < bestd) {
			bestd = d;
			best = AgentRef(a);
		}
	}
	return best;
}

AgentRef creatureCalled(const std::string& moniker) {
	for (auto& a : world.agents)
		if (a && dynamic_cast<CreatureAgent*>(a.get()) && monikerOf(a.get()) == moniker)
			return AgentRef(a);
	return AgentRef();
}

// a picture fitted into a PIC x PIC square at (x, y)
void drawFitted(RenderTarget* surface, creaturesImage& img, unsigned int frame, float x, float y, int size, uint8_t alpha = 255) {
	if (frame >= img.numframes())
		return;
	float w = (float)img.width(frame), h = (float)img.height(frame);
	if (w <= 0 || h <= 0)
		return;
	float k = std::min(size / w, size / h);
	RenderOptions o;
	o.smooth = true;
	o.alpha = alpha;
	// (an explicit size: RenderOptions::scale is applied twice on this path)
	o.override_drawsize = true;
	o.overridden_drawwidth = std::max(1, (int)std::lround(w * k));
	o.overridden_drawheight = std::max(1, (int)std::lround(h * k));
	surface->renderCreaturesImage(img, frame, (int)std::lround(x + (size - w * k) / 2), (int)std::lround(y + (size - h * k) / 2), o);
}

// a nightmare's bubble: C2's own, darkened toward a deep violet
Image darkened(const Image& src) {
	const bool sixteen = src.format == if_rgb565 || src.format == if_rgb555;
	const bool rgba = src.format == if_rgba32;
	if (!sixteen && !rgba)
		return src;
	Image out = src;
	const size_t n = (size_t)src.width * src.height;
	const int bpp = rgba ? 4 : 2;
	out.data = shared_array<uint8_t>(n * bpp);
	std::memcpy(out.data.data(), src.data.data(), n * bpp);
	auto dark = [](float& r, float& g, float& b) {
		r = r * 0.38f + 26, g = g * 0.32f + 14, b = b * 0.46f + 40;
	};
	for (size_t i = 0; i < n; i++) {
		uint8_t* p = out.data.data() + i * bpp;
		if (rgba) {
			if (p[3] == 0)
				continue;
			float r = p[0], g = p[1], b = p[2];
			dark(r, g, b);
			p[0] = (uint8_t)std::clamp(r, 0.f, 255.f), p[1] = (uint8_t)std::clamp(g, 0.f, 255.f), p[2] = (uint8_t)std::clamp(b, 0.f, 255.f);
			continue;
		}
		uint16_t v;
		std::memcpy(&v, p, 2);
		if (v == 0)
			continue; // transparent
		float r, g, b;
		if (src.format == if_rgb565)
			r = ((v >> 11) & 31) * 255 / 31.f, g = ((v >> 5) & 63) * 255 / 63.f;
		else
			r = ((v >> 10) & 31) * 255 / 31.f, g = ((v >> 5) & 31) * 255 / 31.f;
		b = (v & 31) * 255 / 31.f;
		dark(r, g, b);
		unsigned int R = (unsigned int)std::clamp(r, 0.f, 255.f), G = (unsigned int)std::clamp(g, 0.f, 255.f), B = (unsigned int)std::clamp(b, 0.f, 255.f);
		v = src.format == if_rgb565 ? (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3)) : (uint16_t)(((R >> 3) << 10) | ((G >> 3) << 5) | (B >> 3));
		if (v == 0)
			v = 1 << 5; // (opaque black must not turn transparent)
		std::memcpy(p, &v, 2);
	}
	return out;
}

std::shared_ptr<creaturesImage> nightmareBubble(const std::shared_ptr<creaturesImage>& syst) {
	static std::shared_ptr<creaturesImage> img;
	static creaturesImage* from = nullptr;
	if (img && from == syst.get())
		return img;
	std::vector<Image> frames;
	for (unsigned int f = 0; f < syst->numframes(); f++)
		frames.push_back(darkened(syst->getImageForFrame(f)));
	img = imageManager::fromFrames("nightmare bubble", std::move(frames));
	from = syst.get();
	return img;
}

} // namespace

Mode mode() {
	if (s_mode < 0) {
		std::string v = readPlayerSetting("thought-bubbles");
		s_mode = v == "0" ? OFF : v == "1" ? SELECTED : EVERY;
	}
	return (Mode)s_mode;
}

void setMode(Mode m) {
	s_mode = m;
	writePlayerSetting("thought-bubbles", std::to_string((int)m));
}

static int s_signs = -1;
bool signsOn() {
	if (s_signs < 0)
		s_signs = readPlayerSetting("creature-signs") == "0" ? 0 : 1;
	return s_signs == 1;
}

void setSignsOn(bool on) {
	s_signs = on ? 1 : 0;
	writePlayerSetting("creature-signs", on ? "1" : "0");
}

static void show(Agent* creature, const std::vector<std::string>& items, const std::string& key, bool dream, bool nightmare);

void think(Agent* creature, const std::vector<std::string>& items, const std::string& key) {
	if (!creature || items.empty() || engine.version != 2)
		return;
	unsigned int now = world.tickcount;
	auto it = s_showing.find(creature->getUNID());
	if (it != s_showing.end() && it->second.key == key && now < it->second.start + SAME_AGAIN_TICKS)
		return;
	show(creature, items, key, false, false);
}

void dream(Agent* creature, const std::vector<std::string>& items, bool nightmare, const std::string& key) {
	if (!creature || items.empty() || engine.version != 2)
		return;
	show(creature, items, key, true, nightmare);
}

void woke(Agent* creature) {
	if (!creature)
		return;
	auto it = s_showing.find(creature->getUNID());
	if (it != s_showing.end() && it->second.dream)
		s_showing.erase(it);
}

static void show(Agent* creature, const std::vector<std::string>& items, const std::string& key, bool dream, bool nightmare) {
	const unsigned int now = world.tickcount;
	Showing sh;
	sh.dream = dream;
	sh.nightmare = nightmare;
	sh.creature = AgentRef(creature);
	sh.key = key;
	sh.start = now;
	for (auto& t : items) {
		Item item;
		if (t.rfind("cat:", 0) == 0) {
			item.thing = thingOf(creature, atoi(t.c_str() + 4));
			if (!item.thing)
				continue; // none of that kind about to picture
		} else if (t == "hand") {
			// the hand (a dream of a tickle or a slap)
			item.thing = AgentRef((Agent*)world.hand());
			if (!item.thing)
				continue;
		} else if (t.rfind("who:", 0) == 0) {
			item.thing = creatureCalled(t.substr(4));
			item.face = true;
			if (!item.thing)
				continue;
		} else {
			for (int i = 0; i < (int)(sizeof(SYMBOLS) / sizeof(SYMBOLS[0])); i++)
				if (t == SYMBOLS[i])
					item.symbol = i;
			if (item.symbol < 0)
				continue;
		}
		sh.items.push_back(item);
		if (sh.items.size() >= 4)
			break;
	}
	if (sh.items.empty())
		return;
	s_showing[creature->getUNID()] = sh;
	static const bool watch = devenv("OPENC2E_WATCH_THOUGHTS") != nullptr;
	if (watch)
		fmt::print("* {} {}: {}\n", nightmare ? "NIGHTMARE" : dream ? "DREAMS" : "THINKS", creature->getUNID(), key);
}

// how long a bubble stays up
static unsigned int showTicks(const Showing& sh) {
	return sh.dream ? DREAM_TICKS : SHOW_TICKS;
}

// whether a thought bubble of its own is up now
// (anyMode: whatever View > Thought Bubbles says, as in a photo)
static bool thoughtShowing(const Agent* c, bool anyMode = false) {
	auto it = s_showing.find(c->getUNID());
	if (it == s_showing.end() || (!anyMode && (mode() == OFF || (mode() == SELECTED && world.selectedcreature.get() != c))))
		return false;
	return world.tickcount >= it->second.start && world.tickcount < it->second.start + showTicks(it->second);
}

// C2's stars for a creature out cold (owner, 2026-11-13: "a halo of stars
// starts circling around their heads in the same location as the
// indicator halo"): the player's own star.s16, ten frames of a ring of
// stars turning, drawn by the engine (no world script uses it) over each
// unconscious creature, where the selection halo sits: over its head,
// the ring's middle a little above the head's top
//
// And its Z's over a sleeping one, for as long as it sleeps (a player,
// 2026-11-22): the player's own zzzz.s16, a Z drifting up from the head,
// shrinking and fading over 16 frames (the 17th is empty), which no world
// script uses either. Each creature starts its own Z at its own time. Not
// while a bubble of its own is up there, nor over a rider hidden in a lift.
static void drawStates(RenderTarget* surface, int adjustx, int adjusty, int wrapWidth, Agent* skip, Agent* only, bool photo) {
	std::shared_ptr<creaturesImage> star, zzzz;
	for (Agent* a : world.creaturesNow()) {
		if (!a || a->family != 4 || a->isDying() || (only && a != only))
			continue;
		auto* ca = dynamic_cast<CreatureAgent*>(a);
		auto* oc = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
		if (!oc || !oc->isAlive() || !(oc->isUnconscious() || oc->isAsleep()))
			continue;
		bool out = oc->isUnconscious();
		if (!out && (a == skip || Bubble::hiddenRider(a) || speechBubbleShowing(a) || thoughtShowing(a, photo)))
			continue;
		auto& image = out ? star : zzzz;
		if (!image) {
			image = galleryImage(out ? "star" : "zzzz");
			if (!image || image->numframes() == 0)
				continue;
		}
		unsigned int frame = out ? world.tickcount % image->numframes() : (world.tickcount / Z_TICKS + a->getUNID() * 5) % image->numframes();
		int w = (int)image->width(frame), h = (int)image->height(frame);
		// round its head (lying down, its head is off to one side)
		float cx = a->x + a->getWidth() / 2.0f;
		float top = a->y;
		if (auto* sc = dynamic_cast<SkeletalCreature*>(a))
			if (float dx, dy; sc->headTop(cx, top) && sc->drawnHeadShift(dx, dy)) // (as drawn: SmoothMovement.cpp)
				cx += dx, top += dy;
		for (int pass = 0; pass < (wrapWidth > 0 ? 3 : 1); pass++) {
			float shift = pass == 1 ? (float)wrapWidth : pass == 2 ? -(float)wrapWidth : 0.0f;
			float sx = cx - w / 2.0f - adjustx + shift;
			float sy = top - h * (out ? 0.6f : 0.85f) - adjusty;
			if (sx + w < 0 || sx > surface->getWidth())
				continue;
			surface->renderCreaturesImage(*image, frame, (int)sx, (int)sy);
		}
	}
}

// The heart over two that have just mated (HeartSign.h), and else the cell
// over the head of a hivemind's member (HiveSign.h): clear of the
// selected one's halo, a sleeper's Zs and the stars of one out cold.
static void drawSigns(RenderTarget* surface, int adjustx, int adjusty, int wrapWidth, Agent* skip, Agent* only, bool hearts) {
	if (!signsOn())
		return;
	for (Agent* a : world.creaturesNow()) {
		std::shared_ptr<creaturesImage> picture;
		unsigned int frame = 0;
		float up = 0;
		if (!a || a->isDying() || (only && a != only) || a == skip || (HeartSign::shown(a, picture, frame) != hearts) || (!hearts && !HiveSign::shown(a, picture, frame, up)) || Bubble::hiddenRider(a))
			continue;
		auto* sc = dynamic_cast<SkeletalCreature*>(a);
		auto* oc = sc ? dynamic_cast<oldCreature*>(sc->getCreature()) : nullptr;
		float cx, top, dx, dy;
		if (!oc || !oc->isAlive() || !sc->headTop(cx, top))
			continue;
		if (sc->drawnHeadShift(dx, dy)) // (as drawn: SmoothMovement.cpp)
			cx += dx, top += dy;
		top += (float)sc->headSpare() - sc->hopLift() - up;
		// (two hearts over heads close together: side by side)
		if (Agent* mate = HeartSign::mateOf(a); mate && !only)
			if (auto* ms = dynamic_cast<SkeletalCreature*>(mate)) {
				float mx, mtop, mdx, mdy;
				if (ms->headTop(mx, mtop)) {
					if (ms->drawnHeadShift(mdx, mdy))
						mx += mdx, mtop += mdy;
					mtop += (float)ms->headSpare() - ms->hopLift();
					const float mine = a->x + a->getWidth() / 2.0f, theirs = mate->x + mate->getWidth() / 2.0f;
					if (std::fabs(cx - mx) < 100) // (not across the seam of the world)
						cx += HeartSign::apart(cx - mx, top - mtop, mine != theirs ? (mine > theirs ? 1 : -1) : a->getUNID() > mate->getUNID() ? 1 : -1);
				}
			}
		const bool haloed = !only && a == world.selectedcreature.get() && std::any_of(world.agents.begin(), world.agents.end(), [](const auto& h) { return h && h->family == 2 && h->genus == 1 && h->species == 3 && h->visible && !h->isDying(); });
		if (oc->isUnconscious() || haloed)
			top -= 14;
		else if (oc->isAsleep())
			cx -= 14;
		const int w = (int)picture->width(frame), h = (int)picture->height(frame);
		for (int pass = 0; pass < (wrapWidth > 0 ? 3 : 1); pass++) {
			const float sx = cx - w / 2.0f - adjustx + (pass == 1 ? (float)wrapWidth : pass == 2 ? -(float)wrapWidth : 0.0f);
			if (sx + w < 0 || sx > surface->getWidth())
				continue;
			surface->renderCreaturesImage(*picture, frame, (int)std::lround(sx), (int)std::lround(top - 11 - h / 2.0f - adjusty));
		}
	}
}

// the bubble's frame in syst for a thought of n pictures, on the creature's
// right (tail bottom left) or its left
static unsigned int bubbleFrame(int n, bool leftside) {
	int need = 16 + n * PIC + (n - 1) * GAP;
	int size = need <= 112 ? 0 : need <= 176 ? 1 : 2;
	return (leftside ? 27 : 24) + size;
}

static void drawAll(RenderTarget* surface, int adjustx, int adjusty, int wrapWidth, Agent* skip, Agent* only, bool photo) {
	if (engine.version == 2) {
		drawSigns(surface, adjustx, adjusty, wrapWidth, skip, only, false);
		drawStates(surface, adjustx, adjusty, wrapWidth, skip, only, photo);
	}
	// developer aid: OPENC2E_TEST_THOUGHT="hungry,east" (symbol names) makes
	// the creature nearest the view's middle think that, again whenever its
	// last has gone, for snapshots of the bubble
	if (static const char* tt = devenv("OPENC2E_TEST_THOUGHT"); tt && engine.version == 2 && !photo) {
		std::vector<std::string> items;
		std::string s = tt;
		for (size_t p = 0; p != std::string::npos;) {
			size_t q = s.find(',', p);
			items.push_back(s.substr(p, q == std::string::npos ? q : q - p));
			p = q == std::string::npos ? q : q + 1;
		}
		float mx = adjustx + surface->getWidth() / 2.0f, my = adjusty + surface->getHeight() / 2.0f;
		Agent* best = nullptr;
		float bestd = 1e18f;
		for (auto& a : world.agents)
			if (a && a->family == 4 && !a->isDying() && !speechBubbleShowing(a.get()) && !Bubble::hiddenRider(a.get())) {
				float d = (a->x - mx) * (a->x - mx) + (a->y - my) * (a->y - my);
				if (d < bestd)
					bestd = d, best = a.get();
			}
		if (best && s_showing.find(best->getUNID()) == s_showing.end()) {
			if (mode() == SELECTED)
				world.selectCreature(AgentRef(best).lock());
			think(best, items, fmt::format("test{}", world.tickcount));
		}
	}
	if (s_showing.empty())
		return;
	unsigned int now = world.tickcount;
	Mode m = mode();
	std::shared_ptr<creaturesImage> syst = galleryImage("syst");
	for (auto it = s_showing.begin(); it != s_showing.end();) {
		Showing& sh = it->second;
		Agent* c = sh.creature.get();
		if (!c || c->isDying() || now >= sh.start + showTicks(sh) || now < sh.start) {
			it = s_showing.erase(it);
			continue;
		}
		++it;
		// one bubble at a time: while it speaks, its thought is not shown
		if ((!photo && (m == OFF || (m == SELECTED && world.selectedcreature.get() != c))) || (only && c != only) || Bubble::hiddenRider(c) || speechBubbleShowing(c) || c == skip)
			continue;
		if (!syst || syst->numframes() < 30)
			continue;
		// C2's thought bubble: to the right of the creature when it is on
		// the left half of the view (tail bottom left), else to its left
		// (tail bottom right), its foot at the creature's top, as the hand's
		// typing bubble is placed
		int n = (int)sh.items.size();
		float cx = c->x + c->getWidth() / 2.0f - adjustx;
		// (a little to the left of the middle: a creature the camera follows
		// is at the middle, where its bubble would go from side to side; in
		// a photo, framed with its bubble to its right, toward the middle)
		bool leftside = photo ? cx <= surface->getWidth() / 2.0f : cx < engine.camera->getWidth() / 2.0f - 40.0f;
		unsigned int frame = bubbleFrame(n, leftside);
		int bw = (int)syst->width(frame), bh = (int)syst->height(frame);
		for (int pass = 0; pass < (wrapWidth > 0 ? 3 : 1); pass++) {
			float shift = pass == 1 ? (float)wrapWidth : pass == 2 ? -(float)wrapWidth : 0.0f;
			float bx = leftside ? c->x + c->getWidth() - 2 - adjustx + shift : c->x - bw + 2 - adjustx + shift;
			float by = c->y - bh - adjusty;
			// a dream drifts up and down; a nightmare shakes
			if (sh.nightmare)
				bx += (float)((int)((now / 2 + c->getUNID()) % 3) - 1);
			else if (sh.dream)
				by += 1.5f * std::sin((now + c->getUNID() % 97) * 0.35f);
			float dx, dy;
			if (auto* sc = dynamic_cast<SkeletalCreature*>(c)) // (as drawn: SmoothMovement.cpp)
				if (sc->drawnShift(dx, dy))
					bx += dx, by += dy;
			if (bx + bw < 0 || bx > surface->getWidth())
				continue;
			{
				RenderOptions bo;
				bo.alpha = sh.dream && !sh.nightmare ? 190 : 255;
				surface->renderCreaturesImage(sh.nightmare ? *nightmareBubble(syst) : *syst, frame, (int)bx, (int)by, bo);
			}
			const uint8_t ia = sh.dream && !sh.nightmare ? 215 : 255;
			// the pictures, centred in the bubble's body (its top 22 px; the
			// tail's dots are below), set 2.5 px lower than the arithmetic
			// middle: the body's rim is heavier at the top, and at the middle
			// they looked 2-3 px high (owner, 2026-11-13)
			float x = bx + (bw - (n * PIC + (n - 1) * GAP)) / 2.0f;
			float y = by + 4.5f;
			for (auto& item : sh.items) {
				if (item.symbol >= 0) {
					if (auto sym = symbols())
						drawFitted(surface, *sym, (unsigned int)item.symbol, x, y, PIC, ia);
				} else if (Agent* a = item.thing.get()) {
					if (item.face) {
						if (auto* sc = dynamic_cast<SkeletalCreature*>(a); sc && sc->headSprite())
							drawFitted(surface, *sc->headSprite(), 8, x - 2, y - 2, PIC + 4, ia);
					} else if (auto* sp = dynamic_cast<SpritePart*>(a->part(0)); sp && sp->getSprite()) {
						drawFitted(surface, *sp->getSprite(), sp->getCurrentSprite(), x, y, PIC, ia);
					}
				}
				x += PIC + GAP;
			}
		}
	}
}

void draw(RenderTarget* surface, int adjustx, int adjusty, int wrapWidth, Agent* skip) {
	drawAll(surface, adjustx, adjusty, wrapWidth, skip, nullptr, false);
	if (engine.version == 2) // (hearts over the bubbles: they are soon gone)
		drawSigns(surface, adjustx, adjusty, wrapWidth, skip, nullptr, true);
}

void drawInPhoto(RenderTarget* surface, int adjustx, int adjusty, int wrapWidth, Agent* only) {
	drawAll(surface, adjustx, adjusty, wrapWidth, nullptr, only, true);
	if (engine.version == 2)
		drawSigns(surface, adjustx, adjusty, wrapWidth, nullptr, only, true);
}

bool photoBubbleSize(Agent* c, int& w, int& h) {
	if (!c || engine.version != 2 || !thoughtShowing(c, true) || speechBubbleShowing(c) || Bubble::hiddenRider(c))
		return false;
	std::shared_ptr<creaturesImage> syst = galleryImage("syst");
	if (!syst || syst->numframes() < 30)
		return false;
	unsigned int frame = bubbleFrame((int)s_showing[c->getUNID()].items.size(), true);
	w = (int)syst->width(frame);
	h = (int)syst->height(frame);
	return true;
}

} // namespace Thoughts
