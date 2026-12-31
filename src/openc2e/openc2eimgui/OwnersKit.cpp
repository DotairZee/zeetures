// The Owner's Kit (Creatures 2): birth registration (a name, the birth
// certificate), photographs, the family and the life log of births, deaths
// and pregnancies (also announced as notices on the status bar). C2's own art from the player's
// Applet Data; our layout. Names, registration, birth times, photos and
// notes are kept with the world (WorldSave, monikerData).

#include "ImGuiUtils.h"
#include "creatures/TestCreatures.h"
#include "creatures/Achievements.h"
#include "UiFont.h"
#include "Agent.h"
#include "common/devenv.h"
#include "C2Kits.h"
#include "C2KitsInternal.h"
#include "FamilyRelations.h"
#include "WorldSave.h"
#include "Camera.h"
#include "Engine.h"
#include "PointerAgent.h"
#include "World.h"
#include "common/backend/Backend.h"
#include "creatures/CreatureAgent.h"
#include "caosValue.h"
#include "creatures/oldCreature.h"
#include "fileformats/ImageUtils.h"
#include "historyManager.h"
#include "creatures/Lightning.h"
#include "imageManager.h"
#include "creatures/SkeletalCreature.h"
#include "creatures/Thoughts.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/Disease.h"
#include "creatures/Experiments.h"
#include "creatures/Comfort.h"
#include "creatures/CreatureMind.h"
#include "Bubble.h"
#include "PixelText.h"
#include "UiLanguage.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <climits>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <sstream>

using namespace ImGuiUtils;
namespace fs = std::filesystem;

namespace Openc2eImgui {

static const ImU32 INK = IM_COL32(74, 46, 22, 255);
static const char* s_stages[] = {"baby", "child", "adolescent", "youth", "adult", "old", "senile"};

static const char* stageWord(int st) {
	return st >= 0 && st < 7 ? s_stages[st] : "?";
}

// ---- Registration ------------------------------------------------------------------

static monikerData* recordOf(const std::string& mon);
static std::string recordName(monikerData* m);
static unsigned int photoTick(const std::string& file);
static std::string takePhoto(Agent* a, monikerData& m, bool lightning = false, unsigned int extras = 0);
// what the Photos page's boxes add (World::PHOTO_*), kept with each world
// (its settings.txt, "photo-show"; owner, 2026-12-01); the weather alone at
// first (Caitlin, 2026-12-21), so its bit is kept the other way round: set
// when unticked, and a world from before it has the weather in too
// (developer aid: OPENC2E_PHOTO_EXTRAS=N, ticked for this run, not saved)
static unsigned int photoExtras() {
	if (static const char* pe = devenv("OPENC2E_PHOTO_EXTRAS"); pe)
		return (unsigned int)atoi(pe);
	return (unsigned int)atoi(readPlayerSetting("photo-show").c_str()) ^ World::PHOTO_WEATHER;
}
static void setPhotoExtras(unsigned int bits) {
	if (!devenv("OPENC2E_PHOTO_EXTRAS"))
		writePlayerSetting("photo-show", std::to_string(bits ^ World::PHOTO_WEATHER));
}

// a seal for a registered birth: our own, drawn (red wax, a ribbon, a tick)
static void drawSeal(ImDrawList* dl, ImVec2 c, float r) {
	dl->AddTriangleFilled(c + ImVec2(-r * 0.6f, r * 0.4f), c + ImVec2(-r * 0.15f, r * 0.5f), c + ImVec2(-r * 0.75f, r * 1.7f), IM_COL32(70, 90, 170, 255));
	dl->AddTriangleFilled(c + ImVec2(r * 0.6f, r * 0.4f), c + ImVec2(r * 0.15f, r * 0.5f), c + ImVec2(r * 0.75f, r * 1.7f), IM_COL32(70, 90, 170, 255));
	dl->AddCircleFilled(c, r, IM_COL32(150, 24, 28, 255), 24);
	dl->AddCircleFilled(c - ImVec2(r * 0.15f, r * 0.15f), r * 0.82f, IM_COL32(196, 42, 44, 255), 24);
	dl->AddCircle(c, r * 0.62f, IM_COL32(120, 16, 20, 255), 24, 1.5f);
	dl->AddPolyline(std::vector<ImVec2>{c + ImVec2(-r * 0.32f, 0), c + ImVec2(-r * 0.08f, r * 0.26f), c + ImVec2(r * 0.36f, -r * 0.28f)}.data(), 3, IM_COL32(255, 220, 200, 255), 0, 2.5f);
}

static void RegistrationPage() {
	if (!KitNeedsCreature())
		return;
	Agent* a = KitCreatureAgent();
	c2Creature* c = KitCreature();
	monikerData* m = KitRecordsOf(a);
	if (!m) {
		ImGui::TextDisabled("This creature has no records.");
		return;
	}
	const float W = 560;
	const ImVec4 gold(0.86f, 0.70f, 0.40f, 1), dim = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
	int st = m->died ? m->diedstage : (int)c->getStage();
	std::string mon = world.history->findMoniker(c->getGenome());

	KitBeginCard("idcard", ImVec2(W, 0));
	ImDrawList* dl = ImGui::GetWindowDrawList();
	// its latest photo (the Photos page takes more)
	const float PW = 168, PH = 126;
	ImVec2 pp = ImGui::GetCursorScreenPos();
	int n = (int)m->photos.size();
	Texture tex = n ? KitPhotoTexture(engine.currentworlddir / m->photos[n - 1]) : Texture();
	if (tex)
		dl->AddImage(tex.as<ImTextureID>(), pp, pp + ImVec2(PW, PH));
	else {
		dl->AddRectFilled(pp, pp + ImVec2(PW, PH), IM_COL32(18, 18, 20, 255));
		const char* none = "no photo yet";
		ImVec2 ns = ImGui::CalcTextSize(none);
		dl->AddText(pp + ImVec2((PW - ns.x) / 2, (PH - ns.y) / 2), IM_COL32(110, 110, 110, 255), none);
	}
	dl->AddRect(pp - ImVec2(1, 1), pp + ImVec2(PW + 1, PH + 1), IM_COL32(205, 170, 95, 255));
	ImGui::Dummy(ImVec2(PW, PH));
	if (n) {
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + PW);
		ImGui::TextDisabled("photo, %s", KitDateText(photoTick(m->photos[n - 1])).c_str());
		ImGui::PopTextWrapPos();
	}
	else if (ImGui::SmallButton("Take a photo"))
		takePhoto(a, *m, false, photoExtras());
	float leftBottom = ImGui::GetCursorPosY();

	// the details, right of the photo
	ImGui::SetCursorScreenPos(pp + ImVec2(PW + 18, 0));
	ImGui::BeginGroup();
	// the name, which the owner may change
	static char name[64];
	static monikerData* editing = nullptr;
	// (and when it was named elsewhere: a default name given to a blank one)
	if (editing != m || (ImGui::GetActiveID() != ImGui::GetID("##name") && m->name != name)) {
		editing = m;
		std::snprintf(name, sizeof(name), "%s", m->name.c_str());
	}
	ImGui::SetNextItemWidth(W - PW - 60);
	if (ImGui::InputTextWithHint("##name", "type a name", name, sizeof(name)))
		m->name = name;
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Their name (kept with the world)");
	ImGui::TextColored(gold, "%s %s, %s", c->isFemale() ? "female" : "male", KitSpeciesWord(a), stageWord(st));
	ImGui::Spacing();
	auto row = [&](const char* k, const std::string& v) {
		if (UiLanguage::current() == "en") {
			ImGui::TextColored(dim, "%-10s", k);
			ImGui::SameLine(0, 4);
		} else { // (no word there is as long as "Parents   " is)
			const float x = ImGui::GetCursorPosX();
			ImGui::TextColored(dim, "%s", k);
			ImGui::SameLine();
			ImGui::SetCursorPosX(x + UiLanguage::room(74, {"Born", "First seen", "Died", "Age", "Parent", "Parents", "Children", "Moniker"}));
		}
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + W - PW - 160);
		ImGui::TextUnformatted(v.c_str());
		ImGui::PopTextWrapPos();
	};
	row(m->bornknown ? "Born" : "First seen", KitDateText(m->borntick));
	if (m->died)
		row("Died", KitDateText(m->diedtick));
	else
		row("Age", (m->bornknown ? "" : "at least ") + KitAgeText(KitAgeTicks(*m), false));
	auto nameOf = [](const std::string& mm) {
		monikerData* r = recordOf(mm);
		return r ? recordName(r) : std::string("unknown");
	};
	if (m->mother.empty() && m->father.empty())
		row("Parents", "none: they hatched from an egg laid by the Hatchery or the Breeder's Kit");
	else if (m->mother == m->father && m->metamorph) // the Metamorph Device: its former self
		row("Parent", "changed in the Metamorph Device from " + nameOf(m->mother) + ", their former self");
	else if (m->mother == m->father) // one genome copied (NEW: GENE of one creature: the gene splicer with one pod)
		row("Parent", "cloned from " + nameOf(m->mother));
	else if (m->spliced) // the gene splicer's (NEW: GENE of two creatures)
		row("Parents", fmt::format("spliced from {} and {} in the gene lab", nameOf(m->mother), nameOf(m->father)));
	else
		row("Parents", fmt::format("{} and {}", m->mother.empty() ? "unknown" : nameOf(m->mother), m->father.empty() ? "unknown" : nameOf(m->father)));
	std::vector<std::string> kids;
	for (auto& [k, r] : world.history->all())
		if (!mon.empty() && (r.mother == mon || r.father == mon))
			kids.push_back(recordName(&r));
	std::string kidText;
	for (size_t i = 0; i < kids.size(); i++)
		kidText += (i == 0 ? "" : i + 1 < kids.size() ? ", " : kids.size() > 2 ? ", and " : " and ") + kids[i];
	row("Children", kids.empty() ? "none yet" : kidText);
	row("Moniker", mon);
	ImGui::EndGroup();
	float rightBottom = ImGui::GetCursorPosY();

	// registration: a button, or the seal
	ImGui::SetCursorPosY(std::max(leftBottom, rightBottom) + 6);
	if (m->registered) {
		ImVec2 sp = ImGui::GetCursorScreenPos();
		drawSeal(dl, sp + ImVec2(18, 16), 15);
		ImGui::SetCursorScreenPos(sp + ImVec2(44, 8));
		ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.5f, 1), "Registered");
		ImGui::SetCursorScreenPos(sp + ImVec2(0, 44));
	} else {
		if (ImGui::Button("Register this birth"))
			m->registered = true;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Seal their record. The name can still be changed.");
	}
	KitEndCard();

	// its life stage, older or younger: stage by stage, as natural ageing
	// (moved here from the Creatures menu; owner, 2026-11-12)
	if (c->isAlive() && !m->died) {
		static const char* const stages[] = {"Baby", "Child", "Adolescent", "Youth", "Adult", "Old", "Senile"};
		int stage = (int)c->getStage();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Life stage");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(140);
		if (ImGui::BeginCombo("##lifestage", stage >= 0 && stage < 7 ? stages[stage] : "?")) {
			for (int i = 0; i < 7; i++)
				if (ImGui::Selectable(stages[i], i == stage) && i != stage)
					if (auto sp = AgentRef(a).lock())
						WorldSave::RequestLifeStage(sp, i);
			ImGui::EndCombo();
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Make them older or younger: they change a stage at a time, as natural ageing does,\nkeeping their memories, chemistry, and health.");
	}

	if (m->died) {
		std::string age = KitAgeText(KitAgeTicks(*m), false);
		KitNoteColored(ImVec4(0.85f, 0.45f, 0.45f, 1), "Died %s, aged %s%s, a%s %s.", KitDateText(m->diedtick).c_str(), m->bornknown ? "" : "at least ",
			age.c_str(), st == 4 || st == 5 ? "n" : "", stageWord(st));
	}

	// notes: wrapped at the box's width, with a scroll bar when they pass
	// its height (Caitlin, 2026-12-16: "all of the writing stays on the top
	// line and goes out of bounds"); the rest of the tab's height, at least
	// four lines
	ImGui::TextDisabled("Notes");
	const float notesHeight = std::max(ImGui::GetTextLineHeight() * 4 + ImGui::GetStyle().FramePadding.y * 2, ImGui::GetContentRegionAvail().y - 4);
	ImGuiUtils::InputTextWrapped("##notes", m->notes, 1023, ImVec2(-1, notesHeight));
}

// ---- Photographs --------------------------------------------------------------------

static constexpr int PHOTO_W = 240, PHOTO_H = 180;

class PhotoCamera : public Camera {
  public:
	unsigned int getWidth() const override { return PHOTO_W; }
	unsigned int getHeight() const override { return PHOTO_H; }
};

static std::map<std::string, Texture> s_photos; // by full path

Texture KitPhotoTexture(const fs::path& path) {
	auto key = path.string();
	auto it = s_photos.find(key);
	if (it != s_photos.end())
		return it->second;
	Texture t;
	std::error_code ec;
	if (fs::exists(path, ec)) {
		try {
			MultiImage im = ImageUtils::ReadImage(path);
			if (!im.empty())
				t = get_backend()->createTextureFromImage(im[0]);
		} catch (std::exception&) {
		}
	}
	s_photos[key] = t;
	return t;
}

// photo_<world tick>_<n>.bmp: when it was taken
static unsigned int photoTick(const std::string& file) {
	unsigned int t = 0;
	std::sscanf(fs::path(file).filename().string().c_str(), "photo_%u", &t);
	return t;
}

static std::string takePhoto(Agent* a, monikerData& m, bool lightning, unsigned int extras) {
	if (engine.currentworlddir.empty())
		return "This world has no folder to keep photos in.";
	static std::unique_ptr<PhotoCamera> cam;
	static std::shared_ptr<RenderTarget> target;
	if (!cam)
		cam = std::make_unique<PhotoCamera>();
	if (!target)
		target = get_backend()->newRenderTarget(PHOTO_W, PHOTO_H);
	// framed on the creature, or on it and its bubble when the photo shows
	// that (owner, 2026-12-01), keeping all of the creature in the picture
	float x0 = a->x, y0 = a->y, x1 = a->x + a->getWidth(), y1 = a->y + a->getHeight();
	bool withBubble = false;
	auto take = [&](float bx, float by, float bw, float bh) {
		x0 = std::min(x0, bx), y0 = std::min(y0, by);
		x1 = std::max(x1, bx + bw), y1 = std::max(y1, by + bh);
		withBubble = true;
	};
	if (extras & World::PHOTO_SPEECH)
		for (auto& b : world.agents)
			if (b && dynamic_cast<Bubble*>(b.get()) && b->floatingagent.get() == a)
				take(b->x, b->y, b->getWidth(), b->getHeight());
	if (int bw, bh; (extras & World::PHOTO_THOUGHTS) && Thoughts::photoBubbleSize(a, bw, bh))
		take(a->x + a->getWidth() - 2, a->y - bh, (float)bw, (float)bh);
	float left = (x0 + x1) / 2.0f - PHOTO_W / 2.0f;
	float top = (y0 + y1) / 2.0f - PHOTO_H / 2.0f - (withBubble ? 0 : 10);
	const float room = 8; // (its limbs reach a little past its box)
	left = std::clamp(left, a->x + a->getWidth() + room - PHOTO_W, a->x - room);
	top = std::clamp(top, a->y + a->getHeight() - PHOTO_H, (float)a->y);
	cam->moveToGlobal((int)left, (int)top, jump);
	// no other creature in the picture, nor bubbles, unless asked for
	world.drawWorld(cam.get(), target.get(), true, a, false, nullptr, nullptr, extras);
	// risen as Frankenstein's creature: framed by the game's own lightning
	// (its storm's bolt pictures, weat 19-21), two down each side (owner,
	// 2026-11-26: "image D")
	if (lightning)
		if (auto weat = world.gallery->getImage("weat", true); !weat || weat->numframes() <= 21)
			fmt::print("* Photo: no lightning picture (weat {})\n", weat ? (int)weat->numframes() : -1);
		else {
			struct Bolt {
				unsigned int frame;
				int x, y;
				bool mirror;
			};
			const float k = PHOTO_W / 240.0f;
			for (Bolt b : {Bolt{19, -14, -4, false}, Bolt{20, 190, -4, true}, Bolt{21, -10, 60, false}, Bolt{19, 186, 60, true}}) {
				RenderOptions o;
				o.scale = 0.8f * k;
				o.smooth = true;
				o.mirror = b.mirror;
				target->renderCreaturesImage(*weat, b.frame, (int)(b.x * k), (int)(b.y * k), o);
			}
		}
	fs::path dir = engine.currentworlddir / "photos";
	std::error_code ec;
	fs::create_directories(dir, ec);
	std::string file;
	for (int n = 0; n < 1000; n++) {
		file = fmt::format("photo_{}_{}.bmp", world.worldtickcount, n);
		if (!fs::exists(dir / file, ec))
			break;
	}
	if (!target->saveToFile((dir / file).string()))
		return "Couldn't save the photo.";
	m.photos.push_back("photos/" + file);
	world.history->tell(m.getName(), storyEntry::photo);
	return "Photo taken.";
}

