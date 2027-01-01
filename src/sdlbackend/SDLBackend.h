/*
 *  SDLBackend.h
 *  openc2e
 *
 *  Created by Alyssa Milburn on Sun Oct 24 2004.
 *  Copyright (c) 2004-2006 Alyssa Milburn. All rights reserved.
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

#include "common/backend/Backend.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <array>
#include <memory>
#include <string>
#include <utility>

class SDLBackend;

class SDLRenderTarget : public RenderTarget {
  public:
	SDLBackend* parent;
	SDL_Texture* texture = nullptr;
	int viewport_offset_top = 0;
	int viewport_offset_bottom = 0;
	int viewport_offset_right = 0;

	SDLRenderTarget(SDLBackend* parent);
	SDLRenderTarget(const SDLRenderTarget&) = delete;
	SDLRenderTarget(SDLRenderTarget&&) = delete;
	SDLRenderTarget& operator=(const SDLRenderTarget&) = delete;
	SDLRenderTarget& operator=(SDLRenderTarget&&) = delete;
	~SDLRenderTarget();

	void renderTexture(const Texture& tex, Rect2i src, Rect2f dest, RenderOptions options) override;
	void renderCreaturesImage(creaturesImage& tex, unsigned int frame, int x, int y, RenderOptions options) override;
	void renderLine(float x1, float y1, float x2, float y2, Color color) override;
	void blitRenderTarget(RenderTarget* src, Rect2f dest) override;
	void blitFinished(RenderTarget* src, Rect2f dest) override; // (Effects.cpp)
	void blitRenderTargetPart(RenderTarget* src, Rect2f from, Rect2f dest) override;

	// the size without the panels round the world, kept for a frame (the
	// window's) or for good (a texture's): it is asked for at every sprite
	mutable int32_t knownw = -1, knownh = -1;

	// dimensions in logical window points (device-independent pixels), not pixels
	int32_t getWidth() const override;
	int32_t getHeight() const override;
	void setClip(Rect2f dest) override;

	void renderClear() override;
	void setViewportOffsetTop(int offset_top) override;
	void setViewportOffsetBottom(int offset_bottom) override;
	void setViewportOffsetRight(int offset_right) override;
	void* getNativeTexture() const override { return texture; }
	bool saveToFile(const std::string& path) override;
};

class SDLBackend : public Backend {
	friend class SDLRenderTarget;

  protected:
	SDL_Renderer* renderer = nullptr;
	// effects the graphics card makes (Effects.cpp)
	bool effects_asked = false;
	std::shared_ptr<struct SDLEffects> effects; // none when they cannot be drawn
	SDL_Renderer* createEffectsRenderer();
	void effectsFrame();
	bool seasonsShader(bool begin); // for what is drawn now, if the season changes it
	std::shared_ptr<SDLRenderTarget> mainrendertarget;

	SDLBackend();
	SDLBackend(const SDLBackend&) = delete;
	SDLBackend(SDLBackend&&) = delete;
	SDLBackend& operator=(const SDLBackend&) = delete;
	SDLBackend& operator=(SDLBackend&&) = delete;

	int translateScancode(int key);

  public:
	void requestScreenshot(const std::string& path) override { pending_screenshot = path; }
	std::string pending_screenshot;
	void setFrameSink(FrameSink sink) override { frame_sink = std::move(sink); }
	FrameSink frame_sink;
	void hideWindows() override;
	void setWindowTitle(const std::string& title) override;
	bool isFullscreen() override;
	void setFullscreen(bool on) override;
	void setUiWindows(bool on) override;
	void askEffects() override { effects_asked = true; }
	bool effectsReady() override { return effects != nullptr; }
	void setEffectsMap(const Image& map) override;
	void setSnowMap(int w, int h, const uint8_t* look) override;
	bool uiWindows() override { return ui_windows; }
	bool uiWindowsActive() override;
	bool ui_windows = false; // asked for
	bool ui_windows_applied = false; // ImGui's flags set to match
	SDL_Window* window = nullptr;

	static Backend* get_instance();
	void init(const std::string& name, int32_t width, int32_t height) override;
	void run(std::function<bool()> render_callback) override;
	void shutdown() override;

	bool pollEvent(BackendEvent& e) override;

	Texture createTexture(int32_t width, int32_t height) override;
	void updateTexture(Texture& tex, Rect2i location, const Image& image) override;

	RenderTarget* getMainRenderTarget() override;
	std::shared_ptr<RenderTarget> newRenderTarget(int32_t width, int32_t height) override;

	bool keyDown(Openc2eKeycode key) override;
};
