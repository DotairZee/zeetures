#pragma once

#include <string>

namespace Openc2eImgui {

bool IsAgentInjectorEnabled();
void SetAgentInjectorOpen(bool);
void ToggleAgentInjector();
void DrawAgentInjector();
// C2: a minimized Agent Injector's chip on the status bar (DrawC2KitChips calls it)
void DrawAgentInjectorChip();
// the director's "inject NAME hand" (the Add to world button, into the hand)
void DirectorAddByHand(const std::string& name);

} // namespace Openc2eImgui