static void PhotosPage() {
	if (!KitNeedsCreature())
		return;
	Agent* a = KitCreatureAgent();
	monikerData* m = KitRecordsOf(a);
	if (!m)
		return;
	static std::string message;
	static int big = -1;
	static monikerData* shown = nullptr;
	if (shown != m) {
		shown = m;
		big = -1;
		message.clear();
	}
	// developer aid: OPENC2E_TEST_PHOTO=N takes one photo once the world has
	// run N ticks (1: at once)
	static bool testPhoto = devenv("OPENC2E_TEST_PHOTO") != nullptr;
	static unsigned int testPhotoTick = testPhoto ? (unsigned int)atoi(devenv("OPENC2E_TEST_PHOTO")) : 0;
	// (OPENC2E_TEST_PHOTO_SET="0,1,4": one photo with each set of boxes, all
	// at that same tick, for comparing them)
	// (OPENC2E_TEST_PHOTO_WHEN=speech: not until it is saying something)
	static bool waitSpeech = devenv("OPENC2E_TEST_PHOTO_WHEN") && std::string(devenv("OPENC2E_TEST_PHOTO_WHEN")) == "speech";
	if (testPhoto && world.worldtickcount >= testPhotoTick && (!waitSpeech || speechBubbleShowing(a))) {
		testPhoto = false;
		if (const char* set = devenv("OPENC2E_TEST_PHOTO_SET"))
			for (const char* q = set; *q;) {
				message = takePhoto(a, *m, false, (unsigned int)atoi(q));
				fmt::print("* TEST PHOTO extras {}: {} {}\n", atoi(q), message, m->photos.empty() ? "" : m->photos.back());
				q = std::strchr(q, ',') ? std::strchr(q, ',') + 1 : q + std::strlen(q);
			}
		else
			message = takePhoto(a, *m, false, photoExtras());
		big = (int)m->photos.size() - 1;
	}
	if (ImGui::Button("Take a photo"))
		message = takePhoto(a, *m, false, photoExtras()), big = (int)m->photos.size() - 1;
	ImGui::SameLine();
	ImGui::Text("%s: %d photo%s", KitCreatureName(a).c_str(), (int)m->photos.size(), m->photos.size() == 1 ? "" : "s");
	if (!message.empty()) {
		ImGui::SameLine();
		ImGui::TextDisabled("%s", message.c_str());
	}
	// what else is in the picture (owner, 2026-12-01; all off but the weather,
	// as a world starts: the creature alone on the room's background; kept
	// per world), in two rows
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("Show");
	struct Box {
		const char* label;
		unsigned int bit;
		const char* tip;
	};
	const float firstBox = ImGui::GetCursorPosX() + ImGui::CalcTextSize("Show").x + ImGui::GetStyle().ItemSpacing.x * 2;
	const float boxStep = ImGui::CalcTextSize("Thought bubbles").x + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x * 3;
	int box = 0;
	for (Box b : {Box{"Objects", World::PHOTO_OBJECTS, "The things around them: food, toys, machines, plants, and the rest (what they hold is always in)"},
			 Box{"Other creatures", World::PHOTO_OTHERS, "Other creatures nearby, and what they carry"},
			 Box{"Weather", World::PHOTO_WEATHER, "The weather as the photo is taken: rain, snow, fog, clouds, lightning, and the rest"},
			 Box{"Speech bubbles", World::PHOTO_SPEECH, "What they are saying as the photo is taken (and the others, when they are in it)"},
			 Box{"Thought bubbles", World::PHOTO_THOUGHTS, "What they are thinking as the photo is taken, whatever View > Thought Bubbles is set to (and the others, when they are in it)"}}) {
		// (three to a row, the second row's under the first's)
		if (box % 3 != 0)
			ImGui::SameLine(firstBox + (box % 3) * boxStep);
		else if (box == 0)
			ImGui::SameLine(firstBox);
		else
			ImGui::SetCursorPosX(firstBox);
		box++;
		unsigned int extras = photoExtras();
		bool on = (extras & b.bit) != 0;
		if (ImGui::Checkbox(b.label, &on))
			setPhotoExtras(on ? (extras | b.bit) : (extras & ~b.bit));
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%s", b.tip);
	}

	// the album: thumbnails in frames, three to a row
	const float cellW = 136, thumbW = 120, thumbH = 90;
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	int rows = ((int)m->photos.size() + 2) / 3;
	float rowH = thumbH + 22;
	for (size_t i = 0; i < m->photos.size(); i++) {
		ImVec2 cell = p + ImVec2(cellW * (i % 3), rowH * (i / 3));
		dl->AddRectFilled(cell + ImVec2(2, 2), cell + ImVec2(cellW - 2, rowH - 2), IM_COL32(26, 28, 34, 255), 5);
		dl->AddRect(cell + ImVec2(2, 2), cell + ImVec2(cellW - 2, rowH - 2), IM_COL32(70, 72, 80, 255), 5);
		Texture t = KitPhotoTexture(engine.currentworlddir / m->photos[i]);
		ImVec2 at = cell + ImVec2((cellW - thumbW) / 2, 11);
		if (t)
			dl->AddImage(t.as<ImTextureID>(), at, at + ImVec2(thumbW, thumbH));
		else
			dl->AddText(at + ImVec2(10, 36), IM_COL32(160, 160, 160, 255), "(missing)");
		ImGui::SetCursorScreenPos(at);
		ImGui::PushID((int)i);
		if (ImGui::InvisibleButton("photo", ImVec2(thumbW, thumbH)))
			big = (int)i;
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Taken %s", KitDateText(photoTick(m->photos[i])).c_str());
		ImGui::PopID();
		if ((int)i == big)
			dl->AddRect(at - 2, at + ImVec2(thumbW, thumbH) + 2, IM_COL32(255, 220, 120, 255), 0, 0, 2);
	}
	ImGui::SetCursorScreenPos(p + ImVec2(0, std::max(1, rows) * rowH + 4));
	if (m->photos.empty())
		KitNote("No photos yet. The camera frames the creature where they stand; the boxes above choose what else is in the picture.");

	// the chosen photo, full size
	if (big >= 0 && big < (int)m->photos.size()) {
		Texture t = KitPhotoTexture(engine.currentworlddir / m->photos[big]);
		if (t)
			ImGui::Image(t.as<ImTextureID>(), ImVec2(t.width, t.height));
		ImGui::TextDisabled("Taken %s", KitDateText(photoTick(m->photos[big])).c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Delete..."))
			ImGui::OpenPopup("delete photo");
		if (ImGui::BeginPopup("delete photo")) {
			ImGui::Text("Delete this photo for good?");
			if (ImGui::Button("Delete it")) {
				fs::path f = engine.currentworlddir / m->photos[big];
				std::error_code ec;
				fs::remove(f, ec);
				s_photos.erase(f.string());
				m->photos.erase(m->photos.begin() + big);
				big = -1;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Keep it"))
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}
	}
}

// ---- Life log, and the notices on the status bar ------------------------------------

static const char* kindWord(int kind) {
	switch (kind) {
		case lifeLogEntry::birth: return "Born";
		case lifeLogEntry::death: return "Died";
		case lifeLogEntry::eggLaid: return "Egg laid";
		case lifeLogEntry::unconscious: return "Unconscious";
		case lifeLogEntry::cameRound: return "Came round";
		case lifeLogEntry::changed: return "Changed";
		case lifeLogEntry::together: return "Together";
		case lifeLogEntry::fellIll: return "Ill";
		case lifeLogEntry::recovered: return "Recovered";
		case lifeLogEntry::ancestor: return "Ancestor";
		case lifeLogEntry::milestone: return "Unlocked";
		case lifeLogEntry::cryolab: return "Cryolab";
		case lifeLogEntry::achievement: return "Achievement";
		default: return "Pregnant";
	}
}

static const char* genusWord(int genus) {
	switch (genus) {
		case 2: return "grendel";
		case 3: return "ettin";
		default: return "norn";
	}
}

// its name now (it may have been named since), else then, else "Unnamed norn"
static std::string entryName(const lifeLogEntry& e) {
	if (e.kind == lifeLogEntry::together) // "4 norns"
		return fmt::format("{} {}s", e.stage, genusWord(e.genus));
	if (e.kind == lifeLogEntry::achievement) // its name, not who earned it
		return e.name;
	if (world.history->hasMoniker(e.moniker) && !world.history->getMoniker(e.moniker).name.empty())
		return world.history->getMoniker(e.moniker).name;
	if (!e.name.empty())
		return e.name;
	return fmt::format("Unnamed {}", genusWord(e.genus));
}

static std::string entryDetail(const lifeLogEntry& e) {
	std::string who = fmt::format("{} {}", e.female ? "female" : "male", genusWord(e.genus));
	switch (e.kind) {
		case lifeLogEntry::birth: return "a " + who;
		case lifeLogEntry::death: {
			std::string age = KitAgeText(e.age);
			age = age.substr(0, age.find(" ("));
			// what it died of, in plain words (owner, 2026-11-11); entries
			// from before causes were kept only know old age
			std::string cause = !e.cause.empty() ? e.cause : e.oldage ? "old age" : "cause not recorded";
			return fmt::format("{}, aged {}{}, {}: {}", who, e.ageknown ? "" : "at least ", age, stageWord(e.stage), cause);
		}
		case lifeLogEntry::unconscious:
			// (why, when it was not for want of energy: lightning, the cryo cabinet)
			if (!e.cause.empty())
				return fmt::format("a {}, {}: {}", who, stageWord(e.stage), e.cause);
			return fmt::format("a {}, {}: out of energy. Mend the cause soon (out of water, fed, a Health Kit injection)", who, stageWord(e.stage));
		case lifeLogEntry::cameRound: return fmt::format("a {}, {}: {}", who, stageWord(e.stage), e.cause == "revived" ? "brought back to life" : "came round");
		case lifeLogEntry::changed: return fmt::format("a {}, {}: {}", who, stageWord(e.stage), e.cause.empty() ? "changed into something else" : e.cause);
		case lifeLogEntry::together: return fmt::format("{} hatched together, grew old together, and reached the end together", e.cause);
		case lifeLogEntry::ancestor: return e.cause;
		case lifeLogEntry::milestone: return e.cause;
		case lifeLogEntry::achievement: return e.cause;
		case lifeLogEntry::cryolab: {
			// (as the other lines read: from a small letter)
			std::string d = e.cause;
			if (!d.empty())
				d[0] = (char)std::tolower((unsigned char)d[0]);
			return d;
		}
		case lifeLogEntry::fellIll: return fmt::format("a {}, {}: caught {}. Keep them warm and fed; the Health Kit shows how they are", who, stageWord(e.stage), e.cause.empty() ? "an illness" : e.cause);
		case lifeLogEntry::recovered: return fmt::format("a {}, {}: got over {}", who, stageWord(e.stage), e.cause.empty() ? "an illness" : e.cause);
		case lifeLogEntry::eggLaid: {
			std::string s = fmt::format("laid by a {}, {}", who, stageWord(e.stage));
			if (auto egg = KitEggOf(e.child))
				s += fmt::format("; the egg is at {:.0f}, {:.0f}, {}", egg->x, egg->y, KitEggState(egg.get()));
			else if (KitHatchedFrom(e.child))
				s += "; it has hatched";
			return s;
		}
		default: return fmt::format("{}, {}", who, stageWord(e.stage));
	}
}

// the creature's body, if it is still in the world
static std::shared_ptr<Agent> entryBody(const lifeLogEntry& e) {
	if (!world.history->hasMoniker(e.moniker))
		return nullptr;
	Agent* a = world.history->getMoniker(e.moniker).owner.get();
	if (!a || a->isDying() || !dynamic_cast<CreatureAgent*>(a))
		return nullptr;
	return AgentRef(a).lock();
}

// an "Ill" notice whose creature still has that illness (alive, in the
// world): it stays on the status bar until the creature is over it
static bool stillIll(const lifeLogEntry& e) {
	if (e.kind != lifeLogEntry::fellIll || !Disease::isIll(e.moniker) || !entryBody(e))
		return false;
	if (e.cause.empty()) // (which illness not recorded: any will do)
		return true;
	for (auto& i : Disease::illnessesOf(e.moniker))
		if (auto* s = Disease::strain(i.strain); s && s->name() == e.cause)
			return true;
	return false;
}

// the memorial stone (memorial.cos), if this world has it
static std::shared_ptr<Agent> memorialStone() {
	for (auto& a : world.agents)
		if (a && !a->isDying() && a->family == 2 && a->genus == 3 && a->species == 254)
			return a;
	return nullptr;
}

static void followEntry(const lifeLogEntry& e) {
	// grew old together: the memorial stone, its words open. Only creatures
	// press the stone (owner, 2026-11-15), so the notice marks the press as
	// its own (OV09 1; memorial.cos) for the stone to open its window.
	if (e.kind == lifeLogEntry::together) {
		if (auto stone = memorialStone()) {
			KitLookAt(stone);
			stone->var[9] = caosValue(1);
			stone->queueScript(1, world.hand());
		} else
			OpenC2KitAt("chronicles", "History");
		return;
	}
	// an achievement: the creature that earned it, if it is still here
	// (late, 2026-12-31: "how would you feel about clicking an achievement
	// taking you to the creature in question?"), and the Achievements Kit,
	// at it
	if (e.kind == lifeLogEntry::achievement) {
		if (auto body = entryBody(e))
			KitGoTo(body);
		Achievements::openKitAt(e.child);
		return;
	}
	// something new in the world (the Cryolab): the view goes there; to the
	// cryo cabinet wherever it stands now, if it has been moved since
	if (e.kind == lifeLogEntry::milestone) {
		float x = (float)e.x, y = (float)e.y;
		if (e.name == "The Cryolab")
			Experiments::cabinetMiddle(x, y);
		if (x >= 0 && engine.camera) {
			engine.camera->trackAgent(AgentRef(), 0, 0, brittle, none);
			engine.camera->moveTo((int)(x - engine.camera->getWidth() / 2.0f), (int)(y - engine.camera->getHeight() / 2.0f), smoothscroll);
		}
		return;
	}
	// the chimes' tune of ages: the ancestor, or its gravestone
	if (e.kind == lifeLogEntry::ancestor) {
		if (auto body = entryBody(e))
			KitLookAt(body);
		else
			OpenGraveyardAt(e.moniker);
		return;
	}
	// a death: its gravestone (the Graveyard Kit)
	if (e.kind == lifeLogEntry::death) {
		OpenGraveyardAt(e.moniker);
		return;
	}
	// an egg: go to the egg wherever it is now, or the baby once it hatched
	if (e.kind == lifeLogEntry::eggLaid) {
		if (auto egg = KitEggOf(e.child)) {
			KitLookAt(egg);
			return;
		}
		if (auto baby = KitHatchedFrom(e.child)) {
			KitGoTo(baby);
			return;
		}
	}
	auto body = entryBody(e);
	if (!body) { // gone: its line in the log is all there is
		OpenC2KitAt("owners", "Life log");
		return;
	}
	KitGoTo(body);
	if (e.kind == lifeLogEntry::pregnancy)
		OpenC2KitAt("breeders", "Reproductive");
	else if (e.kind == lifeLogEntry::birth)
		OpenC2KitAt("owners", "Registration");
	// fell unconscious or came round: going to it is enough (owner,
	// 2026-11-12: the Owner's Kit opening there wasn't needed)
}

// The world's history (Chronicles Kit; was the Owner's Kit's life log)
void WorldHistoryPage() {
	auto& log = world.history->lifelog;
	if (log.empty()) {
		KitNote("No births, deaths, or pregnancies yet. They are recorded here as they happen.");
		return;
	}
	// a word search (Caitlin, 2026-12-16): the entries with every word typed
	// somewhere in their when, what, who, or details, in any case and order
	static char search[64] = "";
	auto lower = [](const std::string& t) { return UiLanguage::forSearch(t); };
	std::vector<std::string> words;
	{
		std::istringstream in(lower(search));
		for (std::string w; in >> w;)
			words.push_back(w);
	}
	// (worked out again when the search or the history changes, and once a
	// second for a name changed: a world's history runs to thousands)
	static std::vector<char> hits;
	static std::string hitsFor;
	static size_t hitsSize = 0;
	static uint64_t hitsAt = 0;
	const uint64_t nowMs = ImGui::GetTime() * 1000;
	if (!words.empty() && (hitsFor != lower(search) || hitsSize != log.size() || nowMs - hitsAt > 1000)) {
		hitsFor = lower(search), hitsSize = log.size(), hitsAt = nowMs;
		hits.assign(log.size(), 1);
		for (size_t i = 0; i < log.size(); i++) {
			const lifeLogEntry& e = log[i];
			const std::string text = lower(UiLanguage::searched(KitDateText(e.tick)) + " " + UiLanguage::searched(kindWord(e.kind)) + " " + entryName(e) + " " + UiLanguage::searched(entryDetail(e)));
			for (auto& w : words)
				if (text.find(w) == std::string::npos)
					hits[i] = 0;
		}
	}
	auto matches = [&](size_t i) { return words.empty() || (i < hits.size() && hits[i]); };
	ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
	// fixed columns, the kit fitting them (owner, 2026-11-20: the Details
	// column half as wide; its texts wrap, 2026-12-31, and before showed whole
	// only on hovering; before, 2026-11-13, the
	// list filled a window the player sized, which made the Statistics page
	// as wide)
	// (in a longer language, a date of each season, and the buttons, need more)
	float date = 180;
	if (UiLanguage::current() != "en")
		for (const char* season : {"Spring", "Summer", "Autumn", "Winter"})
			date = std::max(date, ImGui::CalcTextSize(fmt::format("{}, day {}, year {:03d}", season, 4, world.year).c_str()).x + 6);
	const float colW[5] = {date,
		UiLanguage::room(96, {"Unconscious", "Came round", "Recovered", "Achievement"}, 4), UiLanguage::room(120, {"Follow My Leader", "Well Travelled", "Hot Foot"}, 4), 230,
		UiLanguage::room(44, {"Grave", "Go"}, 2 * ImGui::GetStyle().FramePadding.x)};
	const ImGuiStyle& st = ImGui::GetStyle();
	float tableW = st.ScrollbarSize + 6;
	for (float w : colW)
		tableW += w + st.CellPadding.x * 2 + 1;
	// the search box, as wide as the list, its clear button, and how many match
	int shown = 0;
	for (size_t i = 0; i < log.size(); i++)
		shown += matches(i) ? 1 : 0;
	const std::string count = words.empty() ? std::string() : fmt::format("{} of {}", shown, log.size());
	const float clearWidth = ImGui::CalcTextSize("x").x + st.FramePadding.x * 2;
	const float countWidth = 90;
	ImGui::SetNextItemWidth(tableW - clearWidth - countWidth - st.ItemSpacing.x * 2);
	ImGui::InputTextWithHint("##historysearch", "Search the history", search, sizeof(search));
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Type words to list only the entries that have them all, in their date, kind, name, or details\n(a name, \"died\", \"egg\", \"spring\"...)");
	ImGui::SameLine();
	ImGui::BeginDisabled(search[0] == 0);
	if (ImGui::SmallButton("x##clearhistory"))
		search[0] = 0;
	ImGui::EndDisabled();
	if (search[0] != 0 && ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Clear the search: the whole history again");
	ImGui::SameLine();
	ImGui::TextDisabled("%s", count.c_str());
	if (!words.empty() && shown == 0)
		KitNote("No entries have all of those words.");
	// (the list as much shorter as the search row is tall: the kit keeps its size)
	const float listH = 430 - ImGui::GetFrameHeightWithSpacing() - (!words.empty() && shown == 0 ? ImGui::GetTextLineHeightWithSpacing() : 0);
	if (ImGui::BeginTable("log", 5, flags, ImVec2(tableW, listH))) {
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("When", 0, colW[0]);
		ImGui::TableSetupColumn("What", 0, colW[1]); // room for "Unconscious"
		ImGui::TableSetupColumn("Who", 0, colW[2]);
		ImGui::TableSetupColumn("Details", 0, colW[3]);
		ImGui::TableSetupColumn("", 0, colW[4]);
		ImGui::TableHeadersRow();
		// a row out of view is only as much empty room as it was tall when it
		// was last drawn: a world's history runs to thousands of them, most of
		// more than one line
		static std::vector<float> tall;
		static std::string tallFor;
		if (const std::string now = fmt::format("{} {} {} {}", UiLanguage::current(), ImGui::GetFontSize(), colW[2], engine.currentworlddir.string()); now != tallFor || log.size() < tall.size())
			tall.clear(), tallFor = now;
		tall.resize(log.size(), 0);
		const ImGuiTable* table = ImGui::GetCurrentTable();
		int last = -1; // (a row's height is known when the next begins)
		float lastTop = 0;
		for (int i = (int)log.size() - 1; i >= 0; i--) {
			auto& e = log[i];
			if (!matches((size_t)i))
				continue;
			ImGui::TableNextRow(0, tall[i]);
			const float top = table->RowPosY1;
			if (last >= 0)
				tall[last] = top - lastTop;
			last = i, lastTop = top;
			if (tall[i] > 0 && (top + tall[i] < table->InnerClipRect.Min.y || top > table->InnerClipRect.Max.y))
				continue;
			ImGui::PushID(i);
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(KitDateText(e.tick).c_str());
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(kindWord(e.kind));
			ImGui::TableNextColumn();
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + colW[2]);
			ImGui::TextUnformatted(entryName(e).c_str());
			ImGui::PopTextWrapPos();
			ImGui::TableNextColumn();
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + colW[3]);
			ImGui::TextUnformatted(entryDetail(e).c_str());
			ImGui::PopTextWrapPos();
			ImGui::TableNextColumn();
			// (no grave while one brought back to life lives)
			if (e.kind == lifeLogEntry::death && world.history->hasMoniker(e.moniker) && world.history->getMoniker(e.moniker).died) {
				if (ImGui::SmallButton("Grave"))
					followEntry(e);
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("Their gravestone in the Graveyard Kit");
			} else if (entryBody(e) && ImGui::SmallButton("Go"))
				followEntry(e);
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
}

static int s_notice_menu = -1; // the notice right-clicked for its menu (-1: the "+N" button)
static ImVec2 s_more_at; // where the "+N" list opens (its bottom left)

void DrawLifeNotices(float room) {
	if (engine.version != 2 || !world.history)
		return;
	// the notices on the bar: the world's own list, saved with it, so they
	// last through relaunches (owner, 2026-11-15)
	std::vector<lifeLogEntry>& s_notices = world.history->shownNotices;
	// (each kind only if its kit's checkbox is ticked: KitNoticeShown)
	for (auto& e : world.history->notices)
		if (KitNoticeShown(e.kind))
			s_notices.push_back(e);
	world.history->notices.clear();
	// developer aid: OPENC2E_TEST_NOTICES=1 announces one of each for the
	// selected creature (not logged), =N that many; =follow also follows the
	// last one; OPENC2E_TEST_NOTICES_AT=T waits for world tick T
	static bool test = devenv("OPENC2E_TEST_NOTICES") != nullptr;
	static const unsigned int testAt = devenv("OPENC2E_TEST_NOTICES_AT") ? (unsigned int)atoi(devenv("OPENC2E_TEST_NOTICES_AT")) : 0;
	if (test && world.selectedcreature && world.tickcount >= testAt) {
		test = false;
		std::string mon = world.history->findMoniker(AgentRef(world.selectedcreature));
		// (=N, a number over 3: N notices, the kinds in turn)
		int count = std::max(3, atoi(devenv("OPENC2E_TEST_NOTICES")));
		for (int k = 0; k < count; k++) {
			lifeLogEntry e;
			e.kind = k % 7;
			e.tick = world.worldtickcount;
			e.moniker = mon;
			e.genus = world.selectedcreature->genus;
			s_notices.push_back(e);
		}
		if (std::string(devenv("OPENC2E_TEST_NOTICES")) == "follow") // as if the pregnancy notice were clicked
			followEntry(s_notices.back());
	}
	// OPENC2E_TEST_DEATH=1: the selected creature dies (logged and announced)
	static bool testDeath = devenv("OPENC2E_TEST_DEATH") != nullptr;
	if (testDeath && world.selectedcreature) {
		testDeath = false;
		if (auto* ca = dynamic_cast<CreatureAgent*>(world.selectedcreature.get()))
			if (ca->getCreature()->isAlive())
				ca->getCreature()->die();
	}
	// OPENC2E_TEST_TOGETHER=1: four living creatures are given the same
	// birth tick and die of old age at once, for the memorial's notice
	static bool testTogether = devenv("OPENC2E_TEST_TOGETHER") != nullptr;
	if (testTogether && world.tickcount > 30) {
		testTogether = false;
		std::vector<CreatureAgent*> four;
		for (auto& a : world.agents)
			if (auto* ca = dynamic_cast<CreatureAgent*>(a.get()))
				if (!a->isDying() && ca->getCreature()->isAlive() && four.size() < 4)
					four.push_back(ca);
		for (auto* ca : four) {
			std::string mon = world.history->findMoniker(ca->getCreature()->getGenome());
			monikerData& m = world.history->getMoniker(mon);
			m.borntick = world.worldtickcount > 5000 ? world.worldtickcount - 5000 : 0;
			m.bornknown = true;
			ca->getCreature()->dieOfOldAge();
		}
		fmt::print("* TEST TOGETHER: {} died together\n", four.size());
	}
	// OPENC2E_TEST_STONE=1: the first living creature presses the memorial
	// stone (as its own activation would), with its Loneliness Decrease
	// (chemical 42) and loneliness drive printed before and after
	static bool testStone = devenv("OPENC2E_TEST_STONE") != nullptr;
	static int testStoneAt = -1;
	static AgentRef testStoneBy;
	if (testStone && world.tickcount > 40) {
		testStone = false;
		auto stone = memorialStone();
		for (auto& a : world.agents)
			if (auto* ca = dynamic_cast<CreatureAgent*>(a.get()))
				if (stone && !a->isDying() && ca->getCreature()->isAlive()) {
					auto* c = dynamic_cast<oldCreature*>(ca->getCreature());
					if (!c)
						continue;
					fmt::print("* TEST STONE: before chem42 {} loneliness {}\n", (int)c->getChemical(42), (int)c->getDrive(7));
					stone->queueScript(1, a.get());
					testStoneBy = a.get();
					testStoneAt = (int)world.tickcount;
					break;
				}
		if (!stone)
			fmt::print("* TEST STONE: no stone\n");
	}
	if (testStoneAt >= 0 && (int)world.tickcount == testStoneAt + 5 && testStoneBy)
		if (auto* ca = dynamic_cast<CreatureAgent*>(testStoneBy.get()))
			if (auto* c = dynamic_cast<oldCreature*>(ca->getCreature()))
				fmt::print("* TEST STONE: after chem42 {} loneliness {}\n", (int)c->getChemical(42), (int)c->getDrive(7));
	if (testStoneAt >= 0 && (int)world.tickcount == testStoneAt + 100 && testStoneBy)
		if (auto* ca = dynamic_cast<CreatureAgent*>(testStoneBy.get()))
			if (auto* c = dynamic_cast<oldCreature*>(ca->getCreature()))
				fmt::print("* TEST STONE: later chem42 {} loneliness {}\n", (int)c->getChemical(42), (int)c->getDrive(7));
	if (s_notices.empty())
		return;

	// the newest that fit in the room (at most three), the rest behind "+N".
	// A creature still ill comes first, whatever came after (a player,
	// 2026-11-30: the notice went from the bar while the norn was still ill,
	// pushed behind "+N" by newer notices)
	auto label = [](const lifeLogEntry& e, int i) { return fmt::format("{}: {}##notice{}", kindWord(e.kind), entryName(e), i); };
	const ImGuiStyle& style = ImGui::GetStyle();
	float used = ImGui::CalcTextSize("+99").x + style.FramePadding.x * 2 + style.ItemSpacing.x;
	std::vector<char> ill(s_notices.size()); // (asked once a frame: a world keeps hundreds)
	for (size_t i = 0; i < s_notices.size(); i++)
		ill[i] = stillIll(s_notices[i]);
	// an achievement earned in the last five minutes of play (newest first),
	// then still ill (newest first), then the rest, newest first: a new
	// achievement is not hidden behind a world's illnesses
	auto fresh = [&](int i) {
		const lifeLogEntry& e = s_notices[i];
		return e.kind == lifeLogEntry::achievement && world.worldtickcount >= e.tick && world.worldtickcount - e.tick < 3000;
	};
	std::vector<int> order;
	for (int pass = 2; pass >= 0; pass--)
		for (int i = (int)s_notices.size() - 1; i >= 0; i--)
			if ((fresh(i) ? 2 : ill[i] ? 1 : 0) == pass)
				order.push_back(i);
	std::vector<int> onBar; // (always at least one)
	for (int i : order) {
		if (onBar.size() >= 3)
			break;
		float w = ImGui::CalcTextSize(label(s_notices[i], i).c_str(), nullptr, true).x + style.FramePadding.x * 2 + style.ItemSpacing.x;
		if (used + w > room && !onBar.empty())
			break;
		used += w;
		onBar.push_back(i);
	}
	std::sort(onBar.begin(), onBar.end()); // (the bar keeps them oldest to newest)
	std::vector<int> hiddenAt; // the ones behind "+N", oldest first
	for (int i = 0; i < (int)s_notices.size(); i++)
		if (!std::binary_search(onBar.begin(), onBar.end(), i))
			hiddenAt.push_back(i);
	const int first = (int)hiddenAt.size(); // how many are behind "+N"
	// developer aid: OPENC2E_WATCH_NOTICES=1 prints the bar's notices
	// whenever they change
	static const bool watchNotices = devenv("OPENC2E_WATCH_NOTICES") != nullptr;
	if (watchNotices) {
		static std::string said;
		std::string now;
		for (int i : onBar)
			now += fmt::format(" [{}: {}{}]", kindWord(s_notices[i].kind), entryName(s_notices[i]), ill[i] ? ", still ill" : "");
		now += fmt::format(" +{}", first);
		if (now != said)
			fmt::print("* NOTICES t{} bar:{}\n", world.tickcount, now);
		said = now;
	}
	if (first > 0) {
		std::string more = fmt::format("+{}##morenotices", first);
		bool moreClicked = ImGui::SmallButton(more.c_str());
		// the list stays just above the button, wherever the bar's layout
		// puts it this frame
		s_more_at = ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMin().y - 4);
		if (moreClicked) {
			// a list of the notices not shown, above the button (owner,
			// 2026-11-15: the click made them all disappear into the life log)
			ImGui::OpenPopup("##morenoticelist");
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("%d other notice%s: click to list them; right-click to clear them all", first, first == 1 ? "" : "s");
		// developer aid: OPENC2E_TEST_MORE_NOTICES keeps the list open while
		// five or more notices are hidden, for a snapshot of it
		static bool testMore = devenv("OPENC2E_TEST_MORE_NOTICES") != nullptr;
		if (testMore && first >= 5 && !ImGui::IsPopupOpen("##morenoticelist"))
			ImGui::OpenPopup("##morenoticelist");
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
			s_notice_menu = -1;
			ImGui::OpenPopup("##noticemenu");
		}
	}
	int remove = -1;
	bool clearHidden = false; // "Clear these" in the "+N" list
	// one notice as a coloured button: a click follows it and clears it
	// (a click is enough for every notice, eggs too: owner, 2026-11-13, the
	// Hatchery's Find eggs is for finding eggs later); returns true when
	// clicked. full: as wide as the list it is in
	auto chip = [&](int i, bool full) {
		auto& e = s_notices[i];
		ImVec4 col = e.kind == lifeLogEntry::birth ? ImVec4(0.20f, 0.52f, 0.25f, 1) : e.kind == lifeLogEntry::death ? ImVec4(0.30f, 0.30f, 0.36f, 1)
																: e.kind == lifeLogEntry::eggLaid			? ImVec4(0.62f, 0.50f, 0.18f, 1)
																: e.kind == lifeLogEntry::unconscious		? ImVec4(0.75f, 0.16f, 0.14f, 1)
																: e.kind == lifeLogEntry::cameRound		? ImVec4(0.20f, 0.52f, 0.25f, 1)
															: e.kind == lifeLogEntry::changed			? ImVec4(0.16f, 0.44f, 0.50f, 1)
															: e.kind == lifeLogEntry::together			? ImVec4(0.42f, 0.36f, 0.56f, 1)
															: e.kind == lifeLogEntry::milestone		? ImVec4(0.18f, 0.50f, 0.62f, 1)
															: e.kind == lifeLogEntry::achievement	? ImVec4(0.72f, 0.55f, 0.12f, 1)
																										  : ImVec4(0.70f, 0.30f, 0.50f, 1);
		ImGui::PushStyleColor(ImGuiCol_Button, col);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(col.x + 0.12f, col.y + 0.12f, col.z + 0.12f, 1));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(col.x + 0.2f, col.y + 0.2f, col.z + 0.2f, 1));
		bool clicked = full ? ImGui::Button(label(e, i).c_str(), ImVec2(-FLT_MIN, 0)) : ImGui::SmallButton(label(e, i).c_str());
		ImGui::PopStyleColor(3);
		bool stays = stillIll(e);
		if (clicked) {
			followEntry(e);
			if (!stays) // (an illness notice stays while it is ill)
				remove = i;
		}
		if (ImGui::IsItemHovered()) {
			// what a click does (followEntry)
			const char* does = e.kind == lifeLogEntry::together ? "go to the memorial stone and read it"
							   : e.kind == lifeLogEntry::milestone ? "go there"
							   : e.kind == lifeLogEntry::achievement ? "open the Achievements Kit there"
							   : e.kind == lifeLogEntry::eggLaid ? "go to the egg (or the baby, once it hatches)"
							   : e.kind == lifeLogEntry::death ? "open their page in the Graveyard Kit"
							   : e.kind == lifeLogEntry::pregnancy ? "go to them and open the Breeder's Kit"
							   : e.kind == lifeLogEntry::birth ? "go to them and open the Owner's Kit"
															   : "go to them";
			ImGuiUtils::SetTooltip("%s %s\n%s\nClick to %s; right-click to dismiss it.%s",
				kindWord(e.kind), KitDateText(e.tick).c_str(), entryDetail(e).c_str(), does,
				stays ? "\nIt stays here while the creature is ill." : "");
		}
		return clicked;
	};
	for (int i : onBar) {
		chip(i, false);
		if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
			s_notice_menu = i;
			ImGui::OpenPopup("##noticemenu");
		}
	}
	// the "+N" list: every notice not shown on the bar, newest first, in a
	// window above the button that scrolls when long; each clickable as on
	// the bar, right-click to dismiss one
	ImGui::SetNextWindowPos(s_more_at, ImGuiCond_Always, ImVec2(0, 1));
	if (ImGui::BeginPopup("##morenoticelist", ImGuiWindowFlags_AlwaysAutoResize)) {
		int hidden = first;
		ImGui::TextDisabled("%d other notice%s", hidden, hidden == 1 ? "" : "s");
		float rowH = ImGui::GetFrameHeightWithSpacing();
		// as wide as the longest notice, no wider (owner, 2026-11-15: it was
		// a fixed 420 px, about twice what it needed), with room for the
		// scroll bar when the list scrolls
		float listH = std::min(300.0f, rowH * hidden + 4);
		float w = ImGui::CalcTextSize("Open the life log").x + ImGui::CalcTextSize("Clear these").x + style.FramePadding.x * 4 + style.ItemSpacing.x;
		for (int i : hiddenAt)
			w = std::max(w, ImGui::CalcTextSize(label(s_notices[i], i).c_str(), nullptr, true).x + style.FramePadding.x * 2 + 8);
		if (rowH * hidden + 4 > listH)
			w += style.ScrollbarSize;
		ImGui::BeginChild("##morescroll", ImVec2(w, listH), ImGuiChildFlags_None);
		for (int k = hidden - 1; k >= 0; k--) {
			int i = hiddenAt[k];
			ImGui::PushID(i);
			if (chip(i, true))
				ImGui::CloseCurrentPopup();
			if (ImGui::BeginPopupContextItem("##dismissone")) {
				if (ImGui::MenuItem("Dismiss"))
					remove = i;
				ImGui::EndPopup();
			}
			ImGui::PopID();
		}
		ImGui::EndChild();
		ImGui::Separator();
		if (ImGui::SmallButton("Open the life log")) {
			OpenC2KitAt("owners", "Life log");
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::SmallButton("Clear these")) {
			clearHidden = true;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	// developer aid: OPENC2E_TEST_NOTICE_MENU opens the menu on the newest
	// notice once, for a snapshot of it
	static bool testMenu = devenv("OPENC2E_TEST_NOTICE_MENU") != nullptr;
	if (testMenu && world.tickcount > 30) {
		testMenu = false;
		s_notice_menu = (int)s_notices.size() - 1;
		ImGui::OpenPopup("##noticemenu");
	}
	// right-click on a notice: dismiss it, or clear them all (owner, 2026-11-13)
	bool clearAll = false;
	if (ImGui::BeginPopup("##noticemenu")) {
		if (s_notice_menu >= 0 && s_notice_menu < (int)s_notices.size() && ImGui::MenuItem("Dismiss"))
			remove = s_notice_menu;
		if (ImGui::MenuItem("Clear all"))
			clearAll = true;
		ImGui::EndPopup();
	}
	if (clearAll) {
		s_notices.clear();
		return;
	}
	if (clearHidden) {
		for (int k = (int)hiddenAt.size() - 1; k >= 0; k--)
			s_notices.erase(s_notices.begin() + hiddenAt[k]);
		return;
	}
	if (remove >= 0)
		s_notices.erase(s_notices.begin() + remove);
	// egg notices go once the egg has hatched (the life log keeps them);
	// checked once a world tick, when an egg can hatch, not every frame: each
	// check scans every object and every record (performance, 2026-11-16)
	static unsigned int s_eggs_checked_tick = (unsigned int)-1;
	if (s_eggs_checked_tick == world.tickcount)
		return;
	s_eggs_checked_tick = world.tickcount;
	s_notices.erase(std::remove_if(s_notices.begin(), s_notices.end(), [](const lifeLogEntry& e) {
		return e.kind == lifeLogEntry::eggLaid && !e.child.empty() && !KitEggOf(e.child) && KitHatchedFrom(e.child);
	}), s_notices.end());
}

// ---- Family tree, with each member's photos ---------------------------------------

static monikerData* recordOf(const std::string& mon) {
	return !mon.empty() && world.history->hasMoniker(mon) ? &world.history->getMoniker(mon) : nullptr;
}

static std::shared_ptr<Agent> bodyOf(monikerData* m) {
	Agent* a = m ? m->owner.get() : nullptr;
	if (!a || a->isDying() || !dynamic_cast<CreatureAgent*>(a))
		return nullptr;
	return AgentRef(a).lock();
}

static std::string recordName(monikerData* m) {
	UiLanguage::keep(m->name);
	return m->name.empty() ? fmt::format("Unnamed {}", genusWord(m->genus)) : m->name;
}

// "female adult" (at death, for the dead), then its age or when it died
static std::pair<std::string, std::string> recordStatus(monikerData* m) {
	auto body = bodyOf(m);
	c2Creature* c = body ? KitC2Of(body.get()) : nullptr;
	bool female = c ? c->isFemale() : m->gender == 2;
	const char* sex = c || m->gender > 0 ? (female ? "female " : "male ") : "";
	if (m->died)
		return {fmt::format("died: {}{}", sex, stageWord(m->diedstage)), KitDateText(m->diedtick)};
	if (c) {
		std::string age = KitAgeText(KitAgeTicks(*m));
		age = age.substr(0, age.find(" ("));
		return {fmt::format("{}{}", sex, stageWord((int)c->getStage())), (m->bornknown ? "age " : "at least ") + age};
	}
	// gone without dying: changed in the Metamorph Device, or used up by
	// the gene splicer, if a creature made from it says so
	for (auto& [mon, r] : world.history->all())
		if (r.mother == m->getMonikerName() || r.father == m->getMonikerName()) {
			if (r.metamorph)
				return {"metamorphosed", ""};
			if (r.spliced)
				return {"spliced in the gene lab", ""};
		}
	return {"no longer in the world", ""};
}

// in the player's language (so it is drawn as it is: ImGui::TextAsIs)
static std::string fitText(std::string t, float w) {
	t = UiLanguage::shown(t);
	const ImGui::TextAsIs asIs;
	// (Arabic letters are as wide as they are where they join)
	auto wideness = [](const std::string& text) {
		return ImGui::CalcTextSize(ImGui::g_Mirrored ? PixelText::encode(PixelText::joined(PixelText::decode(text))).c_str() : text.c_str()).x;
	};
	if (wideness(t) <= w)
		return t;
	// (in a longer language, only the first half of "33.8 days / 16 h 5 min")
	if (size_t half = t.find(" / "); UiLanguage::current() != "en" && half != std::string::npos && wideness(t.substr(0, half)) <= w)
		return t.substr(0, half);
	while (!t.empty() && wideness(t + "..") > w) {
		while (t.size() > 1 && (t.back() & 0xC0) == 0x80) // (a letter such as "ü" is two bytes)
			t.pop_back();
		t.pop_back();
	}
	return t + "..";
}

// The tree is laid out as cards in rows, one row per generation: every
// ancestor the records reach above this creature, every descendant below
// (owner, 2026-12-18: "I want it to literally show all generations!"). A
// creature shows up once however many ways it is related (a mother who is
// also the father's mother): its card says every way, and lines from it go
// to each of its children shown.
static const float CARD_W = 184, CARD_GAP = 14, ROW_GAP = 34, SUB_GAP = 14, THUMB_W = 56, THUMB_H = 42, LINE_H = 15, PAD = 5;
// below this zoom the cards are drawn plainer: name only, then boxes only
static const float TREE_COMPACT = 0.55f, TREE_BOXES = 0.2f, TREE_MIN_ZOOM = 0.1f, TREE_MAX_ZOOM = 2.0f;

struct FamilyCard {
	std::string mon; // empty for an unknown parent
	std::vector<std::string> roles; // how it is related, in order
	std::vector<std::string> allRoles; // (every way, when there are too many for the card)
	int gen = 0; // generations above (positive) or below this creature
	int row = 0; // visual row (top first)
	int sub = 0; // in a block of children (many with no children of their own): its line in the block
	bool inBlock = false;
	ImVec2 at, size; // relative to the tree's top-left
	bool self = false;
	// the branch above (ancestors) or below (descendants) it can be folded
	// away; hidden: how many are out of sight while it is
	bool canUp = false, canDown = false, hidUp = false, hidDown = false;
	int hiddenUp = 0, hiddenDown = 0;
	bool died = false; // (when laid out: a death lays the tree out again)
	// this creature's brother or sister: 1 full, 2 half on its mother's side,
	// 3 on its father's, 4 through its sole parent (a clone's); 0 not one
	int sibling = 0;
	bool mate = false; // had young with this creature
	// beside this creature only, as a sibling or mate: not otherwise in the
	// tree (no branch of its own to fold)
	bool side = false;
	float mid() const { return at.x + size.x / 2; }
};

// the tree's zoom (mouse wheel, middle-drag to pan, the slider)
static float s_treeScale = 1;
static ImVec2 sc(ImVec2 v, float k) { return ImVec2(v.x * k, v.y * k); }

// the zoomed-in photo, drawn over the tree
static std::string s_zoom; // whose photo; empty when not zoomed
static int s_zoomPhoto = 0;
static double s_zoomStart = 0;
static ImVec2 s_zoomFrom0, s_zoomFrom1; // the thumbnail it grows out of (screen)
static float s_zoomTreeScroll = 0;

static void zoomTo(const std::string& mon, int photo, ImVec2 from0, ImVec2 from1) {
	s_zoom = mon;
	s_zoomPhoto = photo;
	s_zoomStart = ImGui::GetTime();
	s_zoomFrom0 = from0;
	s_zoomFrom1 = from1;
}

static int femaleOf(monikerData* m) { // 1 female, 0 male, -1 not known
	if (!m)
		return -1;
	auto body = bodyOf(m);
	if (c2Creature* c = body ? KitC2Of(body.get()) : nullptr)
		return c->isFemale() ? 1 : 0;
	return m->gender > 0 ? (m->gender == 2 ? 1 : 0) : -1;
}

static std::string roleText(const std::vector<std::string>& roles) {
	if (roles.empty())
		return "";
	std::string t = roles[0];
	const size_t also = roles.size() - 1; // the roles after "also"
	for (size_t i = 1; i < roles.size(); i++) {
		std::string r = roles[i];
		r[0] = (char)std::tolower((unsigned char)r[0]);
		t += (i == 1 ? ", also " : i < also ? ", " : also > 2 ? ", and " : " and ") + r;
	}
	return t;
}

// the card's text: name and relation beside the thumbnail, then its life
struct CardText {
	std::string name, role, status, when;
	std::string aged; // the dead: their age when they died
	float roleH = LINE_H;
};

// text broken into lines at spaces, or just after a hyphen ("great-great-"
// then "grandmother"), never inside a word unless one is wider than a line
static std::string wrapWords(const std::string& text, float width) {
	std::vector<std::string> words; // each with the space or hyphen after it
	std::string cur;
	for (char ch : text) {
		cur += ch;
		if (ch == ' ' || ch == '-') {
			for (auto& part : ImGuiUtils::BreakableParts(cur))
				words.push_back(part);
			cur.clear();
		}
	}
	if (!cur.empty())
		for (auto& part : ImGuiUtils::BreakableParts(cur))
			words.push_back(part);
	auto trimmed = [](std::string t) {
		while (!t.empty() && t.back() == ' ')
			t.pop_back();
		return t;
	};
	std::string out, line;
	for (auto& w : words) {
		if (line.empty() || ImGui::CalcTextSize(trimmed(line + w).c_str()).x <= width)
			line += w;
		else {
			out += trimmed(line) + "\n";
			line = w;
		}
	}
	return out + trimmed(line);
}

// (measured at the tree's zoom k, with the font scaled to match)
static CardText cardText(const FamilyCard& c, float k = 1) {
	CardText t;
	t.role = wrapWords(UiLanguage::shown(roleText(c.roles)), (recordOf(c.mon) ? CARD_W - THUMB_W - 3 * PAD : CARD_W - 2 * PAD) * k);
	t.roleH = std::max(LINE_H * k, ImGui::CalcTextSize(t.role.c_str()).y);
	if (monikerData* m = recordOf(c.mon)) {
		t.name = recordName(m);
		auto [status, when] = recordStatus(m);
		t.status = m->died && status.rfind("died: ", 0) == 0 ? status.substr(6) : status; // red says it died
		// "Summer, day 4, year 002" in short: "Summer 4, yr 002"
		std::string d = when;
		if (auto k = d.find(", day "); k != std::string::npos)
			d.replace(k, 6, " ");
		if (auto k = d.find(", year "); k != std::string::npos)
			d.replace(k, 7, ", yr ");
		t.when = m->died ? "died " + d : when;
		// their age when they died (owner, 2026-12-18: "The age of deceased
		// creatures does not show in family trees"), in the certificate's
		// and the Graveyard Kit's words; born and died ticks are kept in
		// every record of the dead
		if (m->died) {
			std::string age = KitAgeText(KitAgeTicks(*m), false);
			t.aged = (m->bornknown ? "aged " : "aged at least ") + age;
		}
	}
	return t;
}

static ImVec2 cardSize(const FamilyCard& c) {
	CardText t = cardText(c);
	monikerData* m = recordOf(c.mon);
	if (!m) // unknown: the relation, then "unknown"
		return ImVec2(CARD_W, PAD * 2 + t.roleH + LINE_H);
	float top = std::max(THUMB_H, LINE_H + t.roleH);
	return ImVec2(CARD_W, PAD + top + PAD + (m->died ? 3 : 2) * LINE_H + PAD);
}

// one card: a small photo (click to zoom in), name, relation, life; drawn
// at the tree's zoom k (the child window's font is scaled to match)
// photos read from disk this frame: a big tree brought into view loads its
// thumbnails a few at a time rather than stalling on hundreds at once
static int s_photoLoads = 0;
static int s_photoLoadsFrame = -1;

static Texture treePhoto(const fs::path& path, bool* waiting) {
	if (s_photoLoadsFrame != ImGui::GetFrameCount()) {
		s_photoLoadsFrame = ImGui::GetFrameCount();
		s_photoLoads = 0;
	}
	if (!s_photos.count(path.string()) && ++s_photoLoads > 6) {
		*waiting = true;
		return Texture();
	}
	return KitPhotoTexture(path);
}

// (true when its relation was cut short to fit)
static bool drawCard(const FamilyCard& c, ImVec2 o, bool interactive, float k) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const ImU32 gray = IM_COL32(150, 150, 150, 255), gold = IM_COL32(205, 180, 125, 255);
	monikerData* m = recordOf(c.mon);
	ImVec2 at = o + sc(c.at, k), end = at + sc(c.size, k);
	const bool died = m && m->died;
	ImU32 edge = c.self ? IM_COL32(255, 220, 120, 255) : !m ? IM_COL32(70, 70, 78, 255) : died ? IM_COL32(150, 95, 95, 255) : IM_COL32(90, 90, 100, 255);
	dl->AddRectFilled(at, end, m ? IM_COL32(30, 30, 34, 255) : IM_COL32(24, 24, 27, 255), 4 * k);
	dl->AddRect(at, end, edge, 4 * k, 0, std::max(1.0f, (c.self ? 2.0f : 1.0f) * k));
	// a sibling: a band along the top, the whole width for a full one, half
	// for a half one (on the side of the parent they share); a mate: a pink
	// band along the foot (the Relationships page's mate colour). Drawn at
	// every zoom, so they still tell apart as names or boxes.
	{
		const float band = std::max(2.0f, 3 * k), inset = std::max(2.0f, 4 * k);
		if (c.sibling) {
			float x0 = at.x + inset, x1 = end.x - inset, half = (x1 - x0) / 2;
			if (c.sibling == 2)
				x1 = x0 + half;
			else if (c.sibling == 3)
				x0 = x1 - half;
			else if (c.sibling == 4) {
				x0 += half / 2;
				x1 -= half / 2;
			}
			dl->AddRectFilled(ImVec2(x0, at.y + 1), ImVec2(x1, at.y + 1 + band), IM_COL32(110, 185, 205, 255));
		}
		if (c.mate)
			dl->AddRectFilled(ImVec2(at.x + inset, end.y - 1 - band), ImVec2(end.x - inset, end.y - 1), IM_COL32(240, 90, 150, 255));
	}
	ImFont* font = ImGui::GetFont();
	float fs = ImGui::GetFontSize();
	const float pad = PAD * k, line = LINE_H * k, tw = THUMB_W * k, th = THUMB_H * k, cw = CARD_W * k;
	// zoomed far out: boxes alone, then the name alone (hover for the rest)
	if (k < TREE_BOXES)
		return false;
	if (k < TREE_COMPACT) {
		std::string name = m ? recordName(m) : "unknown";
		// (a default name too long: its number, "Norn 0668" as "0668")
		if (ImGui::CalcTextSize(name.c_str()).x > cw - 4 && name.find(' ') != std::string::npos)
			name = name.substr(name.rfind(' ') + 1);
		float y = std::max(1.0f, (end.y - at.y - fs) / 2);
		const ImGui::TextAsIs asIs;
		dl->AddText(font, fs, at + ImVec2(2, std::min(y, pad)), m ? (died ? IM_COL32(210, 170, 170, 255) : IM_COL32(235, 235, 235, 255)) : gray,
			fitText(name, cw - 4).c_str());
		// and their age (at death, for the dead), in days, if there is room
		if (m && end.y - at.y >= 2 * fs + pad + 4) {
			std::string age = (died ? "aged " : "age ") + KitDayCount(KitAgeTicks(*m));
			dl->AddText(font, fs, at + ImVec2(2, std::min(y, pad) + fs + 2), died ? IM_COL32(210, 120, 120, 255) : gray, fitText(age, cw - 4).c_str());
		}
		return false;
	}
	CardText t = cardText(c, k);
	if (!m) {
		dl->AddText(font, fs, at + ImVec2(pad + 1, pad), gold, t.role.c_str());
		dl->AddText(font, fs, at + ImVec2(pad + 1, std::max(pad + line, c.size.y * k - pad - line)), gray, "unknown");
		return false;
	}
	ImGui::PushID(c.mon.c_str());
	bool cut = false;
	int n = (int)m->photos.size();
	ImVec2 tp = at + ImVec2(pad, pad);
	bool waiting = false;
	Texture tex = n ? treePhoto(engine.currentworlddir / m->photos[n - 1], &waiting) : Texture();
	if (tex) {
		dl->AddImage(tex.as<ImTextureID>(), tp, tp + ImVec2(tw, th));
		if (n > 1) { // how many there are
			std::string count = std::to_string(n);
			ImVec2 cs = ImGui::CalcTextSize(count.c_str());
			ImVec2 cp = tp + ImVec2(tw - cs.x - 3 * k, th - cs.y - 1 * k);
			dl->AddRectFilled(cp - ImVec2(3 * k, 1 * k), cp + cs + ImVec2(2 * k, 0), IM_COL32(0, 0, 0, 170), 3 * k);
			dl->AddText(font, fs, cp, IM_COL32(235, 235, 235, 255), count.c_str());
		}
	} else {
		dl->AddRectFilled(tp, tp + ImVec2(tw, th), IM_COL32(18, 18, 20, 255));
		const char* none = waiting ? "" : n ? "missing" : "none";
		ImVec2 ns = ImGui::CalcTextSize(none);
		dl->AddText(font, fs, tp + ImVec2((tw - ns.x) / 2, (th - ns.y) / 2), IM_COL32(110, 110, 110, 255), none);
	}
	dl->AddRect(tp, tp + ImVec2(tw, th), IM_COL32(70, 70, 78, 255));
	if (interactive) {
		ImGui::SetCursorScreenPos(tp);
		if (ImGui::InvisibleButton("photo", ImVec2(tw, th)) && tex)
			zoomTo(c.mon, n - 1, tp, tp + ImVec2(tw, th));
		if (ImGui::IsItemHovered()) {
			if (tex)
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			ImGuiUtils::SetTooltip(tex ? "%s: click to zoom in (%d photo%s)" : "%s: no photos yet", t.name.c_str(), n, n == 1 ? "" : "s");
		}
	}
	auto body = bodyOf(m);
	bool go = interactive && body && !c.self && !m->died;
	float tx = pad * 2 + tw;
	float goW = go ? ImGui::CalcTextSize("Go").x + ImGui::GetStyle().FramePadding.x * 2 + 4 * k : 0;
	ImGui::g_TextAsIs++; // (all of it is in the player's language already)
	dl->AddText(font, fs, at + ImVec2(tx, pad), m->died ? IM_COL32(200, 200, 200, 255) : IM_COL32(240, 240, 240, 255),
		fitText(t.name, cw - tx - pad - goW).c_str());
	// its life at the card's foot; the relation between, as many lines of
	// it as there is room for (the card was measured at 100%: another zoom's
	// font may wrap it longer)
	float y = c.size.y * k - pad - (m->died ? 3 : 2) * line;
	{
		std::stringstream lines(t.role);
		std::string ln;
		float ry = pad + line;
		cut = false;
		const float lh = ImGui::GetTextLineHeight();
		while (std::getline(lines, ln)) {
			const bool more = lines.peek() != EOF;
			const float limit = std::max(y - pad, th + pad); // (beside the photo, at least)
			if (ry + lh > limit + 1)
				break;
			if (more && ry + 2 * lh > limit + 1) { // the last line there is room for
				ln = fitText(ln + "..", cw - tx - pad);
				cut = true;
			}
			dl->AddText(font, fs, at + ImVec2(tx, ry), gold, ln.c_str());
			ry += lh;
		}
	}
	ImU32 sub = m->died ? IM_COL32(210, 120, 120, 255) : gray;
	const float wide = cw - (UiLanguage::current() == "en" ? 2 : 1.5f) * pad; // ("Alter 81,5 Tage / 40h 46m" just fits)
	dl->AddText(font, fs, at + ImVec2(pad + 1, y), sub, fitText(t.status, wide).c_str());
	dl->AddText(font, fs, at + ImVec2(pad + 1, y + line), sub, fitText(t.when, wide).c_str());
	if (!t.aged.empty())
		dl->AddText(font, fs, at + ImVec2(pad + 1, y + 2 * line), sub, fitText(t.aged, wide).c_str());
	ImGui::g_TextAsIs--;
	if (go) {
		ImGui::SetCursorScreenPos(at + ImVec2(cw - pad - goW + 4 * k, pad - 2 * k));
		if (ImGui::SmallButton("Go"))
			KitGoTo(body);
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Select %s and go to them", t.name.c_str());
	}
	ImGui::PopID();
	return cut;
}

