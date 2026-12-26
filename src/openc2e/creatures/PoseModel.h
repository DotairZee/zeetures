#pragma once

// A creature's body posed with no creature in it, for the Breed Builder: the
// pictures and joints of a breed being made, put in the game's own swimming
// and flying poses (Swimming.cpp, Flying.cpp) before the breed exists. The
// body is a SkeletalCreature that never enters the world, so the poses here
// are always the game's, whatever changes there. So is how it moves through
// them (film): the same sums the game's creatures swim, climb out and fly by
// (SwimPhysics.h, FlightPhysics.h, FlyPoses.h, Hopping.h), tick by tick.

#include "common/Image.h"

#include <array>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

class PoseModel {
  public:
	struct Part {
		std::vector<Image> frames; // ten (a head's 120)
		std::vector<std::vector<std::pair<int, int>>> joints; // ten lines
		// a body's with its wings open, ten of each, or none (the game shows
		// them while it flies on wings on its body; so they are given only
		// for a breed that does); ten more for each further position of them
		std::vector<Image> flightFrames;
		std::vector<std::vector<std::pair<int, int>>> flightJoints;
	};
	struct Drawn {
		int part = 0; // the engine's number (0 body, 1 head ...)
		unsigned int frame = 0; // which picture (a turned one past those given)
		int turn = 0; // (and turned this many times 5 degrees besides, between two poses)
		const Image* image = nullptr; // (until the next setParts)
		int x = 0, y = 0; // its corner
		int jointX = 0, jointY = 0; // where it hangs from the part above
	};

	PoseModel();
	~PoseModel();
	// false if a world is not open (moving a body asks the map), or a part is
	// missing pictures or joints
	bool setParts(const std::array<Part, 14>& parts);

	// in the order they are drawn, facing right; empty if there is no body.
	// climb: one of the climbing-out poses (Swimming.cpp: 1 grab, 2 pull, 3 knee)
	std::vector<Drawn> swim(bool surface, int frame, float pitch, int climb = 0);
	std::vector<Drawn> fly(int pose, int wings = 0); // (FlyPoses.h; wings: which position of those on its body)
	std::vector<Drawn> hop(int pose, bool leftLeads); // (Hopping::Pose)
	static int cycleLength(bool surface);

	enum Move {
		PADDLE, STROKE, DIVE, // at the surface; level under water; down at 45 degrees
		HAUL_OUT, HOP_OUT, // onto a ledge (an amphibian hops)
		UP_AND_DOWN, // setting off, up, and landing where it was
		RISE, // up, and still up (wings on the body)
		HOVER, SLOWLY, ALONG, // in the air: still, slowly along, and at full speed (wings on the body: gliding down)
		CLIMB, // along and up at once (wingless)
		LITTLE_HOPS, FROG_LEAPS, BOUNDS, // instead of walking (Hopping::Kind, in that order)
	};
	struct Mover {
		int stage = 4; // of life, 0-6
		int style = 1; // Flight::Style
		float power = 1; // Flight::Gene::power
		float spring = 1; // Hopping::Gene::power
		int wingBeat = 1; // BreedTraits::Traits::wingBeat
		std::string rest; // the pose they stand in, at rest (none: as the game puts them down)
	};
	// Them doing it, well practised, facing right, over a time that repeats:
	// a picture for each time in it the game would draw them somewhere new
	// (rate: SkeletalCreature::creatureFrameRate).
	struct Film {
		struct Moment {
			std::vector<Drawn> parts;
			float midX = 0, midY = 0; // the middle of the body, in the parts' measure
			float x = 0, y = 0; // and where it is
		};
		std::vector<Moment> moments;
		float seconds = 1;
		float goneX = 0, goneY = 0; // how far one time through takes them (0, 0: back where they were)
		bool cut = false; // it ends elsewhere than it began
		// what is round them, in the same measure (px, down +)
		bool hasSurface = false, hasGround = false;
		float surface = 0, ground = 0; // the water's, and the floor's
		float edge = -1e6f; // where the ground begins
		struct Ripple {
			float at, x, size; // (at: seconds from the beginning)
		};
		std::vector<Ripple> ripples;
	};
	Film film(Move move, const Mover& who, int rate);
	// whether they ever fly at full speed (the smallest and the oldest do not)
	static bool fliesFast(const Mover& who);

  private:
	class Body;
	std::unique_ptr<Body> body;
	std::vector<Drawn> drawn();
	std::map<std::tuple<int, unsigned int, int>, std::pair<Image, int>> turned; // by part, picture and turn: it, and its radius
};
