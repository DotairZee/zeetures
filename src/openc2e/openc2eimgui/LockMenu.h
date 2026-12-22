#pragma once

class Agent;

namespace Openc2eImgui {

// The right-click menu of a door, lift, vehicle or teleporter: Lock/Unlock or
// Disable/Enable (ObjectLocks.h).
void OpenLockMenu(Agent* a);
void DrawLockMenu();

} // namespace Openc2eImgui
