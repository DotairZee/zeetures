/*
 *  Effects.cpp
 *  Zeetures (openc2e fork): effects the graphics card makes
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

// How it works (the engine's half: PictureEffects.h). SDL's GPU renderer
// draws everything the other renderers do, and lets a shader of our own stand
// in for its own for some of it (SDL 3.4). So nothing else of the drawing
// changes: seasons.frag stands in for the background and what stands in it, and
// finish.frag for the last copy of the world's picture to the window, with
// shine.frag and spread.frag making the glow it adds, on small copies. Zoomed
// in, that copy is made at the world's own size instead, and enlarge.frag and
// sharpen.frag take it to the window's.

#include "SDLBackend.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <fmt/format.h>
#include <memory>
#include <vector>

#if SDL_VERSION_ATLEAST(3, 4, 0)

#include "shaders/compiled.h"

namespace {

struct Code {
	const unsigned char *spirv, *dxil, *msl;
	size_t spirvSize, dxilSize, mslSize;
	int samplers;
};
#define CODE(name, samplers) \
	Code { name##_spirv, name##_dxil, name##_msl, sizeof name##_spirv, sizeof name##_dxil, sizeof name##_msl, samplers }

SDL_GPUShader* makeShader(SDL_GPUDevice* device, const Code& c) {
	SDL_GPUShaderCreateInfo info{};
	const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
	if (formats & SDL_GPU_SHADERFORMAT_SPIRV)
		info.code = c.spirv, info.code_size = c.spirvSize, info.format = SDL_GPU_SHADERFORMAT_SPIRV, info.entrypoint = "main";
	else if (formats & SDL_GPU_SHADERFORMAT_DXIL)
		info.code = c.dxil, info.code_size = c.dxilSize, info.format = SDL_GPU_SHADERFORMAT_DXIL, info.entrypoint = "main";
	else if (formats & SDL_GPU_SHADERFORMAT_MSL)
		info.code = c.msl, info.code_size = c.mslSize, info.format = SDL_GPU_SHADERFORMAT_MSL, info.entrypoint = "main0";
	else
		return nullptr;
	info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
	info.num_samplers = c.samplers;
	info.num_uniform_buffers = 1;
	return SDL_CreateGPUShader(device, &info);
}

// (shaders/view.glsl)
struct ViewParams {
	float view[4], size[4], how[4], sun[4], rays[4], sky[4], keep[16][4];
};

} // namespace

struct SDLEffects {
	SDL_Renderer* renderer;
	SDL_GPUDevice* device;
	SDL_GPUShader *seasons = nullptr, *shine = nullptr, *spread = nullptr, *finish = nullptr, *enlarge = nullptr, *sharpen = nullptr;
	SDL_GPUSampler *clamped = nullptr, *round = nullptr; // (both blended; the second repeats across, as the world does)
	SDL_Texture* map = nullptr;
	SDL_GPUTexture* snow = nullptr; // where it lies on the background: not one of the renderer's own, whose kinds have four bytes a pixel
	SDL_Texture *nearBy[2] = {}, *farOff[2] = {}; // the glow, at a quarter and a sixteenth of the view's size
	int glowW = 0, glowH = 0;
	SDL_Texture *finished = nullptr, *enlarged = nullptr; // zoomed in: the finished picture at the world's size, and at the window's
	SDL_GPURenderState* seasonStates[17] = {}; // the background's, and objects': by how far out in the snow they stand (0-4), then those with leaves, then plants; and a piece of the background
	SDL_GPURenderState *shineState = nullptr, *finishState = nullptr, *spreadStates[4] = {}, *enlargeState = nullptr, *sharpenState = nullptr;

	// (before the renderer, whose device they are)
	~SDLEffects() {
		for (auto& s : seasonStates)
			drop(s);
		for (auto& s : spreadStates)
			drop(s);
		drop(shineState);
		drop(finishState);
		drop(enlargeState);
		drop(sharpenState);
		for (auto* t : {&map, &nearBy[0], &nearBy[1], &farOff[0], &farOff[1], &finished, &enlarged})
			drop(*t);
		if (snow)
			SDL_ReleaseGPUTexture(device, snow);
		for (auto* s : {seasons, shine, spread, finish, enlarge, sharpen})
			if (s)
				SDL_ReleaseGPUShader(device, s);
		for (auto* s : {clamped, round})
			if (s)
				SDL_ReleaseGPUSampler(device, s);
	}

	static SDL_GPUTexture* textureOf(SDL_Texture* t) {
		return (SDL_GPUTexture*)SDL_GetPointerProperty(SDL_GetTextureProperties(t), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr);
	}
	SDL_GPURenderState* state(SDL_GPUShader* shader, std::initializer_list<SDL_Texture*> with, SDL_GPUTexture* last = nullptr) {
		std::vector<SDL_GPUTextureSamplerBinding> b;
		for (SDL_Texture* t : with)
			b.push_back({textureOf(t), t == map ? round : clamped});
		if (last)
			b.push_back({last, clamped});
		SDL_GPURenderStateCreateInfo ci{};
		ci.fragment_shader = shader;
		ci.num_sampler_bindings = (int)b.size();
		ci.sampler_bindings = b.data();
		return SDL_CreateGPURenderState(renderer, &ci);
	}
	void drop(SDL_GPURenderState*& s) {
		if (s)
			SDL_DestroyGPURenderState(s);
		s = nullptr;
	}
	void drop(SDL_Texture*& t) {
		if (t)
			SDL_DestroyTexture(t);
		t = nullptr;
	}
	bool remakeSeasons() {
		bool made = true;
		for (auto& s : seasonStates) // (with no snow about, the map stands in for its map, and is not looked at)
			drop(s), s = state(seasons, {map}, snow ? snow : textureOf(map)), made = made && s;
		return made;
	}
	// what stands on the map or the glow's pictures is made again with them
	bool remakeStates() {
		const bool made = remakeSeasons();
		drop(shineState);
		drop(finishState);
		shineState = state(shine, {map});
		finishState = nearBy[0] ? state(finish, {map, nearBy[0], farOff[0]}) : state(finish, {map, map, map});
		return made && shineState && finishState;
	}
	// a picture to draw into of this size, kept until another is asked for
	bool picture(SDL_Texture*& t, int w, int h) {
		float tw = 0, th = 0;
		if (t && SDL_GetTextureSize(t, &tw, &th) && tw == w && th == h)
			return true;
		drop(t);
		t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w, h);
		if (!t)
			return false;
		SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
		return true;
	}
	bool glowPictures(int w, int h) {
		if (w == glowW && h == glowH && nearBy[0])
			return true;
		glowW = w, glowH = h;
		auto make = [&](SDL_Texture*& t, int div) {
			return picture(t, std::max(1, (w + div - 1) / div), std::max(1, (h + div - 1) / div));
		};
		if (!make(nearBy[0], 4) || !make(nearBy[1], 4) || !make(farOff[0], 16) || !make(farOff[1], 16)) {
			for (auto* p : {&nearBy[0], &nearBy[1], &farOff[0], &farOff[1]})
				drop(*p);
			return false;
		}
		for (int i = 0; i < 4; i++) {
			if (!spreadStates[i])
				spreadStates[i] = state(spread, {});
			float tw = 1, th = 1;
			SDL_GetTextureSize(i < 2 ? nearBy[0] : farOff[0], &tw, &th);
			const float step[4] = {i % 2 ? 0 : 1 / tw, i % 2 ? 1 / th : 0, 0, 0};
			if (!spreadStates[i] || !SDL_SetGPURenderStateFragmentUniforms(spreadStates[i], 0, step, sizeof step))
				return false;
		}
		return remakeStates();
	}
	void pass(SDL_Texture* from, SDL_Texture* to, SDL_GPURenderState* with) {
		SDL_SetRenderTarget(renderer, to);
		SDL_SetGPURenderState(renderer, with);
		SDL_RenderTexture(renderer, from, nullptr, nullptr);
		SDL_SetGPURenderState(renderer, nullptr);
	}
};

// The renderer that takes our shaders, or nullptr where it cannot start: no
// Vulkan, Direct3D 12 or Metal here.
SDL_Renderer* SDLBackend::createEffectsRenderer() {
	SDL_PropertiesID p = SDL_CreateProperties();
	SDL_SetStringProperty(p, SDL_PROP_RENDERER_CREATE_NAME_STRING, SDL_GPU_RENDERER);
	SDL_SetPointerProperty(p, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, window);
	SDL_SetBooleanProperty(p, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_SPIRV_BOOLEAN, true);
	SDL_SetBooleanProperty(p, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_DXIL_BOOLEAN, true);
	SDL_SetBooleanProperty(p, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_MSL_BOOLEAN, true);
	SDL_Renderer* r = SDL_CreateRendererWithProperties(p);
	SDL_DestroyProperties(p);
	if (!r) {
		fmt::print("* Picture effects: none here ({})\n", SDL_GetError());
		return nullptr;
	}
	auto e = std::make_shared<SDLEffects>();
	e->renderer = r;
	e->device = SDL_GetGPURendererDevice(r);
	e->seasons = makeShader(e->device, CODE(seasons, 3));
	e->shine = makeShader(e->device, CODE(shine, 2));
	e->spread = makeShader(e->device, CODE(spread, 1));
	e->finish = makeShader(e->device, CODE(finish, 4));
	e->enlarge = makeShader(e->device, CODE(enlarge, 1));
	e->sharpen = makeShader(e->device, CODE(sharpen, 1));
	SDL_GPUSamplerCreateInfo si{};
	si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
	si.address_mode_u = si.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
	e->clamped = SDL_CreateGPUSampler(e->device, &si);
	si.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
	e->round = SDL_CreateGPUSampler(e->device, &si);
	if (e->enlarge && e->sharpen) {
		e->enlargeState = e->state(e->enlarge, {});
		e->sharpenState = e->state(e->sharpen, {});
	}
	if (!e->seasons || !e->shine || !e->spread || !e->finish || !e->enlargeState || !e->sharpenState || !e->clamped || !e->round) {
		fmt::print("* Picture effects: none here, {} refused a shader ({})\n", SDL_GetGPUDeviceDriver(e->device), SDL_GetError());
		e.reset();
		SDL_DestroyRenderer(r);
		return nullptr;
	}
	fmt::print("* Picture effects: ready, on {}\n", SDL_GetGPUDeviceDriver(e->device));
	effects = e;
	return r;
}

void SDLBackend::setEffectsMap(const Image& map) {
	if (!effects)
		return;
	float w = 0, h = 0;
	if (effects->map)
		SDL_GetTextureSize(effects->map, &w, &h);
	const bool fresh = !effects->map || w != map.width || h != map.height;
	if (fresh) {
		SDL_Texture* was = effects->map;
		effects->map = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, map.width, map.height);
		if (!effects->map || !effects->remakeStates()) {
			fmt::print("* Picture effects: left out ({})\n", SDL_GetError());
			effects = nullptr;
			return;
		}
		effects->drop(was);
	}
	SDL_UpdateTexture(effects->map, nullptr, map.data.data(), map.width * 4);
}

void SDLBackend::setSnowMap(int w, int h, const uint8_t* look) {
	if (!effects || !effects->map)
		return;
	SDL_GPUDevice* device = effects->device;
	SDL_GPUTexture* fresh = nullptr;
	if (look) {
		SDL_GPUTextureCreateInfo ti{};
		ti.type = SDL_GPU_TEXTURETYPE_2D;
		ti.format = SDL_GPU_TEXTUREFORMAT_R8G8_UNORM;
		ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
		ti.width = (Uint32)w;
		ti.height = (Uint32)h;
		ti.layer_count_or_depth = ti.num_levels = 1;
		SDL_GPUTransferBufferCreateInfo bi{};
		bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		bi.size = (Uint32)w * h * 2;
		fresh = SDL_CreateGPUTexture(device, &ti);
		SDL_GPUTransferBuffer* buffer = fresh ? SDL_CreateGPUTransferBuffer(device, &bi) : nullptr;
		void* to = buffer ? SDL_MapGPUTransferBuffer(device, buffer, false) : nullptr;
		SDL_GPUCommandBuffer* commands = to ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
		if (to) {
			SDL_memcpy(to, look, bi.size);
			SDL_UnmapGPUTransferBuffer(device, buffer);
		}
		if (commands) {
			SDL_GPUCopyPass* pass = SDL_BeginGPUCopyPass(commands);
			const SDL_GPUTextureTransferInfo from{buffer, 0, (Uint32)w, (Uint32)h};
			SDL_GPUTextureRegion region{};
			region.texture = fresh;
			region.w = (Uint32)w;
			region.h = (Uint32)h;
			region.d = 1;
			SDL_UploadToGPUTexture(pass, &from, &region, false);
			SDL_EndGPUCopyPass(pass);
			SDL_SubmitGPUCommandBuffer(commands);
		} else {
			fmt::print("* Picture effects: no snow on the background ({})\n", SDL_GetError());
			if (fresh)
				SDL_ReleaseGPUTexture(device, fresh);
			fresh = nullptr;
		}
		if (buffer)
			SDL_ReleaseGPUTransferBuffer(device, buffer);
	}
	SDL_GPUTexture* was = effects->snow;
	effects->snow = fresh;
	effects->remakeSeasons();
	if (was)
		SDL_ReleaseGPUTexture(device, was);
}

// once a frame, before anything is drawn with them
void SDLBackend::effectsFrame() {
	if (!effects || (g_effects.leaves <= 0 && g_effects.snow <= 0))
		return;
	for (int i = 0; i < 16; i++) { // (the last, as each piece is drawn)
		const float deep = !effects->snow ? 0 : i == 0 ? g_effects.snow : g_effects.snow * (float)((i - 1) % 5) / 4;
		const float how[12] = {g_effects.leaves, g_effects.browned, i == 0 ? 1.0f : 0.0f, i == 0 ? 1.0f : (float)((i - 1) / 5), deep, 0, 0, 0, 1e6f, 0, 0, 0};
		if (effects->seasonStates[i])
			SDL_SetGPURenderStateFragmentUniforms(effects->seasonStates[i], 0, how, sizeof how);
	}
}

bool SDLBackend::seasonsShader(bool begin) {
	if (!begin)
		return SDL_SetGPURenderState(renderer, nullptr);
	if (!effects || !g_effects.drawing || (g_effects.leaves <= 0 && g_effects.snow <= 0))
		return false;
	if (g_effects.drawing == 2 && (g_effects.piece || g_effects.grows || g_effects.share < 1) && effects->seasonStates[16]) {
		const float how[12] = {g_effects.grows ? 0 : g_effects.leaves, g_effects.browned, 0, (float)g_effects.greens, effects->snow ? (g_effects.piece == 1 ? g_effects.snow : g_effects.snow * g_effects.share * g_effects.exposed / 4) : 0, g_effects.piece == 1 ? 1.0f : g_effects.piece ? 0.25f : 0, g_effects.piecex, g_effects.piecey, g_effects.under, 0, 0, 0};
		SDL_SetGPURenderStateFragmentUniforms(effects->seasonStates[16], 0, how, sizeof how);
		return SDL_SetGPURenderState(renderer, effects->seasonStates[16]);
	}
	SDL_GPURenderState* s = effects->seasonStates[g_effects.drawing == 1 ? 0 : 1 + std::clamp(g_effects.exposed, 0, 4) + g_effects.greens * 5];
	return s && SDL_SetGPURenderState(renderer, s);
}

void SDLRenderTarget::blitFinished(RenderTarget* s, Rect2f dest) {
	SDLRenderTarget* src = dynamic_cast<SDLRenderTarget*>(s);
	assert(src);
	SDLEffects* e = parent->effects.get();
	float glow = g_effects.glow;
	const bool finish = e && e->finishState && (g_effects.water > 0 || glow > 0);
	const int w = (int)src->getWidth(), h = (int)src->getHeight();
	// the picture to the window: as it is, or enlarged and sharpened
	auto show = [&](SDL_Texture* from) {
		float sx = 1, sy = 1; // (the window's pixels to each of ours: its display's scale)
		SDL_SetRenderTarget(parent->renderer, texture);
		SDL_GetRenderScale(parent->renderer, &sx, &sy);
		const int ow = (int)std::lround(dest.width * sx), oh = (int)std::lround(dest.height * sy);
		if (!e->picture(e->enlarged, ow, oh))
			return false;
		const float small[4] = {(float)w, (float)h, 0, 0}, large[4] = {(float)ow, (float)oh, 0, 0};
		SDL_SetGPURenderStateFragmentUniforms(e->enlargeState, 0, small, sizeof small);
		SDL_SetGPURenderStateFragmentUniforms(e->sharpenState, 0, large, sizeof large);
		SDL_ScaleMode was = SDL_SCALEMODE_LINEAR;
		SDL_GetTextureScaleMode(from, &was);
		SDL_SetTextureScaleMode(from, SDL_SCALEMODE_LINEAR);
		e->pass(from, e->enlarged, e->enlargeState);
		SDL_SetTextureScaleMode(from, was);
		const SDL_FRect r{dest.x, dest.y + viewport_offset_top, dest.width, dest.height};
		SDL_SetRenderTarget(parent->renderer, texture);
		SDL_SetGPURenderState(parent->renderer, e->sharpenState);
		SDL_RenderTexture(parent->renderer, e->enlarged, nullptr, &r);
		SDL_SetGPURenderState(parent->renderer, nullptr);
		return true;
	};
	const bool sharp = e && g_effects.sharp && dest.width > w;
	if (!finish) {
		if (!sharp || !show(src->texture))
			blitRenderTarget(s, dest);
		return;
	}
	if (glow > 0 && !e->glowPictures(w, h))
		glow = 0;
	float mw = 1, mh = 1;
	SDL_GetTextureSize(e->map, &mw, &mh);
	ViewParams p{{g_effects.viewx, g_effects.viewy, g_effects.seconds, g_effects.surface}, {(float)w, (float)h, mw * 2, mh * 2},
		{g_effects.water, glow, g_effects.dark, (float)std::min<size_t>(16, g_effects.keep.size())}, {}, {}, {}, {}};
	std::copy(g_effects.sun.begin(), g_effects.sun.end(), p.sun);
	std::copy(g_effects.rays.begin(), g_effects.rays.end(), p.rays);
	std::copy(g_effects.sky.begin(), g_effects.sky.end(), p.sky);
	for (size_t i = 0; i < std::min<size_t>(16, g_effects.keep.size()); i++)
		std::copy(g_effects.keep[i].begin(), g_effects.keep[i].end(), p.keep[i]);
	if (glow > 0) {
		SDL_SetGPURenderStateFragmentUniforms(e->shineState, 0, &p, sizeof p);
		e->pass(src->texture, e->nearBy[0], e->shineState);
		e->pass(e->nearBy[0], e->nearBy[1], e->spreadStates[0]);
		e->pass(e->nearBy[1], e->nearBy[0], e->spreadStates[1]);
		e->pass(e->nearBy[0], e->farOff[0], nullptr);
		e->pass(e->farOff[0], e->farOff[1], e->spreadStates[2]);
		e->pass(e->farOff[1], e->farOff[0], e->spreadStates[3]);
	}
	SDL_SetGPURenderStateFragmentUniforms(e->finishState, 0, &p, sizeof p);
	if (sharp && e->picture(e->finished, w, h)) {
		e->pass(src->texture, e->finished, e->finishState);
		if (show(e->finished))
			return;
	}
	const SDL_FRect r{dest.x, dest.y + viewport_offset_top, dest.width, dest.height};
	SDL_SetRenderTarget(parent->renderer, texture);
	SDL_SetGPURenderState(parent->renderer, e->finishState);
	SDL_RenderTexture(parent->renderer, src->texture, nullptr, &r);
	SDL_SetGPURenderState(parent->renderer, nullptr);
}

#else // an SDL from before it took shaders: none of this

struct SDLEffects {};
SDL_Renderer* SDLBackend::createEffectsRenderer() { return nullptr; }
void SDLBackend::setEffectsMap(const Image&) {}
void SDLBackend::effectsFrame() {}
void SDLBackend::setSnowMap(int, int, const uint8_t*) {}
bool SDLBackend::seasonsShader(bool) { return false; }
void SDLRenderTarget::blitFinished(RenderTarget* s, Rect2f dest) { blitRenderTarget(s, dest); }

#endif
