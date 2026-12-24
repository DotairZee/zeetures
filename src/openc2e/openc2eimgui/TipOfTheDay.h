#pragma once

namespace Openc2eImgui {

// A tip of the day (TipOfTheDay.cpp): shown a few seconds after a world
// opens, once a launch, unless turned off; Help > Tip of the Day any time
void OpenTipOfTheDay();
void DrawTipOfTheDay();
void DrawOldBorgNotice(); // BreedersKit.cpp
// whether one is shown at launch (this computer's setting, "tips-at-launch")
bool TipsAtLaunch();
void SetTipsAtLaunch(bool on);

} // namespace Openc2eImgui
