#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// Leaves turning in autumn: green to gold, orange and russet, leaf by leaf.
// Drawn with each picture as it goes into the world, so that only leaves
// turn, never a green creature in front of them.
layout(set = 2, binding = 1) uniform sampler2D u_map; // (a: leaves of the painted background)
layout(set = 3, binding = 0) uniform Params {
	vec4 how; // how far they have turned, how far they have browned (winter), 1 when the picture is the background
} u;
void main() {
	vec4 c = texture(u_picture, v_uv);
	vec2 p = floor(v_uv * vec2(textureSize(u_picture, 0)));
	float leaf = u.how.z > 0.5 ? texture(u_map, v_uv).a : 1.0;
	float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), sat = hi > 0.0 ? (hi - lo) / hi : 0.0;
	float green = smoothstep(-0.02, 0.04, c.g - max(c.r * 0.97, c.b)) * smoothstep(0.08, 0.25, sat);
	// (whole boughs first, then the leaves between them)
	float turned = smoothstep(0.0, 0.3, u.how.x * 1.35 - noise(p / 38.0) * 0.7 - noise(p / 7.0) * 0.3);
	float kind = noise(p / 60.0 + 7.0) * 0.7 + noise(p / 9.0) * 0.3;
	vec3 dead = mix(vec3(1.02, 0.84, 0.26), vec3(0.98, 0.50, 0.20), smoothstep(0.3, 0.55, kind));
	dead = mix(dead, vec3(0.80, 0.33, 0.20), smoothstep(0.58, 0.75, kind));
	dead = mix(dead, vec3(0.74, 0.54, 0.36), u.how.y * 0.7);
	c.rgb = mix(c.rgb, clamp(dead * c.g * 1.02, 0.0, 1.0), green * turned * leaf * 0.9);
	o_color = c * v_color;
}
