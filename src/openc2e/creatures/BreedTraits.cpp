// What a breed made in Zeetures has beside its pictures and genome. See
// BreedTraits.h.

#include "BreedTraits.h"

#include "Agent.h"
#include "AgentRef.h"
#include "BreedSlots.h"
#include "Breeding.h"
#include "Creature.h"
#include "CreatureAgent.h"
#include "CreatureSpeech.h"
#include "Engine.h"
#include "Experiments.h"
#include "Flight.h"
#include "Heredity.h"
#include "Hopping.h"
#include "Inbreeding.h"
#include "KindSounds.h"
#include "Lightning.h"
#include "PathResolver.h"
#include "Nature.h"
#include "Quirks.h"
#include "Pheromones.h"
#include "SkeletalCreature.h"
#include "SpritePart.h"
#include "creatures/Achievements.h"
#include "creatures/oldCreature.h"
#include "TestCreatures.h"
#include "VoiceData.h"
#include "World.h"
#include "caosValue.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "common/io/FileReader.h"
#include "common/io/SpanReader.h"
#include "fileformats/ImageUtils.h"
#include "fileformats/s16Image.h"
#include "fileformats/genomeFile.h"
#include "historyManager.h"
#include "imageManager.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fmt/core.h>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace BreedTraits {

namespace {
float number(const std::string& s) { // (a stranger's file: "nan" is 0)
	const double v = std::atof(s.c_str());
	return std::isfinite(v) ? (float)v : 0.0f;
}


// (line ends and backslashes, for a text kept on one line)
std::string packed(const std::string& s) {
	std::string o;
	for (char c : s)
		o += c == '\n' ? std::string("\\n") : c == '\\' ? std::string("\\\\") : c == '\r' ? std::string() : std::string(1, c);
	return o;
}
std::string unpacked(const std::string& s) {
	std::string o;
	for (size_t i = 0; i < s.size(); i++)
		if (s[i] == '\\' && i + 1 < s.size())
			o += s[++i] == 'n' ? '\n' : s[i];
		else
			o += s[i];
	return o;
}
std::vector<std::string> split(const std::string& s, char sep) {
	std::vector<std::string> out;
	std::stringstream ss(s);
	std::string one;
	while (std::getline(ss, one, sep))
		out.push_back(one);
	return out;
}
template <size_t N>
std::string numbers(const std::array<float, N>& a) {
	std::string s;
	for (float v : a)
		s += fmt::format("{}{:.3g}", s.empty() ? "" : ",", v);
	return s;
}
template <size_t N>
void readNumbers(const std::string& s, std::array<float, N>& a, float lo, float hi) {
	auto v = split(s, ',');
	for (size_t i = 0; i < N && i < v.size(); i++)
		a[i] = std::clamp(number(v[i]), lo, hi);
}
std::string drawText(const Draw& d) {
	return fmt::format("{:.3g},{:.3g}", d.middle, d.spread);
}
void readDraw(const std::string& s, Draw& d) {
	std::array<float, 2> v{d.middle, d.spread};
	readNumbers(s, v, -2, 2);
	d.middle = v[0], d.spread = std::clamp(v[1], 0.0f, 1.0f);
}
std::string colourText(const std::array<uint8_t, 3>& c) {
	return fmt::format("{},{},{}", c[0], c[1], c[2]);
}
void readColour(const std::string& s, std::array<uint8_t, 3>& c) {
	auto v = split(s, ',');
	for (size_t i = 0; i < 3 && i < v.size(); i++)
		c[i] = (uint8_t)std::clamp(std::atoi(v[i].c_str()), 0, 255);
}
std::string wingBeatWord(int beat) { // ("bee")
	std::string s = wingBeats()[std::clamp(beat, 0, 2)];
	s[0] = (char)std::tolower((unsigned char)s[0]);
	return s;
}
// a sex and a life stage: "m4"; and a position of the wings past the first: "m4-2"
bool isFlightWhich(const std::string& s) {
	return (s.size() == 2 || (s.size() == 4 && s[2] == '-' && s[3] >= '2' && s[3] < '1' + WING_POSITIONS)) && (s[0] == 'm' || s[0] == 'f') && s[1] >= '0' && s[1] <= '6';
}
// a file name and nothing else (a breed's file from elsewhere can name one)
std::string plainName(const std::string& s) {
	const std::string n = fs::path(s).filename().string();
	return n == ".." || n == "." || n.find('\\') != std::string::npos ? std::string() : n;
}

} // namespace

bool Voice::usualPitch() const {
	return pitch == Voice().pitch && pace == Voice().pace && male == 1;
}

const std::vector<std::pair<const char*, const char*>>& soundKinds() {
	static const std::vector<std::pair<const char*, const char*>> k = {{"laugh", "Laugh"}, {"hurt", "Hurt"}, {"sneeze", "Sneeze"}, {"cough", "Cough"}, {"shiver", "Shiver"},
		{"snore", "Snore"}, {"kiss", "Kiss"}, {"death", "Death"}};
	return k;
}

const std::vector<const char*>& wingBeats() {
	static const std::vector<const char*> names = {"Butterfly", "Bird", "Bee"};
	return names;
}
const std::vector<const char*>& sharingChoices() {
	static const std::vector<const char*> c = {"Ask me before sharing them", "Share them freely, with my name", "Share and change them, with my name", "Do anything you like with them"};
	return c;
}

