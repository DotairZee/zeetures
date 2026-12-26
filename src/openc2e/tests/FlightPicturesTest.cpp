// A breed whose body has other pictures with its wings open, shown only while
// it flies (BreedTraits::FlightPictures, SkeletalCreature::addFlightPictures):
// they are shown in the air and nowhere else, nothing of the creature moves
// when they take the place of the usual ones, and they are kept with a breed.

#include "creatures/BreedTraits.h"
#include "creatures/FlyPoses.h"
#include "creatures/PoseModel.h"
#include "Engine.h"
#include "Map.h"
#include "MetaRoom.h"
#include "PathResolver.h"
#include "World.h"
#include "creatures/BreedSlots.h"
#include "creatures/Flight.h"
#include "common/creaturesImage.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <random>

namespace fs = std::filesystem;

namespace {

Image oblong(int w, int h) {
	Image im;
	im.width = w, im.height = h, im.format = if_rgb565;
	im.data = shared_array<uint8_t>(size_t(w) * h * 2);
	for (size_t i = 0; i < size_t(w) * h * 2; i++)
		im.data[i] = 0x55;
	return im;
}

using Joints = std::vector<std::vector<std::pair<int, int>>>;

// a body leaning four ways to the right, and four to the left, then upright
Joints bodyJoints(int dx, int dy) {
	Joints all;
	for (int f = 0; f < 10; f++) {
		const int lean = f < 4 ? 9 - 3 * f : f < 8 ? 3 * (f - 4) - 9 : 0;
		std::vector<std::pair<int, int>> line = {{20 + lean, 4}, {17, 34}, {23, 36}, {18 + lean / 2, 12}, {22 + lean / 2, 13}, {14, 33}};
		for (auto& [x, y] : line)
			x += dx, y += dy;
		all.push_back(line);
	}
	return all;
}

// (dx, dy: how much farther in the body's joints are on its flight pictures; none: no such pictures)
std::array<PoseModel::Part, 14> parts(bool open, int dx = 41, int dy = 17) {
	std::array<PoseModel::Part, 14> out;
	for (int i = 0; i < 14; i++) {
		const int frames = i == 1 ? 120 : 10;
		for (int f = 0; f < frames; f++)
			out[i].frames.push_back(oblong(i == 0 ? 40 : 14, i == 0 ? 42 : 24));
		if (i == 0)
			out[i].joints = bodyJoints(0, 0);
		else
			for (int f = 0; f < 10; f++) {
				const int bend = f < 4 ? 3 * f - 5 : f < 8 ? 5 - 3 * (f - 4) : 0;
				out[i].joints.push_back({{7 - bend / 2, 3}, {7 + bend, 20}});
			}
	}
	if (open) {
		for (int f = 0; f < 10; f++)
			out[0].flightFrames.push_back(oblong(130, 80));
		out[0].flightJoints = bodyJoints(dx, dy);
	}
	return out;
}

struct DataHere { // a player's data folder, for a test
	fs::path at;
	std::vector<DataDirectory> was = data_directories;
	int version = engine.version;
	DataHere() {
		at = fs::temp_directory_path() / ("zeetures-flight-pictures-" + std::to_string(std::random_device()()));
		fs::create_directories(at);
		data_directories.push_back(DataDirectory(at));
		engine.version = 2;
		breedFilesChanged();
	}
	~DataHere() {
		data_directories = was;
		engine.version = version;
		breedFilesChanged();
		std::error_code ec;
		fs::remove_all(at, ec);
	}
};

struct SmallWorld {
	DataHere here;
	SmallWorld() {
		world.map->Reset();
		world.map->addMetaRoom(0, 0, 1000, 1000, "");
	}
	~SmallWorld() {
		world.map->Reset();
	}
};

const PoseModel::Drawn* bodyOf(const std::vector<PoseModel::Drawn>& drawn) {
	for (auto& d : drawn)
		if (d.part == 0)
			return &d;
	return nullptr;
}
bool isOpen(const PoseModel::Drawn& d) {
	return d.part == 0 && d.image->width != 40 && d.image->width != 42; // (a turned one is square, or on its side)
}

} // namespace

