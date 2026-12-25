#pragma once

#include "imgui.h"

#include <algorithm>
#include <cmath>

namespace Openc2eImgui {

// A kit's window kept within the game's window. Made smaller (or moved) when
// the game's window no longer has room for it, and given its own size and
// place back once there is room again, unless the player has changed it since.
// Before, it stayed as small as the game's window had ever been: a moment
// unmaximized, tiled, or minimized (which counts as 0 by 0) was enough
// (owner, 2026-12-25).
class WindowFit {
  public:
	// what fits: the toolbar stays in view if there is room
	static void Fit(ImVec2 game, ImVec2& size, ImVec2& at) {
		size = ImVec2(std::min(size.x, game.x - 20), std::min(size.y, game.y - 60));
		at = ImVec2(std::clamp(at.x, 10.f, std::max(10.f, game.x - 10 - size.x)), std::clamp(at.y, 10.f, std::max(10.f, game.y - 10 - size.y)));
	}
	// each frame, with the window as it is (its place within the game's
	// window): true if it is to be changed, to what size and at then say.
	// Only a change of the game's window moves it, not the player's dragging.
	bool Look(ImVec2 game, ImVec2& size, ImVec2& at) {
		if (game.x < 1 || game.y < 1 || Same(game, m_game)) // (minimized: nothing to fit in)
			return false;
		m_game = game;
		const ImVec2 size0 = size, at0 = at;
		if (m_squeezed && Same(size, m_leftSize) && Same(at, m_leftAt))
			size = m_ownSize, at = m_ownAt;
		m_ownSize = size, m_ownAt = at;
		m_squeezed = at.x + size.x > game.x || at.y + size.y > game.y;
		if (m_squeezed)
			Fit(game, size, at);
		m_leftSize = size, m_leftAt = at;
		return !Same(size, size0) || !Same(at, at0);
	}

  private:
	static bool Same(ImVec2 a, ImVec2 b) { // (ImGui rounds down to whole pixels)
		return std::abs(a.x - b.x) < 1.5f && std::abs(a.y - b.y) < 1.5f;
	}
	ImVec2 m_game, m_ownSize, m_ownAt, m_leftSize, m_leftAt;
	bool m_squeezed = false;
};

} // namespace Openc2eImgui
