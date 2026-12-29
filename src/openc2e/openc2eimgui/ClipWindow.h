#pragma once

// Help > Record a Clip: the window that starts and stops a recording and says
// where its files are (ClipRecorder.h does the work).
namespace Openc2eImgui {
void OpenClipWindow();
bool IsClipWindowOpen();
void DrawClipWindow(); // and the recorder's own work, each frame
// what the two shortcuts do (File > Preferences > Keys)
void ClipStartStop();
void ClipSaveLast();
// the red dot and the seconds at the menu bar's right end, while recording;
// pressing it stops
void DrawClipDot();
} // namespace Openc2eImgui
