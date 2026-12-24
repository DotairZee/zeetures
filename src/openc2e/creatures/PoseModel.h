#pragma once

// A creature's body posed with no creature in it, for the Breed Builder: the
// pictures and joints of a breed being made, put in the game's own swimming
// and flying poses (Swimming.cpp, Flying.cpp) before the breed exists. The
// body is a SkeletalCreature that never enters the world, so the poses here
// are always the game's, whatever changes there.

#include "common/Image.h"

#include <array>
#include <memory>
#include <utility>
#include <vector>

class PoseModel {
  public:
	struct Part {
		std::vector<Image> frames; // ten (a head's 120)
		std::vector<std::vector<std::pair<int, int>>> joints; // ten lines
	};
	struct Drawn {
		int part = 0; // the engine's number (0 body, 1 head ...)
		unsigned int frame = 0; // which picture (a turned one past those given)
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
	std::vector<Drawn> fly(int pose); // (FlyPoses.h)
	static int cycleLength(bool surface);

  private:
	class Body;
	std::unique_ptr<Body> body;
	std::vector<Drawn> drawn();
};
