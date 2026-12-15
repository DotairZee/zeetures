#include "C2EyeView.h"
#include "common/devenv.h"

#include "Agent.h"
#include "C2KitsInternal.h"
#include "AgentHelpers.h"
#include "Camera.h"
#include "Catalogue.h"
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "ImGuiUtils.h"
#include "Vehicle.h"
#include "World.h"
#include "PointerAgent.h"
#include "common/backend/Backend.h"
#include "creatures/Creature.h"
#include "creatures/CreatureAgent.h"
#include "creatures/oldCreature.h"
#include "creatures/SkeletalCreature.h"
#include "fileformats/ImageUtils.h"
#include "madeart/MadeArt.h"
#include "Room.h"
#include "historyManager.h"
#include "common/Image.h"
#include "common/creaturesImage.h"
#include "creatures/CreatureSpeech.h" // readPlayerSetting
#include "creatures/Language.h"
#include "fileformats/genomeFile.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <map>
#include <memory>

namespace Openc2eImgui {

// A small window showing what the selected creature is paying attention to,
// seen through its eye (owner, 2026-11-18, after C2's own: a norn's round
// pupil, a grendel's slit, an ettin's coarse sight; our own art, drawn
// here). The view glides to centre whatever it attends to (no brackets);
// with nothing in particular in mind, it shows where the creature is (the
// creature itself is left out of the picture). The eye is alive: its pupil
// narrows in bright rooms and widens in the dark and with fear; its lids
// blink, droop as it grows sleepy and close when it sleeps; its iris and
// lids take the colours of the creature's own eyes; its sight reddens and doubles when it is hurt
// or ill, and ripples under water. A caption says what it is doing.

static constexpr int VIEW_W = 320;
static constexpr int VIEW_H = 240;

class EyeViewCamera : public Camera {
  public:
	unsigned int getWidth() const override { return VIEW_W; }
	unsigned int getHeight() const override { return VIEW_H; }
};

static bool s_eye_view_open = false;
static float s_eye_view_resize = 0; // (Preferences: a size asked for)
static int s_blinking = -1;
static std::unique_ptr<EyeViewCamera> s_camera;
static std::shared_ptr<RenderTarget> s_target;
static AgentRef s_followed;
static float s_cx = 0, s_cy = 0; // the view's center, in world pixels

int EyeViewBlinking() {
	if (s_blinking < 0) {
		std::string v = readPlayerSetting("eye-blink");
		s_blinking = v == "sleep" ? 1 : v == "never" ? 2 : 0;
	}
	return s_blinking;
}

void SetEyeViewBlinking(int mode) {
	s_blinking = std::clamp(mode, 0, 2);
	writePlayerSetting("eye-blink", s_blinking == 1 ? "sleep" : s_blinking == 2 ? "never" : "all");
}

// (a player, 2026-11-25: to see the creature, its bubbles and its name)
static const char* const s_show_keys[] = {"eye-show-self", "eye-show-bubbles", "eye-show-name"};
static int s_shows[3] = {-1, -1, -1};

bool EyeViewShows(EyeViewShow what) {
	int i = (int)what;
	if (s_shows[i] < 0) {
		// (the name on unless turned off, the others off unless ticked;
		// owner, 2026-11-25)
		std::string v = readPlayerSetting(s_show_keys[i]);
		s_shows[i] = v == "1" || (v.empty() && what == EYE_SHOW_NAME) ? 1 : 0;
	}
	return s_shows[i] == 1;
}

void SetEyeViewShows(EyeViewShow what, bool shown) {
	s_shows[(int)what] = shown ? 1 : 0;
	writePlayerSetting(s_show_keys[(int)what], shown ? "1" : "0");
}

void SetEyeViewWidth(int width) {
	s_eye_view_resize = (float)std::clamp(width, 120, 960);
}

bool IsEyeViewOpen() {
	return s_eye_view_open;
}

void SetEyeViewOpen(bool open) {
	s_eye_view_open = open;
}

// What the creature is doing, in plain words (C1/C2 decisions; the world's
// creature scripts carry them out).
static const char* actionWords(int decision) {
	switch (decision) {
		case 0: return "resting";
		case 1: return "pushing";
		case 2: return "pulling";
		case 3: return "stopping";
		case 4: return "going to";
		case 5: return "backing away from";
		case 6: return "picking up";
		case 7: return "dropping";
		case 8: return "asking about";
		case 10: return "walking west past";
		case 11: return "walking east past";
		case 12: return "eating";
		case 13: return "hitting";
		case 25: return "sleeping by";
		case 26: return "walking west past";
		case 27: return "walking east past";
		default: return "looking at";
	}
}

static std::string describe(Agent* a) {
	if (!a)
		return "nothing in particular";
	if (dynamic_cast<CreatureAgent*>(a))
		return "another creature";
	std::string name = catalogue.getAgentName(a->family, a->genus, a->species);
	if (!name.empty())
		return name;
	if (dynamic_cast<Vehicle*>(a))
		return "a lift or vehicle";
	float edible = edibleScent(a);
	if (edible < 0)
		return "something poisonous";
	if (edible > 0)
		return "some food";
	// the game's own word for its kind ("a toy"), as creatures know it
	if (a->category >= 0) {
		std::string noun = KitCategoryNoun(a->category);
		if (noun.rfind("kind ", 0) != 0) {
			for (char& ch : noun)
				ch = (char)tolower((unsigned char)ch);
			// the words that make no sense with "a" before them ("dropping
			// a nature", as a player saw; 2026-11-22)
			static const std::map<std::string, const char*> phrases = {
				{"me", "themselves"},
				{"hand", "the hand"},
				{"nature", "something growing wild"},
				{"food", "some food"},
				{"drink", "something to drink"},
				{"dispensor", "a dispenser"},
				{"implement", "a tool"},
				{"detritus", "some litter"},
				{"medicine", "some medicine"},
				{"weather", "the weather"},
				{"badplant", "a harmful plant"},
				{"badbug", "a harmful bug"},
				{"badcritter", "a harmful critter"},
				{"shee", "the Shee statue"}, // (its word: Language::SHEE_KIND)
				{"mover", "a vehicle"},
				{"mediabox", "a media box"},
				{"leftright", "a sign"},
			};
			if (auto it = phrases.find(noun); it != phrases.end())
				return it->second;
			return fmt::format("{} {}", std::string("aeiou").find(noun[0]) != std::string::npos ? "an" : "a", noun);
		}
	}
	return "something";
}

std::string DescribeCreatureActivity(Agent* self) {
	auto* ca = dynamic_cast<CreatureAgent*>(self);
	Creature* cr = ca ? ca->getCreature() : nullptr;
	if (!cr)
		return {};
	if (!cr->isAlive())
		return "Dead";
	if (cr->isAsleep())
		return "Asleep";
	Agent* focus = cr->getAttentionFocus().get();
	if (focus == self || (focus && focus->isDying()))
		focus = nullptr;
	if (!focus)
		return "Not paying attention to anything";
	std::string s;
	if (cr->getDecisionId() == 7) // (drop: what it holds, whatever it is looking at)
		s = self->carrying ? fmt::format("putting down {}", describe(self->carrying.get())) : fmt::format("looking at {}", describe(focus));
	else if (cr->getDecisionId() == 0 && focus == (Agent*)world.hand()) // (not "resting the hand")
		s = "looking at the hand";
	else
		s = fmt::format("{} {}", actionWords(cr->getDecisionId()), describe(focus));
	// (its own name for this kind of thing, if it has one: Language.h,
	// names for particular things)
	if (auto* oc = dynamic_cast<oldCreature*>(cr)) {
		bool item = false;
		std::string calls = Language::callsThing(oc, focus, &item);
		if (item)
			s += fmt::format(" (they call it \"{}\")", calls);
	}
	if (!s.empty())
		s[0] = (char)toupper((unsigned char)s[0]);
	return s;
}

// the shorter way from x0 to x1 in the creature's metaroom, if it wraps
static MetaRoom* s_room = nullptr;
static float wrapDelta(float x0, float x1) {
	float d = x1 - x0;
	MetaRoom* m = s_room;
	if (m && m->wraparound()) {
		float w = (float)m->width();
		if (d > w / 2)
			d -= w;
		else if (d < -w / 2)
			d += w;
	}
	return d;
}


// ---- the eye ------------------------------------------------------------------

namespace {

struct EyeLook {
	int kind = 0; // 0 norn (round pupil), 1 grendel (slit), 2 ettin (coarse sight)
	float iris[3] = {60, 90, 200};
	float lid[3] = {205, 160, 110};
};

// The colours of the creature's own eyes, read from its head's picture
// (Caitlin, playtesting, 2026-12-12: "change the iris colour to the actual
// colour of the norn's eye"). Until then every norn's iris was one blue,
// tinted by its pigment genes, and every grendel's amber; but C2 draws no
// pigment on its creatures, so the eye in the world is whatever its breed's
// head picture has: green, blue, orange, a grendel's red. The head looking
// out (pose 8) is compared with the same pose with its eyes shut (+10):
// what differs is the eye. The pupils are the two largest dark patches
// there; the iris is the ring of pixels just round them that are neither
// dark nor white, and its colour the most common hue in that ring (each
// pixel counted by how vivid it is, the hues on either side half), so a
// stray bit of fur or the lid's edge does not tint it. The lids are the
// shut picture over the pupils. The pictures are those found for its
// breed, age and sex, as they are in the file; the colours read are then
// taken through the colour steps the head is drawn with (a newborn's
// brighter colours, the old's grey, wet, a lightning scorch, frost), so
// the eye has the head's look. Read from the head as drawn, those steps
// and the growth scaling changed which hue won: a newborn of the "mi"
// pack read green, not yellow; soaked, frozen, scorched or scaled heads
// of several breeds read the lid's or the fur's colour (2026-12-14). False
// when the head has no such pair of pictures, or neither dark pupils nor a
// colour particular to the eye in it.
// a colour's hue, 0 to 6 (red, yellow, green, cyan, blue, magenta)
static float hueOf(const Color& p) {
	int hi = std::max({p.r, p.g, p.b}), lo = std::min({p.r, p.g, p.b}), chroma = hi - lo;
	if (chroma == 0)
		return 0;
	if (hi == p.r)
		return std::fmod((float)(p.g - p.b) / chroma + 6.0f, 6.0f);
	if (hi == p.g)
		return (float)(p.b - p.r) / chroma + 2.0f;
	return (float)(p.r - p.g) / chroma + 4.0f;
}

// (asDrawn, for the developer aid OPENC2E_EYE_AUDIT: read from the head
// as drawn, as before 2026-12-14)
static bool readEyeColours(Agent* c, float iris[3], float lid[3], bool asDrawn) {
	auto* sc = dynamic_cast<SkeletalCreature*>(c);
	std::shared_ptr<creaturesImage> head = !sc ? nullptr : asDrawn ? sc->headSprite() : sc->headSourceSprite();
	if (!head || head->numframes() < 19)
		return false;
	const Image& open = head->getImageForFrame(8);
	const Image& shut = head->getImageForFrame(18);
	if (!open || !shut)
		return false;
	for (const Image* im : {&open, &shut})
		if (im->format != if_index8 && im->format != if_rgb555 && im->format != if_rgb565 && im->format != if_rgba32 && im->format != if_bgr24)
			return false;
	const int w = open.width, h = open.height, n = w * h;
	const int sw = shut.width, sh = shut.height;
	// (see-through: no alpha, or the 16-bit and palette pictures' black)
	auto solidIn = [](const Image& im, const Color& p) { return im.format == if_rgba32 ? p.a > 128 : (p.r | p.g | p.b) != 0; };
	std::vector<Color> o(n), shutPx(sw * sh);
	for (int i = 0; i < n; i++)
		o[i] = ImageUtils::GetPixelColor(open, i % w, i / w);
	for (int i = 0; i < sw * sh; i++)
		shutPx[i] = ImageUtils::GetPixelColor(shut, i % sw, i / sw);
	// the eyes-shut picture laid over the open one where they match best,
	// within three pixels: in many heads it is drawn a pixel or two off (a
	// newborn Horse's two rows), or is a size of its own, and laid square
	// the fur's outline all round the head differed and was read as eye (a
	// newborn Horse's green eyes read orange; a Bulbous grendel female's
	// red read her skin's green; six heads, among them the Bulbous and
	// Boney grendels' and the newborn Brown Mouse female's, not read at all)
	int offX = 0, offY = 0;
	{
		long long bestTot = -1, bestCnt = 1;
		auto tryOffset = [&](int dx, int dy) {
			long long tot = 0, cnt = 0;
			for (int y = 0; y < h; y++) {
				int syy = y + dy;
				if (syy < 0 || syy >= sh)
					continue;
				for (int x = 0; x < w; x++) {
					int sxx = x + dx;
					if (sxx < 0 || sxx >= sw)
						continue;
					const Color &a = o[y * w + x], &b = shutPx[syy * sw + sxx];
					if (!solidIn(open, a) || !solidIn(shut, b))
						continue;
					tot += std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
					cnt++;
				}
			}
			// (most of the head overlapping; square first, kept unless
			// another lies strictly better)
			if (cnt * 10 >= (long long)n * 3 && (bestTot < 0 || tot * bestCnt < bestTot * cnt))
				bestTot = tot, bestCnt = cnt, offX = dx, offY = dy;
		};
		tryOffset(0, 0);
		for (int dy = -3; dy <= 3; dy++)
			for (int dx = -3; dx <= 3; dx++)
				if (dx || dy)
					tryOffset(dx, dy);
		if (bestTot < 0)
			return false;
	}
	std::vector<Color> s(n);
	std::vector<char> seen(n, 0), eye(n, 0), dark(n, 0), pupil(n, 0), under(n, 0);
	for (int i = 0; i < n; i++) {
		int sxx = i % w + offX, syy = i / w + offY;
		under[i] = sxx >= 0 && sxx < sw && syy >= 0 && syy < sh; // (the shut picture covers it)
		s[i] = under[i] ? shutPx[syy * sw + sxx] : Color{0, 0, 0, 0};
		eye[i] = solidIn(open, o[i]) && under[i] && std::abs(o[i].r - s[i].r) + std::abs(o[i].g - s[i].g) + std::abs(o[i].b - s[i].b) > 60;
		dark[i] = eye[i] && std::max({o[i].r, o[i].g, o[i].b}) < 70;
	}
	// the pupils: the two largest dark patches (each at least a third the
	// size of the largest), not the dark specks of fur drawn a little
	// differently in the two pictures
	std::vector<std::vector<int>> patches;
	for (int i = 0; i < n; i++) {
		if (!dark[i] || seen[i])
			continue;
		std::vector<int> patch, todo{i};
		seen[i] = 1;
		while (!todo.empty()) {
			int j = todo.back();
			todo.pop_back();
			patch.push_back(j);
			int x = j % w, y = j / w;
			for (auto [nx, ny] : {std::pair{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}})
				if (nx >= 0 && nx < w && ny >= 0 && ny < h && dark[ny * w + nx] && !seen[ny * w + nx])
					seen[ny * w + nx] = 1, todo.push_back(ny * w + nx);
		}
		patches.push_back(std::move(patch));
	}
	std::sort(patches.begin(), patches.end(), [](auto& a, auto& b) { return a.size() > b.size(); });
	// none: the colour most particular to the eye anywhere in it, if one
	// is (the Grouchy grendel's red slits: read only now and then from a
	// picture scaled for its age, its kind's amber guess otherwise)
	const bool noPupils = patches.empty() || patches[0].size() < 4;
	float lidSum[3] = {0, 0, 0};
	int lidN = 0;
	for (size_t k = 0; !noPupils && k < patches.size() && k < 2; k++) {
		if (patches[k].size() < std::max<size_t>(4, patches[0].size() / 3))
			break;
		for (int j : patches[k]) {
			pupil[j] = 1;
			if ((s[j].r | s[j].g | s[j].b) != 0)
				lidSum[0] += s[j].r, lidSum[1] += s[j].g, lidSum[2] += s[j].b, lidN++;
		}
	}
	// the ring: within two pixels of a pupil, neither dark nor white; its
	// pixels by hue, in twelve bins, weighted by how vivid each is
	float weight[12] = {}, sum[12][3] = {};
	int count[12] = {};
	bool any = false;
	for (int i = 0; i < n; i++) {
		if (!eye[i] || pupil[i] || dark[i])
			continue;
		const Color& p = o[i];
		int hi = std::max({p.r, p.g, p.b}), lo = std::min({p.r, p.g, p.b}), chroma = hi - lo;
		if (lo > 150 && chroma < 80)
			continue; // the white of the eye
		bool nearPupil = noPupils;
		int x = i % w, y = i / w;
		for (int dy = -2; dy <= 2 && !nearPupil; dy++)
			for (int dx = -2; dx <= 2 && !nearPupil; dx++)
				nearPupil = x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h && pupil[(y + dy) * w + x + dx];
		if (!nearPupil)
			continue;
		int bin = std::clamp((int)(hueOf(p) * 2.0f), 0, 11);
		float wt = chroma + 1.0f;
		weight[bin] += wt;
		count[bin]++;
		sum[bin][0] += p.r * wt, sum[bin][1] += p.g * wt, sum[bin][2] += p.b * wt;
		any = true;
	}
	if (!any)
		return false;
	// the rest of the head's hues, likewise (neither dark nor white): a hue
	// counts in the ring for how much of it is there and how particular it
	// is to the eye. Where the iris is only a thin rim, the lid's and the
	// fur's colours round the pupil outweighed it: a Bruin's blue eyes read
	// orange (a playtester's report, 2026-12-13)
	float elsewhere[12] = {};
	for (int i = 0; i < n; i++) {
		if (eye[i])
			continue;
		const Color& p = o[i];
		bool solid = open.format == if_rgba32 ? p.a > 128 : (p.r | p.g | p.b) != 0;
		int hi = std::max({p.r, p.g, p.b}), lo = std::min({p.r, p.g, p.b}), chroma = hi - lo;
		if (!solid || hi < 70 || (lo > 150 && chroma < 80))
			continue;
		elsewhere[std::clamp((int)(hueOf(p) * 2.0f), 0, 11)] += chroma + 1.0f;
	}
	int best = 0;
	float bestScore = -1, bestShare = 0;
	for (int b = 0; b < 12; b++) {
		float ring = weight[b] + 0.5f * (weight[(b + 11) % 12] + weight[(b + 1) % 12]);
		float rest = elsewhere[b] + 0.5f * (elsewhere[(b + 11) % 12] + elsewhere[(b + 1) % 12]);
		if (float score = ring > 0 ? ring * ring / (ring + rest) : 0; score > bestScore)
			bestScore = score, best = b, bestShare = ring > 0 ? ring / (ring + rest) : 0;
	}
	if (noPupils && bestShare < 0.6f)
		return false; // (most of it the head's colours: no eye to be read)
	// (nor from a few pixels: the Boney grendel's small white eyes, once
	// laid over their shut picture, gave four of skin, a peach)
	if (noPupils && count[(best + 11) % 12] + count[best] + count[(best + 1) % 12] < 8)
		return false;
	float total = 0, col[3] = {0, 0, 0};
	for (int b : {(best + 11) % 12, best, (best + 1) % 12}) {
		total += weight[b];
		for (int k = 0; k < 3; k++)
			col[k] += sum[b][k];
	}
	// (coloured as the head is drawn, above)
	auto drawn = [&](float r, float g, float b, float out[3]) {
		auto byte = [](float v) { return (uint8_t)std::clamp(v, 0.0f, 255.0f); };
		Color d = Color{byte(r), byte(g), byte(b), 255};
		if (!asDrawn)
			d = sc->headDrawnColour(d);
		out[0] = d.r, out[1] = d.g, out[2] = d.b;
	};
	// (a ring a few pixels wide is drawn shaded; the eye here is all iris,
	// and drawn darker still at its rim: its colour lifted to be seen;
	// then coloured, so a scorched or soaked eye is darker, a newborn's
	// brighter)
	float most = std::max({col[0], col[1], col[2]}) / total;
	float lift = most > 0 && most < 210.0f ? 210.0f / most : 1.0f;
	drawn(col[0] / total * lift, col[1] / total * lift, col[2] / total * lift, iris);
	if (lidN > 0)
		drawn(lidSum[0] / lidN, lidSum[1] / lidN, lidSum[2] / lidN, lid);
	return true;
}

// heads of the game's breeds and of breed packs whose eyes the reading
// cannot tell, by the colour sampled from each picture (2026-12-15), used
// while the head found is that picture (its name and size)
struct KnownEye {
	const char* head;
	int w, h;
	uint8_t r, g, b; // (as found; a dark iris brought up to 150 to be seen, a ring to 210 as a read one is)
};
static const KnownEye knownEyes[] = {
	// a dark brown iris with only a line of the white's shading round it,
	// which was read (lavender, or a pale blue), or the fur (a tan): the
	// Brown Mouse males' and the White Haired Pixie females'
	{"a00a", 64, 32, 150, 64, 34},
	{"a01a", 80, 41, 150, 61, 33},
	{"a03a", 92, 58, 150, 64, 49},
	{"a05a", 92, 52, 150, 64, 49},
	{"a40b", 48, 34, 150, 94, 51},
	{"a41b", 52, 40, 150, 98, 55},
	{"a43b", 64, 48, 150, 105, 55},
	{"a45b", 64, 48, 150, 107, 56},
	// the Worker ettin male's maroon (read, its rim's salmon)
	{"a20a", 48, 44, 150, 11, 5},
	// the Midsummer females' olive, under a heavy lid whose orange fur was
	// read instead (their males' is read: much the same gold)
	{"a40mi", 88, 44, 210, 179, 56},
	{"a41mi", 92, 48, 210, 174, 44},
	{"a43mi", 108, 52, 210, 173, 38},
	{"a45mi", 108, 52, 210, 179, 51},
};

static const KnownEye* knownEyeOf(const std::shared_ptr<creaturesImage>& head) {
	if (!head || head->numframes() < 9)
		return nullptr;
	std::string name = head->getName();
	std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
	const Image& open = head->getImageForFrame(8);
	for (const KnownEye& k : knownEyes)
		if (name == k.head && open.width == k.w && open.height == k.h)
			return &k;
	return nullptr;
}

// the eye's colours (readEyeColours); for a head above, its colour,
// coloured as the head is drawn; or for a head of Zeetures's own that says
// what its eyes were painted (MadeArt::eyeColour: the female ettin's
// glossy red, which has no dark pupil to read round; read, it gave the
// lid's tan), that colour, lifted and coloured as a read one is
static bool eyeColoursOf(Agent* c, float iris[3], float lid[3], bool asDrawn = false) {
	const bool read = readEyeColours(c, iris, lid, asDrawn);
	auto* sc = dynamic_cast<SkeletalCreature*>(c);
	if (asDrawn || !sc)
		return read;
	if (const KnownEye* k = knownEyeOf(sc->headSourceSprite())) {
		Color d = sc->headDrawnColour(Color{k->r, k->g, k->b, 255});
		iris[0] = d.r, iris[1] = d.g, iris[2] = d.b;
		// (a dark iris no lighter for it: the newborn's brighter colours
		// made a Brown Mouse's brown a bright red, a Worker's maroon a
		// scarlet, where their heads are drawn a dark red-brown)
		const float own = std::max({k->r, k->g, k->b}), now = std::max({iris[0], iris[1], iris[2]});
		if (own <= 150 && now > own)
			for (int i = 0; i < 3; i++)
				iris[i] *= own / now;
		return true;
	}
	uint8_t painted[3];
	if (!sc->headSourceSprite() || !MadeArt::eyeColour(sc->headSourceSprite()->getName(), painted))
		return read;
	float most = std::max({painted[0], painted[1], painted[2]});
	float lift = most > 0 && most < 210.0f ? 210.0f / most : 1.0f;
	auto byte = [](float v) { return (uint8_t)std::clamp(v, 0.0f, 255.0f); };
	Color d = sc->headDrawnColour(Color{byte(painted[0] * lift), byte(painted[1] * lift), byte(painted[2] * lift), 255});
	iris[0] = d.r, iris[1] = d.g, iris[2] = d.b;
	return true;
}

// the creature's pigment genes (C2: red, green and blue pigment amounts,
// 128 neutral), as a factor on each of red, green and blue (1: none, or
// neutral)
static void pigmentOf(Creature* cr, float f[3]) {
	f[0] = f[1] = f[2] = 1.0f;
	if (!cr || !cr->getGenome())
		return;
	float pig[3] = {0, 0, 0};
	int n[3] = {0, 0, 0};
	for (auto& g : cr->getGenome()->genes)
		if (auto* p = dynamic_cast<creaturePigmentGene*>(g.get()); p && p->color < 3) {
			pig[p->color] += p->amount;
			n[p->color]++;
		}
	for (int i = 0; i < 3; i++)
		if (n[i])
			f[i] = std::clamp((pig[i] / n[i]) / 128.0f, 0.4f, 1.8f);
}

// the creature's eye: its kind's look, in its own eyes' colours (above),
// shifted a little by its pigment genes, so creatures of one breed differ
// here as their genes do (Caitlin, playtesting, 2026-12-13: eye colours
// varying from each breed's own; owner: "7: a"; the Creature's View only,
// as C2 draws no pigment in the world: the shift is half the genes' and
// keeps the colour's lightness); for a head they cannot be read from, a
// guess: its kind's, tinted by its pigment genes in full
EyeLook lookOf(Agent* c, Creature* cr) {
	EyeLook l;
	float pf[3];
	pigmentOf(cr, pf);
	int genus = c ? c->genus : 1;
	if (genus == 2) {
		l.kind = 1;
		l.iris[0] = 200, l.iris[1] = 160, l.iris[2] = 40; // amber
		l.lid[0] = 90, l.lid[1] = 115, l.lid[2] = 70;
	} else if (genus == 3) {
		l.kind = 2;
		l.iris[0] = 150, l.iris[1] = 40, l.iris[2] = 35; // deep red
		l.lid[0] = 135, l.lid[1] = 115, l.lid[2] = 105;
	}
	// (developer aid, for pictures: OPENC2E_EYE_GUESS=1 shows the guess)
	static const bool guessOnly = devenv("OPENC2E_EYE_GUESS") != nullptr;
	if (!guessOnly && eyeColoursOf(c, l.iris, l.lid)) {
		// (developer aid: with OPENC2E_OPEN_EYE_VIEW, what was read, and from which picture)
		if (devenv("OPENC2E_OPEN_EYE_VIEW"))
			if (auto* sc = dynamic_cast<SkeletalCreature*>(c); sc && sc->headSprite())
				fmt::print("* Eye view: {} head {} iris {:.0f},{:.0f},{:.0f} lid {:.0f},{:.0f},{:.0f} pigment x{:.2f},{:.2f},{:.2f}\n", world.history->findMoniker(AgentRef(c)),
					sc->headSprite()->getName(), l.iris[0], l.iris[1], l.iris[2], l.lid[0], l.lid[1], l.lid[2], pf[0], pf[1], pf[2]);
		const float before = l.iris[0] + l.iris[1] + l.iris[2];
		float shifted[3], after = 0;
		for (int i = 0; i < 3; i++)
			after += shifted[i] = l.iris[i] * (1.0f + (pf[i] - 1.0f) * 0.5f);
		for (int i = 0; i < 3; i++)
			l.iris[i] = std::clamp(after > 0 ? shifted[i] * before / after : l.iris[i], 0.0f, 255.0f);
		return l;
	}
	if (devenv("OPENC2E_OPEN_EYE_VIEW"))
		if (auto* sc = dynamic_cast<SkeletalCreature*>(c); sc && sc->headSprite())
			fmt::print("* Eye view: {} head {} ({} pictures, {}x{} format {}): its eyes could not be read, a guess\n", world.history->findMoniker(AgentRef(c)), sc->headSprite()->getName(),
				sc->headSprite()->numframes(), sc->headSprite()->getImageForFrame(8).width, sc->headSprite()->getImageForFrame(8).height, (int)sc->headSprite()->getImageForFrame(8).format);
	for (int i = 0; i < 3; i++)
		l.iris[i] = std::clamp(l.iris[i] * pf[i], 0.0f, 255.0f);
	return l;
}

struct EyeState {
	AgentRef who;
	bool lookRead = false;
	const creaturesImage* head = nullptr; // the head picture its look was read from
	EyeLook look;
	float pupil = 0.5f; // 0 narrow .. 1 wide, eased
	float open = 1.0f; // lids: 1 wide open .. 0 shut, eased
	unsigned int nextBlink = 0, blinkUntil = 0;
	Texture tex;
	Image img;
};
EyeState s_eye;

float noise2(int x, int y) {
	unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}

} // namespace

// The view, then the eye over it: whatever is not the pupil is iris,
// white of the eye or lid. Built as a picture each frame (the eye moves).
static void drawThroughEye(ImTextureID view, ImVec2 o, ImVec2 size, Agent* c, Creature* cr) {
	EyeState& e = s_eye;
	if (e.who != world.selectedcreature) {
		e.who = world.selectedcreature;
		e.lookRead = false; // (read just below)
		e.pupil = 0.5f;
		e.open = 1.0f;
	}
	// its look: read when it is chosen, and again when its head is drawn
	// anew (grown up, wet, scorched...)
	auto* skel = dynamic_cast<SkeletalCreature*>(c);
	const creaturesImage* head = skel ? skel->headSprite().get() : nullptr;
	if (!e.lookRead || head != e.head) {
		e.head = head;
		e.lookRead = true;
		e.look = lookOf(c, cr);
	}

	auto* oc = dynamic_cast<oldCreature*>(cr);
	auto drive = [&](int i) { return oc ? oc->getDrive(i) / 255.0f : 0.0f; };
	bool asleep = cr && cr->isAsleep();
	bool dead = cr && !cr->isAlive();
	float cx = c->x + c->getWidth() / 2.0f, cy = c->y + c->getHeight() / 2.0f;
	auto room = world.map ? world.map->roomAt(cx, cy) : nullptr;
	auto headRoom = world.map ? world.map->roomAt(cx, c->y + c->getHeight() * 0.2f) : nullptr;
	bool underwater = headRoom && headRoom->type == 2;
	float light = room ? std::clamp(room->lite / 255.0f, 0.0f, 1.0f) : 0.5f;
	float fear = drive(9), sleepy = std::max(drive(5), drive(6)), hurt = std::max(drive(0), drive(13));
	unsigned int now = world.tickcount;

	// the pupil: narrow in bright light, wide in the dark and with fear
	float wantPupil = std::clamp(1.0f - 0.8f * light + 0.5f * fear, 0.15f, 1.0f);
	e.pupil += (wantPupil - e.pupil) * 0.08f;
	// the lids: a blink every few seconds, drooping as it grows sleepy,
	// shut in sleep (and in death)
	// (Preferences: blinks can be left out, or the lids kept open; a
	// player, 2026-11-23: "as a player it's pretty distracting sometimes")
	int blinks = EyeViewBlinking();
	if (now >= e.nextBlink) {
		e.blinkUntil = blinks == 0 ? now + 2 : 0;
		e.nextBlink = now + 30 + (unsigned int)(noise2((int)now, 7) * 50);
	}
	float wantOpen = asleep || dead ? 0.0f : now < e.blinkUntil ? 0.05f : 1.0f - 0.5f * std::clamp((sleepy - 0.5f) / 0.5f, 0.0f, 1.0f);
	if (blinks == 2)
		wantOpen = 1.0f;
	e.open += (wantOpen - e.open) * (now < e.blinkUntil ? 0.7f : 0.25f);

	ImDrawList* dl = ImGui::GetWindowDrawList();
	ImVec2 o1(o.x + size.x, o.y + size.y);
	dl->PushClipRect(o, o1, true);
	// what it sees: rippling under water, doubled when hurt
	if (underwater) {
		const int strips = 30;
		float t = now * 0.25f;
		for (int i = 0; i < strips; i++) {
			float v0 = (float)i / strips, v1 = (float)(i + 1) / strips;
			float dx = 4.0f * std::sin(t + i * 0.6f);
			dl->AddImage(view, ImVec2(o.x + dx, o.y + v0 * size.y), ImVec2(o1.x + dx, o.y + v1 * size.y), ImVec2(0, v0), ImVec2(1, v1));
		}
		dl->AddRectFilled(o, o1, IM_COL32(20, 90, 110, 70));
	} else
		dl->AddImage(view, o, o1);
	if (hurt > 0.4f) {
		float k = std::clamp((hurt - 0.4f) / 0.6f, 0.0f, 1.0f);
		int off = 1 + (int)(4 * k);
		dl->AddImage(view, ImVec2(o.x + off, o.y), ImVec2(o1.x + off, o1.y), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, (int)(90 * k)));
		dl->AddImage(view, ImVec2(o.x - off, o.y + 1), ImVec2(o1.x - off, o1.y + 1), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, (int)(70 * k)));
		dl->AddRectFilled(o, o1, IM_COL32(170, 20, 10, (int)(80 * k)));
	}

	// the eye, as a picture
	// drawn at the size it is shown, so the checkered screen stays one
	// pixel each way at any size (owner, 2026-11-23: stretched, it clumped);
	// its shapes scale with it (sc)
	const int W = std::max(1, (int)std::lround(size.x)), H = std::max(1, (int)std::lround(size.y));
	const float sc = W / (float)VIEW_W;
	if (!e.img.data || e.img.width != W || e.img.height != H) {
		e.tex = Texture();
		e.img.width = W;
		e.img.height = H;
		e.img.format = if_rgba32;
		e.img.data = shared_array<uint8_t>(size_t(W) * H * 4);
	}
	const EyeLook& L = e.look;
	const float mx = W / 2.0f, my = H / 2.0f;
	// (owner, 2026-11-18: less eye, more view: the opening reaches past
	// the view's sides so the lids only take its corners, the pupil is
	// large, and the white, the iris and the lids' inner edge are a
	// checkered screen the world shows through, in C2's way)
	const float irisR = H * 0.55f;
	const float pupilR = irisR * (0.72f + 0.25f * e.pupil); // round pupils (at their smallest still most of the iris)
	const float slitW = irisR * (0.30f + 0.65f * e.pupil); // a grendel's slit, half width at its middle
	const float eyeW = W * 0.68f, eyeH = H * 0.82f * e.open;
	uint8_t* px = e.img.data.data();
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			float dx = x + 0.5f - mx, dy = y + 0.5f - my;
			float r = std::sqrt(dx * dx + dy * dy);
			float R = 0, G = 0, B = 0, A = 0;
			// the lids: an almond opening, shut as open falls to 0
			float across = std::clamp(dx / eyeW, -1.0f, 1.0f);
			float half = eyeH * std::sqrt(std::max(0.0f, 1.0f - across * across));
			float lidEdge = std::fabs(dy) - half;
			bool checker = ((x + y) & 1) == 0; // every other pixel, as C2 drew see-through
			if (lidEdge > 0 || std::fabs(dx) >= eyeW) {
				float shade = std::clamp(1.0f - lidEdge / (120.0f * sc), 0.55f, 1.0f) * (0.92f + 0.08f * noise2((int)(x / (2 * sc)), (int)(y / (2 * sc))));
				if (lidEdge < 4 * sc && std::fabs(dx) < eyeW)
					shade *= 0.35f; // the lash line
				R = L.lid[0] * shade, G = L.lid[1] * shade, B = L.lid[2] * shade, A = 255;
				// the lids' inner edge: checkered, solid further out (and
				// solid when shut, so sleep is dark)
				if (e.open > 0.2f && lidEdge >= 4 * sc && lidEdge < 40 * sc && checker)
					A = 0;
			} else {
				bool inPupil;
				if (L.kind == 1) {
					float t = std::clamp(dy / irisR, -1.0f, 1.0f);
					inPupil = std::fabs(dx) < slitW * std::sqrt(std::max(0.0f, 1.0f - t * t)) && r < irisR;
				} else
					inPupil = r < pupilR;
				if (inPupil) {
					A = 0;
					// an ettin's coarse sight: a dotted fringe at the pupil's
					// edge, its middle clear (owner, 2026-11-18: still see
					// clearly what it is focused on)
					if (L.kind == 2) {
						float rim = r / pupilR;
						if (rim > 0.78f && ((x / 2 + y / 2) & 1) == 0 && noise2(x / 2, y / 2) < (rim - 0.78f) * 3.0f)
							R = L.iris[0] * 0.5f, G = L.iris[1] * 0.5f, B = L.iris[2] * 0.5f, A = 200;
					}
				} else if (r < irisR) {
					// the iris: fibres round the pupil, darker at its rim
					float ang = std::atan2(dy, dx);
					float fib = 0.75f + 0.25f * std::sin(ang * 46.0f + noise2((int)(ang * 30), 3) * 6.0f);
					float rim = std::clamp((r - irisR * 0.85f) / (irisR * 0.15f), 0.0f, 1.0f);
					float k = fib * (1.0f - 0.55f * rim);
					R = L.iris[0] * k, G = L.iris[1] * k, B = L.iris[2] * k, A = 255;
					// a screen over the iris: half clear, solid at its dark rim
					if (rim < 0.6f && checker)
						A = 0;
				} else {
					// the white, shaded toward the lids: half see-through
					float s = std::clamp(1.0f - (std::fabs(dy) / std::max(1.0f, half)) * 0.25f - (std::fabs(dx) / eyeW) * 0.2f, 0.6f, 1.0f);
					R = 245 * s, G = 238 * s, B = 230 * s, A = checker ? 0 : 255;
				}
			}
			// a glint, up and to the left of the pupil
			float gx = dx + irisR * 0.45f, gy = dy + irisR * 0.45f;
			float glint = std::exp(-(gx * gx + gy * gy) / (120.0f * sc * sc));
			if (lidEdge <= 0 && glint > 0.02f) {
				R = R + (255 - R) * glint, G = G + (255 - G) * glint, B = B + (255 - B) * glint;
				A = std::max(A, 255.0f * glint * 0.8f);
			}
			uint8_t* q = px + (size_t(y) * W + x) * 4;
			q[0] = (uint8_t)R, q[1] = (uint8_t)G, q[2] = (uint8_t)B, q[3] = (uint8_t)A;
		}
	if (!e.tex)
		e.tex = get_backend()->createTexture(W, H);
	get_backend()->updateTexture(e.tex, Rect2i{0, 0, W, H}, e.img);
	dl->AddImage(e.tex.as<ImTextureID>(), o, o1);
	dl->PopClipRect();
}

