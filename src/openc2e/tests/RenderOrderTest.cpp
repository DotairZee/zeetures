// The drawing order is a sorted set keyed on planes as they are now: a plane
// changed without a re-sort is put right before drawing (World::
// keepRendersSorted; owner, 2026-12-03: a creature drawn behind the medicine
// cabinet).

#include "World.h"
#include "renderable.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {

struct Flat : renderable {
	unsigned int plane;
	explicit Flat(unsigned int p)
		: plane(p) { addZOrder(); }
	void render(RenderTarget*, int, int) override {}
	unsigned int getZOrder() const override { return plane; }
};

std::vector<unsigned int> planes() {
	std::vector<unsigned int> out;
	for (auto* r : world.renders)
		if (dynamic_cast<Flat*>(r)) // (other tests may leave pieces in the world)
			out.push_back(r->getZOrder());
	return out;
}

} // namespace

TEST(RenderOrder, PlaneChangedWithoutResortIsPutRight) {
	const size_t before = world.renders.size();
	std::vector<std::unique_ptr<Flat>> all;
	for (unsigned int p : {1000u, 1450u, 1500u, 1600u, 5500u})
		all.push_back(std::make_unique<Flat>(p));
	// a creature (1500) boards a cable car: drawn at the car's plane now, but
	// left in its old place
	Flat* rider = all[2].get();
	rider->plane = 5600;
	EXPECT_FALSE(std::is_sorted(world.renders.begin(), world.renders.end(), world.renders.key_comp()));
	// and a creature put down meanwhile goes in somewhere
	all.push_back(std::make_unique<Flat>(1500));
	world.keepRendersSorted();
	EXPECT_EQ(planes(), (std::vector<unsigned int>{1000, 1450, 1500, 1600, 5500, 5600}));
	// already in order: left alone
	world.keepRendersSorted();
	EXPECT_EQ(planes(), (std::vector<unsigned int>{1000, 1450, 1500, 1600, 5500, 5600}));
	all.clear();
	EXPECT_EQ(world.renders.size(), before);
}
