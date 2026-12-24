#pragma once

// Help > Report a Crash (owner, 2026-12-12: players send their crash logs
// themselves): the crash file and logs zipped onto the Desktop, and the
// project's GitHub issue page opened for the player to drop the zip into.
namespace Openc2eImgui {
void OpenCrashReport();
void DrawCrashReport();
// Help > Sound Report (owner, 2026-12-18): SoundReport.h's text written to
// a file on the Desktop, and the issue page opened, as above
void OpenSoundReport();
void DrawSoundReport();
} // namespace Openc2eImgui