// developer aid: OPENC2E_EYE_AUDIT=folder, once the world has run a
// little (OPENC2E_EYE_AUDIT_TICK, 40 ticks), writes for every creature its
// head looking out (frame 8) as found and as drawn, and with its eyes shut
// as found (PPM), and a line in eyes.txt: the iris and lid read from the
// head as drawn (before 2026-12-14) and as now
static void eyeAudit() {
	static bool done = false;
	const char* dir = devenv("OPENC2E_EYE_AUDIT");
	static const unsigned int at = devenv("OPENC2E_EYE_AUDIT_TICK") ? (unsigned int)atoi(devenv("OPENC2E_EYE_AUDIT_TICK")) : 40;
	if (done || !dir || world.tickcount < at)
		return;
	done = true;
	std::filesystem::create_directories(dir);
	FILE* out = fopen((std::filesystem::path(dir) / "eyes.txt").string().c_str(), "w");
	if (!out)
		return;
	auto ppm = [&](const Image& im, const std::string& name) {
		FILE* f = fopen((std::filesystem::path(dir) / name).string().c_str(), "wb");
		if (!f)
			return;
		fprintf(f, "P6\n%d %d\n255\n", im.width, im.height);
		for (int y = 0; y < im.height; y++)
			for (int x = 0; x < im.width; x++) {
				Color p = ImageUtils::GetPixelColor(im, x, y);
				bool solid = im.format == if_rgba32 ? p.a > 128 : (p.r | p.g | p.b) != 0;
				unsigned char rgb[3] = {solid ? p.r : (uint8_t)255, solid ? p.g : (uint8_t)0, solid ? p.b : (uint8_t)255};
				fwrite(rgb, 1, 3, f);
			}
		fclose(f);
	};
	int n = 0;
	for (auto& a : world.agents) {
		auto* sc = a && !a->isDying() ? dynamic_cast<SkeletalCreature*>(a.get()) : nullptr;
		Creature* cr = sc ? sc->getCreature() : nullptr;
		if (!sc || !cr || !sc->headSprite() || sc->headSprite()->numframes() < 9)
			continue;
		n++;
		float wasIris[3] = {0, 0, 0}, wasLid[3] = {0, 0, 0}, nowIris[3] = {0, 0, 0}, nowLid[3] = {0, 0, 0};
		bool was = eyeColoursOf(a.get(), wasIris, wasLid, true);
		bool now = eyeColoursOf(a.get(), nowIris, nowLid);
		float pf[3];
		pigmentOf(cr, pf);
		std::string key = fmt::format("{:03d}", n);
		ppm(sc->headSourceSprite()->getImageForFrame(8), key + "-found.ppm");
		if (sc->headSourceSprite()->numframes() > 18)
			ppm(sc->headSourceSprite()->getImageForFrame(18), key + "-found-shut.ppm");
		ppm(sc->headSprite()->getImageForFrame(8), key + "-drawn.ppm");
		fmt::print(out, "{} {} genus {} stage {} head {} ({}x{} as found, {}x{} drawn) was {} {:.0f},{:.0f},{:.0f} now {} {:.0f},{:.0f},{:.0f} pigment x{:.2f},{:.2f},{:.2f}\n",
			key, world.history->findMoniker(AgentRef(a)), (int)a->genus, (int)cr->getStage(), sc->headSprite()->getName(),
			sc->headSourceSprite()->getImageForFrame(8).width, sc->headSourceSprite()->getImageForFrame(8).height,
			sc->headSprite()->getImageForFrame(8).width, sc->headSprite()->getImageForFrame(8).height,
			was ? "read" : "guess", wasIris[0], wasIris[1], wasIris[2], now ? "read" : "guess", nowIris[0], nowIris[1], nowIris[2], pf[0], pf[1], pf[2]);
	}
	fclose(out);
	fmt::print("* Eye audit: {} creatures, in {}\n", n, dir);
}