// a line from a parent's card down to a child's (in tree units)
struct FamilyLine {
	int p = 0, c = 0; // parent card, child card
	bool tree = true; // false: another way the two are related (inbreeding), drawn fainter
	std::vector<ImVec2> pts;
	ImVec2 lo, hi; // its bounds
};

struct FamilyLayout {
	std::vector<FamilyCard> cards;
	std::vector<FamilyLine> lines;
	std::vector<float> rowTop, rowBottom;
	float width = 0, height = 0;
	int up = 0, down = 0; // generations shown above and below this creature
	int ancestors = 0, descendants = 0; // known creatures shown
	int siblings = 0, halfSiblings = 0, mates = 0; // this creature's, shown (wherever their card is)
	int sideSiblings = 0; // siblings with a card only as such (not also an ancestor or descendant)
	int siblingsFolded = 0, matesFolded = 0; // this creature's, out of sight with its ancestors or descendants
	int self = 0; // this creature's card
};

// branches folded away: whose ancestors, whose descendants are out of sight,
// for the creature whose tree is shown (s_treeSubject); each creature's are
// kept while the world is open, and in kits.ini (owner, 2026-12-19: "Keep
// folds open": they were cleared whenever another creature's tree opened)
static std::set<std::string> s_hideUp, s_hideDown;
static unsigned int s_hideVersion = 0;
static std::string s_treeSubject;
static std::map<std::string, std::pair<std::set<std::string>, std::set<std::string>>> s_treeFolds; // by tree