std::string write(const Traits& t) {
	const Traits d;
	std::string s;
	auto line = [&](const std::string& key, const std::string& value) { s += key + "=" + value + "\n"; };
	auto text = [&](const char* key, const std::string& v, const std::string& usual) {
		if (v != usual)
			line(key, packed(v));
	};
	text("called", t.name, d.name);
	text("author", t.author, d.author);
	text("version", t.version, d.version);
	text("email", t.email, d.email);
	text("website", t.website, d.website);
	text("credits", t.credits, d.credits);
	text("about", t.about, d.about);
	text("care", t.care, d.care);
	text("tags", t.tags, d.tags);
	if (t.sharing)
		line("sharing", std::to_string(t.sharing));
	if (t.flight)
		line("flies", fmt::format("{},{}", t.flight, t.flightCopies));
	if (t.hops)
		line("hops", fmt::format("{},{}", t.hops, t.hopCopies));
	for (auto& [k, v] : t.founders)
		line("founder", fmt::format("{},{:.3g}", k, v));
	for (auto& g : t.gifts)
		line("gift", fmt::format("{}|{}|{}|{}", g.key, g.recessive ? "recessive" : "dominant", g.copies, g.options));
	for (int i = 0; i < NUM_TRAITS; i++)
		if (!t.temperament[i].usual())
			line("temperament", fmt::format("{},{}", i, drawText(t.temperament[i])));
	for (int i = 0; i < NUM_MIND_GENES; i++)
		if (!t.mind[i].usual())
			line("mind", fmt::format("{},{}", i, drawText(t.mind[i])));
	if (!t.season.usual())
		line("season", drawText(t.season));
	if (!t.ageing.usual())
		line("ageing", drawText(t.ageing));
	if (!t.brainGrowth.usual())
		line("brain-growth", drawText(t.brainGrowth));
	if (!t.brainResilience.usual())
		line("brain-resilience", drawText(t.brainResilience));
	if (!t.warmth.usual())
		line("warmth", drawText(t.warmth));
	for (auto& [k, v] : t.ways)
		line("habit", fmt::format("{},{:.3g}", k, v));
	for (auto& [k, v] : t.quirks)
		line("quirk", fmt::format("{},{}", k, v));
	for (size_t i = 0; i < t.patches.size(); i++)
		if (t.patches[i] >= 0)
			line("patch", fmt::format("{},{}", i, t.patches[i]));
	if (t.stock)
		line("stock", std::to_string(t.stock));
	text("rules", t.rules, d.rules);
	if (t.egg.kind != Egg::USUAL) {
		const Egg& e = t.egg;
		line("egg", fmt::format("{},{},{},{:.3g},{:.3g},{:.3g},{},{:.3g},{:.3g},{:.3g},{:.3g}", e.kind, e.stock, e.pattern, e.size, e.amount, e.gloss, e.seed, e.x, e.y, e.zoom, e.clear));
		line("egg-shell", colourText(e.shell));
		line("egg-marks", colourText(e.marks));
		text("egg-picture", e.picture, "");
	}
	const Voice& v = t.voice;
	if (!v.tongue.empty())
		line("tongue", fmt::format("{},{}", v.tongue, v.seed));
	if (v.syllables != d.voice.syllables) {
		std::string all;
		for (auto& x : v.syllables)
			all += (all.empty() ? "" : ",") + (x.empty() ? "-" : x);
		line("syllables", all);
	}
	if (!v.usualPitch()) {
		line("pitch", numbers(v.pitch));
		line("pace", numbers(v.pace));
		line("male-pitch", fmt::format("{:.3g}", v.male));
	}
	for (auto& [k, f] : v.sounds)
		if (!f.empty())
			line("sound", k + "," + f);
	if (t.babiesAsDrawn || t.ancientsAsDrawn)
		line("as-drawn", !t.ancientsAsDrawn ? "babies" : !t.babiesAsDrawn ? "ancients" : "babies,ancients");
	if (!t.flightPictures.empty()) {
		std::string all;
		for (auto& which : t.flightPictures)
			all += (all.empty() ? "" : ",") + which;
		line("flight-pictures", all);
	}
	if (t.wingBeat != Traits().wingBeat)
		line("wing-beat", wingBeatWord(t.wingBeat));
	return s;
}

bool readLine(const std::string& key, const std::string& value, Traits& t) {
	auto both = [&](std::string& a, std::string& b) { // "a,b"
		const size_t at = value.find(',');
		if (at == std::string::npos)
			return false;
		a = value.substr(0, at), b = value.substr(at + 1);
		return true;
	};
	std::string a, b;
	if (key == "called")
		t.name = unpacked(value);
	else if (key == "author")
		t.author = unpacked(value);
	else if (key == "version")
		t.version = unpacked(value);
	else if (key == "email")
		t.email = unpacked(value);
	else if (key == "website")
		t.website = unpacked(value);
	else if (key == "credits")
		t.credits = unpacked(value);
	else if (key == "about")
		t.about = unpacked(value);
	else if (key == "care")
		t.care = unpacked(value);
	else if (key == "tags")
		t.tags = unpacked(value);
	else if (key == "sharing")
		t.sharing = std::clamp(std::atoi(value.c_str()), 0, (int)sharingChoices().size() - 1);
	else if (key == "flies" && both(a, b))
		t.flight = std::clamp(std::atoi(a.c_str()), 0, 3), t.flightCopies = std::clamp(std::atoi(b.c_str()), 1, 2);
	else if (key == "hops" && both(a, b))
		t.hops = std::clamp(std::atoi(a.c_str()), 0, (int)Hopping::STYLE_COUNT - 1), t.hopCopies = std::clamp(std::atoi(b.c_str()), 1, 2);
	else if (key == "founder" && both(a, b)) {
		if (Heredity::findLocus(a))
			t.founders[a] = std::clamp(number(b), 0.0f, 1.0f);
	} else if (key == "gift") {
		auto f = split(value, '|');
		if (f.size() >= 3 && !f[0].empty())
			t.gifts.push_back({f[0], f.size() > 3 ? f[3] : "", f[1] == "recessive", std::clamp(std::atoi(f[2].c_str()), 1, 2)});
	} else if (key == "temperament" && both(a, b)) {
		if (int i = std::atoi(a.c_str()); i >= 0 && i < NUM_TRAITS)
			readDraw(b, t.temperament[i]);
	} else if (key == "mind" && both(a, b)) {
		if (int i = std::atoi(a.c_str()); i >= 0 && i < NUM_MIND_GENES)
			readDraw(b, t.mind[i]);
	} else if (key == "season")
		readDraw(value, t.season);
	else if (key == "ageing")
		readDraw(value, t.ageing);
	else if (key == "brain-growth")
		readDraw(value, t.brainGrowth);
	else if (key == "brain-resilience")
		readDraw(value, t.brainResilience);
	else if (key == "warmth")
		readDraw(value, t.warmth);
	else if (key == "habit" && both(a, b)) {
		if (Nature::wayFromKey(a) >= 0)
			t.ways[a] = std::clamp(number(b), 0.0f, 2.0f);
	} else if (key == "quirk" && both(a, b)) {
		if (Quirks::fromKey(a) >= 0)
			t.quirks[a] = std::clamp(std::atoi(b.c_str()), 0, (int)QUIRK_EASILY);
	} else if (key == "patch" && both(a, b)) {
		if (int i = std::atoi(a.c_str()); i >= 0 && i < (int)t.patches.size())
			t.patches[i] = std::atoi(b.c_str()) ? 1 : 0;
	} else if (key == "stock")
		t.stock = std::clamp(std::atoi(value.c_str()), 0, 64);
	else if (key == "as-drawn")
		for (auto& who : split(value, ',')) {
			t.babiesAsDrawn |= who == "babies";
			t.ancientsAsDrawn |= who == "ancients";
		}
	else if (key == "flight-pictures") {
		t.flightPictures.clear();
		for (auto& which : split(value, ','))
			if (isFlightWhich(which) && std::find(t.flightPictures.begin(), t.flightPictures.end(), which) == t.flightPictures.end())
				t.flightPictures.push_back(which);
	} else if (key == "wing-beat") {
		for (size_t i = 0; i < wingBeats().size(); i++)
			if (wingBeatWord((int)i) == value)
				t.wingBeat = (int)i;
	} else if (key == "rules")
		t.rules = unpacked(value);
	else if (key == "egg") {
		auto f = split(value, ',');
		f.resize(11, "0");
		Egg& e = t.egg;
		auto share = [&](int i) { return std::clamp(number(f[i]), 0.0f, 1.0f); };
		e.kind = std::clamp(std::atoi(f[0].c_str()), 0, (int)Egg::DRAWN), e.stock = std::clamp(std::atoi(f[1].c_str()), 0, 10);
		e.pattern = std::clamp(std::atoi(f[2].c_str()), 0, (int)Egg::PATTERNS - 1);
		e.size = share(3), e.amount = share(4), e.gloss = share(5);
		e.seed = (uint32_t)std::strtoul(f[6].c_str(), nullptr, 10);
		e.x = std::clamp(number(f[7]), -2.0f, 2.0f), e.y = std::clamp(number(f[8]), -2.0f, 2.0f);
		e.zoom = std::clamp(number(f[9]), 0.05f, 20.0f);
		e.clear = share(10);
	} else if (key == "egg-shell")
		readColour(value, t.egg.shell);
	else if (key == "egg-marks")
		readColour(value, t.egg.marks);
	else if (key == "egg-picture")
		t.egg.picture = plainName(unpacked(value));
	else if (key == "tongue" && both(a, b))
		t.voice.tongue = a, t.voice.seed = (uint32_t)std::strtoul(b.c_str(), nullptr, 10);
	else if (key == "syllables") {
		auto f = split(value, ',');
		for (size_t i = 0; i < f.size() && i < t.voice.syllables.size(); i++)
			t.voice.syllables[i] = f[i] == "-" ? "" : plainName(f[i]);
	} else if (key == "pitch")
		readNumbers(value, t.voice.pitch, 0.3f, 3);
	else if (key == "pace")
		readNumbers(value, t.voice.pace, 0.3f, 3);
	else if (key == "male-pitch")
		t.voice.male = std::clamp(number(value), 0.4f, 2.0f);
	else if (key == "sound" && both(a, b)) {
		for (auto& k : soundKinds())
			if (a == k.first)
				t.voice.sounds[a] = plainName(b);
	} else
		return false;
	return true;
}

