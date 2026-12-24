#pragma once

#include <string>

namespace Openc2eImgui {

bool IsAgentInjectorEnabled();
bool IsAgentInjectorOpen(); // (minimized too)
void SetAgentInjectorOpen(bool);
void ToggleAgentInjector();
void DrawAgentInjector();
// C2: a minimized Agent Injector's chip on the status bar (DrawC2KitChips calls it)
void DrawAgentInjectorChip();
// the director's "inject NAME hand" (the Add to world button, into the hand)
void DirectorAddByHand(const std::string& name, bool intoHand = true); // (intoHand false: "injectadd NAME", the box unticked)
// the director's "removeone F G S" (Remove one..., on the first of that kind)
void DirectorRemoveOne(int family, int genus, int species);

} // namespace Openc2eImgui