// the shown tree's folds changed: kept for it, and the layout redone
static void foldsChanged() {
	s_hideVersion++;
	if (!s_treeSubject.empty()) {
		if (s_hideUp.empty() && s_hideDown.empty())
			s_treeFolds.erase(s_treeSubject);
		else
			s_treeFolds[s_treeSubject] = {s_hideUp, s_hideDown};
	}
	if (ImGui::GetCurrentContext())
		ImGui::MarkIniSettingsDirty();
}

// another creature's tree: its own folds, as it was left
static void showTreeOf(const std::string& self) {
	s_treeSubject = self;
	s_hideUp.clear();
	s_hideDown.clear();
	if (auto it = s_treeFolds.find(self); it != s_treeFolds.end()) {
		s_hideUp = it->second.first;
		s_hideDown = it->second.second;
	}
	s_hideVersion++;
}

void KitTreeFoldsReadLine(const char* line) {
	std::string l = line;
	const size_t sp = l.find(' ');
	if (sp == std::string::npos || sp == 0)
		return;
	auto& f = s_treeFolds[l.substr(0, sp)];
	FamilyRelations::parseFoldList(l.substr(sp + 1), f.first, f.second);
	if (f.first.empty() && f.second.empty())
		s_treeFolds.erase(l.substr(0, sp));
}

void KitTreeFoldsWrite(ImGuiTextBuffer* buf) {
	for (auto& [mon, f] : s_treeFolds) {
		// (creatures no longer on record: left out)
		if (world.history && !world.history->hasMoniker(mon))
			continue;
		std::string list = FamilyRelations::foldList(f.first, f.second);
		if (!list.empty())
			buf->appendf("TreeFold=%s %s\n", mon.c_str(), list.c_str());
	}
}

// "great-", "great-great-", "3x great-"
static std::string greats(int n) {
	return n <= 0 ? "" : n == 1 ? "great-" : n == 2 ? "great-great-" : fmt::format("{}x great-", n);
}

static std::string capital(std::string s) {
	if (!s.empty())
		s[0] = (char)std::toupper((unsigned char)s[0]);
	return s;
}