TEST(FlightPictures, ShownInTheAirAndTheCreatureDoesNotJump) {
	SmallWorld here;
	PoseModel plain, open;
	ASSERT_TRUE(plain.setParts(parts(false)));
	ASSERT_TRUE(open.setParts(parts(true)));
	PoseModel::Mover who;
	who.style = Flight::BODY_WINGS;
	for (auto move : {PoseModel::UP_AND_DOWN, PoseModel::RISE, PoseModel::ALONG}) {
		const PoseModel::Film a = plain.film(move, who, 40), b = open.film(move, who, 40);
		ASSERT_EQ(a.moments.size(), b.moments.size());
		int opened = 0, closed = 0;
		for (size_t t = 0; t < a.moments.size(); t++) {
			auto &p = a.moments[t], &q = b.moments[t];
			ASSERT_EQ(p.parts.size(), q.parts.size());
			EXPECT_NEAR(p.x, q.x, 1) << move << " " << t;
			EXPECT_NEAR(p.y, q.y, 1) << move << " " << t;
			for (size_t i = 0; i < p.parts.size(); i++) {
				ASSERT_EQ(p.parts[i].part, q.parts[i].part);
				if (p.parts[i].part == 0) {
					const PoseModel::Drawn &x = p.parts[i], &y = q.parts[i];
					isOpen(y) || y.turn || x.turn ? opened++ : closed++;
					continue;
				}
				// (every other part where it is without them)
				EXPECT_NEAR(p.parts[i].x - p.midX, q.parts[i].x - q.midX, 1.01f) << move << " " << t << " part " << p.parts[i].part;
				EXPECT_NEAR(p.parts[i].y - p.midY, q.parts[i].y - q.midY, 1.01f) << move << " " << t << " part " << p.parts[i].part;
			}
		}
		EXPECT_GT(opened, 0) << move;
		if (move == PoseModel::UP_AND_DOWN) { // (open as it crouches to take off, shut once it has landed)
			EXPECT_GT(closed, 0);
			EXPECT_TRUE(isOpen(*bodyOf(b.moments.front().parts)));
			EXPECT_FALSE(isOpen(*bodyOf(b.moments.back().parts)));
		} else
			EXPECT_EQ(closed, 0) << move;
	}
}

TEST(FlightPictures, EveryPoseOfTheFlightHasThem) {
	SmallWorld here;
	PoseModel plain, open;
	ASSERT_TRUE(plain.setParts(parts(false)));
	ASSERT_TRUE(open.setParts(parts(true)));
	for (int pose : {FlyPoses::CROUCH, FlyPoses::HANG, FlyPoses::HANG_FWD, FlyPoses::HANG_BACK, FlyPoses::FLARE}) {
		const auto a = plain.fly(pose), b = open.fly(pose);
		const PoseModel::Drawn *usual = bodyOf(a), *wings = bodyOf(b);
		ASSERT_TRUE(usual && wings);
		EXPECT_TRUE(isOpen(*wings));
		EXPECT_EQ(wings->frame, usual->frame + 10); // (of the same lean)
		// its neck on the same spot as the usual picture's
		EXPECT_EQ(wings->jointX, usual->jointX);
		EXPECT_EQ(wings->jointY, usual->jointY);
	}
}

TEST(FlightPictures, NeverShownSwimmingOrHopping) {
	SmallWorld here;
	PoseModel plain, open;
	ASSERT_TRUE(plain.setParts(parts(false)));
	ASSERT_TRUE(open.setParts(parts(true)));
	auto same = [&](const std::vector<PoseModel::Drawn>& a, const std::vector<PoseModel::Drawn>& b, const std::string& what) {
		ASSERT_EQ(a.size(), b.size()) << what;
		for (size_t i = 0; i < a.size(); i++) {
			EXPECT_EQ(a[i].x, b[i].x) << what;
			EXPECT_EQ(a[i].y, b[i].y) << what;
			EXPECT_EQ(a[i].image->width, b[i].image->width) << what;
			EXPECT_EQ(a[i].image->height, b[i].image->height) << what;
		}
	};
	(void)open.fly(FlyPoses::HANG); // (just down from a flight)
	for (float pitch = -90; pitch <= 90; pitch += 15)
		for (int f = 0; f < PoseModel::cycleLength(false); f++)
			same(plain.swim(false, f, pitch), open.swim(false, f, pitch), "under water at " + std::to_string(pitch));
	for (int f = 0; f < PoseModel::cycleLength(true); f++)
		same(plain.swim(true, f, 0), open.swim(true, f, 0), "at the surface");
	for (int climb : {1, 2, 3})
		same(plain.swim(true, 0, 0, climb), open.swim(true, 0, 0, climb), "climbing out");
	for (int pose = 0; pose < 3; pose++)
		same(plain.hop(pose, true), open.hop(pose, true), "hopping");
}

TEST(FlightPictures, OneNotDrawnIsNeverShown) {
	// (only one lean drawn: the others are blank, with no joints)
	SmallWorld here;
	auto p = parts(true);
	for (int f = 0; f < 10; f++)
		if (f != 1 && f != 5) {
			p[0].flightFrames[f] = oblong(4, 4);
			p[0].flightJoints[f].assign(6, {0, 0});
		}
	PoseModel open;
	ASSERT_TRUE(open.setParts(p));
	for (int pose : {FlyPoses::CROUCH, FlyPoses::HANG, FlyPoses::HANG_BACK, FlyPoses::FLARE}) {
		const auto drawn = open.fly(pose);
		ASSERT_TRUE(bodyOf(drawn));
		EXPECT_EQ(bodyOf(drawn)->frame, 11u) << pose;
	}
}

// ---- kept with a breed ----