Traits read(const std::string& text) {
	Traits t;
	std::istringstream in(text);
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (const size_t at = line.find('='); at != std::string::npos && line[0] != '#')
			readLine(line.substr(0, at), line.substr(at + 1), t);
	}
	return t;
}

// ---- installed breeds ------------------------------------------------------------

fs::path folder() {
	return getUserDataDir() / "Breed Traits";
}

std::string fileStem(int species, int slot) {
	return fmt::format("{}-{}", species, breedSlotName(slot));
}

namespace {

// "Sounds" under a data folder, however it is written there
fs::path soundsFolder(const fs::path& main) {
	std::error_code ec;
	for (auto& e : fs::directory_iterator(main, ec)) {
		std::string n = e.path().filename().string();
		if (std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::tolower(c); }); n == "sounds" && e.is_directory(ec))
			return e.path().filename();
	}
	return "Sounds";
}

std::map<std::pair<int, int>, std::unique_ptr<Traits>> s_known; // (null: looked for, none)
std::map<std::tuple<int, int, bool, int>, std::vector<FlightPictures>> s_flight; // (the same, of a sex and a life stage)
unsigned s_seen = 0; // breed files' generation (BreedSlots.h)
unsigned s_generation = 1; // raised whenever s_known starts again

void freshen() {
	if (breedFilesChangedSince(s_seen))
		s_known.clear(), s_flight.clear(), s_generation++;
}

fs::path fileOf(int species, int slot) {
	const std::string name = fileStem(species, slot) + ".txt";
	std::error_code ec;
	for (auto& dir : {folder(), TestCreatures::pictures() / "Breed Traits"})
		if (fs::exists(dir / name, ec))
			return dir / name;
	return {};
}

std::vector<uint8_t> bytesOf(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// ten pictures of a size a creature could be, with the joints of a body for each
bool readFlightPictures(const std::vector<uint8_t>& pictures, const std::vector<uint8_t>& joints, MultiImage& frames, attFile& att) {
	if (pictures.size() < 86 || pictures.size() > 8000000 || joints.empty() || joints.size() > 100000)
		return false;
	auto at16 = [&](size_t i) { return size_t(pictures[i]) | size_t(pictures[i + 1]) << 8; };
	size_t all = 86; // (as long as it says it is: its header, and ten pictures of 16 bits a pixel)
	for (size_t f = 0; f < 10; f++)
		all += at16(10 + 8 * f) * at16(12 + 8 * f) * 2;
	if (at16(4) != 10 || all > pictures.size())
		return false;
	try {
		SpanReader s(pictures);
		frames = ReadS16File(s);
		SpanReader a(joints);
		att = ReadAttFile(a);
	} catch (std::exception&) {
		return false;
	}
	return frames.size() == 10 && std::all_of(frames.begin(), frames.end(), [](auto& f) { return f.width > 0 && f.height > 0 && f.width <= 1000 && f.height <= 1000; }) && att.nolines >= 10 && att.noattachments[0] == 12;
}
bool goodFlightPictures(const std::vector<uint8_t>& pictures, const std::vector<uint8_t>& joints) {
	MultiImage frames;
	attFile att;
	return readFlightPictures(pictures, joints, frames, att);
}

} // namespace

std::string flightFile(const std::string& which) {
	return "fly-" + which;
}

std::string flightWhich(bool female, int stage, int position) {
	return fmt::format("{}{}{}", female ? 'f' : 'm', stage, position > 0 ? fmt::format("-{}", position + 1) : "");
}

const std::vector<FlightPictures>& flightPictures(int species, int slot, bool female, int stage) {
	static const std::vector<FlightPictures> none;
	const Traits* t = of(species, slot);
	if (!t || t->flightPictures.empty())
		return none;
	auto [it, unknown] = s_flight.try_emplace({species, slot, female, stage});
	if (unknown)
		for (int position = 0; position < WING_POSITIONS; position++) {
			const std::string which = flightWhich(female, stage, position);
			if (std::find(t->flightPictures.begin(), t->flightPictures.end(), which) == t->flightPictures.end())
				continue;
			const fs::path file = fileOf(species, slot).parent_path() / (fileStem(species, slot) + "-" + flightFile(which));
			MultiImage frames;
			FlightPictures got;
			if (readFlightPictures(bytesOf(file.string() + ".s16"), bytesOf(file.string() + ".att"), frames, got.joints)) {
				got.pictures = imageManager::fromFrames(file.filename().string(), std::vector<Image>(frames.begin(), frames.end()));
				it->second.push_back(std::move(got));
			}
		}
	return it->second;
}

bool isWav(const std::vector<uint8_t>& d) {
	return d.size() > 44 && d.size() < 8000000 && std::memcmp(d.data(), "RIFF", 4) == 0 && std::memcmp(d.data() + 8, "WAVE", 4) == 0;
}
bool isPng(const std::vector<uint8_t>& d) {
	return d.size() > 32 && d.size() < 8000000 && std::memcmp(d.data(), "\x89PNG\r\n\x1a\n", 8) == 0;
}

