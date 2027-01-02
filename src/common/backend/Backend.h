/*
 *  Backend.h
 *  openc2e
 *
 *  Created by Alyssa Milburn on Sat Dec 2 2006.
 *  Copyright (c) 2006 Alyssa Milburn. All rights reserved.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 */

#pragma once

#include "BackendEvent.h"
#include "BackendTexture.h"
#include "Keycodes.h"
#include "common/Image.h"
#include "common/math/Rect.h"

#include <array>
#include <functional>
#include <memory>
#include <span>
#include <stdint.h>
#include <string>
#include <vector>

// reasonable defaults
constexpr int32_t OPENC2E_DEFAULT_WIDTH = 800;
constexpr int32_t OPENC2E_DEFAULT_HEIGHT = 600;

class creaturesImage;

struct RenderOptions {
	uint8_t alpha = 255;
	bool mirror = false;
	bool multiply = false; // multiply what is beneath by the texture's colour (a light filter)
	bool additive = false; // add the texture's colour (times its alpha) to what is beneath (a light's halo)
	bool brighten = false; // light what is beneath: its colour, times one and the texture's (whose alpha must be 0)
	bool smooth = false; // scale with linear filtering
	uint8_t tintr = 255, tintg = 255, tintb = 255; // multiplies the picture's colour (a creature under water: Swimming.cpp)
	float scale = 1.0;
	bool override_drawsize = false;
	int overridden_drawwidth;
	int overridden_drawheight;
};

// Effects the graphics card makes (PictureEffects.h): what the engine wants
// drawn now, for the backend's shaders. All 0 where there are none.
struct EffectsNow {
	float leaves = 0, browned = 0; // how far they have turned in autumn
	float water = 0, glow = 0; // how strong the light in the water is, and the glow
	float viewx = 0, viewy = 0, seconds = 0, dark = 0; // where the view is in the background, the time, how far night has fallen
	float surface = 0; // where the water's surface is in the background
	std::array<float, 4> sun{}, rays{}, sky{}; // the light in the water by the time of day and the weather (shaders/view.glsl)
	bool sharp = false; // the world zoomed in is enlarged sharply
	std::vector<std::array<float, 4>> keep; // parts of the view left as drawn (at most 16)
	float snow = 0; // how deep the snow lies (0-1)
	int drawing = 0; // whose picture is drawn now: 1 the background, 2 an object that changes with the seasons, 0 anything else
	int greens = 0; // whether that object has leaves (1), is a plant (2), or is a piece of the background whose leaves are on its map (3)
	bool grows = false; // it is a growing plant, whose leaves autumn leaves alone
	int exposed = 0; // how far out in the snow that object stands, 0 (not at all) to 4
	int piece = 0; // whether that object is a piece of the background (1), or scenery cut out to stand before it (2), and where in it that is
	float piecex = 0, piecey = 0; // where in the background its picture is
	float share = 1; // how much of its snow lies on it (a drum struck a while ago)
	float under = 1e6f; // the row of its picture from which it is under the sea, where no snow falls
};
inline EffectsNow g_effects;

class RenderTarget {
  public:
	virtual void renderTexture(const Texture& tex, Rect2i src, Rect2f dest, RenderOptions options = {}) = 0;
	virtual void renderCreaturesImage(creaturesImage& tex, unsigned int frame, int x, int y, RenderOptions options = {}) = 0;
	void renderCreaturesImage(const std::shared_ptr<creaturesImage>& tex, unsigned int frame, int x, int y, RenderOptions options = {}) {
		assert(tex.get() != nullptr);
		renderCreaturesImage(*tex.get(), frame, x, y, options);
	}
	virtual void renderLine(float x1, float y1, float x2, float y2, Color color) = 0;
	virtual void blitRenderTarget(RenderTarget* src, Rect2f dest) = 0;
	// the world's finished picture onto dest, with the effects over it that
	// g_effects asks for (by default, and where there are none, as it is)
	virtual void blitFinished(RenderTarget* src, Rect2f dest) { blitRenderTarget(src, dest); }
	// part of another target (from, in its pixels) onto dest (the heatwave's
	// shimmer: Weather.h); by default the whole of it, clipped to dest
	virtual void blitRenderTargetPart(RenderTarget* src, Rect2f from, Rect2f dest) {
		const float sx = from.width > 0 ? dest.width / from.width : 1.0f, sy = from.height > 0 ? dest.height / from.height : 1.0f;
		setClip(dest);
		blitRenderTarget(src, Rect2f(dest.x - from.x * sx, dest.y - from.y * sy, src->getWidth() * sx, src->getHeight() * sy));
		setClip(Rect2f{});
	}
	virtual int32_t getWidth() const = 0;
	virtual int32_t getHeight() const = 0;
	virtual void setClip(Rect2f dest) = 0;
	virtual void renderClear() = 0;
	virtual void setViewportOffsetTop(int offset_top) = 0;
	virtual void setViewportOffsetBottom(int offset_bottom) = 0;
	virtual void setViewportOffsetRight(int) {}
	// the backend texture behind an off-screen target, for showing it in the UI
	virtual void* getNativeTexture() const { return nullptr; }
	// saves an off-screen target's picture as a BMP file (Owner's Kit photos)
	virtual bool saveToFile(const std::string&) { return false; }
	virtual ~RenderTarget() {}
};

