#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "view.glsl"
// Over the finished picture of the world (not the kits or the toolbar): light
// playing through the water, and the glow added. Nothing is moved: every
// pixel stays where it was drawn.
layout(set = 2, binding = 2) uniform sampler2D u_near;
layout(set = 2, binding = 3) uniform sampler2D u_far;
float ripples(vec2 w, float t) {
	// two sets of wandering ripples; light gathers along their crests
	vec2 q = w / 34.0;
	q += 0.45 * vec2(sin(q.y * 1.7 + t * 0.7), cos(q.x * 1.3 - t * 0.6));
	float a = abs(noise(q + vec2(t * 0.25, t * 0.12)) * 2.0 - 1.0);
	float b = abs(noise(q * 1.7 - vec2(t * 0.20, t * 0.17) + 9.0) * 2.0 - 1.0);
	return pow(1.0 - a, 6.0) * 0.8 + pow(1.0 - b, 6.0) * 0.45;
}
void main() {
	vec2 px = v_uv * u.size.xy;
	vec3 c = texture(u_picture, v_uv).rgb;
	if (!kept(px)) {
		vec4 m = mapAt(px);
		if (u.how.x > 0.0 && m.b > 0.01) {
			vec2 w = u.view.xy + px;
			float t = u.view.z, depth = clamp(m.r / max(m.b, 0.01), 0.0, 1.0), deep = min(depth * u.rays.z, 1.0);
			float light = ripples(w * vec2(1.0, 1.6), t) * (1.0 - 0.75 * deep) * u.sun.a;
			// (the rays swing round where they enter the water, as the sun crosses the sky)
			float along = w.x + (w.y - u.view.w) * u.rays.x;
			float beam = noise(vec2(along / 26.0 + t * 0.10, t * 0.15)) * noise(vec2(along / 61.0 - t * 0.06, 3.0));
			beam = smoothstep(0.22, 0.6, beam) * (1.0 - deep) * u.rays.y;
			vec3 shine = u.how.x * m.b * smoothstep(0.0, 0.03, depth) * (0.40 * light + 0.50 * beam) * u.sun.rgb;
			c += shine * (c + u.rays.w);
		}
		if (u.how.y > 0.0) {
			vec3 spill = (texture(u_near, v_uv).rgb * 0.45 + texture(u_far, v_uv).rgb * 0.85) * u.how.y * mix(0.7, 1.0, u.how.z);
			c = 1.0 - (1.0 - c) * (1.0 - clamp(spill, 0.0, 0.9)); // (never burning out what is bright already)
		}
	}
	o_color = vec4(c, 1.0) * v_color;
}
