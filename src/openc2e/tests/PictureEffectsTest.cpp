// The effects the graphics card makes (PictureEffects.h): the leaves by the
// calendar, the light in the water by the time of day, and its frame rate.
#include "PictureEffects.h"

#include "Weather.h"
#include "common/Image.h"

#include <cmath>
#include <gtest/gtest.h>

using namespace PictureEffects;

TEST(PictureEffects, LeavesTurnInAutumnAndGrowGreenInSpring) {
	EXPECT_EQ(autumnAt(1, 3.9f).turned, 0);
	EXPECT_EQ(autumnAt(2, 0).turned, 0);
	EXPECT_GT(autumnAt(2, 1.5f).turned, 0.3f);
	EXPECT_EQ(autumnAt(2, 3).turned, 1);
	EXPECT_EQ(autumnAt(2, 3).browned, 0);
	EXPECT_EQ(autumnAt(3, 3).browned, 1);
	EXPECT_EQ(autumnAt(0, 0).turned, 1);
	EXPECT_EQ(autumnAt(0, 2).turned, 0);
}

TEST(PictureEffects, TheSunCrossesTheSkyInOneSweep) {
	EXPECT_GT(waterLightAt(0, 0).slant, 1); // from the east
	EXPECT_LT(waterLightAt(3, 1).slant, -1); // from the west
	float last = 9;
	for (int part = 0; part < 4; part++)
		for (float through : {0.0f, 0.5f, 0.99f}) {
			const float s = waterLightAt(part, through).slant;
			EXPECT_LT(s, last);
			last = s;
		}
	for (int part = 0; part < 3; part++) // (no jump from one part of the day to the next)
		EXPECT_NEAR(waterLightAt(part, 1).slant, waterLightAt(part + 1, 0).slant, 1e-4f);
}

TEST(PictureEffects, TheWaterTakesTheColorOfTheHour) {
	const auto noon = waterLightAt(2, 0.5f), dusk = waterLightAt(3, 0.5f), night = waterLightAt(4, 0.5f);
	EXPECT_GT(dusk.color[0], 2 * dusk.color[2]); // amber
	EXPECT_GT(night.color[2], night.color[0]); // silver-blue
	EXPECT_GT(noon.ripples, dusk.ripples);
	EXPECT_GT(dusk.ripples, night.ripples);
	EXPECT_GT(night.fade, noon.fade); // the moon's light goes less deep
}

TEST(PictureEffects, TheWeatherReachesTheWater) {
	const auto clear = waterWeatherAt(Weather::CLEAR, 1), storm = waterWeatherAt(Weather::THUNDERSTORM, 1);
	EXPECT_EQ(clear.rays, 1);
	EXPECT_EQ(clear.patter, 0);
	for (int s : {Weather::THUNDERSTORM, Weather::TORRENTIAL, Weather::FOG})
		EXPECT_EQ(waterWeatherAt(s, 1).rays, 0); // no sunbeams through those
	for (int s : {Weather::LIGHT_SHOWERS, Weather::SHOWERS, Weather::THUNDERSTORM, Weather::TORRENTIAL})
		EXPECT_GT(waterWeatherAt(s, 1).patter, 0);
	for (int s : {Weather::FOG, Weather::SNOW, Weather::HEATWAVE, Weather::WINDSTORM})
		EXPECT_EQ(waterWeatherAt(s, 1).patter, 0);
	EXPECT_GT(waterWeatherAt(Weather::WINDSTORM, 1).speed, 2);
	EXPECT_LT(waterWeatherAt(Weather::FOG, 1).speed, 1);
	EXPECT_GT(waterWeatherAt(Weather::HEATWAVE, 1).rays, 1);
	const auto frozen = waterWeatherAt(Weather::CLEAR, 1, 1);
	EXPECT_EQ(frozen.rays, 0);
	EXPECT_LT(frozen.speed, 0.5f);
	EXPECT_GT(frozen.ripples, 0);
	// (and it comes on as the spell does)
	EXPECT_EQ(waterWeatherAt(Weather::THUNDERSTORM, 0).ripples, clear.ripples);
	EXPECT_NEAR(waterWeatherAt(Weather::THUNDERSTORM, 0.5f).ripples, (clear.ripples + storm.ripples) / 2, 1e-5f);
}

TEST(PictureEffects, TheFrameRateHoldsItStillBetweenSteps) {
	EXPECT_FLOAT_EQ(stepped(1.2345f, 0), 1.2345f); // every frame
	EXPECT_FLOAT_EQ(stepped(1.01f, 10), stepped(1.09f, 10));
	EXPECT_GT(stepped(1.11f, 10), stepped(1.09f, 10));
	for (int rate : {30, 20, 15, 12, 10}) { // that many steps in a second, and no more
		int steps = 0;
		float last = -1;
		for (int i = 0; i < 600; i++)
			if (const float t = stepped(i / 600.0f, rate); t != last)
				last = t, steps++;
		EXPECT_EQ(steps, rate);
	}
}

