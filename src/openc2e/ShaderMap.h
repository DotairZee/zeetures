#pragma once

// The shader trial (branch shaders, 2027-01-01; off unless asked for with
// OPENC2E_SHADER or OPENC2E_SHADER_SNOW in a developer build): what the
// engine tells the shaders. Nothing is shipped or saved.
//
// OPENC2E_SHADER=EFFECT[,strength[,more]]: glow, water, crt, sharp,
//   mist, or plain (the GPU renderer and the extra copy, no effect)
// OPENC2E_SHADER_SNOW=AMOUNT (0-1), or FROM-TO:SECONDS to build up
// OPENC2E_SHADER_AUTUMN=the same, for leaves turning
// OPENC2E_SHADER_DIR=FOLDER: where the compiled shaders are

class Agent;
class MetaRoom;

namespace ShaderMap {

bool wanted(); // asked for
// before each frame: what is in view, and the map made the first time
void frame(MetaRoom* m, int camx, int camy, float zoom);
// what the season does to this object (ShaderTrial::snowOn): 0 nothing (a
// creature, or not out in the open), 1 snow lies on it, 3 and its green turns
// in autumn (plants and scenery), 4 that alone (waterfalls)
int coverOn(Agent* a);

} // namespace ShaderMap