bool install(const Traits& given, int species, int slot, const fs::path& main, const ReadFile& read, std::vector<std::string>* files) {
	std::error_code ec;
	const std::string stem = fileStem(species, slot);
	fs::create_directories(main / "Breed Traits", ec);
	Traits t = given;
	auto put = [&](const fs::path& rel, const std::vector<uint8_t>& data) {
		std::ofstream out(main / rel, std::ios::binary);
		out.write((const char*)data.data(), (std::streamsize)data.size());
		if (!out)
			return false;
		if (files)
			files->push_back(rel.generic_string());
		return true;
	};
	const std::string eggName = stem + "-egg.png";
	fs::remove(main / "Breed Traits" / eggName, ec); // (an earlier install's)
	if (!t.egg.picture.empty()) {
		const auto data = read(t.egg.picture);
		t.egg.picture = isPng(data) && put(fs::path("Breed Traits") / eggName, data) ? eggName : "";
	}
	const fs::path sounds = soundsFolder(main);
	for (auto& k : soundKinds()) {
		const std::string name = "breed-" + stem + "-" + k.first + ".wav";
		fs::remove(main / sounds / name, ec);
		auto it = t.voice.sounds.find(k.first);
		if (it == t.voice.sounds.end())
			continue;
		const auto data = it->second.empty() ? std::vector<uint8_t>() : read(it->second);
		fs::create_directories(main / sounds, ec);
		if (isWav(data) && put(sounds / name, data))
			it->second = name;
		else
			t.voice.sounds.erase(it);
	}
	// (both files of each, or neither)
	std::vector<std::string> open;
	for (int n = 0; n < 14 * WING_POSITIONS; n++) {
		const std::string which = flightWhich(n / 7 % 2, n % 7, n / 14), name = flightFile(which);
		for (const char* ext : {".s16", ".att"})
			fs::remove(main / "Breed Traits" / (stem + "-" + name + ext), ec);
		if (std::find(t.flightPictures.begin(), t.flightPictures.end(), which) == t.flightPictures.end())
			continue;
		const auto pictures = read(name + ".s16"), joints = read(name + ".att");
		if (goodFlightPictures(pictures, joints) && put(fs::path("Breed Traits") / (stem + "-" + name + ".s16"), pictures) && put(fs::path("Breed Traits") / (stem + "-" + name + ".att"), joints))
			open.push_back(which);
	}
	t.flightPictures = open;
	const std::string text = "# A breed made in Zeetures: what they have beside their pictures and genome\n" + write(t);
	const bool ok = put(fs::path("Breed Traits") / (stem + ".txt"), std::vector<uint8_t>(text.begin(), text.end()));
	breedFilesChanged();
	return ok;
}

void moved(int species, int slot, int toSpecies, int toSlot, std::vector<std::string>& files) {
	const Traits* t = of(species, slot);
	if (!t)
		return;
	const fs::path main = getUserDataDir();
	const std::string stem = fileStem(species, slot);
	install(
		Traits(*t), toSpecies, toSlot, main, [&](const std::string& name) {
			if (name.rfind("fly-", 0) == 0)
				return bytesOf(main / "Breed Traits" / (stem + "-" + name));
			return bytesOf(name.size() > 4 && name.compare(name.size() - 4, 4, ".png") == 0 ? main / "Breed Traits" / name : main / soundsFolder(main) / name);
		},
		&files);
}

const Traits* of(int species, int slot) {
	if (engine.version != 2 || slot < 0)
		return nullptr;
	freshen();
	auto it = s_known.find({species, slot});
	if (it == s_known.end()) {
		it = s_known.emplace(std::make_pair(species, slot), nullptr).first;
		try {
			if (const fs::path p = fileOf(species, slot); !p.empty()) {
				std::ifstream f(p, std::ios::binary);
				std::stringstream ss;
				ss << f.rdbuf();
				it->second = std::make_unique<Traits>(read(ss.str()));
			}
		} catch (std::exception&) { // (no user folder yet)
		}
	}
	return it->second.get();
}

const Traits* ofGenome(const genomeFile& g, std::string* key) {
	for (auto& gp : g.genes)
		if (auto* a = dynamic_cast<const creatureAppearanceGene*>(gp.get()); a && a->part == 0) {
			const int species = geneBreedSpecies(a->species), slot = geneBreedSlot(a->species, a->variant);
			const Traits* t = of(species, slot);
			if (t && key)
				*key = fileStem(species, slot);
			return t;
		}
	return nullptr;
}

namespace {
struct Worn {
	std::weak_ptr<genomeFile> genome;
	unsigned int at = 0, generation = 0;
	const Traits* traits = nullptr;
	std::string key;
};
std::map<const genomeFile*, Worn> s_worn; // (looked at again every few seconds: a head can change, Assimilation.h)

const Worn* wornBy(oldCreature* c) {
	auto g = c && engine.version == 2 ? c->getGenome() : nullptr;
	if (!g)
		return nullptr;
	freshen();
	Worn& w = s_worn[g.get()];
	if (w.generation != s_generation || w.genome.lock() != g || world.tickcount - w.at > 50) {
		w.genome = g, w.at = world.tickcount, w.generation = s_generation;
		w.key.clear();
		w.traits = ofGenome(*g, &w.key);
	}
	return &w;
}
} // namespace

const Traits* of(oldCreature* c) {
	const Worn* w = wornBy(c);
	return w ? w->traits : nullptr;
}

std::string keyOf(oldCreature* c) {
	const Worn* w = wornBy(c);
	return w ? w->key : std::string();
}

// ---- a founder's own share ---------------------------------------------------------

namespace {
bool founder(const genomeFile& g) {
	if (!world.history)
		return false;
	for (auto& gn : g.genes)
		if (auto* genus = dynamic_cast<const creatureGenusGene*>(gn.get())) {
			const std::string mum = genus->mum.c_str(), dad = genus->dad.c_str();
			return !(mum.size() == 4 && world.history->hasMoniker(mum)) && !(dad.size() == 4 && world.history->hasMoniker(dad));
		}
	return true;
}
bool s_founderNow = false, s_forced = false; // (hatching() found one: hatched() follows at once)

float drawn(const Draw& d, float usual) {
	return std::clamp(d.middle + d.spread * usual, -2.0f, 2.0f);
}
} // namespace

void hatching(oldCreature* c, const std::string& genome, bool force) {
	s_founderNow = false;
	const Traits* t = of(c);
	if (!t || !(force || founder(*c->getGenome())))
		return;
	s_founderNow = true, s_forced = force;
	for (auto& g : t->gifts) {
		Heredity::Trait given;
		given.key = g.key;
		given.dominance = g.recessive ? Heredity::RECESSIVE : Heredity::DOMINANT;
		given.ticks = Lightning::FOREVER;
		given.options = g.options;
		given.copies = g.copies;
		Heredity::giveTraitUnborn(genome, given);
	}
}