TEST(PictureEffects, TheSnowsMapSaysWhereItLiesAndHowFarOutAThingStands) {
	Image picture;
	picture.width = 64;
	picture.height = 48;
	picture.format = if_rgba32;
	picture.data = shared_array<uint8_t>((size_t)64 * 48 * 4);
	for (int y = 0; y < 48; y++)
		for (int x = 0; x < 64; x++) {
			uint8_t* p = picture.data.data() + (y * 64 + x) * 4;
			p[0] = (uint8_t)x;
			p[1] = (uint8_t)y;
			p[2] = x < 32 ? 255 : 0; // (snow reaches the left half)
			p[3] = 255;
		}
	const SnowMap s = readSnowMap(picture);
	ASSERT_EQ(s.look.size(), (size_t)64 * 48 * 2);
	EXPECT_EQ(s.look[(5 * 64 + 7) * 2], 7);
	EXPECT_EQ(s.look[(5 * 64 + 7) * 2 + 1], 5);
	EXPECT_EQ(s.exposed(0, 0, 32, 40), 4);
	EXPECT_EQ(s.exposed(32, 0, 64, 40), 0);
	EXPECT_EQ(s.exposed(16, 0, 48, 40), 2);
	EXPECT_EQ(s.exposed(64, 0, 96, 40), 4); // (the world is round)
	EXPECT_EQ(s.exposed(-32, 0, 0, 40), 0);
	EXPECT_EQ(s.exposed(0, 200, 32, 240), 0); // (below the map)
	EXPECT_EQ(SnowMap{}.exposed(0, 0, 10, 10), 0);
}

TEST(PictureEffects, AnotherPaintingDoesNotGetTheMapsSnow) {
	Image picture;
	picture.width = 8352;
	picture.height = 2400;
	picture.format = if_rgb24;
	picture.data = shared_array<uint8_t>((size_t)8352 * 2400 * 3);
	for (int grey : {0, 60, 255}) {
		std::fill_n(picture.data.data(), (size_t)8352 * 2400 * 3, (uint8_t)grey);
		EXPECT_LT(paintingLikeness(picture), 0.3f);
	}
	picture.width = 4096;
	EXPECT_EQ(paintingLikeness(picture), 0);
}

// (late, 2027-01-01)
TEST(PictureEffects, OnlyLeavesTurnInAutumn) {
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(1240, 480)); // the shrub by the great tree
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(1380, 590)); // the boulder beneath it
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(3000, 1000)); // the jungle tree, high and low
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(3700, 1600));
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(3980, 1780));
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(3000, 1660)); // the glass tube
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(2300, 2000)); // a dome's garden
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(4070, 700)); // ivy on the arch
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(4662, 180)); // the bell
	// (the clusters the owner circled, 2027-01-02)
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(3500, 1590)); // above the glass tube's end
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(3460, 1650)); // the tube itself
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(1790, 760)); // the fern in the ruins
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(2080, 690)); // the palm on the boulder
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(2300, 840)); // the big-leaved plant
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(2250, 730)); // the log over it
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(1800, 1130)); // the trees in the cave
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(1730, 100)); // but not the great tree's ivy
	EXPECT_TRUE(PictureEffects::paintedLeavesTurn(3850, 670)); // the palms at the bridge's east end
	EXPECT_FALSE(PictureEffects::paintedLeavesTurn(3762, 760)); // a post before them
}

TEST(PictureEffects, SnowGathersOnADrumAgain) {
	EXPECT_EQ(PictureEffects::gathered(0), 0);
	EXPECT_EQ(PictureEffects::gathered(50), 0);
	EXPECT_NEAR(PictureEffects::gathered(500), 0.5f, 0.01f);
	EXPECT_EQ(PictureEffects::gathered(5000), 1);
}

TEST(Weather, TheBiodomesKeepTheirClimate) {
	EXPECT_TRUE(Weather::inBiodome(1934, 1730)); // the globe
	EXPECT_TRUE(Weather::inBiodome(1938, 2068)); // the two domes
	EXPECT_TRUE(Weather::inBiodome(2380, 2068));
	EXPECT_TRUE(Weather::inBiodome(8296, 968)); // the garden globe, on both sides of the map's seam
	EXPECT_TRUE(Weather::inBiodome(29, 951));
	EXPECT_TRUE(Weather::inBiodome(111, 1269)); // the dome below it
	EXPECT_FALSE(Weather::inBiodome(3000, 1000)); // the jungle
	EXPECT_FALSE(Weather::inBiodome(5000, 500)); // the desert
}