// An ancestor's relation, from every way it is one: {generations up, side,
// last}. Side: 1 through the mother, 2 the father, 3 through a sole parent
// (a clone's), 4 through a former self (the Metamorph Device). Last: 1 it
// is a mother, 0 a father, 2 a sole parent.
static std::vector<std::string> ancestorRoles(const std::set<std::array<int, 3>>& ways) {
	static const char* const prefix[] = {"", "Mother's", "Father's", "Parent's", "Former self's"};
	auto noun = [](int last) { return last == 1 ? "mother" : last == 0 ? "father" : "parent"; };
	std::vector<std::string> out;
	std::set<std::pair<int, int>> done; // {generations, last} said "on both sides"
	for (auto& w : ways) {
		const int d = w[0], side = w[1], last = w[2];
		if (d == 1) {
			out.push_back(side == 1 ? "Mother" : side == 2 ? "Father" : side == 3 ? "Sole parent" : "Former self");
			continue;
		}
		const bool both = (side == 1 || side == 2) && ways.count({d, 1, last}) && ways.count({d, 2, last});
		if (both) {
			if (done.insert({d, last}).second)
				out.push_back(capital(greats(d - 2) + "grand" + noun(last)) + " on both sides");
			continue;
		}
		if (d == 2)
			out.push_back(fmt::format("{} {}", prefix[std::clamp(side, 1, 4)], last == 2 ? "sole parent" : noun(last)));
		else
			out.push_back(capital(greats(d - 2) + "grand" + noun(last)) + (side == 1 ? " (mother's side)" : side == 2 ? " (father's side)" : ""));
	}
	return out;
}

// a descendant's: generations down, and whether it is this creature's own
// later self (the Metamorph Device)
static std::vector<std::string> descendantRoles(const std::set<int>& ways, int female, bool laterSelf) {
	std::vector<std::string> out;
	const char* kid = female == 1 ? "daughter" : female == 0 ? "son" : "child";
	for (int d : ways) {
		if (d == 1 && laterSelf)
			out.push_back("Later self");
		else
			out.push_back(capital(greats(d - 2) + (d >= 2 ? "grand" : "") + kid));
	}
	return out;
}

// many ways (a long-inbred line): the nearest, then how many more (all of
// them on hovering the card)
static void capRoles(FamilyCard& c) {
	if (c.roles.size() > 2) {
		c.allRoles = c.roles;
		c.roles = {c.roles[0], fmt::format("related in {} more ways", c.allRoles.size() - 1)};
	}
}

// Places a row's items, in order, as near where each wants to be as they
// can be without overlapping (least squares: the pool-adjacent-violators
// way). In columns (a card and its gap); widths in columns too.
static std::vector<float> packRow(const std::vector<float>& want, const std::vector<float>& width) {
	const size_t n = want.size();
	std::vector<float> c(n, 0); // each one's least distance from the first
	for (size_t i = 1; i < n; i++)
		c[i] = c[i - 1] + (width[i - 1] + width[i]) / 2;
	struct Pool {
		double sum;
		int n;
		double mean() const { return sum / n; }
	};
	std::vector<Pool> pools;
	for (size_t i = 0; i < n; i++) {
		pools.push_back({want[i] - c[i], 1});
		while (pools.size() > 1 && pools[pools.size() - 2].mean() > pools.back().mean()) {
			pools[pools.size() - 2].sum += pools.back().sum;
			pools[pools.size() - 2].n += pools.back().n;
			pools.pop_back();
		}
	}
	std::vector<float> x;
	for (auto& p : pools)
		for (int i = 0; i < p.n; i++)
			x.push_back((float)p.mean() + c[x.size()]);
	return x;
}

// Lays the cards out a row per generation, this creature's alone in its
// row, working outward: each ancestor wants to be over its children shown
// (a mother to the left, a father to the right), each descendant under the
// parent it hangs from (the nearest way it is related; any other way gets a
// line of its own), brothers and sisters side by side, oldest first; then
// each row is packed as tight as it goes, so a family of hundreds is only
// as wide as its widest generation.
static FamilyLayout layOutFamily(const std::string& self) {
	FamilyLayout L;
	auto& cards = L.cards;
	std::map<std::string, int> index;
	auto addCard = [&](const std::string& mon) {
		FamilyCard c;
		c.mon = mon;
		cards.push_back(c);
		if (!mon.empty())
			index[mon] = (int)cards.size() - 1;
		return (int)cards.size() - 1;
	};
	// every creature's children, oldest first
	std::map<std::string, std::vector<std::string>> kidsOf;
	for (auto& [mon, r] : world.history->all()) {
		if (!r.mother.empty() && r.mother != mon)
			kidsOf[r.mother].push_back(mon);
		if (!r.father.empty() && r.father != r.mother && r.father != mon)
			kidsOf[r.father].push_back(mon);
	}
	for (auto& [p, ks] : kidsOf)
		std::stable_sort(ks.begin(), ks.end(), [](auto& x, auto& y) { return recordOf(x)->borntick < recordOf(y)->borntick; });
	// its known parents, mother first (a sole parent once)
	auto parentsOf = [](const std::string& mon) {
		std::vector<std::string> v;
		if (monikerData* r = recordOf(mon)) {
			if (r->mother != mon && recordOf(r->mother))
				v.push_back(r->mother);
			if (r->father != mon && r->father != r->mother && recordOf(r->father))
				v.push_back(r->father);
		}
		return v;
	};
	auto childrenOf = [&](const std::string& mon) -> const std::vector<std::string>& {
		static const std::vector<std::string> none;
		auto it = kidsOf.find(mon);
		return it == kidsOf.end() ? none : it->second;
	};
	// everyone reachable through a creature, up or down (to count a folded
	// branch)
	auto reach = [&](const std::string& from, bool upward) {
		std::set<std::string> seen;
		std::vector<std::string> todo = {from};
		while (!todo.empty()) {
			std::string x = todo.back();
			todo.pop_back();
			for (auto& y : upward ? parentsOf(x) : childrenOf(x))
				if (y != from && seen.insert(y).second)
					todo.push_back(y);
		}
		return seen;
	};

	// ancestors, breadth first; upKids: each one's children among them
	std::vector<std::string> upOrder = {self};
	std::set<std::string> upSet = {self};
	std::map<std::string, std::vector<std::string>> upKids;
	for (size_t i = 0; i < upOrder.size(); i++) {
		const std::string x = upOrder[i];
		if (s_hideUp.count(x))
			continue;
		for (auto& p : parentsOf(x)) {
			upKids[p].push_back(x);
			if (upSet.insert(p).second)
				upOrder.push_back(p);
		}
	}
	// generations: an ancestor sits a row above its highest child shown
	std::map<std::string, int> upGen;
	std::function<int(const std::string&)> genUp = [&](const std::string& a) -> int {
		if (auto it = upGen.find(a); it != upGen.end())
			return it->second;
		upGen[a] = 0; // (a loop in damaged records ends here)
		int g = 0;
		for (auto& k : upKids[a])
			g = std::max(g, genUp(k) + 1);
		return upGen[a] = g;
	};
	// descendants, the same way down (none that is also an ancestor, which
	// only damaged records could give)
	std::vector<std::string> downOrder = {self};
	std::set<std::string> downSet = {self};
	std::map<std::string, std::vector<std::string>> downParents;
	for (size_t i = 0; i < downOrder.size(); i++) {
		const std::string x = downOrder[i];
		if (s_hideDown.count(x))
			continue;
		for (auto& ch : childrenOf(x)) {
			if (upSet.count(ch))
				continue;
			downParents[ch].push_back(x);
			if (downSet.insert(ch).second)
				downOrder.push_back(ch);
		}
	}
	std::map<std::string, int> downGen;
	std::function<int(const std::string&)> genDown = [&](const std::string& d) -> int {
		if (auto it = downGen.find(d); it != downGen.end())
			return it->second;
		downGen[d] = 0;
		int g = 0;
		for (auto& p : downParents[d])
			g = std::max(g, genDown(p) + 1);
		return downGen[d] = g;
	};

	// the cards: this creature, its ancestors nearest first, its descendants
	const int me = addCard(self);
	cards[me].self = true;
	L.self = me;
	std::vector<std::string> ups(upOrder.begin() + 1, upOrder.end());
	std::stable_sort(ups.begin(), ups.end(), [&](auto& a, auto& b) { return genUp(a) < genUp(b); });
	// each hangs from the first of its children a row below it
	std::map<std::string, std::string> upHang;
	for (auto& a : ups)
		for (auto& k : upKids[a])
			if (genUp(k) == genUp(a) - 1 && (k == self || upHang.count(k))) {
				upHang[a] = k;
				break;
			}
	for (auto& a : ups)
		if (upHang.count(a))
			cards[addCard(a)].gen = genUp(a);
	std::vector<std::string> downs(downOrder.begin() + 1, downOrder.end());
	std::stable_sort(downs.begin(), downs.end(), [&](auto& a, auto& b) { return genDown(a) < genDown(b); });
	std::map<std::string, std::string> downHang; // from the first of its parents a row above
	for (auto& d : downs)
		for (auto& p : downParents[d])
			if (genDown(p) == genDown(d) - 1 && (p == self || downHang.count(p))) {
				downHang[d] = p;
				break;
			}
	for (auto& d : downs)
		if (downHang.count(d))
			cards[addCard(d)].gen = -genDown(d);

	// how each is related, from the ways its children (up) or parents
	// (down) are
	std::map<std::string, std::set<std::array<int, 3>>> upWays;
	upWays[self].insert({0, 0, -1});
	for (auto& a : ups) {
		if (!index.count(a))
			continue;
		for (auto& x : upKids[a]) {
			monikerData* xr = recordOf(x);
			if (!xr || !upWays.count(x))
				continue;
			const bool sole = xr->mother == xr->father;
			const int last = sole ? 2 : a == xr->mother ? 1 : 0;
			for (auto& w : upWays[x]) {
				const int side = w[0] > 0 ? w[1] : sole ? (xr->metamorph ? 4 : 3) : last == 1 ? 1 : 2;
				upWays[a].insert({w[0] + 1, side, last});
			}
		}
		cards[index[a]].roles = ancestorRoles(upWays[a]);
	}
	std::map<std::string, std::set<int>> downWays;
	downWays[self] = {0};
	for (auto& d : downs) {
		if (!index.count(d))
			continue;
		for (auto& p : downParents[d])
			if (downWays.count(p))
				for (int w : downWays[p])
					downWays[d].insert(w + 1);
		monikerData* dr = recordOf(d);
		cards[index[d]].roles = descendantRoles(downWays[d], femaleOf(dr), dr && dr->metamorph && dr->mother == self);
	}
	cards[me].roles = {"This creature"};

	// its brothers and sisters, and its mates, in its own row (owner,
	// 2026-12-19: "Add siblings and mates"). This creature's only: an
	// ancestor's siblings and mates (aunts, great-uncles, step-grandparents)
	// would multiply a tree of hundreds; the Go button on a living one's
	// card shows its own tree. Siblings hang from the parents, so they fold
	// away with this creature's ancestors; mates go down to the young they
	// had together, so they fold away with its descendants. One already in
	// the tree another way (inbreeding) keeps its card and gains the role.
	FamilyRelations::Records recs;
	for (auto& [mon, r] : world.history->all()) {
		auto& p = recs[mon];
		p.mother = r.mother;
		p.father = r.father;
		p.born = r.borntick;
		p.metamorph = r.metamorph;
		p.spliced = r.spliced;
	}
	const auto sibs = FamilyRelations::siblingsOf(recs, self);
	const auto mates = FamilyRelations::matesOf(recs, self);
	std::vector<int> sideSibs[3]; // half on the mother's side, full, half on the father's
	std::vector<int> sideMates;
	int sibsHidden = 0, matesHidden = 0;
	for (auto& s : sibs) {
		if (s_hideUp.count(self)) {
			sibsHidden += !index.count(s.mon);
			L.siblingsFolded++;
			continue;
		}
		const int kind = s.kind == FamilyRelations::SiblingKind::full ? 1 : s.kind == FamilyRelations::SiblingKind::halfMother ? 2 : s.kind == FamilyRelations::SiblingKind::halfFather ? 3 : 4;
		const int female = femaleOf(recordOf(s.mon));
		std::string role = kind == 1 ? (female == 1 ? "Sister" : female == 0 ? "Brother" : "Sibling")
									 : (female == 1 ? "Half-sister" : female == 0 ? "Half-brother" : "Half-sibling");
		if (kind == 2)
			role += " (mother's side)";
		else if (kind == 3)
			role += " (father's side)";
		int ci;
		if (auto it = index.find(s.mon); it != index.end())
			ci = it->second;
		else {
			ci = addCard(s.mon);
			cards[ci].side = true;
			sideSibs[kind == 1 ? 1 : kind == 3 ? 2 : 0].push_back(ci);
			L.sideSiblings++;
		}
		cards[ci].sibling = kind;
		cards[ci].roles.push_back(role);
		L.siblings++;
		L.halfSiblings += kind != 1;
	}
	for (auto& mt : mates) {
		if (s_hideDown.count(self)) {
			matesHidden += !index.count(mt.mon);
			L.matesFolded++;
			continue;
		}
		std::string role = fmt::format("{} ({} {})", mt.allSpliced ? "Gene-lab partner" : "Mate", mt.children, mt.children == 1 ? "child" : "children");
		int ci;
		if (auto it = index.find(mt.mon); it != index.end())
			ci = it->second;
		else {
			ci = addCard(mt.mon);
			cards[ci].side = true;
			sideMates.push_back(ci);
		}
		cards[ci].mate = true;
		cards[ci].roles.push_back(role);
		L.mates++;
	}
	for (size_t i = 0; i < cards.size(); i++)
		if ((int)i != me)
			capRoles(cards[i]);

	// an unknown parent (one of a pair not on record) gets a card of its own
	// above its child
	struct Unknown {
		int card, child;
		bool mother;
	};
	std::vector<Unknown> unknownOf;
	{
		std::vector<std::string> withParents = {self};
		for (auto& a : ups)
			if (index.count(a))
				withParents.push_back(a);
		for (auto& x : withParents) {
			const int xi = index[x];
			monikerData* xr = recordOf(x);
			if (s_hideUp.count(x) || !xr || xr->mother == xr->father)
				continue;
			const bool hasM = recordOf(xr->mother) != nullptr, hasF = recordOf(xr->father) != nullptr;
			if (hasM == hasF) // (both known, or neither: none shown)
				continue;
			int u = addCard("");
			cards[u].gen = cards[xi].gen + 1;
			auto& ways = upWays[x];
			auto w = ways.empty() ? std::array<int, 3>{0, 0, -1} : *ways.begin();
			const int last = hasM ? 0 : 1;
			const int side = w[0] > 0 ? w[1] : last == 1 ? 1 : 2;
			cards[u].roles = ancestorRoles({std::array<int, 3>{w[0] + 1, side, last}});
			unknownOf.push_back({u, xi, !hasM});
		}
	}
	int top = 0, bottom = 0;
	for (auto& c : cards) {
		top = std::max(top, c.gen);
		bottom = std::min(bottom, c.gen);
	}
	L.up = top;
	L.down = -bottom;
	std::vector<float> xs(cards.size(), 0); // in columns

	// above: each ancestor over the children it has shown, mother to the left
	std::vector<std::vector<std::pair<int, float>>> over(cards.size()); // its children's cards, and its side of them
	for (size_t i = 0; i < cards.size(); i++) {
		monikerData* r = recordOf(cards[i].mon);
		if (!r || cards[i].gen < 0 || cards[i].side) // (siblings beside this creature: the parents stay over it)
			continue;
		for (auto& p : parentsOf(cards[i].mon))
			if (auto pi = index.find(p); pi != index.end() && cards[pi->second].gen > cards[i].gen)
				over[pi->second].push_back({(int)i, r->mother == r->father ? 0.0f : p == r->mother ? -0.5f : 0.5f});
	}
	for (auto& u : unknownOf)
		over[u.card].push_back({u.child, u.mother ? -0.5f : 0.5f});

	// this creature's row: half siblings on its mother's side at the far
	// left, then its full siblings, oldest first; itself; its mates, in the
	// order of their first young together; half siblings on its father's
	// side at the far right. More than four siblings of a kind go in a block
	// of two lines (a squarer one, as children's blocks are, set the row of
	// young far below: 30 half siblings four lines deep put a creature's
	// children three card-heights further down); mates stay in line (lines
	// run down from each to its young).
	{
		auto place = [&](const std::vector<int>& group, bool block, float& edge, bool left) {
			if (group.empty())
				return;
			const int n = (int)group.size();
			const int cols = block && n > 4 ? std::max(4, (n + 1) / 2) : n;
			const float wide = (float)std::min(n, cols);
			const float x0 = left ? edge - wide : edge;
			edge = left ? x0 : edge + wide;
			for (int j = 0; j < n; j++) {
				FamilyCard& c = cards[group[j]];
				xs[group[j]] = x0 + (j % cols) + 0.5f;
				if (cols < n) {
					c.sub = j / cols;
					c.inBlock = true;
				}
			}
		};
		float left = xs[me] - 0.5f, right = xs[me] + 0.5f;
		place(sideSibs[1], true, left, true);
		place(sideSibs[0], true, left, true);
		place(sideMates, false, right, false);
		place(sideSibs[2], true, right, false);
	}
	for (int g = 1; g <= top; g++) {
		std::vector<int> row;
		std::vector<float> want;
		for (size_t i = 0; i < cards.size(); i++)
			if (cards[i].gen == g) {
				float sum = 0;
				for (auto& [ch, side] : over[i])
					sum += xs[ch] + side;
				row.push_back((int)i);
				want.push_back(over[i].empty() ? 0 : sum / over[i].size());
			}
		std::vector<int> order(row.size());
		for (size_t i = 0; i < order.size(); i++)
			order[i] = (int)i;
		std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return want[a] < want[b]; });
		std::vector<float> w, wd;
		for (int o : order) {
			w.push_back(want[o]);
			wd.push_back(1);
		}
		std::vector<float> x = packRow(w, wd);
		for (size_t i = 0; i < order.size(); i++)
			xs[row[order[i]]] = x[i];
	}

	// below: each one's children side by side under it, oldest first; those
	// with none of their own shown go in a block, a few abreast, when there
	// are more than four (as the tree's first rows of children went four to
	// a row), rather than in one row as wide as all of them
	std::set<std::string> hasKidsShown;
	for (auto& d : downs)
		if (index.count(d))
			for (auto& p : downParents[d])
				hasKidsShown.insert(p);
	std::map<int, std::vector<int>> under; // a parent's card: the children hanging from it
	for (auto& d : downs)
		if (index.count(d))
			under[index[downHang[d]]].push_back(index[d]);
	struct Item {
		std::vector<int> cards; // one, or a block's
		int cols = 1;
		float want = 0;
		float width() const { return (float)std::min((int)cards.size(), cols); }
	};
	for (int g = -1; g >= bottom; g--) {
		std::vector<int> parents; // the row above's, left to right
		for (auto& [pi, ks] : under)
			if (cards[pi].gen == g + 1)
				parents.push_back(pi);
		std::stable_sort(parents.begin(), parents.end(), [&](int a, int b) { return xs[a] < xs[b]; });
		// (this creature's young by each mate beside it: under the middle
		// of the two, a mate's nearest; any others under it)
		struct Group {
			float at;
			std::vector<int> ks;
		};
		std::vector<Group> groups;
		for (int pi : parents) {
			auto ks = under[pi];
			std::stable_sort(ks.begin(), ks.end(), [&](int a, int b) { return recordOf(cards[a].mon)->borntick < recordOf(cards[b].mon)->borntick; });
			if (pi != me) {
				groups.push_back({xs[pi], ks});
				continue;
			}
			std::vector<Group> mineByMate;
			for (int k : ks) {
				monikerData* kr = recordOf(cards[k].mon);
				const std::string other = kr->mother == self ? kr->father : kr->mother;
				float at = xs[me];
				if (auto it = index.find(other); other != self && it != index.end() && cards[it->second].mate && cards[it->second].gen == 0)
					at = (xs[me] + xs[it->second]) / 2;
				auto g = std::find_if(mineByMate.begin(), mineByMate.end(), [&](const Group& x) { return x.at == at; });
				if (g == mineByMate.end())
					mineByMate.push_back({at, {k}});
				else
					g->ks.push_back(k);
			}
			std::stable_sort(mineByMate.begin(), mineByMate.end(), [](const Group& a, const Group& b) { return a.at < b.at; });
			groups.insert(groups.end(), mineByMate.begin(), mineByMate.end());
		}
		std::vector<Item> items;
		for (auto& grp : groups) {
			const auto& ks = grp.ks;
			std::vector<Item> mine;
			Item block;
			for (int k : ks) {
				if (hasKidsShown.count(cards[k].mon))
					mine.push_back({{k}});
				else
					block.cards.push_back(k);
			}
			if (block.cards.size() > 4) {
				block.cols = std::clamp((int)std::ceil(std::sqrt((double)block.cards.size())), 4, 8);
				mine.push_back(block);
			} else // a few: in birth order with the rest
				for (int k : ks)
					if (!hasKidsShown.count(cards[k].mon)) {
						auto at = std::find_if(mine.begin(), mine.end(), [&](const Item& it) { return recordOf(cards[it.cards[0]].mon)->borntick > recordOf(cards[k].mon)->borntick; });
						mine.insert(at, Item{{k}});
					}
			float total = 0;
			for (auto& it : mine)
				total += it.width();
			float at = grp.at - total / 2;
			for (auto& it : mine) {
				it.want = at + it.width() / 2;
				at += it.width();
				items.push_back(it);
			}
		}
		std::vector<float> w, wd;
		for (auto& it : items) {
			w.push_back(it.want);
			wd.push_back(it.width());
		}
		std::vector<float> x = packRow(w, wd);
		for (size_t i = 0; i < items.size(); i++) {
			const Item& it = items[i];
			const int n = (int)it.cards.size(), wide = (int)it.width();
			for (int j = 0; j < n; j++) {
				FamilyCard& c = cards[it.cards[j]];
				xs[it.cards[j]] = x[i] - wide / 2.0f + (j % it.cols) + 0.5f;
				if (n > 1) {
					c.sub = j / it.cols;
					c.inBlock = true;
				}
			}
		}
	}

	// rows, top first
	const float col = CARD_W + CARD_GAP;
	const int nrows = top - bottom + 1;
	std::vector<float> rowH(nrows, 0);
	std::vector<int> rowSubs(nrows, 0);
	float minX = 0, maxX = CARD_W;
	for (size_t i = 0; i < cards.size(); i++) {
		FamilyCard& c = cards[i];
		c.row = top - c.gen;
		c.size = cardSize(c);
		c.at.x = xs[i] * col - CARD_W / 2;
		rowH[c.row] = std::max(rowH[c.row], c.size.y);
		rowSubs[c.row] = std::max(rowSubs[c.row], c.sub);
		minX = std::min(minX, c.at.x);
		maxX = std::max(maxX, c.at.x + CARD_W);
	}
	float y = 0;
	for (int r = 0; r < nrows; r++) {
		L.rowTop.push_back(y);
		y += rowH[r] + rowSubs[r] * (rowH[r] + SUB_GAP);
		L.rowBottom.push_back(y);
		y += ROW_GAP;
	}
	for (auto& c : cards) {
		c.at.x -= minX;
		c.at.y = L.rowTop[c.row] + c.sub * (rowH[c.row] + SUB_GAP);
		monikerData* m = recordOf(c.mon);
		c.died = m && m->died;
		if (m && c.gen >= 0 && !c.side) {
			c.canUp = !parentsOf(c.mon).empty();
			c.hidUp = c.canUp && s_hideUp.count(c.mon);
		}
		if (m && c.gen <= 0 && !c.side) {
			c.canDown = !childrenOf(c.mon).empty();
			c.hidDown = c.canDown && s_hideDown.count(c.mon);
		}
		if (c.hidUp)
			for (auto& a : reach(c.mon, true))
				c.hiddenUp += !index.count(a);
		if (c.hidDown)
			for (auto& d : reach(c.mon, false))
				c.hiddenDown += !index.count(d);
		if (c.self) { // (its siblings fold with its ancestors, its mates with its descendants)
			c.hiddenUp += sibsHidden;
			c.hiddenDown += matesHidden;
		}
		if (m && !c.self && !c.side)
			(c.gen > 0 ? L.ancestors : L.descendants)++;
	}
	L.width = maxX - minX;
	L.height = y - ROW_GAP;

	// the lines: every parent shown to every child shown; the one each hangs
	// from is the tree's own, any other a second way they are related
	std::vector<std::vector<std::pair<float, float>>> rowSpans(nrows); // the cards across each row
	for (auto& c : cards)
		rowSpans[c.row].push_back({c.at.x, c.at.x + c.size.x});
	for (auto& r : rowSpans) {
		std::sort(r.begin(), r.end());
		r.erase(std::unique(r.begin(), r.end()), r.end());
	}
	auto clear = [&](float x, int r0, int r1) { // no card across x in rows r0-r1
		for (int r = r0; r <= r1; r++) {
			auto& sp = rowSpans[r];
			auto it = std::lower_bound(sp.begin(), sp.end(), x - 6, [](const std::pair<float, float>& s, float v) { return s.second < v; });
			if (it != sp.end() && it->first < x + 6)
				return false;
		}
		return true;
	};
	// each card's track: its place in its row, in turn
	const int TRACKS = 4;
	std::vector<int> track_(cards.size(), 0);
	{
		std::vector<int> byX(cards.size());
		for (size_t i = 0; i < byX.size(); i++)
			byX[i] = (int)i;
		std::stable_sort(byX.begin(), byX.end(), [&](int a, int b) { return cards[a].row != cards[b].row ? cards[a].row < cards[b].row : cards[a].at.x < cards[b].at.x; });
		for (size_t i = 0, n = 0; i < byX.size(); i++, n++) {
			if (i && cards[byX[i]].row != cards[byX[i - 1]].row)
				n = 0;
			track_[byX[i]] = (int)(n % TRACKS);
		}
	}
	auto route = [&](int pi, int ci, bool tree) {
		const FamilyCard& p = cards[pi];
		const FamilyCard& c = cards[ci];
		if (c.row <= p.row)
			return;
		FamilyLine ln;
		ln.p = pi;
		ln.c = ci;
		ln.tree = tree;
		const float ax = p.mid();
		// across the gaps between rows on the parent's own track (one of
		// several), so the lines from neighbours run apart and each
		// parent's read as one
		auto track = [&](int r) { return L.rowBottom[r] + (L.rowTop[r + 1] - L.rowBottom[r]) * (1 + track_[pi]) / (TRACKS + 1); };
		const float below = track(p.row); // the gap under the parent's row
		const float above = track(c.row - 1); // the gap over the child's
		// into a block: down the gap at its column's left, then across
		const float bx = c.inBlock ? c.at.x - CARD_GAP / 2 : c.mid();
		auto& pts = ln.pts;
		pts.push_back(ImVec2(ax, p.at.y + p.size.y));
		if (c.row == p.row + 1 || clear(ax, p.row + 1, c.row - 1)) {
			pts.push_back(ImVec2(ax, above));
		} else if (clear(bx, p.row + 1, c.row - 1)) {
			pts.push_back(ImVec2(ax, below));
			pts.push_back(ImVec2(bx, below));
		} else { // a lane between the cards of the rows between, nearest the middle
			const float want = (ax + bx) / 2;
			std::vector<float> lanes = {-CARD_GAP / 2, L.width + CARD_GAP / 2};
			for (int r = p.row + 1; r < c.row; r++)
				for (auto& s : rowSpans[r]) {
					lanes.push_back(s.first - CARD_GAP / 2);
					lanes.push_back(s.second + CARD_GAP / 2);
				}
			std::sort(lanes.begin(), lanes.end(), [&](float a, float b) { return std::abs(a - want) < std::abs(b - want); });
			float best = lanes.back();
			for (float x : lanes)
				if (clear(x, p.row + 1, c.row - 1)) {
					best = x;
					break;
				}
			pts.push_back(ImVec2(ax, below));
			pts.push_back(ImVec2(best, below));
			pts.push_back(ImVec2(best, above));
		}
		pts.push_back(ImVec2(bx, pts.back().y));
		if (c.inBlock) {
			const float cy = c.at.y + c.size.y / 2;
			pts.push_back(ImVec2(bx, cy));
			pts.push_back(ImVec2(c.at.x, cy));
		} else
			pts.push_back(ImVec2(bx, c.at.y));
		ln.lo = ln.hi = pts[0];
		for (auto& q : pts) {
			ln.lo = ImVec2(std::min(ln.lo.x, q.x), std::min(ln.lo.y, q.y));
			ln.hi = ImVec2(std::max(ln.hi.x, q.x), std::max(ln.hi.y, q.y));
		}
		L.lines.push_back(std::move(ln));
	};
	for (size_t i = 0; i < cards.size(); i++) {
		const std::string& ch = cards[i].mon;
		if (ch.empty())
			continue;
		for (auto& p : parentsOf(ch)) {
			auto pi = index.find(p);
			if (pi == index.end())
				continue;
			bool tree = cards[i].gen >= 0 ? upHang.count(p) && upHang[p] == ch : downHang.count(ch) && downHang[ch] == p;
			// a sibling's lines from the parents it shares with this
			// creature; a mate's to the young they had together
			if (cards[i].side && cards[i].sibling && cards[pi->second].gen == 1 && upHang.count(p) && upHang[p] == self)
				tree = true;
			if (cards[pi->second].mate && cards[i].gen == -1 && cards[pi->second].gen == 0)
				tree = true;
			route(pi->second, (int)i, tree);
		}
	}
	for (auto& u : unknownOf)
		route(u.card, u.child, true);
	return L;
}