bool morphsSet(const Traits& t) {
	return std::any_of(t.founders.begin(), t.founders.end(), [](auto& f) {
		const Heredity::Locus* l = Heredity::findLocus(f.first);
		return !(l && (std::string(l->group) == "health" || std::string(l->group) == "care"));
	});
}

bool foundersSet(const Traits& t) {
	return std::any_of(t.founders.begin(), t.founders.end(), [](auto& f) { return f.first != "richmilk" || f.second > 0; });
}

void hatched(Agent* a, oldCreature* c, const std::string& moniker) {
	if (!s_founderNow)
		return;
	s_founderNow = false;
	const Traits* t = of(c);
	if (!t || moniker.empty())
		return;
	bool any = false;
	for (int i = 0; i < NUM_TRAITS; i++)
		if (!t->temperament[i].usual())
			c->temperamentBorn.z[i] = drawn(t->temperament[i], c->temperamentBorn.z[i]), any = true;
	if (any)
		c->refreshTemperament();
	for (int i = 0; i < NUM_MIND_GENES; i++)
		if (!t->mind[i].usual())
			c->mindGenes.z[i] = drawn(t->mind[i], c->mindGenes.z[i]);
	if (!t->season.usual())
		c->seasonalZ = drawn(t->season, c->seasonalZ);
	if (!t->ageing.usual())
		c->lifespanScale = 1.0f + Nature::AGEING_SD * drawn(t->ageing, (c->lifespanScale - 1.0f) / Nature::AGEING_SD);
	Quirks::settle(c, moniker);
	Nature::settle(c, moniker); // (genes for all this, before its coat is drawn)
	if (t->stock)
		Inbreeding::founding(moniker, keyOf(c) + t->name, t->stock);
	for (auto& [key, share] : t->founders) {
		Heredity::Pair p{};
		if (key == "richmilk" || key == "milkseeking") { // (the breed's: none, one, or two copies, not a chance)
			const int n = (int)std::lround(share * 2);
			p = {(uint8_t)(n > 0), (uint8_t)(n > 1)};
		} else if (const Heredity::Locus* l = Heredity::findLocus(key); l && std::string(l->group) == "health") // (carried unseen, never two)
			p[rand_bool() ? 1 : 0] = rand_float(0, 1) < 2 * share ? 1 : 0;
		else
			for (auto& copy : p)
				copy = rand_float(0, 1) < share ? 1 : 0;
		Heredity::setPair(moniker, key, p);
	}
	// (an installed breed's flight and hopping are its settings, which the
	// player can change)
	int style = t->flight, hops = t->hops;
	if (!s_forced) {
		const std::string key = keyOf(c);
		const int slot = breedSlotFromName(key.substr(2));
		style = std::max(0, Flight::breedStyle(key[0] - '0', slot));
		hops = std::max(0, Hopping::breedStyle(key[0] - '0', slot));
	}
	if (style > 0) {
		Flight::give(moniker, (Flight::Style)style, Flight::BY_BREED);
		if (t->flightCopies == 1) {
			Flight::Gene g = Flight::geneOf(moniker);
			g.copy[1].style = Flight::NONE, g.shown = 0;
			Flight::setGene(moniker, g);
		}
	}
	if (hops > 0) {
		Hopping::Gene g;
		g.copy = {(Hopping::Style)hops, t->hopCopies == 1 ? Hopping::NONE : (Hopping::Style)hops};
		g.source = Hopping::BY_BREED;
		Hopping::setGene(moniker, g);
	}
	if (auto* sk = dynamic_cast<SkeletalCreature*>(a); sk && !t->founders.empty())
		sk->skeletonInit(); // (drawn before its colour genes were known)
	if (!s_forced)
		Achievements::note("first_of_their_line", moniker);
	fmt::print("* BREED {} hatched as a founder of {} ({}); boldness {:.2f}, first mind gene {:.2f}, seasons {:.2f}, voice x{:.2f}, flight {} + {}, hopping {} + {}, {}; {} vigour genes matching\n", moniker, t->name, Heredity::describe(moniker), c->temperamentBorn.z[0], c->mindGenes.z[0], c->seasonalZ, pitch(a, 1, 0), (int)Flight::geneOf(moniker).copy[0].style, (int)Flight::geneOf(moniker).copy[1].style, (int)Hopping::geneOf(moniker).copy[0], (int)Hopping::geneOf(moniker).copy[1], c->isFemale() ? "female" : "male", Inbreeding::matching(moniker));
}

// ---- the voice ---------------------------------------------------------------------