void DrawEyeView() {
	eyeAudit();
	// developer aid: OPENC2E_OPEN_EYE_VIEW=1 selects the first norn and
	// opens this view (for headless snapshots); =2 a grendel, =3 an ettin
	static bool test_opened = false;
	if (!test_opened && devenv("OPENC2E_OPEN_EYE_VIEW")) {
		int want = std::clamp(atoi(devenv("OPENC2E_OPEN_EYE_VIEW")), 1, 3);
		for (auto& a : world.agents) {
			if (a && dynamic_cast<CreatureAgent*>(a.get()) && a->genus == want) {
				world.selectedcreature = a;
				s_eye_view_open = test_opened = true;
				break;
			}
		}
	}
	if (!s_eye_view_open)
		return;
	if (!world.selectedcreature) {
		s_eye_view_open = false;
		return;
	}
	if (!s_camera)
		s_camera = std::make_unique<EyeViewCamera>();
	if (!s_target)
		s_target = get_backend()->newRenderTarget(VIEW_W, VIEW_H);

	Agent* c = world.selectedcreature.get();
	Creature* cr = nullptr;
	if (auto* ca = dynamic_cast<CreatureAgent*>(c))
		cr = ca->getCreature();
	Agent* focus = cr ? cr->getAttentionFocus().get() : nullptr;
	if (focus == c || (focus && focus->isDying()))
		focus = nullptr;
	int decision = cr ? cr->getDecisionId() : -1;

	// where to look
	float crx = c->x + c->getWidth() / 2.0f, cry = c->y + c->getHeight() / 2.0f;
	s_room = world.map->metaRoomAt((unsigned int)std::max(0.0f, crx), (unsigned int)std::max(0.0f, cry));
	float tx = crx, ty = cry;
	if (focus) {
		// what it looks at, centred (owner, 2026-11-18: no brackets)
		tx = crx + wrapDelta(crx, focus->x + focus->getWidth() / 2.0f);
		ty = focus->y + focus->getHeight() / 2.0f;
		// the Shee statue's face, not its middle (Caitlin, 2026-12-14): its
		// body (2 19 8, additions/throne-statue.cos) reaches from its head,
		// eyes 18 px down, to the throne's foot
		if (focus->family == 2 && focus->genus == 19 && focus->species == 8)
			ty = focus->y + 18.0f;
	}
	// glide there (jump when a new creature is chosen or the target is far)
	float gdx = wrapDelta(s_cx, tx), gdy = ty - s_cy;
	if (s_followed != world.selectedcreature || std::fabs(gdx) > 2000 || std::fabs(gdy) > 2000) {
		s_followed = world.selectedcreature;
		s_cx = tx;
		s_cy = ty;
	} else {
		s_cx += gdx * 0.18f;
		s_cy += gdy * 0.18f;
	}
	s_camera->moveToGlobal((int)std::lround(s_cx) - VIEW_W / 2, (int)std::lround(s_cy) - VIEW_H / 2, jump);
	// (without the creature itself: the view is, roughly, what it sees, and
	// it does not see itself; owner, 2026-11-13; unless Preferences show it,
	// or its bubbles)
	world.drawWorld(s_camera.get(), s_target.get(), false, nullptr, false, EyeViewShows(EYE_SHOW_SELF) ? nullptr : c, EyeViewShows(EYE_SHOW_BUBBLES) ? nullptr : c);

	// any size, dragged by its corner, keeping the picture's shape (a
	// player, 2026-11-23: "a click-n-draggable size changer"); remembered
	// ("eye-view-width" in settings.txt)
	const float padW = 16, padH = 62;
	static float savedW = -1;
	if (savedW < 0) {
		savedW = (float)atoi(readPlayerSetting("eye-view-width").c_str());
		if (savedW < 120)
			savedW = VIEW_W;
		ImGui::SetNextWindowSize(ImVec2(savedW + padW, savedW * 3 / 4 + padH));
	}
	if (s_eye_view_resize > 0) {
		ImGui::SetNextWindowSize(ImVec2(s_eye_view_resize + padW, s_eye_view_resize * 3 / 4 + padH));
		s_eye_view_resize = 0;
	}
	ImGui::SetNextWindowSizeConstraints(ImVec2(120 + padW, 90 + padH), ImVec2(960 + padW, 720 + padH), [](ImGuiSizeCallbackData* d) {
		float w = std::clamp(d->DesiredSize.x - 16, 120.0f, 960.0f);
		d->DesiredSize = ImVec2(w + 16, std::round(w * 3 / 4) + 62);
	});
	// the title can carry the creature's name, so the window is known by
	// "###Creature's View"; where it was under its old name is kept
	static bool moved_settings = false;
	if (!moved_settings) {
		moved_settings = true;
		if (!ImGui::FindWindowSettingsByID(ImHashStr("###Creature's View")))
			if (ImGuiWindowSettings* old = ImGui::FindWindowSettingsByID(ImHashStr("Creature's View"))) {
				ImGuiWindowSettings was = *old;
				ImGuiWindowSettings* now = ImGui::CreateNewWindowSettings("###Creature's View"); // (may move the old one)
				now->Pos = was.Pos;
				now->Size = was.Size;
				now->ViewportPos = was.ViewportPos;
				now->ViewportId = was.ViewportId;
				now->DockId = was.DockId;
				now->ClassId = was.ClassId;
				now->DockOrder = was.DockOrder;
				now->Collapsed = was.Collapsed;
			}
	}
	// the name, if asked for: when "Creature's View: " and the name do not
	// both fit in the title bar, the name alone (owner, 2026-11-25)
	std::string title = "Creature's View###Creature's View";
	if (EyeViewShows(EYE_SHOW_NAME)) {
		std::string name = KitCreatureName(c);
		std::string full = fmt::format("Creature's View: {}", name);
		const ImGuiStyle& st = ImGui::GetStyle();
		ImGuiWindow* was = ImGui::FindWindowByName("###Creature's View");
		float room = (was ? was->Size.x : savedW + padW) - 2 * (ImGui::GetFontSize() + st.FramePadding.x) - 2 * st.FramePadding.x - st.ItemInnerSpacing.x;
		title = (ImGui::CalcTextSize(full.c_str()).x <= room ? full : name) + "###Creature's View";
	}
	if (ImGui::Begin(title.c_str(), &s_eye_view_open, ImGuiWindowFlags_NoScrollbar)) {
		void* tex = s_target->getNativeTexture();
		float w = std::floor(std::max(120.0f, ImGui::GetContentRegionAvail().x)); // (whole pixels: the screen is one pixel)
		ImVec2 size(w, std::round(w * 3 / 4));
		if (tex) {
			ImVec2 o = ImGui::GetCursorScreenPos();
			o = ImVec2(std::floor(o.x), std::floor(o.y));
			ImGui::Dummy(size);
			drawThroughEye((ImTextureID)(uintptr_t)tex, o, size, c, cr);
		}
		if (std::fabs(w - savedW) >= 1 && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			savedW = w;
			writePlayerSetting("eye-view-width", std::to_string((int)w));
		}
		if (cr && cr->isAsleep())
			ImGui::TextUnformatted("Asleep");
		else if (focus)
			ImGui::TextWrapped("%s %s", actionWords(decision), describe(focus).c_str());
		else
			ImGui::TextUnformatted("Not paying attention to anything");
	}
	ImGui::End();
}

} // namespace Openc2eImgui
