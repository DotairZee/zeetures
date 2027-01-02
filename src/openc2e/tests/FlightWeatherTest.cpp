// Weather and flight (creatures/FlightWeather.h): harder in a storm but never
// refused, and each kind of flier feels each kind of weather its own way.
#include "Weather.h"
#include "creatures/Flight.h"
#include "creatures/FlightWeather.h"

#include <gtest/gtest.h>

using namespace FlightWeather;

namespace {
Sky worstStorm() {
	Sky s;
	s.storm = 1, s.wind = 2.4f, s.gust = 1, s.wet = 1;
	return s;
}
const int STYLES[] = {Flight::WINGLESS, Flight::BODY_WINGS, Flight::ARM_WINGS};
} // namespace

TEST(FlightWeather, NoWeatherChangesNothing) {
	for (int style : STYLES)
		for (int dir : {-1, 0, 1}) {
			const Toll t = toll(Sky{}, style, 0.5f, dir);
			EXPECT_FLOAT_EQ(t.level, 1);
			EXPECT_FLOAT_EQ(t.climb, 1);
			EXPECT_FLOAT_EQ(t.rise, 1);
			EXPECT_FLOAT_EQ(t.cost, 1);
			EXPECT_FLOAT_EQ(t.rest, 1);
			EXPECT_FLOAT_EQ(t.push, 0);
			EXPECT_FLOAT_EQ(t.bob, 0);
			EXPECT_FLOAT_EQ(urge(Sky{}, style, 0, 0, 0, 0, 0, 0), 1);
		}
	EXPECT_GT(reach(0, 0), 1e8f);
}

TEST(FlightWeather, StormsMakeItHarderButNeverStopAnyone) {
	for (int style : STYLES)
		for (int dir : {-1, 0, 1}) {
			Sky s;
			s.storm = 1;
			const Toll t = toll(s, style, 0, dir);
			EXPECT_LT(t.level, 1);
			EXPECT_LT(t.climb, 1);
			EXPECT_LT(t.rise, 1);
			EXPECT_GT(t.cost, 1);
			const Toll worst = toll(worstStorm(), style, 0, dir);
			EXPECT_LE(worst.cost, 2.2f);
			EXPECT_GT(worst.level, 0.5f);
			EXPECT_GT(worst.climb, 0.4f);
			EXPECT_GT(worst.rise, 0.3f);
		}
	EXPECT_GT(urge(worstStorm(), Flight::BODY_WINGS, -1, -2, 1, 0, 0, 0), 0);
}

TEST(FlightWeather, WindHelpsOneWayAndHindersTheOther) {
	Sky s;
	s.wind = 2;
	for (int style : STYLES) {
		EXPECT_LT(toll(s, style, 0.5f, 1).cost, 1);
		EXPECT_GT(toll(s, style, 0.5f, -1).cost, 1);
		// (never blown backward)
		for (float speed : {0.8f, 2.0f, 5.0f})
			EXPECT_LT(pushed(toll(s, style, 0.5f, -1).push, speed, -1), speed * 0.5f);
	}
	EXPECT_LT(toll(s, Flight::ARM_WINGS, 0.5f, -1).cost, toll(s, Flight::BODY_WINGS, 0.5f, -1).cost);
	s.gust = 1;
	EXPECT_LT(toll(s, Flight::BODY_WINGS, 1, 1).bob, toll(s, Flight::BODY_WINGS, 0, 1).bob);
}

TEST(FlightWeather, WetColdAndWarmthByTheKindOfFlight) {
	Sky wet, cold, warm;
	wet.wet = 1, cold.cold = 1, warm.lift = warm.heat = 1;
	EXPECT_GT(toll(wet, Flight::BODY_WINGS, 0.5f, 1).cost, 1.3f);
	EXPECT_FLOAT_EQ(toll(wet, Flight::WINGLESS, 0.5f, 1).cost, 1);
	EXPECT_LT(toll(wet, Flight::WINGLESS, 0.5f, 1).level, 1);
	EXPECT_LT(toll(cold, Flight::ARM_WINGS, 0.5f, 1).rest, toll(cold, Flight::WINGLESS, 0.5f, 1).rest);
	EXPECT_LT(toll(warm, Flight::BODY_WINGS, 0.5f, 0).cost, 0.6f);
	EXPECT_LT(toll(warm, Flight::ARM_WINGS, 0.5f, 0).cost, 1);
	EXPECT_GT(toll(warm, Flight::WINGLESS, 0.5f, 0).cost, 1);
}