// Called before each frame of the program's own windows (ImGui), outside
// one: true when it gave their font new letters (Openc2eImgui UiFont), and
// the backend then sends the font's picture to the screen again.
inline std::function<bool()> g_beforeUiFrame;
// a test run's frames that nobody will look at (UiTour.h): laid out as ever,
// but not drawn, and one straight after another
inline bool g_unseenFrames = false;

// What is on the game window, just before it is shown: 32 bits a pixel, the
// channels' bytes at r, g and b in each (Help > Record a Clip).
struct ScreenFrame {
	std::shared_ptr<const void> keep; // holds the pixels, which any thread may read
	const uint8_t* pixels = nullptr;
	int width = 0, height = 0, pitch = 0; // (in the screen's own pixels)
	int r = 0, g = 1, b = 2;
};

// Something that takes pictures of the game window. Before each frame is shown
// it is asked whether it wants this one; reading it back costs a few
// milliseconds, so only a yes does.
struct FrameSink {
	std::function<bool()> wanted;
	std::function<void(ScreenFrame&&)> take;
};

class Backend {
  public:
	virtual void init(const std::string& name, int32_t width, int32_t height) = 0;
	virtual void shutdown() = 0;

	virtual bool pollEvent(BackendEvent& e) = 0;
	virtual bool keyDown(Openc2eKeycode key) = 0;

	virtual RenderTarget* getMainRenderTarget() = 0;
	virtual std::shared_ptr<RenderTarget> newRenderTarget(int32_t width, int32_t height) = 0;

	virtual Texture createTexture(int32_t width, int32_t height) = 0;
	virtual void updateTexture(Texture& tex, Rect2i location, const Image& image) = 0;
	Texture createTextureFromImage(const Image& image) {
		Texture tex = createTexture(image.width, image.height);
		updateTexture(tex, Rect2i{}, image);
		return tex;
	}

	// Effects the graphics card makes (PictureEffects.h). Asked for before
	// init, they choose the renderer; effectsReady: it runs them.
	virtual void askEffects() {}
	virtual bool effectsReady() { return false; }
	// the background's map for them (rgba, half its size: PictureEffects.cpp)
	virtual void setEffectsMap(const Image&) {}
	// and the map of where snow lies on it, two bytes a pixel (when, and how
	// bright: PictureEffects.cpp); nullptr lets go of it
	virtual void setSnowMap(int, int, const uint8_t*) {}

	virtual void run(std::function<bool()> render_callback) = 0;
	virtual void setWindowTitle(const std::string&) {}
	// the main window filling the screen (borderless, at the desktop's size)
	virtual bool isFullscreen() { return false; }
	virtual void setFullscreen(bool) {}
	// developer aid: save the next presented frame as a BMP file
	virtual void requestScreenshot(const std::string&) {}
	virtual void setFrameSink(FrameSink) {}
	// every window put out of sight (the program is about to end, and has
	// something to finish first)
	virtual void hideWindows() {}
	// Kits in their own windows (experimental, branch kit-windows): the
	// interface's windows can be dragged out of the game window into windows
	// of their own (Dear ImGui's multi-viewports), and dock together as tabs.
	// Asked for before init, it also picks a window system that allows it
	// (XWayland under a Wayland session). uiWindowsActive: windows can leave
	// the game window now (false when the window system cannot place them).
	virtual void setUiWindows(bool) {}
	virtual bool uiWindows() { return false; }
	virtual bool uiWindowsActive() { return false; }

	virtual ~Backend() {}
};

// global instance
Backend* get_backend();
void set_backend(Backend*);