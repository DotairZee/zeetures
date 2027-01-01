#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "view.glsl"
// The glow, first step: what shines, a quarter of the picture's size. Bright,
// and warm or vivid; outdoors by day nothing does.
vec3 shine(vec2 px) {
	if (kept(px))
		return vec3(0.0);
	vec3 c = texture(u_picture, clamp(px / u.size.xy, 0.0, 1.0)).rgb;
	float top = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));
	return c * smoothstep(0.50, 0.85, top) * mix(0.25, 1.0, smoothstep(0.15, 0.6, top - low));
}
void main() {
	vec2 px = v_uv * u.size.xy;
	// (each of these reads four pixels, blended: all sixteen are counted, or
	// small lights would flicker as the view scrolls)
	vec3 c = shine(px + vec2(-1, -1)) + shine(px + vec2(1, -1)) + shine(px + vec2(-1, 1)) + shine(px + vec2(1, 1));
	float day = mapAt(px).g * (1.0 - u.how.z);
	o_color = vec4(c * 0.25 * (1.0 - smoothstep(0.1, 0.9, day)), 1.0) * v_color; // (v_color: see build.py)
}
