#pragma once

// Birth portraits (C2; openc2e addition, owner 2026-11-11). A moment after a
// creature hatches, a picture is made of it alone, in one of a few cheerful
// poses (side views with its face turned to you, or facing you), happy, on
// the bare background of the place it was born, with every object and
// other creature left out. It is the first picture in its photo album.
// Nothing is shipped: it is drawn from the player's own sprites and
// background, and kept with the world like any photo.

#include "AgentRef.h"

#include <string>
#include <vector>

namespace BirthPortrait {

// a creature has just hatched: make its portrait in a few ticks, once its
// hatching script has put it in place
void schedule(AgentRef creature);

// developer aid (the director's "portraits"): every creature in each pose
// (a C2 pose string), all at their own size, as
// folder/<name>_<life stage>_<pose number>.bmp; how many were made
int photographAll(const std::string& folder, const std::vector<std::string>& poses);

// called every world tick
void tick();

} // namespace BirthPortrait