// the zoomed-in photo over the tree: it grows out of the thumbnail; arrows
// and the row of thumbnails page through them; click outside it or Back to
// return
static void familyZoom(ImVec2 r0, ImVec2 r1) {
	monikerData* m = recordOf(s_zoom);
	if (!m || m->photos.empty()) {
		s_zoom.clear();
		return;
	}
	ImDrawList* dl = ImGui::GetWindowDrawList();
	int n = (int)m->photos.size();
	s_zoomPhoto = std::clamp(s_zoomPhoto, 0, n - 1);
	float t = std::clamp((float)((ImGui::GetTime() - s_zoomStart) / 0.2), 0.0f, 1.0f);
	float e = 1 - (1 - t) * (1 - t) * (1 - t); // ease out
	dl->AddRectFilled(r0, r1, IM_COL32(12, 12, 14, (int)(225 * e)));
	// where the photo ends up: as big as fits, leaving room for the caption
	// and the row of thumbnails
	const float capH = 26, stripH = n > 1 ? 50 : 0;
	ImVec2 room = (r1 - r0) - ImVec2(24, 24 + capH + stripH + 28);
	float scale = std::min({room.x / PHOTO_W, room.y / PHOTO_H, 3.0f});
	ImVec2 sz(PHOTO_W * scale, PHOTO_H * scale);
	ImVec2 p0(r0.x + ((r1.x - r0.x) - sz.x) / 2, r0.y + 36);
	auto lerp = [e](ImVec2 from, ImVec2 to) { return ImVec2(from.x + (to.x - from.x) * e, from.y + (to.y - from.y) * e); };
	ImVec2 a = lerp(s_zoomFrom0, p0), b = lerp(s_zoomFrom1, p0 + sz);
	Texture tex = KitPhotoTexture(engine.currentworlddir / m->photos[s_zoomPhoto]);
	if (tex)
		dl->AddImage(tex.as<ImTextureID>(), a, b);
	else {
		dl->AddRectFilled(a, b, IM_COL32(18, 18, 20, 255));
		dl->AddText(a + ImVec2(8, 8), IM_COL32(150, 150, 150, 255), "(this photo's file is missing)");
	}
	dl->AddRect(a - ImVec2(1, 1), b + ImVec2(1, 1), IM_COL32(205, 180, 125, (int)(255 * e)), 0, 0, 2);
	if (t < 1)
		return;
	// the title and Back
	ImGui::SetCursorScreenPos(r0 + ImVec2(12, 9));
	ImGui::TextColored(ImVec4(1, 0.9f, 0.7f, 1), "%s", recordName(m).c_str());
	ImGui::SetCursorScreenPos(ImVec2(r1.x - 132, r0.y + 6));
	bool back = ImGui::Button("Back to the tree", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape);
	// the caption, with arrows either side
	std::string cap = fmt::format("Photo {} of {}, taken {}", s_zoomPhoto + 1, n, KitDateText(photoTick(m->photos[s_zoomPhoto])));
	float cw = ImGui::CalcTextSize(cap.c_str()).x;
	float cy = p0.y + sz.y + 8;
	float cx = r0.x + ((r1.x - r0.x) - cw) / 2;
	if (n > 1) {
		ImGui::SetCursorScreenPos(ImVec2(cx - 34, cy - 2));
		if (ImGui::ArrowButton("prev", ImGuiDir_Left) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
			s_zoomPhoto = (s_zoomPhoto + n - 1) % n;
		ImGui::SetCursorScreenPos(ImVec2(cx + cw + 12, cy - 2));
		if (ImGui::ArrowButton("next", ImGuiDir_Right) || ImGui::IsKeyPressed(ImGuiKey_RightArrow))
			s_zoomPhoto = (s_zoomPhoto + 1) % n;
	}
	dl->AddText(ImVec2(cx, cy), IM_COL32(225, 225, 225, 255), cap.c_str());
	// all of them, small
	if (n > 1) {
		const float tw = 52, th = 39, gap = 6;
		int fit = std::max(1, (int)((r1.x - r0.x - 24 + gap) / (tw + gap)));
		int first = std::clamp(s_zoomPhoto - fit / 2, 0, std::max(0, n - fit));
		int shown = std::min(n, fit);
		float sx = r0.x + ((r1.x - r0.x) - (shown * (tw + gap) - gap)) / 2;
		for (int i = first; i < first + shown; i++) {
			ImVec2 q(sx + (i - first) * (tw + gap), cy + capH);
			Texture th2 = KitPhotoTexture(engine.currentworlddir / m->photos[i]);
			if (th2)
				dl->AddImage(th2.as<ImTextureID>(), q, q + ImVec2(tw, th));
			else
				dl->AddRectFilled(q, q + ImVec2(tw, th), IM_COL32(40, 40, 44, 255));
			dl->AddRect(q - ImVec2(1, 1), q + ImVec2(tw + 1, th + 1), i == s_zoomPhoto ? IM_COL32(255, 220, 120, 255) : IM_COL32(80, 80, 88, 255), 0, 0, i == s_zoomPhoto ? 2.0f : 1.0f);
			ImGui::SetCursorScreenPos(q);
			ImGui::PushID(i);
			if (ImGui::InvisibleButton("thumb", ImVec2(tw, th)))
				s_zoomPhoto = i;
			ImGui::PopID();
		}
	}
	// a click anywhere else on the dimmed tree goes back too
	bool outside = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(r0, r1) && !ImGui::IsAnyItemHovered() && !ImGui::IsMouseHoveringRect(p0, p0 + sz);
	if (back || outside)
		s_zoom.clear();
}

// Another creature's family in place of the selected one's: the dead, from
// the Graveyard Kit (a playtester, 2026-12-04: "a button that opens up the
// Family tab of the Owner's Kit so you can see the family of the deceased").
// Shown until another creature is selected, or the page is left.
static std::string s_familyOf; // its moniker
static const Agent* s_familyOfWhile = nullptr; // the creature selected then (compared, never used)
static int s_familyOfSeen = 0; // the frame it was last shown on

void OpenFamilyOf(const std::string& moniker) {
	s_familyOf = moniker;
	s_familyOfWhile = KitCreatureAgent();
	s_familyOfSeen = ImGui::GetFrameCount() + 5; // (the kit turns to the page within a few frames)
	OpenC2KitAt("owners", "Family");
}

static void FamilyPage() {
	const int frame = ImGui::GetFrameCount();
	if (!s_familyOf.empty() && (frame > s_familyOfSeen + 1 || KitCreatureAgent() != s_familyOfWhile || !world.history || !world.history->hasMoniker(s_familyOf)))
		s_familyOf.clear();
	monikerData* m = nullptr;
	if (!s_familyOf.empty()) {
		s_familyOfSeen = std::max(s_familyOfSeen, frame);
		m = &world.history->getMoniker(s_familyOf);
		std::string who = !m->name.empty() ? m->name : fmt::format("{} {}", m->genus == 2 ? "Grendel" : m->genus == 3 ? "Ettin" : "Norn", s_familyOf);
		if (m->died)
			KitNoteColored(ImVec4(1.0f, 0.88f, 0.55f, 1), "The family of %s (died %s).", who.c_str(), KitDateText(m->diedtick).c_str());
		else
			KitNoteColored(ImVec4(1.0f, 0.88f, 0.55f, 1), "The family of %s.", who.c_str());
		if (m->died) {
			if (ImGui::SmallButton("Back to their gravestone"))
				OpenGraveyardAt(s_familyOf);
			ImGui::SameLine();
		}
		if (KitCreature() && ImGui::SmallButton(fmt::format("{}'s family", KitCreatureName(KitCreatureAgent())).c_str()))
			s_familyOf.clear();
		ImGui::Spacing();
		if (s_familyOf.empty())
			return; // (the selected one's, next frame)
	} else {
		if (!KitNeedsCreature())
			return;
		m = KitRecordsOf(KitCreatureAgent());
	}
	if (!m)
		return;
	std::string self = m->getName();
	// the layout, kept until the lineage changes, a branch is folded or
	// opened, someone in the tree dies, or another creature's tree is shown
	// (a big family takes a moment to lay out; drawing it is quick)
	static FamilyLayout L;
	static std::string s_laidOut, s_centreOn;
	static unsigned int s_laidLineage = 0, s_laidHide = 0;
	static const historyManager* s_laidHistory = nullptr;
	static int s_centreFrames = 0;
	if (self != s_treeSubject) { // another creature's tree: with its own folds, centred on them
		showTreeOf(self);
		s_centreOn = self;
		s_centreFrames = 3;
	}
	bool fresh = self == s_laidOut && s_laidLineage == historyManager::lineageGeneration && s_laidHide == s_hideVersion && s_laidHistory == world.history.get();
	if (fresh)
		for (auto& c : L.cards)
			if (monikerData* r = recordOf(c.mon); r && r->died != c.died) {
				fresh = false;
				break;
			}
	// developer aid: OPENC2E_TEST_TREE_TIMING prints how long laying out and
	// drawing take
	static const bool timing = devenv("OPENC2E_TEST_TREE_TIMING") != nullptr;
	if (!fresh) {
		auto t0 = std::chrono::steady_clock::now();
		L = layOutFamily(self);
		if (timing)
			fmt::print("* Family tree of {}: {} cards, {} lines, laid out in {:.1f} ms\n", self, L.cards.size(), L.lines.size(),
				std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
		s_laidOut = self;
		s_laidLineage = historyManager::lineageGeneration;
		s_laidHide = s_hideVersion;
		s_laidHistory = world.history.get();
		if (L.up >= 10)
			Achievements::note("deep_roots", self);
		// (relatives by blood: siblings count, mates do not)
		if (L.ancestors + L.descendants + L.sideSiblings >= 100)
			Achievements::note("family_reunion", self);
	}
	// developer aid: OPENC2E_TEST_ALBUM=1 zooms in on this creature's photo
	static bool testAlbum = devenv("OPENC2E_TEST_ALBUM") != nullptr;
	if (testAlbum && !m->photos.empty()) {
		testAlbum = false;
		zoomTo(self, (int)m->photos.size() - 1, ImVec2(), ImVec2());
		s_zoomStart = -10; // already grown
	}
	// developer aids: OPENC2E_TEST_TREE_ZOOM=60 starts the tree at 60% ("fit":
	// all of it in view); OPENC2E_TEST_TREE_FOLD="up:MONIKER,down:MONIKER"
	// folds those branches
	static bool zoomEnv = true, fitEnv = false;
	if (zoomEnv) {
		zoomEnv = false;
		if (const char* z = devenv("OPENC2E_TEST_TREE_ZOOM")) {
			fitEnv = std::string(z) == "fit";
			s_treeScale = std::clamp(atoi(z) / 100.0f, TREE_MIN_ZOOM, TREE_MAX_ZOOM);
		}
		if (const char* f = devenv("OPENC2E_TEST_TREE_FOLD")) {
			FamilyRelations::parseFoldList(f, s_hideUp, s_hideDown);
			foldsChanged();
			L = layOutFamily(self);
		}
	}
	if (!s_zoom.empty() && !recordOf(s_zoom))
		s_zoom.clear();
	bool zoomed = !s_zoom.empty();
	const FamilyCard& me = L.cards[L.self];
	const bool parents = L.up > 0 || me.hidUp;
	const bool children = L.down > 0 || me.hidDown;
	bool engineered = false;
	for (auto& e : m->events)
		if (e.eventno == 2)
			engineered = true;

	// how far it reaches, and the branches folded away
	if (L.up > 0 || L.down > 0 || L.siblings > 0 || L.mates > 0 || !s_hideUp.empty() || !s_hideDown.empty()) {
		auto gens = [](int n) { return fmt::format("{} generation{}", n, n == 1 ? "" : "s"); };
		std::string reach;
		if (L.up > 0)
			reach = fmt::format("{} ancestor{} over {} back", L.ancestors, L.ancestors == 1 ? "" : "s", gens(L.up));
		if (L.siblings > 0) { // "1 half-sibling", "33 siblings (30 half)"
			reach += fmt::format("{}{} {}sibling{}", reach.empty() ? "" : "; ", L.siblings, L.halfSiblings == L.siblings ? "half-" : "", L.siblings == 1 ? "" : "s");
			if (L.halfSiblings > 0 && L.halfSiblings < L.siblings)
				reach += fmt::format(" ({} half)", L.halfSiblings);
		}
		if (L.mates > 0)
			reach += fmt::format("{}{} mate{}", reach.empty() ? "" : "; ", L.mates, L.mates == 1 ? "" : "s");
		if (L.down > 0)
			reach += fmt::format("{}{} descendant{} over {} down", reach.empty() ? "" : "; ", L.descendants, L.descendants == 1 ? "" : "s", gens(L.down));
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("%s", capital(reach).c_str());
		if (!s_hideUp.empty() || !s_hideDown.empty()) {
			ImGui::SameLine();
			if (ImGui::SmallButton("Show every branch")) {
				s_hideUp.clear();
				s_hideDown.clear();
				foldsChanged();
			}
			if (ImGui::IsItemHovered())
				ImGuiUtils::SetTooltip("Open the branches hidden with the small - buttons");
		}
	}

	// the view: as big as the tree at 100% up to what the screen allows,
	// then scrollbars; the zoom changes what is in it, not its size (and a
	// zoomed-in photo wants at least a good-sized view)
	const float k = s_treeScale;
	float height = L.height + (children ? 0 : 24);
	ImGuiIO& io = ImGui::GetIO();
	float room = std::max(300.0f, io.DisplaySize.y - 300);
	float viewW = std::clamp(L.width, 4 * (CARD_W + CARD_GAP) - CARD_GAP, std::max(780.0f, io.DisplaySize.x - 160));
	float viewH = std::min(height, room);
	if (zoomed)
		viewH = std::max(viewH, std::min(room, 470.0f));
	auto fitScale = [&] { return std::clamp(std::floor(std::min(viewW / L.width, viewH / height) * 20) / 20, TREE_MIN_ZOOM, TREE_MAX_ZOOM); };
	if (fitEnv) {
		fitEnv = false;
		s_treeScale = fitScale();
	}
	float contentW = std::max(L.width * k, viewW), contentH = height * k;
	const float bar = ImGui::GetStyle().ScrollbarSize;
	bool barX = contentW > viewW + 0.5f, barY = contentH > viewH + 0.5f;
	ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_HorizontalScrollbar;
	auto drawStart = std::chrono::steady_clock::now();
	ImGui::BeginChild("tree", ImVec2(viewW + (barY ? bar : 0), viewH + (barX ? bar : 0)), false, flags);
	if (zoomed)
		ImGui::SetScrollY(s_zoomTreeScroll);
	// the cards' text in the pixel font nearest the zoom in size, drawn
	// pixel for pixel, sharp at every zoom (owner, 2026-11-28: the default
	// font, drawn at a fraction of its size, "gets illegible when you zoom
	// in and out"; a plain sans "breaks the theme"); the default font scaled
	// if none is there
	ImFont* zoomFont = Openc2eImgui::UiPixelFont(13.0f * k);
	if (zoomFont)
		ImGui::PushFont(zoomFont);
	else
		ImGui::SetWindowFontScale(k);
	ImVec2 start = ImGui::GetCursorScreenPos();
	const float offX = (contentW - L.width * k) / 2;
	ImVec2 o = start + ImVec2(offX, 0);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	// centre a card in the view (a new tree on its creature; a branch
	// folded or opened, or a card clicked at a far zoom, on that card);
	// for a few frames, as the scroll range follows the content's size
	if (s_centreFrames > 0 && !zoomed) {
		s_centreFrames--;
		for (auto& c : L.cards)
			if (!c.mon.empty() && c.mon == s_centreOn) {
				ImGui::SetScrollX(std::max(0.0f, offX + c.mid() * k - viewW / 2));
				ImGui::SetScrollY(std::max(0.0f, (c.at.y + c.size.y / 2) * k - viewH / 2));
				break;
			}
	}
	// only what is in view is drawn: a family of hundreds stays quick
	const ImVec2 clip0 = ImGui::GetWindowPos() - ImVec2(12, 12), clip1 = ImGui::GetWindowPos() + ImGui::GetWindowSize() + ImVec2(12, 12);
	auto inView = [&](ImVec2 a, ImVec2 b) { return b.x >= clip0.x && a.x <= clip1.x && b.y >= clip0.y && a.y <= clip1.y; };
	std::vector<int> shown;
	for (size_t i = 0; i < L.cards.size(); i++) {
		ImVec2 a = o + sc(L.cards[i].at, k);
		if (inView(a, a + sc(L.cards[i].size, k)))
			shown.push_back((int)i);
	}
	// the card under the pointer: its lines stand out (which of a crowd of
	// lines are its parents' and children's)
	int hovered = -1;
	const bool overTree = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
	if (overTree && !zoomed)
		for (int i : shown) {
			ImVec2 a = o + sc(L.cards[i].at, k), b = a + sc(L.cards[i].size, k);
			if (ImGui::IsMouseHoveringRect(a - ImVec2(0, 12 * k), b + ImVec2(0, 12 * k), false))
				hovered = i;
		}
	const float lineW = std::max(1.0f, 2 * k);
	for (int pass = 0; pass < 3; pass++) // the second ways, the tree's, then the highlighted
		for (auto& ln : L.lines) {
			const bool lit = hovered >= 0 && (ln.p == hovered || ln.c == hovered);
			if ((pass == 2) != lit || (!lit && (pass == 1) != ln.tree))
				continue;
			// a second way that spans generations (inbreeding) goes round
			// the rows between: shown only for the card under the pointer,
			// as a crowd of them hides the tree (each card says every way)
			if (!lit && !ln.tree && L.cards[ln.c].row - L.cards[ln.p].row > 1)
				continue;
			if (!inView(o + sc(ln.lo, k), o + sc(ln.hi, k)))
				continue;
			std::vector<ImVec2> pts(ln.pts.size());
			for (size_t i = 0; i < pts.size(); i++)
				pts[i] = o + sc(ln.pts[i], k);
			ImU32 col = lit ? IM_COL32(255, 215, 130, 255) : ln.tree ? IM_COL32(170, 150, 110, 255) : IM_COL32(125, 112, 88, 190);
			dl->AddPolyline(pts.data(), (int)pts.size(), col, 0, lit ? std::max(1.5f, 2.5f * k) : ln.tree ? lineW : std::max(1.0f, 1.2f * k));
		}
	const bool full = k >= TREE_COMPACT; // whole cards (else names or boxes)
	bool hoveredCut = false; // (its relation shortened on the card)
	for (int i : shown)
		if (drawCard(L.cards[i], o, !zoomed && full, k) && i == hovered)
			hoveredCut = true;
	// the small buttons that hide and show a card's branch: above it for its
	// ancestors, below for its descendants; "-" on the card under the
	// pointer, "+" and how many are hidden on a folded one
	if (full && !zoomed)
		for (int i : shown) {
			const FamilyCard& c = L.cards[i];
			for (int upward = 1; upward >= 0; upward--) {
				if (!(upward ? c.canUp : c.canDown))
					continue;
				const bool hid = upward ? c.hidUp : c.hidDown;
				if (!hid && i != hovered)
					continue;
				const int n = upward ? c.hiddenUp : c.hiddenDown;
				std::string label = hid ? fmt::format("+{}", n) : "-";
				ImVec2 ts = ImGui::CalcTextSize(label.c_str());
				float h = std::round(ts.y + 2 * k + 2), w = std::max(h + 4, ts.x + 10 * k);
				ImVec2 at = o + sc(c.at, k);
				ImVec2 p0(std::round(at.x + 10 * k), std::round(upward ? at.y - h + 3 * k : at.y + c.size.y * k - 3 * k)), p1 = p0 + ImVec2(w, h);
				ImGui::SetCursorScreenPos(p0);
				ImGui::PushID(i);
				ImGui::PushID(upward);
				const bool clicked = ImGui::InvisibleButton("fold", ImVec2(w, h));
				const bool hov = ImGui::IsItemHovered();
				ImGui::PopID();
				ImGui::PopID();
				dl->AddRectFilled(p0, p1, hov ? IM_COL32(78, 70, 52, 255) : IM_COL32(44, 42, 38, 255), h / 2);
				dl->AddRect(p0, p1, IM_COL32(170, 150, 110, 255), h / 2);
				dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), p0 + ImVec2(std::round((w - ts.x) / 2), std::round((h - ts.y) / 2)), IM_COL32(235, 220, 180, 255), label.c_str());
				std::string who = recordOf(c.mon) ? recordName(recordOf(c.mon)) : c.mon;
				if (hov) {
					ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
					// (this creature's siblings go with its ancestors, its
					// mates with its descendants)
					const char* what = upward ? (c.self && L.siblings + L.siblingsFolded > 0 ? "ancestors and siblings" : "ancestors")
											  : (c.self && L.mates + L.matesFolded > 0 ? "descendants and mates" : "descendants");
					if (hid)
						ImGuiUtils::SetTooltip("Show %s's %s (%d more)", who.c_str(), what, n);
					else
						ImGuiUtils::SetTooltip("Hide %s's %s", who.c_str(), what);
				}
				if (clicked) {
					auto& set = upward ? s_hideUp : s_hideDown;
					if (hid)
						set.erase(c.mon);
					else
						set.insert(c.mon);
					foldsChanged();
					s_centreOn = c.mon;
					s_centreFrames = 3;
				}
			}
		}
	// every way a card is related, when there were too many for it
	if (full && hovered >= 0 && !zoomed && !ImGui::IsAnyItemHovered() && (hoveredCut || !L.cards[hovered].allRoles.empty())) {
		const FamilyCard& c = L.cards[hovered];
		std::string all;
		for (auto& r : c.allRoles.empty() ? c.roles : c.allRoles)
			all += (all.empty() ? "" : "\n") + r;
		ImGuiUtils::SetTooltip("%s", all.c_str());
	}
	// zoomed far out: who a card is, on hovering; a click zooms in on it
	if (!full && hovered >= 0 && !zoomed) {
		const FamilyCard& c = L.cards[hovered];
		CardText t = cardText(c);
		if (recordOf(c.mon)) {
			std::string tip = fmt::format("{}\n{}\n{}{}{}", t.name, t.role, t.status, t.when.empty() ? "" : ", " + t.when, t.aged.empty() ? "" : "\n" + t.aged);
			ImGuiUtils::SetTooltip("%s", tip.c_str());
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				s_treeScale = 1;
				s_centreOn = c.mon;
				s_centreFrames = 3;
			}
		} else
			ImGuiUtils::SetTooltip("%s: unknown", t.role.c_str());
	}
	if (inView(o + sc(me.at, k) - ImVec2(260 * k, 0), o + sc(me.at + me.size, k) + ImVec2(0, 30 * k))) {
		ImVec2 q = o + sc(me.at, k);
		if (!parents) {
			std::string why = engineered ? "No parents: they hatched from an egg the Hatchery or Breeder's Kit laid." : "No parents recorded.";
			float w = std::min(me.at.x - 16, 240.0f) * k;
			if (w > 80 * k)
				dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(q.x - w - 12 * k, q.y + 4 * k), IM_COL32(140, 140, 140, 255), why.c_str(), nullptr, w);
		}
		if (!children)
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), q + ImVec2(0, (me.size.y + 8) * k), IM_COL32(140, 140, 140, 255), m->died ? "No children." : "No children yet.");
	}
	ImGui::SetCursorScreenPos(start);
	ImGui::Dummy(ImVec2(contentW, contentH));
	if (zoomFont)
		ImGui::PopFont();
	else
		ImGui::SetWindowFontScale(1);
	if (zoomed) {
		ImVec2 r0 = ImGui::GetWindowPos(), r1 = r0 + ImGui::GetWindowSize();
		familyZoom(r0, r1);
	} else {
		s_zoomTreeScroll = ImGui::GetScrollY();
		bool over = overTree;
		// Ctrl and the wheel zoom, keeping the spot under the pointer in place,
		// in small steps (7% a notch; a trackpad's pinch-scroll by its own
		// amount); the wheel alone, or two fingers on a trackpad, move the
		// tree in any direction, as on the world (owner, 2026-11-28: "zoom in
		// and out here a little more slowly, and by holding ctrl+scroll. two
		// fingers should pan in all directions, like the map")
		if (over && !io.KeyCtrl && (io.MouseWheel != 0 || io.MouseWheelH != 0)) {
			const float speed = 51.0f; // (the world's own)
			ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseWheelH * speed);
			ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseWheel * speed);
		}
		if (over && io.KeyCtrl && io.MouseWheel != 0) {
			float nk = std::clamp(std::round(k * std::pow(1.07f, io.MouseWheel) * 100) / 100, TREE_MIN_ZOOM, TREE_MAX_ZOOM);
			if (nk != k) {
				ImVec2 view0 = ImGui::GetWindowPos() + ImGui::GetStyle().WindowPadding;
				ImVec2 mouse = io.MousePos - view0;
				ImVec2 scroll(ImGui::GetScrollX(), ImGui::GetScrollY());
				// the point under the pointer, in tree units
				float oldX = (contentW - L.width * k) / 2, newContentW = std::max(L.width * nk, viewW), newX = (newContentW - L.width * nk) / 2;
				ImVec2 tree((mouse.x + scroll.x - oldX) / k, (mouse.y + scroll.y) / k);
				ImGui::SetScrollX(std::max(0.0f, tree.x * nk + newX - mouse.x));
				ImGui::SetScrollY(std::max(0.0f, tree.y * nk - mouse.y));
				s_treeScale = nk;
			}
		}
		// the middle button drags the tree around
		static bool panning = false;
		if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
			panning = true;
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle))
			panning = false;
		if (panning) {
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
			ImGui::SetScrollX(ImGui::GetScrollX() - io.MouseDelta.x);
			ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
		}
	}
	ImGui::EndChild();
	if (static int frames = 0; timing && ++frames % 120 == 0)
		fmt::print("* Family tree drawn in {:.2f} ms at {:.0f}% ({} cards in view)\n",
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - drawStart).count(), k * 100, shown.size());
	// a hint, and the zoom as a percentage on the right
	ImGui::TextDisabled(zoomed ? "Arrows or thumbnails: other photos. Back, Esc, or a click outside: the tree."
					   : full  ? "Click a photo to see it big. Ctrl+wheel: zoom. Wheel: move."
							   : "Click a card to zoom in on it. Ctrl+wheel: zoom. Wheel: move.");
	if (!zoomed) {
		const float sliderW = 150;
		const float buttonsW = ImGui::CalcTextSize("Centre").x + ImGui::CalcTextSize("Fit").x + ImGui::GetStyle().FramePadding.x * 4 + ImGui::GetStyle().ItemSpacing.x * 2;
		ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - sliderW - buttonsW - 8));
		if (ImGui::SmallButton("Centre")) {
			s_centreOn = self;
			s_centreFrames = 3;
		}
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Bring %s back to the middle of the view", recordName(m).c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Fit")) // the whole tree in view
			s_treeScale = fitScale();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Zoom so the whole tree fits");
		ImGui::SameLine();
		int pct = (int)std::lround(s_treeScale * 100);
		ImGui::SetNextItemWidth(sliderW);
		if (ImGui::SliderInt("##treezoom", &pct, (int)std::lround(TREE_MIN_ZOOM * 100), (int)std::lround(TREE_MAX_ZOOM * 100), "%d%%"))
			s_treeScale = pct / 100.0f;
	}
}