namespace {

std::shared_ptr<VoiceData> gameVoice(const std::string& name) {
	static std::map<std::string, std::shared_ptr<VoiceData>> known;
	auto it = known.find(name);
	if (it == known.end()) {
		it = known.emplace(name, nullptr).first;
		try {
			if (const fs::path p = findMainDirectoryFile(name + ".vce"); !p.empty()) {
				FileReader f(p);
				it->second = std::make_shared<VoiceData>(f);
			}
		} catch (std::exception&) {
		}
	}
	return it->second;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

} // namespace

const std::vector<std::string>& syllables(int place) {
	static std::array<std::vector<std::string>, 3> all;
	static bool read = false;
	if (!read) {
		read = true;
		std::array<std::set<std::string>, 3> had;
		for (auto& v : {gameVoice("female"), gameVoice("male"), gameVoice("grendel"), gameVoice("ettin"), KindSounds::ettinVoice()})
			if (v)
				for (size_t i = 4; i < v->entries().size(); i++) {
					const int p = i < 11 ? 0 : i < 18 ? 1 : 2;
					const std::string& n = v->entries()[i].name;
					if (!n.empty() && had[p].insert(n).second)
						all[p].push_back(n);
				}
	}
	return all[std::clamp(place, 0, 2)];
}

std::shared_ptr<VoiceData> tongueOf(const Voice& v, int genus) {
	if (v.tongue == "grendel")
		return gameVoice("grendel");
	if (v.tongue == "ettin")
		return KindSounds::ettinVoice() ? KindSounds::ettinVoice() : gameVoice("ettin");
	if (v.tongue == "norn")
		return gameVoice("female");
	if (v.tongue != "dialect" && v.tongue != "own")
		return nullptr;
	const auto base = genus == 2 ? gameVoice("grendel") : genus == 3 ? (KindSounds::ettinVoice() ? KindSounds::ettinVoice() : gameVoice("ettin")) : gameVoice("female");
	if (!base)
		return nullptr;
	std::vector<VoiceEntry> e = base->entries();
	std::vector<uint32_t> lookup = base->lookup();
	if (v.tongue == "dialect") {
		// each place's sounds change places among themselves
		uint32_t s = v.seed * 2654435761u + 1;
		auto next = [&](uint32_t n) { return s ^= s << 13, s ^= s >> 17, s ^= s << 5, s % n; };
		for (auto [from, to] : {std::pair<int, int>{4, 11}, {11, 18}, {18, 32}})
			for (int i = to - 1; i > from; i--)
				std::swap(e[i], e[from + next(i - from + 1)]);
	} else {
		for (int i = 0; i < 28; i++) {
			const int k = i < 21 ? i : i - 7; // (the middle's seven, twice)
			std::string n = v.syllables[k];
			if (n.empty())
				continue;
			VoiceEntry out{n, 2, ""};
			for (auto& known : {gameVoice("female"), gameVoice("male"), gameVoice("grendel"), gameVoice("ettin"), KindSounds::ettinVoice()})
				if (known)
					for (auto& x : known->entries())
						if (x.name == n)
							out = x;
			e[4 + i] = out;
		}
		lookup.assign(3 * 27, 0xffffffffu); // (each letter allows every sound of its place)
	}
	return std::make_shared<VoiceData>(std::move(e), std::move(lookup));
}

std::shared_ptr<VoiceData> voiceFor(const Voice& v, int genus, bool female) {
	if (v.tongue == "norn" || (v.tongue.empty() && genus == 1))
		return gameVoice(female ? "female" : "male");
	if (auto own = tongueOf(v, genus))
		return own;
	return genus == 2 ? gameVoice("grendel") : KindSounds::ettinVoice() ? KindSounds::ettinVoice() : gameVoice("ettin");
}

bool setVoice(Agent* a) {
	oldCreature* c = creatureOf(a);
	const Worn* w = wornBy(c);
	if (!w || !w->traits || w->traits->voice.tongue.empty())
		return false;
	const Voice& v = w->traits->voice;
	if (v.tongue == "norn" && !c->isFemale()) {
		if (auto male = gameVoice("male")) {
			a->voice = male;
			return true;
		}
	}
	static std::map<std::string, std::shared_ptr<VoiceData>> made;
	static unsigned generation = 0;
	if (generation != s_generation)
		made.clear(), generation = s_generation;
	auto it = made.find(w->key);
	if (it == made.end())
		it = made.emplace(w->key, tongueOf(v, a->genus)).first;
	if (!it->second)
		return false;
	a->voice = it->second;
	return true;
}

float pitch(Agent* a, float usual, int stage) {
	oldCreature* c = creatureOf(a);
	const Traits* t = of(c);
	return t && stage >= 0 && stage < 7 && !t->voice.usualPitch() ? t->voice.pitch[stage] * (c->isFemale() ? 1 : t->voice.male) : usual;
}

float pace(Agent* a, float usual, int stage) {
	const Traits* t = of(creatureOf(a));
	return t && stage >= 0 && stage < 7 && !t->voice.usualPitch() ? t->voice.pace[stage] : usual;
}

std::string sound(Agent* a, const std::string& asked, int event) {
	const Worn* w = wornBy(creatureOf(a));
	if (!w || !w->traits || w->traits->voice.sounds.empty())
		return "";
	// (the creatures' own scripts, scrp 4 x 0 EVENT: 1 and 2 tickled, 0, 3,
	// and 12 hurt, 64 flinch, 66 sneeze, 67 cough, 68 shiver, 70 asleep, 72
	// dying; a kiss is told by its sound)
	const std::string kind = asked.rfind("kis", 0) == 0 ? "kiss"
		: event == 1 || event == 2						? "laugh"
		: event == 0 || event == 3 || event == 12 || event == 64 ? "hurt"
		: event == 66									? "sneeze"
		: event == 67									? "cough"
		: event == 68									? "shiver"
		: event == 70									? "snore"
		: event == 72									? "death"
														: "";
	auto it = w->traits->voice.sounds.find(kind);
	if (it == w->traits->voice.sounds.end() || it->second.empty())
		return "";
	const std::string name = "breed-" + w->key + "-" + kind;
	return findSoundFile(name + ".wav").empty() ? "" : name;
}

// ---- the egg -----------------------------------------------------------------------

namespace {

uint32_t hash2(int x, int y, uint32_t seed) {
	uint32_t h = seed * 374761393u + (uint32_t)x * 668265263u + (uint32_t)y * 2147483647u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}
float unit(uint32_t h) {
	return (h & 0xffffff) / 16777216.0f;
}
float smooth(float a, float b, float x) {
	x = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
	return x * x * (3 - 2 * x);
}
float noise(float x, float y, uint32_t seed) {
	const int ix = (int)std::floor(x), iy = (int)std::floor(y);
	const float fx = smooth(0, 1, x - ix), fy = smooth(0, 1, y - iy);
	auto v = [&](int dx, int dy) { return unit(hash2(ix + dx, iy + dy, seed)); };
	return (v(0, 0) * (1 - fx) + v(1, 0) * fx) * (1 - fy) + (v(0, 1) * (1 - fx) + v(1, 1) * fx) * fy;
}
// round marks scattered in cells: how much of one is here
float dots(float x, float y, float share, uint32_t seed) {
	const int ix = (int)std::floor(x), iy = (int)std::floor(y);
	float best = 0;
	for (int dy = -1; dy <= 1; dy++)
		for (int dx = -1; dx <= 1; dx++) {
			const uint32_t h = hash2(ix + dx, iy + dy, seed);
			if (unit(h) > share)
				continue;
			const uint32_t k = hash2(ix + dx, iy + dy, seed + 77);
			const float cx = ix + dx + 0.2f + 0.6f * unit(k), cy = iy + dy + 0.2f + 0.6f * unit(k >> 7), r = 0.18f + 0.32f * unit(hash2(ix + dx, iy + dy, seed + 5));
			best = std::max(best, 1 - smooth(r * 0.75f, r, std::hypot(x - cx, (y - cy) * 0.9f)));
		}
	return best;
}
// how much of a mark is here, by place round the egg (radians) and up it (-1 to 1)
float markAt(const Egg& e, float round, float up) {
	const float k = 9.0f - 7.0f * e.size; // (more and smaller, to fewer and larger)
	const float x = round * k, y = up * k * 1.4f;
	switch (e.pattern) {
		case Egg::SPECKLED: return dots(x * 1.6f, y * 1.6f, 0.15f + 0.85f * e.amount, e.seed);
		case Egg::SPOTTED: return dots(x * 0.65f, y * 0.65f, 0.2f + 0.8f * e.amount, e.seed);
		case Egg::MARBLED: {
			const float n = noise(x * 0.8f, y * 0.8f, e.seed) + 0.5f * noise(x * 1.7f, y * 1.7f, e.seed + 9), vein = std::fabs(n - 0.75f);
			const float w = 0.03f + 0.35f * e.amount;
			return 1 - smooth(w * 0.6f, w, vein);
		}
		case Egg::CHECKED: {
			const float share = 0.25f + 0.5f * e.amount;
			const bool a = x * 0.5f - std::floor(x * 0.5f) < share, b = y * 0.5f - std::floor(y * 0.5f) < share;
			return a != b ? 1.0f : 0.0f;
		}
		case Egg::BANDED: {
			const float yy = y * 0.6f + 0.35f * noise(x * 0.8f, y * 0.4f, e.seed), at = yy - std::floor(yy), w = 0.15f + 0.7f * e.amount;
			return smooth(0, 0.08f, at) * (1 - smooth(w, w + 0.08f, at));
		}
	}
	return 0;
}

struct Px {
	float r = 0, g = 0, b = 0;
	bool drawn = false;
	float light() const { return 0.3f * r + 0.59f * g + 0.11f * b; }
};
Px pixel(const Image& im, int i) {
	Px p;
	const uint8_t* d = im.data.data();
	if (im.format == if_rgb565 || im.format == if_rgb555) {
		const uint16_t v = d[i * 2] | (d[i * 2 + 1] << 8);
		p.drawn = v != 0;
		if (im.format == if_rgb565)
			p.r = ((v >> 11) & 31) * 255 / 31.f, p.g = ((v >> 5) & 63) * 255 / 63.f, p.b = (v & 31) * 255 / 31.f;
		else
			p.r = ((v >> 10) & 31) * 255 / 31.f, p.g = ((v >> 5) & 31) * 255 / 31.f, p.b = (v & 31) * 255 / 31.f;
	}
	return p;
}

} // namespace

std::vector<Image> eggPictures(const Egg& e, const Rgba* picture) {
	std::vector<Image> out;
	std::shared_ptr<creaturesImage> eggs;
	try {
		eggs = world.gallery->getImage("eggs");
	} catch (std::exception&) {
	}
	if (!eggs || eggs->images.size() < 88)
		return out;
	if (e.kind == Egg::STOCK || e.kind == Egg::USUAL) {
		for (int f = 0; f < 8; f++)
			out.push_back(eggs->images[size_t(e.stock) * 8 + f]);
		return out;
	}
	const int PLAIN_EGG = 1; // the game's plainest: its light and shade are laid over ours
	const Image& whole = eggs->images[PLAIN_EGG * 8 + 3];
	for (int f = 0; f < 8; f++) {
		const Image& shape = eggs->images[PLAIN_EGG * 8 + f];
		const Image& outline = f >= 4 ? whole : shape; // (where the pattern lies: the whole egg's, for the broken one too)
		if (shape.format != if_rgb565 && shape.format != if_rgb555)
			return {};
		int lx = outline.width, ly = outline.height, hx = -1, hy = -1;
		std::vector<std::pair<int, int>> rows(outline.height, {1 << 20, -1});
		double sum = 0, n = 0;
		for (int y = 0; y < outline.height; y++)
			for (int x = 0; x < outline.width; x++)
				if (const Px p = pixel(outline, y * outline.width + x); p.drawn) {
					lx = std::min(lx, x), ly = std::min(ly, y), hx = std::max(hx, x), hy = std::max(hy, y);
					rows[y].first = std::min(rows[y].first, x), rows[y].second = std::max(rows[y].second, x);
					sum += p.light(), n++;
				}
		if (n < 1)
			return {};
		const float usual = (float)(sum / n) * 1.12f;
		Image im;
		im.width = shape.width, im.height = shape.height, im.format = shape.format;
		im.colorkey = shape.colorkey; // (black is see-through, as in the game's: without it the egg stands in a black box)
		std::vector<uint8_t> d(size_t(im.width) * im.height * 2, 0);
		for (int y = 0; y < im.height; y++)
			for (int x = 0; x < im.width; x++) {
				const int i = y * im.width + x;
				Px p = pixel(shape, i);
				if (!p.drawn)
					continue;
				// (inside the broken shell: what all the game's eggs share)
				bool inside = f == 7;
				for (int k = 0; inside && k < 11; k++) {
					const Image& other = eggs->images[size_t(k) * 8 + f];
					const Px q = other.width == im.width && other.height == im.height ? pixel(other, i) : Px();
					inside = q.drawn && q.r == p.r && q.g == p.g && q.b == p.b;
				}
				if (!inside) {
					const auto row = y < (int)rows.size() ? rows[y] : std::make_pair(lx, hx);
					const float mid = (row.first + row.second) / 2.0f, half = std::max(1.0f, (row.second - row.first + 1) / 2.0f);
					const float across = std::clamp((x - mid) / half, -0.999f, 0.999f), up = 2.0f * (y - ly) / std::max(1, hy - ly) - 1;
					const float light = p.light() / usual;
					float c[3] = {(float)e.shell[0], (float)e.shell[1], (float)e.shell[2]};
					const float m = markAt(e, std::asin(across), up);
					for (int k = 0; k < 3; k++)
						c[k] += (e.marks[k] - c[k]) * m;
					if (picture && picture->w > 0) {
						// (fitted to the egg's height at zoom 1)
						const float s = picture->h / (std::max(1, hy - ly + 1) * e.zoom);
						const float ew = (float)(hx - lx + 1), eh = (float)(hy - ly + 1);
						const int px = (int)std::floor((x + 0.5f - (lx + hx + 1) / 2.0f - e.x * ew) * s + picture->w / 2.0f), py = (int)std::floor((y + 0.5f - (ly + hy + 1) / 2.0f - e.y * eh) * s + picture->h / 2.0f);
						if (px >= 0 && py >= 0 && px < picture->w && py < picture->h) {
							const uint8_t* q = &picture->px[(size_t(py) * picture->w + px) * 4];
							for (int k = 0; k < 3; k++)
								c[k] += (q[k] - c[k]) * (q[3] / 255.0f) * (1 - e.clear);
						}
					}
					const float gx = across + 0.35f, gy = up + 0.45f, shine = f == 7 ? 0 : e.gloss * std::exp(-(gx * gx * 14 + gy * gy * 9));
					for (int k = 0; k < 3; k++)
						c[k] = std::clamp(c[k] * light + 255 * shine, 0.0f, 255.0f);
					p.r = c[0], p.g = c[1], p.b = c[2];
				}
				uint16_t v;
				if (im.format == if_rgb565)
					v = (uint16_t)(((int)std::lround(p.r * 31 / 255) << 11) | ((int)std::lround(p.g * 63 / 255) << 5) | (int)std::lround(p.b * 31 / 255));
				else
					v = (uint16_t)(((int)std::lround(p.r * 31 / 255) << 10) | ((int)std::lround(p.g * 31 / 255) << 5) | (int)std::lround(p.b * 31 / 255));
				if (!v)
					v = 1 << 5; // (black is see-through)
				d[size_t(i) * 2] = v & 255, d[size_t(i) * 2 + 1] = v >> 8;
			}
		im.data = shared_array<uint8_t>(d.begin(), d.end());
		out.push_back(im);
	}
	return out;
}

Image withClearBlack(const Image& im) {
	Image out;
	out.width = im.width, out.height = im.height, out.format = if_rgba32;
	out.data = shared_array<uint8_t>(size_t(im.width) * im.height * 4);
	for (int i = 0; i < im.width * im.height; i++) {
		const Px p = pixel(im, i);
		uint8_t* o = &out.data[size_t(i) * 4];
		o[0] = (uint8_t)p.r, o[1] = (uint8_t)p.g, o[2] = (uint8_t)p.b, o[3] = p.drawn ? 255 : 0;
	}
	return out;
}

std::vector<Image> eggPicturesOf(int species, int slot) {
	const Traits* t = of(species, slot);
	if (!t || t->egg.kind == Egg::USUAL)
		return {};
	Rgba picture;
	if (t->egg.kind == Egg::DRAWN && !t->egg.picture.empty())
		try {
			MultiImage m = ImageUtils::ReadImage(fileOf(species, slot).parent_path() / (fileStem(species, slot) + "-egg.png"));
			if (!m.empty()) {
				const Image& im = m[0];
				picture.w = im.width, picture.h = im.height;
				const uint8_t* d = im.data.data();
				for (int i = 0; i < im.width * im.height; i++)
					switch (im.format) {
						case if_rgba32: picture.px.insert(picture.px.end(), d + i * 4, d + i * 4 + 4); break;
						case if_rgb24: picture.px.insert(picture.px.end(), {d[i * 3], d[i * 3 + 1], d[i * 3 + 2], 255}); break;
						case if_index8: {
							const Color c = im.palette ? im.palette[d[i]] : Color{d[i], d[i], d[i], 255};
							picture.px.insert(picture.px.end(), {c.r, c.g, c.b, c.a});
							break;
						}
						default: picture.px.insert(picture.px.end(), {0, 0, 0, 0});
					}
			}
		} catch (std::exception&) { // (the plain shell)
		}
	return eggPictures(t->egg, picture.w ? &picture : nullptr);
}

// ---- in the game ------------------------------------------------------------------

namespace {

std::set<std::string> s_ruled; // the breeds whose rules are in force
unsigned s_ruledFor = 0;
std::map<std::pair<std::string, int>, std::shared_ptr<creaturesImage>> s_eggs; // by breed and the egg picture it takes the place of
unsigned s_eggsFor = 0;
std::map<int, std::string> s_eggBreeds; // by the baby's genome name (OBV0): the breed whose egg it is, "" for the game's own look

// the breed with an egg of its own that this egg's baby is of, or "". A C2
// egg holds only the name of its baby's genome, in OBV0, so its genome is
// read from its file, once for each egg.
std::string eggBreedOf(int baby) {
	auto it = s_eggBreeds.find(baby);
	if (it != s_eggBreeds.end())
		return it->second;
	std::string key;
	try {
		const std::string name = genomeNameFromInt(baby);
		std::shared_ptr<genomeFile> g;
		if (world.history && world.history->hasMoniker(name))
			g = world.history->getMoniker(name).genome.lock();
		if (!g)
			g = world.loadGenome(name);
		const Traits* t = g ? ofGenome(*g, &key) : nullptr;
		if (!t || t->egg.kind == Egg::USUAL)
			key.clear();
	} catch (std::exception&) { // (a genome that cannot be read: the game's own egg)
		key.clear();
	}
	return s_eggBreeds[baby] = key;
}

void bringRules() {
	// every installed breed's rules, and a test creature's
	std::map<std::string, std::string> want;
	std::error_code ec;
	for (auto& dir : {folder(), TestCreatures::pictures() / "Breed Traits"})
		for (auto& f : fs::directory_iterator(dir, ec)) {
			const std::string stem = f.path().stem().string();
			const size_t dash = stem.find('-');
			const int slot = f.path().extension() == ".txt" && dash == 1 ? breedSlotFromName(stem.substr(2)) : -1;
			const Traits* t = slot >= 0 ? of(stem[0] - '0', slot) : nullptr;
			if (t && !t->rules.empty())
				want[stem] = t->rules;
		}
	for (auto& k : s_ruled)
		if (!want.count(k))
			Pheromones::removeRuleSet("", "breed " + k);
	s_ruled.clear();
	for (auto& [k, text] : want) {
		std::string errors;
		Pheromones::addRuleSet("", "breed " + k, text, &errors);
		s_ruled.insert(k);
		fmt::print("* BREED {}: its rules are in force{}{}\n", k, errors.empty() ? "" : ", less some lines: ", errors);
	}
}

void dressEggs() {
	if (s_eggsFor != s_generation)
		s_eggs.clear(), s_eggBreeds.clear(), s_eggsFor = s_generation;
	for (auto& a : world.agents) {
		if (!a || a->family != 2 || a->genus != 5 || a->species != 2 || a->isDying())
			continue;
		if (!a->var[0].hasInt() || a->var[0].getInt() == 0) // (no baby in it)
			continue;
		auto* sp = dynamic_cast<SpritePart*>(a->part(0));
		if (!sp)
			continue;
		const std::string key = eggBreedOf(a->var[0].getInt());
		if (key.empty())
			continue;
		const int first = (int)sp->getFirstImg();
		auto& ours = s_eggs[{key, first}];
		if (!ours) {
			// the game's egg pictures with this one's eight changed, under the
			// same name, so a saved egg is one of the game's
			const auto now = sp->getSprite();
			std::vector<Image> made = eggPicturesOf(key[0] - '0', breedSlotFromName(key.substr(2)));
			if (made.size() != 8 || now->images.size() < size_t(first) + 8) {
				s_eggBreeds[a->var[0].getInt()].clear(); // (not tried again every tick)
				continue;
			}
			std::vector<Image> frames = now->images;
			for (int f = 0; f < 8; f++)
				frames[size_t(first) + f] = made[f];
			ours = imageManager::fromFrames(now->getName(), std::move(frames));
		}
		if (sp->getSprite() != ours)
			sp->changeSprite(ours);
	}
}

} // namespace

void reset() {
	s_ruled.clear(), s_ruledFor = 0;
	s_worn.clear(), s_eggs.clear(), s_eggBreeds.clear();
	s_founderNow = false;
}

void tick() {
	if (engine.version != 2)
		return;
	dressEggs(); // (every tick, so a new egg is never seen in the game's own look first)
	if (world.tickcount % 10 != 3)
		return;
	freshen();
	if (s_ruledFor != s_generation) {
		const bool first = s_ruledFor == 0;
		s_ruledFor = s_generation;
		bringRules();
		if (!first) // (a breed's voice changed: those here speak with it)
			for (auto& a : world.agents)
				if (a && !a->isDying() && creatureOf(a.get()))
					setVoice(a.get());
	}
	if (world.tickcount % 5000 == 3) {
		s_eggBreeds.clear(); // (eggs long hatched; those still here are looked at again)
		for (auto it = s_worn.begin(); it != s_worn.end();)
			it = it->second.genome.expired() ? s_worn.erase(it) : std::next(it);
	}
}

} // namespace BreedTraits
