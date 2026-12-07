#pragma once

namespace Openc2eImgui {

// The layer tools (HandMovable.h): eight buttons in a column at the top left
// of the object the hand picked up (owner, 2026-12-06, from the mockup he
// approved): raise 50, 10, 1 planes; Lock position; Gravity toggle; lower
// 1, 10, 50 planes. The arrows are muted red, bright green for a moment
// when clicked; the lock is muted green (free) or bright red (locked); the
// gravity is bright green (falls when let go) or bright red (stays where it
// is). While the object is held they only show (it follows the hand);
// once it is put down they can be clicked.
void DrawLayerTools();

} // namespace Openc2eImgui