// A trait's bar: its own color filling to where the creature stands, a mark
// at the middle (average), nothing judged good or bad. Colors from the
// commonest color-feeling associations, kept apart for color-blind eyes:
// temper red (anger), energy yellow (activity), steadiness blue (calm),
// boldness orange, curiosity teal (the new and open), sociability pink
// (warmth), reactivity purple (nervous arousal).
void TraitBar(int trait, int percent, const char* label, float width) {
	static const ImU32 colors[NUM_TRAITS] = {
		IM_COL32(235, 140, 40, 255), // boldness
		IM_COL32(40, 175, 170, 255), // curiosity
		IM_COL32(230, 200, 40, 255), // energy
		IM_COL32(230, 110, 170, 255), // sociability
		IM_COL32(215, 55, 50, 255), // temper
		IM_COL32(150, 90, 210, 255), // reactivity
		IM_COL32(70, 120, 220, 255), // steadiness
	};
	const float h = ImGui::GetTextLineHeight() + 6;
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), IM_COL32(45, 45, 50, 255), 3);
	dl->AddRectFilled(p, ImVec2(p.x + width * std::clamp(percent, 0, 100) / 100.0f, p.y + h), colors[trait], 3);
	dl->AddLine(ImVec2(p.x + width / 2, p.y), ImVec2(p.x + width / 2, p.y + h), IM_COL32(255, 255, 255, 140), 1.0f);
	dl->AddRect(p, ImVec2(p.x + width, p.y + h), IM_COL32(110, 110, 120, 255), 3);
	ImVec2 ts = ImGui::CalcTextSize(label);
	ImVec2 tp(p.x + 6, p.y + (h - ts.y) / 2);
	dl->AddText(ImVec2(tp.x + 1, tp.y + 1), IM_COL32(0, 0, 0, 200), label);
	dl->AddText(tp, IM_COL32(255, 255, 255, 255), label);
	ImGui::Dummy(ImVec2(width, h));
}

