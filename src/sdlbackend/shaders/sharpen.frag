#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// The world zoomed in, second step: sharpened where it is soft, and left
// alone where it is crisp already, so that edges get no halo. The method is
// AMD's Contrast Adaptive Sharpening (FidelityFX CAS), used under the MIT
// license (also in AUTHORS, which goes with the program):
//   Copyright (c) 2017-2019 Advanced Micro Devices, Inc. All rights reserved.
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
//   files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
//   modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
//   Software is furnished to do so, subject to the following conditions:
//   The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
//   Software.
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
//   WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE AUTHORS OR
//   COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
//   ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
layout(set = 3, binding = 0) uniform Params {
	vec4 size; // the picture's width and height
} u;
vec3 at(float x, float y) { return texture(u_picture, v_uv + vec2(x, y) / u.size.xy).rgb; }
void main() {
	vec3 c = at(0, 0), n = at(0, -1), w = at(-1, 0), e = at(1, 0), s = at(0, 1);
	vec3 lo = min(c, min(min(n, w), min(e, s))), hi = max(c, max(max(n, w), max(e, s)));
	vec3 a = at(-1, -1), b = at(1, -1), d = at(-1, 1), f = at(1, 1);
	lo += min(lo, min(min(a, b), min(d, f)));
	hi += max(hi, max(max(a, b), max(d, f)));
	vec3 k = sqrt(clamp(min(lo, 2.0 - hi) / max(hi, 1e-4), 0.0, 1.0)) * (-1.0 / 6.2);
	// (ours: the game's art has few colors, dithered, in skies and seas; what
	// differs by no more than a step or two of them is left as it is)
	vec3 apart = (hi - lo) * 0.5;
	k *= smoothstep(0.05, 0.15, max(apart.r, max(apart.g, apart.b)));
	o_color = vec4(clamp(((n + w + e + s) * k + c) / (1.0 + 4.0 * k), 0.0, 1.0), 1.0) * v_color;
}
