#include "BirthPortrait.h"
#include "creatures/TestCreatures.h"
#include "common/devenv.h"

#include "Camera.h"
#include "Engine.h"
#include "World.h"
#include "common/backend/Backend.h"
#include "creatures/Creature.h"
#include "creatures/CreatureAgent.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/Temperament.h"
#include "creatures/oldCreature.h"
#include "historyManager.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fmt/format.h>
#include <functional>
#include <vector>

namespace fs = std::filesystem;

namespace BirthPortrait {

namespace {

constexpr int OUT_W = 240, OUT_H = 180; // the album's photo size

class PortraitCamera : public Camera {
  public:
	unsigned int w = OUT_W, h = OUT_H;
	unsigned int getWidth() const override { return w; }
	unsigned int getHeight() const override { return h; }
};

// The poses: direction, then head, body, left thigh, shin, foot, right
// thigh, shin, foot, left upper arm, forearm, right upper arm, forearm, tail
// root, tail tip (angles 0-3; head 4: turned to you; body 2 upright, 3
// leaning back). Facing you, every part has one picture only, so the lively
// ones are side views with the face turned to you. Expressions: 0 neutral,
// 1 happy, 2 sad, 3 angry, 4 startled, 5 sleepy.
struct Pose {
	const char* name;
	std::string pose;
	unsigned int expression = 1;
	bool eyesClosed = false;
};
// Each picture shows the creature's strongest trait (owner, 2026-11-11),
// for each trait its high end and its low end (Temperament.h order). No
// arm is raised: with the face turned to you, a raised arm covers it.
const Pose traitPoses[NUM_TRAITS][2] = {
	{{"bold: chest out, tail high", "243222222000033", 1}, {"shy: turned away, peeking back", "342222222222200", 2}},
	{{"curious: looking up, reaching out, interested", "232222222221112", 1}, {"incurious: half asleep", "111111111111111", 5}},
	{{"energetic: in mid-stride, arms swinging", "242111111220013", 1}, {"placid: eyes closed, smiling", "111111111111111", 1, true}},
	{{"sociable: arms open, big smile", "242222222222211", 1}, {"aloof: nose in the air", "322222222111111", 0}},
	{{"quick to anger: an angry stare", "111111111111111", 3}, {"easygoing: relaxed smile", "242222222000011", 1}},
	{{"highly strung: startled, ready to bolt", "242111111111133", 4}, {"steady-nerved: a calm look", "111111111111111", 0}},
	{{"persistent: reaching on ahead", "222222222222211", 0}, {"flighty: about to dash off", "331111111111133", 4}},
};
const Pose evenTempered = {"even-tempered: hello", "111111111111111", 1};

// the pose for a temperament: its strongest trait if one stands out (as
// Temperaments::describe takes it), else a plain hello
const Pose& poseFor(const Temperament& t) {
	int best = -1;
	float most = 0.9f;
	for (int i = 0; i < NUM_TRAITS; i++)
		if (std::fabs(t.z[i]) >= most) {
			most = std::fabs(t.z[i]);
			best = i;
		}
	if (best < 0)
		return evenTempered;
	return traitPoses[best][t.z[best] > 0 ? 0 : 1];
}


struct Pending {
	AgentRef creature;
	unsigned int due;
};
std::vector<Pending> s_pending;

// draws a's portrait in the given pose into a new 240 x 180 picture and
// saves it to file
// (sameScale: at its own size whatever that is, so ages can be compared)
bool draw(SkeletalCreature* sc, const Pose& p, const std::string& file, bool sameScale = false) {
	Agent* a = sc;
	// framed so the creature fills about half the height: newborns are
	// drawn at twice their size, pixel for pixel
	auto memo = sc->memoPose();
	float standsAt = sc->footY(); // where its foot is on the floor now
	sc->poseInPlace("111111111111111"); // measured standing, facing you
	int scale = !sameScale && a->getHeight() * 2 <= OUT_H * 2 / 3 ? 2 : 1; // twice its size if that leaves room
	sc->poseInPlace(p.pose);
	// stood on that floor: posed in place (its corner kept where it was),
	// a portrait pose reaches lower than the pose it was standing in, and
	// the photos showed creatures sunk into the ground (owner, 2026-11-12).
	// Its lowest foot goes where its foot stood (restorePose puts it back).
	a->y += standsAt - (a->y + std::max(sc->attachmentY(11, 1), sc->attachmentY(12, 1)));
	sc->setFacialExpression(p.expression);
	sc->setEyesClosed(p.eyesClosed);
	static PortraitCamera cam;
	cam.w = OUT_W / scale;
	cam.h = OUT_H / scale;
	auto small = get_backend()->newRenderTarget(cam.w, cam.h);
	// its feet a little above the bottom (or, if it is too tall for that,
	// centred)
	float cx = a->x + a->getWidth() / 2.0f;
	int top = (int)(a->y + a->getHeight()) + (int)cam.h / 8 - (int)cam.h;
	if (a->getHeight() > cam.h * 7 / 8)
		top = (int)(a->y + a->getHeight() / 2.0f) - (int)cam.h / 2;
	cam.moveToGlobal((int)cx - (int)cam.w / 2, top, jump);
	if (sameScale) { // (on plain gray, to look at the creature alone)
		for (int gy = 0; gy < (int)cam.h; gy++)
			small->renderLine(0, gy, (int)cam.w, gy, Color{120, 120, 128, 255});
		sc->render(small.get(), (int)a->x - (int)cam.getX(), (int)a->y - (int)cam.getY());
	} else
		world.drawWorld(&cam, small.get(), true, a, true);
	sc->restorePose(memo);
	std::shared_ptr<RenderTarget> out = small;
	if (scale != 1) {
		out = get_backend()->newRenderTarget(OUT_W, OUT_H);
		out->blitRenderTarget(small.get(), Rect2f(0, 0, OUT_W, OUT_H));
	}
	return out->saveToFile(file);
}

void take(SkeletalCreature* sc) {
	if (engine.currentworlddir.empty())
		return;
	auto* ca = dynamic_cast<CreatureAgent*>(sc);
	if (!ca || !ca->getCreature())
		return;
	std::string mon = world.history->findMoniker(ca->getCreature()->getGenome());
	if (mon.empty() || TestCreatures::is(mon)) // (no photo left behind)
		return;
	monikerData& m = world.history->getMoniker(mon);
	auto* oc = dynamic_cast<oldCreature*>(ca->getCreature());
	if (!oc)
		return;
	const Pose& p = poseFor(oc->temperament);
	fs::path dir = engine.currentworlddir / "photos";
	std::error_code ec;
	fs::create_directories(dir, ec);
	std::string file;
	for (int n = 0; n < 1000; n++) {
		file = fmt::format("photo_{}_{}.bmp", world.worldtickcount, n);
		if (!fs::exists(dir / file, ec))
			break;
	}
	if (!draw(sc, p, (dir / file).string()))
		return;
	m.photos.insert(m.photos.begin(), "photos/" + file);
	fmt::print("* Birth portrait of {} ({}): {}\n", m.getName(), p.name, file);
}

} // namespace

void schedule(AgentRef creature) {
	if (engine.version != 2)
		return;
	s_pending.push_back({creature, world.worldtickcount + 10});
}

int photographAll(const std::string& folder, const std::vector<std::string>& poses) {
	std::error_code ec;
	fs::create_directories(folder, ec);
	int n = 0;
	for (auto& a : world.agents) {
		auto* sc = dynamic_cast<SkeletalCreature*>(a.get());
		auto* ca = sc && !sc->isDying() ? dynamic_cast<CreatureAgent*>(sc) : nullptr;
		if (!ca || !ca->getCreature())
			continue;
		auto& m = world.history->getMoniker(world.history->findMoniker(ca->getCreature()->getGenome()));
		for (size_t i = 0; i < poses.size(); i++)
			n += draw(sc, {"test", poses[i], 0}, fmt::format("{}/{}_{}_{}.bmp", folder, m.getName(), (int)ca->getCreature()->getStage(), i), true);
	}
	return n;
}

void tick() {
	// developer aid: OPENC2E_TEST_PORTRAITS=<folder> draws every pose of
	// every creature there (<moniker>_<pose number>.bmp)
	// (30 ticks into the run: a restored world's tick count starts far on)
	static const char* test = devenv("OPENC2E_TEST_PORTRAITS");
	static unsigned int s_start = world.worldtickcount;
	static bool s_done = false;
	if (test && !s_done && world.worldtickcount >= s_start + 30) {
		s_done = true;
		for (auto& a : world.agents)
			if (auto* sc = dynamic_cast<SkeletalCreature*>(a.get())) {
				auto* ca = dynamic_cast<CreatureAgent*>(sc);
				std::string mon = ca && ca->getCreature() ? world.history->findMoniker(ca->getCreature()->getGenome()) : "x";
				// (OPENC2E_TEST_PORTRAIT_POSES="pose;pose;..." tries others)
				std::vector<Pose> list;
				for (auto& tp : traitPoses)
					list.push_back(tp[0]), list.push_back(tp[1]);
				list.push_back(evenTempered);
				std::vector<std::string> keep;
				if (const char* tp = devenv("OPENC2E_TEST_PORTRAIT_POSES")) {
					list.clear();
					std::string all = tp;
					for (size_t at = 0; at <= all.size();) {
						size_t e = all.find(';', at);
						if (e == std::string::npos)
							e = all.size();
						keep.push_back(all.substr(at, e - at));
						at = e + 1;
					}
					// each "pose" or "pose/expression" or "pose/expression/c" (eyes closed)
					for (auto& k : keep) {
						Pose q{"test", k.substr(0, k.find('/'))};
						size_t sl = k.find('/');
						if (sl != std::string::npos) {
							q.expression = (unsigned int)std::atoi(k.c_str() + sl + 1);
							q.eyesClosed = k.find("/c") != std::string::npos;
						}
						list.push_back(q);
					}
				}
				for (size_t i = 0; i < list.size(); i++)
					draw(sc, list[i], fmt::format("{}/{}_{}.bmp", test, mon, i));
			}
		fmt::print("* TEST PORTRAITS written to {}\n", test);
	}
	for (size_t i = 0; i < s_pending.size();) {
		if (world.worldtickcount < s_pending[i].due) {
			i++;
			continue;
		}
		if (auto* sc = dynamic_cast<SkeletalCreature*>(s_pending[i].creature.get()))
			if (!sc->isDying() && !sc->carriedby)
				take(sc);
		s_pending.erase(s_pending.begin() + i);
	}
}

} // namespace BirthPortrait
