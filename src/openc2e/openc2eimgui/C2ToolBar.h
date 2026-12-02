#pragma once

#include "Camera.h"

namespace Openc2eImgui {

int GetC2ToolBarHeight();
void DrawC2Toolbar();
// File > Save World (also Ctrl+S): saves the world now and says how it went
void SaveWorldNow();
// how the interface moves the view to a place or creature: a glide with
// Camera > Smooth Scrolling on, else a jump
panstyle UiPanStyle();

} // namespace Openc2eImgui