// one bar of the Temperament page and the Mind Kit's Genes tab at p: its
// color filling to where the creature stands, a mark at the middle
// (average; none for the comfort bars, which are not ranks), its label;
// the tooltip when hovered
static void temperamentBar(ImVec2 p, float width, float h, int pc, ImU32 fill, const std::string& label, const std::string& tip, bool middle = true) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), IM_COL32(45, 45, 50, 255), 3);
	dl->AddRectFilled(p, ImVec2(p.x + width * std::clamp(pc, 0, 100) / 100.0f, p.y + h), fill, 3);
	if (middle)
		dl->AddLine(ImVec2(p.x + width / 2, p.y), ImVec2(p.x + width / 2, p.y + h), IM_COL32(255, 255, 255, 140), 1.0f);
	dl->AddRect(p, ImVec2(p.x + width, p.y + h), IM_COL32(110, 110, 120, 255), 3);
	ImVec2 ts = ImGui::CalcTextSize(label.c_str());
	ImVec2 tp(p.x + 6, p.y + (h - ts.y) / 2);
	dl->PushClipRect(p, ImVec2(p.x + width, p.y + h), true);
	dl->AddText(ImVec2(tp.x + 1, tp.y + 1), IM_COL32(0, 0, 0, 200), label.c_str());
	dl->AddText(tp, IM_COL32(255, 255, 255, 255), label.c_str());
	dl->PopClipRect();
	if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(p, ImVec2(p.x + width, p.y + h)))
		ImGuiUtils::SetTooltip("%s", tip.c_str());
}

// Temperament (openc2e addition, owner 2026-11-11): the creature's inborn
// traits (creatures/Temperament.h), each where it stands among creatures
// (50% is average), and a few words for the strongest. Laid out compactly
// (owner, 2026-11-27: "it's too tall"): the traits in two columns with the
// seasonal rhythm as the eighth bar, the mind's settings in four, and the
// general explanations in the bars' and notes' tooltips.
static void TemperamentPage() {
	if (!KitNeedsCreature())
		return;
	Agent* a = KitCreatureAgent();
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!c)
		return;
	const Temperament& t = c->temperament;
	std::string name = KitCreatureName(a);
	std::string words = Temperaments::describe(t);
	KitNoteColored(ImGui::GetStyle().Colors[ImGuiCol_Text], "%s is %s.", name.c_str(), words.c_str());
	ImGui::Spacing();

	static const char* AVERAGE = "50% (the middle mark) is average: the share of creatures with less.";
	const float h = ImGui::GetTextLineHeight() + 6, gap = 10, rowGap = 4;
	const float avail = std::max(300.0f, ImGui::GetContentRegionAvail().x);
	auto bar = [&](ImVec2 p, float width, int pc, ImU32 fill, const std::string& label, const std::string& tip) {
		temperamentBar(p, width, h, pc, fill, label, tip);
	};

	// the seven traits and the seasonal rhythm, two columns of four
	{
		static const ImU32 colors[NUM_TRAITS] = {
			IM_COL32(235, 140, 40, 255), // boldness
			IM_COL32(40, 175, 170, 255), // curiosity
			IM_COL32(230, 200, 40, 255), // energy
			IM_COL32(230, 110, 170, 255), // sociability
			IM_COL32(215, 55, 50, 255), // temper
			IM_COL32(150, 90, 210, 255), // reactivity
			IM_COL32(70, 120, 220, 255), // steadiness
		};
		const float width = std::min(300.0f, (avail - gap) / 2);
		ImVec2 origin = ImGui::GetCursorScreenPos();
		for (int i = 0; i <= NUM_TRAITS; i++) {
			ImVec2 p(origin.x + (i / 4) * (width + gap), origin.y + (i % 4) * (h + rowGap));
			if (i < NUM_TRAITS) {
				int pc = t.percent(i);
				std::string trait = Temperaments::traitName(i);
				trait[0] = (char)std::toupper((unsigned char)trait[0]);
				const char* lean = pc >= 70 ? Temperaments::highWord(i) : pc <= 30 ? Temperaments::lowWord(i) : "";
				bar(p, width, pc, colors[i], fmt::format("{} {}%{}", trait, pc, *lean ? fmt::format(" ({})", lean) : ""),
					fmt::format("{} ... {}\nEvery creature has some of every trait. {}", Temperaments::lowWord(i), Temperaments::highWord(i), AVERAGE));
			} else {
				// the seasonal rhythm (Temperament.h, SeasonalRhythm): inherited,
				// unlike the traits (owner, 2026-11-16)
				int pc = SeasonalRhythm::percent(c->seasonalZ);
				bar(p, width, pc, IM_COL32(190, 120, 50, 255), fmt::format("Seasonal rhythm {}%", pc),
					std::string("lives the same all year ... fattens up in autumn, saves themselves in winter\n"
								"In their genes, one copy of each from either parent; a creature from the game's own eggs has their own by chance.\n") +
						AVERAGE);
			}
		}
		ImGui::Dummy(ImVec2(2 * width + gap, 4 * (h + rowGap)));
	}

	// what has made it so: life since it hatched (Temperament.h, drift while
	// young; owner, 2026-11-17), its own C2 genes (GenomeTraits.h; owner,
	// 2026-11-20), and its seasonal rhythm, in one note
	{
		auto shifts = [&](auto get) {
			std::vector<std::string> v;
			for (int i = 0; i < NUM_TRAITS; i++) {
				float moved = get(i);
				if (std::fabs(moved) < 0.05f)
					continue;
				v.push_back(fmt::format("{} ({:+.2f})", moved > 0 ? Temperaments::highWord(i) : Temperaments::lowWord(i), moved));
			}
			std::string s;
			for (size_t k = 0; k < v.size(); k++)
				s += (k == 0 ? "" : k + 1 < v.size() ? ", " : v.size() > 2 ? ", and " : " and ") + v[k];
			return s;
		};
		Temperament drifted = c->inheritableTemperament();
		std::string life = shifts([&](int i) { return drifted.z[i] - c->temperamentBorn.z[i]; });
		std::string genes = shifts([&](int i) { return c->geneShift[i]; });
		std::string note = life.empty() ? "Their temperament is still the one they hatched with" : fmt::format("Since they hatched, life has made them more {}", life);
		note += genes.empty() ? "; their genes leave them as their species' usual" : fmt::format("; their genes make them more {}", genes);
		note += fmt::format(". They have {}.", SeasonalRhythm::describe(c->seasonalZ));
		ImGui::Spacing();
		KitNote("%s", note.c_str());
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Young creatures are shaped by being hurt or frightened, comforted and played with, fights,\n"
							  "and how trying new things turns out; from youth on their temperament is settled.\n"
							  "The chemistry of this creature's genes (how strongly their body raises fear, boredom, tiredness,\n"
							  "loneliness, anger, and stress, against their species' usual genome) can make them bolder, calmer,\n"
							  "lonelier, and so on.");
		// how its temperament shapes its learning (Temperament.h,
		// learningLine; owner, 2026-11-27)
		std::string learns = Temperaments::learningLine(t);
		learns = learns.empty() ? fmt::format("{} learns about as readily as most creatures in every way.", name) : UiLanguage::current() == "en" ? fmt::format("{} {}.", name, learns) : fmt::format("{}: {}.", name, learns);
		KitNoteColored(ImGui::GetStyle().Colors[ImGuiCol_Text], "%s", learns.c_str());
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Temperament shapes how a creature learns, from the least to the most of each trait:\n"
							  "the bold and the curious pick up new things quickly, the shy and the steady relearn\n"
							  "carefully, the sociable learn from others and the aloof from their own trying,\n"
							  "the reactive learn danger quickly and let go of a fear slowly.");
	}

	ImGui::Spacing();
	CreatureQuirkSection(KitCreatureAgent()); // (Quirks.h; 2026-12-30)

	// comfort (Comfort.h; owner, 2026-12-02: "I like it showing familiarity
	// and comfort"): how well it knows toys, how much one calms it when it is
	// frightened (at its temperament and life stage), and how often one has
	{
		CreatureMind* mind = c->getMind();
		int tries = 0;
		const float fam = mind ? mind->familiarity(Comfort::TOY, &tries) : 0.0f;
		const float ease = Comfort::relief(fam, 255, Comfort::temperamentFactor(t.z), Comfort::stageWeight((int)c->getStage()));
		const float most = Comfort::relief(1.0f, 255, 2.0f, Comfort::stageWeight(0));
		ImGui::Spacing();
		ImGui::Spacing();
		ImGui::TextUnformatted("Comfort");
		const float width = std::min(300.0f, (avail - gap) / 2);
		ImVec2 origin = ImGui::GetCursorScreenPos();
		int pc = (int)std::lround(fam * 100.0f);
		const char* knows = !mind ? "" : tries == 0 ? " (never played)" : pc >= 70 ? " (well)" : pc >= 35 ? " (fairly well)" : pc >= 10 ? " (a little)" : " (hardly)";
		temperamentBar(origin, width, h, pc, IM_COL32(95, 175, 95, 255), fmt::format("Knows toys {}%{}", pc, knows),
			fmt::format("How well {} knows toys, from how often they have played with them and how that went:\n"
						"plenty of good play makes them familiar, and being hurt while playing takes it away\n"
						"until good play makes them safe again. Toys can grow dull with use (boredom) and still\n"
						"be familiar. They have played with toys {} times.",
				name, tries),
			false);
		const char* how = ease < 0.5f ? "none yet" : ease < 2.0f ? "a little" : ease < 5.0f ? "some" : ease < 9.0f ? "a good deal" : "a great deal";
		int seconds = (int)std::lround(ease * 5.0f);
		temperamentBar(ImVec2(origin.x + width + gap, origin.y), width, h, (int)std::lround(100.0f * ease / most), IM_COL32(120, 160, 220, 255),
			fmt::format("Calmed by toys: {}", how),
			fmt::format("When {} is frightened, each push or pull of a toy eases their fear by about {:.0f} (of 255),\n"
						"as much as {} seconds with a friend nearby, and their stress a little less. It comes only while\n"
						"they are frightened and playing. The better they know toys, the more; the shy and the reactive\n"
						"are calmed most, and babies and children most of all. The full bar is the most any creature gets.",
				name, ease, seconds),
			false);
		ImGui::Dummy(ImVec2(2 * width + gap, h + rowGap));
		if (c->toyComforts == 0)
			KitNote("No toy has calmed %s yet.", name.c_str());
		else
			KitNote("Toys have calmed %s %u time%s when they were frightened.", name.c_str(), c->toyComforts, c->toyComforts == 1 ? "" : "s");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Counted each time playing with a toy eased their fear. Their mind learns from it, so the calm\n"
								   "a toy has brought counts toward choosing one the next time they are afraid.");
	}
}

// the mind's own heritable settings (MindGenes.h; owner, 2026-11-20): the
// Mind Kit's Genes tab (on the Temperament page above until 2026-12-01:
// the owner's kit audit, as they are the mind's, not its personality)
void MindGenesPage() {
	if (!KitNeedsCreature())
		return;
	auto* ca = dynamic_cast<CreatureAgent*>(KitCreatureAgent());
	auto* c = ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
	if (!c)
		return;
	static const char* AVERAGE = "50% (the middle mark) is average: the share of creatures with less.";
	const float h = ImGui::GetTextLineHeight() + 6, gap = 10, rowGap = 4;
	const float avail = std::max(300.0f, ImGui::GetContentRegionAvail().x);
	auto bar = [&](ImVec2 p, float width, int pc, ImU32 fill, const std::string& label, const std::string& tip) {
		temperamentBar(p, width, h, pc, fill, label, tip);
	};
	// four columns of two (two of four in a narrow window)
	{
		const int cols = avail >= 4 * 150 + 3 * gap ? 4 : 2;
		const float width = std::min(cols == 4 ? 180.0f : 300.0f, (avail - (cols - 1) * gap) / cols);
		const int rows = (NUM_MIND_GENES + cols - 1) / cols;
		// the readinesses (violet) under their heading "Quick to learn..."
		// (owner, 2026-12-02: the bars read as plain questions)
		const float headingH = ImGui::GetTextLineHeight() + rowGap;
		ImVec2 origin = ImGui::GetCursorScreenPos();
		for (int i = 0; i < NUM_MIND_GENES; i++) {
			float z = c->mindGenes.z[i];
			int pc = (int)std::lround(50.0 * (1.0 + std::erf(z / std::sqrt(2.0))));
			int col = i % cols, row = i / cols;
			ImVec2 p(origin.x + col * (width + gap), origin.y + row * (h + rowGap) + (i >= MG_DANGER ? headingH : 0));
			if (i == MG_DANGER)
				ImGui::GetWindowDrawList()->AddText(ImVec2(origin.x, p.y - headingH), ImGui::GetColorU32(ImGuiCol_Text), "Quick to learn...");
			ImU32 fill = i < MG_DANGER ? IM_COL32(60, 140, 150, 255) : IM_COL32(120, 100, 170, 255); // settings teal, readinesses violet
			std::string ends = fmt::format("{} ... {}", MindGeneSet::lowWord(i), MindGeneSet::highWord(i));
			const char* about = MindGeneSet::about(i);
			bar(p, width, pc, fill, fmt::format("{} {}%", MindGeneSet::label(i), pc),
				about ? fmt::format("{}\n{}\n{}", about, ends, AVERAGE) : fmt::format("{}\n{}", ends, AVERAGE));
		}
		ImGui::Dummy(ImVec2(cols * width + (cols - 1) * gap, rows * (h + rowGap) + headingH));
		KitNote("Their mind's own settings (teal) and how readily they learn about what hurts, what feeds them, being under water, others, and swimming (violet), passed on from their parents.");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Passed on like their seasonal rhythm; what they learn is not passed on,\nbut a line quick to learn what keeps it alive tends to last.");
	}
	// how well they swim, learned (SwimPhysics.h; owner, 2026-12-14)
	{
		const SwimPhysics::Skill& k = c->swimSkill;
		const int cols = avail >= 4 * 150 + 3 * gap ? 4 : avail >= 2 * 150 + gap ? 2 : 1;
		const float width = std::min(cols > 1 ? 180.0f : 300.0f, (avail - (cols - 1) * gap) / cols);
		ImGui::Dummy(ImVec2(0, rowGap));
		ImVec2 origin = ImGui::GetCursorScreenPos();
		const float ceil = SwimPhysics::ceiling(c->mindGenes.z[MG_SWIMMING]);
		struct {
			const char* label;
			float v;
			const char* tip;
		} rows[] = {
			{"Staying up", k.stayUp, "Learnt by time in deep water. Beginners float low, their mouth at the water, and tire within a minute or two; good swimmers float high for ten minutes and more."},
			{"Stroke", k.stroke, "Learnt by paddling. Speed, swimming up from deep water, and how high a ledge they can climb out onto."},
			{"Finding the way out", k.wayOut, "Learnt by climbing out. How far along the water they notice a way out; ways out they have used, or seen another use, they remember."},
			{"Diving", k.under, "Learnt by time under water. How fast they swim under water, and how well they judge their breath: beginners come up with half of it left; good divers stay down until they need the rest to get back."},
		};
		const int n = (int)std::size(rows);
		for (int i = 0; i < n; i++) {
			ImVec2 p(origin.x + (i % cols) * (width + gap), origin.y + (i / cols) * (h + rowGap));
			bar(p, width, (int)std::lround(100.0f * rows[i].v), IM_COL32(70, 120, 190, 255), fmt::format("{} {}%", rows[i].label, (int)std::lround(100.0f * rows[i].v)),
				fmt::format("{}\nThe most they can reach, by their Swimming gene: {}%.", rows[i].tip, (int)std::lround(100.0f * ceil)));
		}
		ImGui::Dummy(ImVec2(cols * width + (cols - 1) * gap, ((n + cols - 1) / cols) * (h + rowGap)));
		const size_t known = k.exits.size();
		KitNote("In deep water they %s.%s", SwimPhysics::stageName(k),
			known ? fmt::format(" They know {} way{} out of the water.", known, known == 1 ? "" : "s").c_str() : "");
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Learnt by swimming and by watching others swim, faster when young and with\na good Swimming gene. What they learn is theirs alone, not passed on.");
		// how they feel about deep water, from their swims (swimming, phase 4)
		MindView v;
		if (CreatureMind* mind = c->getMind(); mind && mind->view(v)) {
			const char* feel = v.waterFeel <= -0.5f ? "dread" : v.waterFeel <= -0.15f ? "are wary of" : v.waterFeel < 0.15f ? "are unsure of" : v.waterFeel < 0.5f ? "are easy in" : "love";
			const int pc = (int)std::lround(100.0f * v.waterEase);
			ImGui::Dummy(ImVec2(0, rowGap));
			ImVec2 p = ImGui::GetCursorScreenPos();
			bar(p, std::min(300.0f, avail), pc, IM_COL32(70, 120, 190, 255), fmt::format("At ease in deep water {}%", pc),
				"How well they swim, and how their swims have gone: good swims ease them in the water,\nones that left them short of breath set them against it (faster for those quick to learn about being Under water).\nAt 40% they go in on purpose, for what they want in it or past it; at 70% just to swim.");
			ImGui::Dummy(ImVec2(std::min(300.0f, avail), h));
			const std::string across = v.crossings ? fmt::format(" They know {} way{} across.", v.crossings, v.crossings == 1 ? "" : "s") : std::string();
			KitNote("They %s deep water%s. %s%s", feel,
				v.swims ? fmt::format(" ({} swim{} so far)", v.swims, v.swims == 1 ? "" : "s").c_str() : "",
				v.swimsByChoice ? "They go in by choice." : "They go in only by accident.", across.c_str());
			// (talking under water: oldCreature::spokeUnder)
			if (!c->breathesWater() && v.holdTongue >= 0.05f) {
				KitNote("%s", v.holdTongue < 0.35f ? "They have begun to learn not to talk under water." : v.holdTongue < 0.7f ? "They often keep quiet under water, to save their breath." : "They keep quiet under water, to save their breath.");
				if (ImGui::IsItemHovered())
					ImGuiUtils::SetTooltip("Talking spends the breath they are holding. They learn it from the breath they\nlose, and soonest when they have little left.");
			}
		}
	}
}

// photos lightning asked for (Frankenstein's creature, newly risen)
void TakeRequestedPhotos() {
	if (std::shared_ptr<Agent> a = Lightning::takePhotoRequest(); a && !TestCreatures::is(a.get())) {
		// reaching for the storm that made it (owner, 2026-11-26: pose B):
		// head tipped back, arms out, facing the way it faces
		// and wide-eyed with surprise (owner, 2026-11-26; C2's face 4), its
		// own face back after
		auto* sc = dynamic_cast<SkeletalCreature*>(a.get());
		unsigned int face = sc ? sc->getFacialExpression() : 0;
		bool shut = sc ? sc->getEyesClosed() : false;
		if (sc) {
			sc->setPose(std::string(sc->facing() == 3 ? "3" : "2") + "31111111222211");
			// (developer aid: OPENC2E_TEST_PHOTO_FACE=n another face, for choosing)
			const char* tf = devenv("OPENC2E_TEST_PHOTO_FACE");
			sc->setFacialExpression(tf ? (unsigned int)std::clamp(atoi(tf), 0, 5) : 4u);
			sc->setEyesClosed(false);
		}
		monikerData* m = KitRecordsOf(a.get());
		std::string said = m ? takePhoto(a.get(), *m, true, World::PHOTO_OBJECTS) : std::string("no records"); // (as it has always been)
		if (sc) {
			sc->setFacialExpression(face);
			sc->setEyesClosed(shut);
		}
		fmt::print("* Photo of a creature risen by lightning: {}\n", said);
	}
}

void DrawOwnersKit() {
	KitCreatureHeader();
	if (ImGui::BeginTabBar("pages")) {
		if (KitTab("Registration")) {
			RegistrationPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Photos")) {
			PhotosPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Family")) {
			FamilyPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Temperament")) {
			TemperamentPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Relationships")) {
			RelationshipsPage();
			ImGui::EndTabItem();
		}
		if (KitTab("Life Story")) {
			LifeStoryPage();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

} // namespace Openc2eImgui
