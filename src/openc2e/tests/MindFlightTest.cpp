// Choosing to fly (HomeostatMind; Flying.cpp does the flying): a creature
// that can fly flies to what it cannot walk to, walks to what is near, keeps
// its flights apart from the ways it walks, and learns them by flying and by
// watching.

#include "openc2e/creatures/CreatureMind.h"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Ledge {
	std::array<unsigned char, 256> chems{};
	std::vector<MindAction> actions = {{0, false}, {12, true}, {10, false}, {11, false}};
	std::unique_ptr<CreatureMind> mind = createCreatureMind("homeostat");
	unsigned int tick = 0;
	bool canFly = true, flying = false;
	float x = 0, y = 0, effort = 0.3f;
	unsigned char hungry = 200;
	std::vector<SeenAgent> seen;
	std::vector<SeenFlight> seenFlights;
	std::vector<FlightPerch> perches;
	int asked = 0;

	MindPerception perceive() {
		MindPerception p;
		p.creatureId = 1;
		p.self = "TEST";
		p.tick = tick;
		p.stage = adult;
		p.genus = 1;
		p.drives[2] = hungry;
		p.chemicals = chems.data();
		p.actions = &actions;
		p.actionFinished = true;
		p.x = x;
		p.y = y;
		p.visible = seen;
		p.flying = flying;
		p.canFly = canFly && !flying;
		p.flyEnergy = 1.0f;
		p.seenFlights = seenFlights;
		p.perches = perches;
		if (p.canFly)
			p.flightWay = [this](float fx, float fy, FlightOffer& o) {
				asked++;
				o.landY = fy + 40;
				o.effort = effort;
				o.distance = std::hypot(fx - x, fy - y);
				return true;
			};
		return p;
	}
	MindOutput step() {
		if (tick == 0)
			mind->born(perceive());
		tick++;
		MindOutput out = mind->tick(perceive());
		seenFlights.clear();
		return out;
	}
	MindView view() {
		MindView v;
		mind->view(v);
		return v;
	}
	// flights asked for in n ticks; where the last was to
	int flights(int n, float* toX = nullptr, float* toY = nullptr) {
		int f = 0;
		for (int i = 0; i < n; i++)
			if (MindOutput o = step(); o.fly) {
				f++;
				if (toX)
					*toX = o.flyX, *toY = o.flyY;
			}
		return f;
	}
};

SeenAgent food(float x, float y, bool reachable) {
	SeenAgent s;
	s.category = 6;
	s.x = x;
	s.y = y;
	s.distance = std::hypot(x, y);
	s.edible = 0.8f;
	s.reachable = reachable;
	return s;
}

} // namespace

TEST(MindFlight, FliesToFoodItCannotWalkTo) {
	Ledge up;
	up.seen = {food(80, -300, false)};
	float x = 0, y = 0;
	EXPECT_GT(up.flights(60, &x, &y), 0);
	EXPECT_FLOAT_EQ(x, 80);
	EXPECT_FLOAT_EQ(y, -300);
	Ledge walker; // (the same, unable to fly)
	walker.canFly = false;
	walker.seen = up.seen;
	EXPECT_EQ(walker.flights(60), 0);
	EXPECT_EQ(walker.asked, 0);
	Ledge spent; // (a flight that would take more strength than it has)
	spent.effort = 1.2f;
	spent.seen = up.seen;
	EXPECT_EQ(spent.flights(60), 0);
}

TEST(MindFlight, WalksToWhatIsNear) {
	Ledge l;
	l.seen = {food(80, 0, true)};
	EXPECT_EQ(l.flights(60), 0);
	Ledge remembers;
	remembers.step();
	remembers.mind->loadState("food 400 0 0 1 3 -1\n"); // (on its own floor)
	EXPECT_EQ(remembers.flights(60), 0);
	Ledge edge; // (just over the line into the next square of its map)
	edge.x = 110, edge.y = 90;
	edge.step();
	edge.mind->loadState("food 130 110 0 1 3 -1\n");
	EXPECT_EQ(edge.flights(60), 0);
}

TEST(MindFlight, FliesToRememberedFoodOnAnotherFloor) {
	Ledge l;
	l.step();
	l.mind->loadState("food 300 -500 0 1 3 -1\n");
	float x = 0, y = 0;
	EXPECT_GT(l.flights(60, &x, &y), 0);
	EXPECT_NEAR(x, 300, 1);
	EXPECT_NEAR(y, -500, 1);
	Ledge walker;
	walker.canFly = false;
	walker.step();
	walker.mind->loadState("flightlink 0 0 300 -500 5 0\nfood 300 -500 0 1 3 -1\n");
	EXPECT_EQ(walker.flights(60), 0); // (a flight it knows is no use on foot)
}

// A flight is learned as a flight and never as a way to walk: nothing goes
// into the place map while it is in the air.
TEST(MindFlight, FlightsAreKeptApartFromTheWalkingMap) {
	Ledge l;
	l.seen = {food(80, -300, false)};
	bool off = false;
	for (int i = 0; i < 60 && !off; i++)
		off = l.step().fly;
	ASSERT_TRUE(off);
	auto edges = [&] {
		const std::string s = l.mind->saveState();
		size_t n = 0;
		for (size_t at = 0; (at = s.find("\npedge ", at)) != std::string::npos; at++)
			n++;
		return n;
	};
	const size_t before = edges();
	l.flying = true;
	for (int i = 0; i < 20; i++) {
		l.x += 4;
		l.y -= 15;
		EXPECT_FALSE(l.step().fly);
	}
	l.flying = false;
	l.step();
	EXPECT_EQ(edges(), before);
	EXPECT_EQ(l.view().flights, 1);
	EXPECT_EQ(l.view().flightWays, 1);
	const std::string saved = l.mind->saveState();
	EXPECT_NE(saved.find("flightlink 0 0 80 -300 1 0"), std::string::npos) << saved.substr(0, 300);
	Ledge other;
	other.step();
	other.mind->loadState(saved);
	EXPECT_EQ(other.view().flightWays, 1);
	EXPECT_EQ(other.view().flights, 1);
}

TEST(MindFlight, LearnsFlightsByWatching) {
	Ledge l;
	l.hungry = 0;
	l.step();
	l.seenFlights = {{0, 0, 200, -400}, {0, 0, 100, 0}}; // (the second could as well be walked)
	l.step();
	EXPECT_EQ(l.view().flightWays, 1);
}

// One that never gets off the ground is not asked for over and over.
TEST(MindFlight, AFlightThatComesToNothingIsLeftAWhile) {
	Ledge l;
	l.seen = {food(80, -300, false)};
	EXPECT_LE(l.flights(300), 6); // (three ticks' asking, then not for 400)
}

// a baby or a beginner flutters along its own floor, though that is near
// enough to walk; one who is past that does not
TEST(MindFlight, TheyPractiseWhereTheyAre) {
	for (bool practice : {true, false}) {
		Ledge l;
		l.hungry = 60;
		l.perches = {{1, l.x + 70, l.y + 40, 70, practice}};
		EXPECT_EQ(l.flights(200) > 0, practice);
	}
}

/* vim: set noet: */

TEST(MindFlight, DoesNotDropOffOnTheWing) {
	Ledge l;
	l.hungry = 60; // (too hungry, it stays awake anyway)
	l.step();
	EXPECT_FALSE(l.step().resistSleep);
	l.flying = true;
	EXPECT_TRUE(l.step().resistSleep);
	l.flying = false; // (landed: it may)
	l.step();
	EXPECT_FALSE(l.step().resistSleep);
}
