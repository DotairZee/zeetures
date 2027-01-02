#pragma once

// Little sprays of droplets and flakes in the world: what a sneeze throws
// out, so that one can tell who in a crowd it was (late, 2027-01-02: "some
// kind of subtle particle spray animation so you can tell which norn is
// sneezing in a group"), and the snow that jumps off a drum when it is struck.
// Nothing touches them, and nothing of them is saved.

#include <string>
#include <vector>

class Agent;
class RenderTarget;

namespace Spray {

struct Bit {
	float x = 0, y = 0; // where it set out, in the world
	float vx = 0, vy = 0; // px a tick
	float fall = 0, drag = 1; // px a tick more each tick, and the share of its speed it keeps
	float lasts = 10; // ticks
	float waits = 0; // ticks before it sets out
	int look = 0; // 0-1 droplets, 2-4 flakes
};
// where it is that many ticks after the spray began; false before it sets out
// and when it is gone. `left`: 1 fresh, down to 0
bool at(const Bit& b, float age, float& x, float& y, float& left);
// a sneeze's droplets from a mouth there, blown to the right (1), the left
// (-1), or toward the viewer (0)
std::vector<Bit> droplets(float x, float y, int way, unsigned int seed);
// the snow off the top of something, from x0 to x1
std::vector<Bit> flakes(float x0, float x1, float y, unsigned int seed);

void sneezed(Agent* creature);
void snowOff(Agent* thing);
// over the creatures, so many ticks (0-1) after the last
void draw(RenderTarget* surface, int adjustx, int adjusty, int worldWidth, float fraction);

bool on(); // the sneezes ("Sneezes" in Preferences)
void setOn(bool on);
void reset(); // at each world load

} // namespace Spray

/* vim: set noet: */