namespace {

std::vector<uint8_t> s16(int frames, int w, int h) {
	std::vector<uint8_t> out;
	auto put16 = [&](uint32_t v) { out.push_back(v & 255), out.push_back((v >> 8) & 255); };
	auto put32 = [&](uint32_t v) { put16(v & 0xffff), put16(v >> 16); };
	put32(1), put16(frames);
	for (int f = 0; f < frames; f++)
		put32(6 + 8 * frames + f * w * h * 2), put16(w), put16(h);
	for (int i = 0; i < frames * w * h; i++)
		put16(0x1234);
	return out;
}
std::vector<uint8_t> att(int lines) {
	std::string s;
	for (int l = 0; l < lines; l++)
		s += "50 10 45 40 55 41 48 20 52 21 40 " + std::to_string(30 + l) + "\r\n";
	return {s.begin(), s.end()};
}
std::vector<uint8_t> flightFiles(const std::string& name) {
	return name.ends_with(".s16") ? s16(10, 100, 60) : name.ends_with(".att") ? att(10) : std::vector<uint8_t>();
}

} // namespace

TEST(FlightPictures, TheirListIsWrittenAndReadSafely) {
	BreedTraits::Traits t;
	t.name = "Scarabs";
	EXPECT_EQ(BreedTraits::write(t).find("flight-pictures"), std::string::npos); // (a breed without any says nothing of them)
	t.flightPictures = {"m4", "f0"};
	EXPECT_EQ(BreedTraits::read(BreedTraits::write(t)).flightPictures, t.flightPictures);
	const std::vector<std::string> good = {"m6"};
	EXPECT_EQ(BreedTraits::read("flight-pictures=m7,x4,../4,m44,,m6,m6,4m\n").flightPictures, good);
}

TEST(FlightPictures, InstalledMovedAndReplaced) {
	DataHere here;
	BreedTraits::Traits t;
	t.name = "Scarabs", t.flight = Flight::BODY_WINGS, t.flightPictures = {"m4", "f4"};
	std::vector<std::string> files;
	ASSERT_TRUE(BreedTraits::install(t, 2, 30, here.at, flightFiles, &files));
	const std::string stem = BreedTraits::fileStem(2, 30);
	EXPECT_EQ(files.size(), 5u); // (two of each, and the list)
	EXPECT_NE(std::find(files.begin(), files.end(), "Breed Traits/" + stem + "-fly-m4.s16"), files.end());
	const auto* got = BreedTraits::flightPictures(2, 30, false, 4);
	ASSERT_TRUE(got);
	EXPECT_EQ(got->pictures->numframes(), 10u);
	EXPECT_EQ(got->pictures->width(0), 100u);
	EXPECT_EQ(got->joints.attachments[3][11], 33u);
	EXPECT_EQ(BreedTraits::flightPictures(2, 30, false, 4), got); // (kept)
	EXPECT_TRUE(BreedTraits::flightPictures(2, 30, true, 4));
	EXPECT_FALSE(BreedTraits::flightPictures(2, 30, false, 3));
	EXPECT_FALSE(BreedTraits::flightPictures(2, 31, false, 4));
	// to another slot
	files.clear();
	BreedTraits::moved(2, 30, 2, 40, files);
	EXPECT_EQ(files.size(), 5u);
	EXPECT_TRUE(BreedTraits::flightPictures(2, 40, true, 4));
	// a later version of it without them: none are left to be found
	t.flightPictures.clear();
	ASSERT_TRUE(BreedTraits::install(t, 2, 30, here.at, flightFiles));
	EXPECT_FALSE(BreedTraits::flightPictures(2, 30, false, 4));
	EXPECT_FALSE(fs::exists(here.at / "Breed Traits" / (stem + "-fly-m4.s16")));
}

TEST(FlightPictures, AStrangersFilesAreLeftOutIfTheyAreNotRight) {
	DataHere here;
	BreedTraits::Traits t;
	t.name = "Odd", t.flight = Flight::BODY_WINGS, t.flightPictures = {"m0", "m1", "m2", "m3", "m4", "m5"};
	auto read = [](const std::string& name) {
		std::vector<uint8_t> d = flightFiles(name);
		if (name == "fly-m0.s16")
			d.resize(d.size() / 2); // cut short
		if (name == "fly-m1.s16")
			d[10] = d[11] = d[12] = d[13] = 0xff; // enormous, by what it says
		if (name == "fly-m2.att")
			d = att(4);
		if (name == "fly-m3.s16")
			d = s16(9, 100, 60);
		if (name == "fly-m5.att")
			d.clear();
		return d;
	};
	ASSERT_TRUE(BreedTraits::install(t, 2, 30, here.at, read));
	const std::vector<std::string> only = {"m4"};
	ASSERT_TRUE(BreedTraits::of(2, 30));
	EXPECT_EQ(BreedTraits::of(2, 30)->flightPictures, only);
	// (and a file that goes missing afterwards: as if there were none)
	fs::remove(here.at / "Breed Traits" / (BreedTraits::fileStem(2, 30) + "-fly-m4.att"));
	breedFilesChanged();
	EXPECT_FALSE(BreedTraits::flightPictures(2, 30, false, 4));
}