TEST(FlightWeather, FlightsTeachTheWeather) {
	Feelings f{};
	Sky storm;
	storm.storm = 1;
	learn(f, kindsOf(storm), -1, 0);
	EXPECT_LT(f[STORM], -0.2f);
	EXPECT_FLOAT_EQ(f[COLD], 0);
	EXPECT_LT(mood(f, storm), 0);
	EXPECT_FLOAT_EQ(mood(f, Sky{}), 0);
	Feelings quick{};
	learn(quick, kindsOf(storm), -1, 2);
	EXPECT_LT(quick[STORM], f[STORM]);
	for (int i = 0; i < 20; i++)
		learn(f, kindsOf(storm), 1, 0);
	EXPECT_GT(f[STORM], 0.8f);
	EXPECT_LE(f[STORM], 1);
}

TEST(FlightWeather, WhenTheyFeelLikeFlying) {
	Sky storm, warm;
	storm.storm = 1, warm.lift = 1;
	EXPECT_LT(urge(storm, Flight::BODY_WINGS, 0, 0, 1, 0, 0, 0), 0.5f);
	EXPECT_GT(urge(storm, Flight::BODY_WINGS, 0, 2, 1, 0, 0, 0), urge(storm, Flight::BODY_WINGS, 0, -2, 1, 0, 0, 0));
	EXPECT_GT(urge(warm, Flight::BODY_WINGS, 0, 0, 0, 0, 0, 0), 2);
	EXPECT_GT(urge(Sky{}, Flight::WINGLESS, 0, 0, 0, 1, 1, 2), urge(Sky{}, Flight::WINGLESS, 0, 0, 0, 1, 0, 0));
	EXPECT_GT(wantsCover(1, -1), wantsCover(1, 1));
	EXPECT_FLOAT_EQ(wantsCover(0, -2), 0);
	EXPECT_LT(reach(1, 0), reach(1, 1));
	EXPECT_LT(reach(1, 1), 600);
}

TEST(FlightWeather, AWindsockTurnsToTheStorm) {
	EXPECT_EQ(Weather::stormOverRoomWind(-40, 0), -40); // calm: its room's own air
	EXPECT_LT(Weather::stormOverRoomWind(-40, 10), 0);
	EXPECT_GE(Weather::stormOverRoomWind(-127, 60), 10); // full east, however its room blows
	EXPECT_GE(Weather::stormOverRoomWind(-127, 210), 200);
	EXPECT_EQ(Weather::stormOverRoomWind(127, 210), 210);
}

TEST(Weather, TheAirShimmersWhereItIsAsHotAsAHeatwave) {
	EXPECT_FLOAT_EQ(Weather::shimmerAt(105), 0); // the incubator
	EXPECT_FLOAT_EQ(Weather::shimmerAt(160), 0); // the caves beside the lava
	EXPECT_FLOAT_EQ(Weather::shimmerAt(180), 0); // the desert on any other day
	EXPECT_GT(Weather::shimmerAt(190), 0.3f); // and in a heatwave
	EXPECT_FLOAT_EQ(Weather::shimmerAt(206), 1); // the volcano's lava chamber
}

TEST(Weather, ABoltsLightFadesWithTheDistance) {
	EXPECT_FLOAT_EQ(Weather::strikeLight(0), 1);
	EXPECT_GT(Weather::strikeLight(100), Weather::strikeLight(200));
	EXPECT_LT(Weather::strikeLight(300), 0.15f);
	EXPECT_LT(Weather::strikeLight(560), 0.01f); // (where its picture ends)
	EXPECT_LT(Weather::strikeLightBy(1), 0.2f); // (noon: the sky is nearly white already)
	EXPECT_GT(Weather::strikeLightBy(0.7f), Weather::strikeLightBy(0.9f));
	EXPECT_FLOAT_EQ(Weather::strikeLightBy(0.45f), 1);
}

// an egg's timer, held back every few ticks while snow lies on it, never
// comes round, and goes on from where it was once the snow is gone
TEST(EggWeather, AnEggUnderSnowDoesNotGrow) {
	unsigned int timer = 250;
	for (unsigned int t = 1; t <= 5000; t++) {
		ASSERT_LT(++timer, 600u);
		if (t % 5 == 0)
			timer = Weather::heldBack(timer, 5);
	}
	EXPECT_EQ(timer, 250u);
	EXPECT_EQ(Weather::heldBack(3, 5), 0u);
}
