#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// Snow settling on an object's own picture (Hex's suggestion, 2027-01-01). A
// snow-cover shader usually cuts a noise at a threshold, which spots the
// picture all over; here the snow lies where it would: on edges that face
// up, and on the lit tops inside (leaf clumps), deeper as it builds up.
bool solid(ivec2 p, ivec2 s) {
	if (u.how.z > 0.5) // (the background: what snow cannot fall through)
		return p.y >= 0 && texelFetch(u_map, p, 0).g < 0.5;
	return p.x >= 0 && p.y >= 0 && p.x < s.x && p.y < s.y && texelFetch(u_picture, p, 0).a > 0.5;
}
bool sky(ivec2 p) { // (the map's b: 1 of 255)
	return p.y < 0 || abs(texelFetch(u_map, p, 0).b * 255.0 - 1.0) < 0.5;
}
float lum(ivec2 p, ivec2 s) {
	return dot(texelFetch(u_picture, clamp(p, ivec2(0), s - 1), 0).rgb, vec3(0.3, 0.59, 0.11));
}
void main() {
	ivec2 s = textureSize(u_picture, 0);
	ivec2 p = ivec2(floor(v_uv * vec2(s)));
	vec4 c = texelFetch(u_picture, clamp(p, ivec2(0), s - 1), 0);
	float amount = u.how.y;
	bool ground = u.how.z > 0.5;
	// the leaves turning (more.x: how far): green alone, and in the
	// background only where the map has leaves
	float turn = u.more.x;
	if (turn > 0.0) {
		vec4 m = ground ? texelFetch(u_map, p, 0) : vec4(0.0, 0.0, 1.0, u.more.y);
		float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), sat = hi > 0.0 ? (hi - lo) / hi : 0.0;
		float green = smoothstep(-0.02, 0.04, c.g - max(c.r * 0.97, c.b)) * smoothstep(0.08, 0.25, sat);
		float k = smoothstep(0.0, 0.3, turn * 1.35 - noise(vec2(p) / 38.0) * 0.7 - noise(vec2(p) / 7.0) * 0.3);
		float kind = noise(vec2(p) / 60.0 + 7.0) * 0.7 + noise(vec2(p) / 9.0) * 0.3;
		vec3 dead = mix(vec3(1.02, 0.84, 0.26), vec3(0.98, 0.50, 0.20), smoothstep(0.3, 0.55, kind));
		dead = mix(dead, vec3(0.80, 0.33, 0.20), smoothstep(0.58, 0.75, kind));
		c.rgb = mix(c.rgb, clamp(dead * c.g * 1.02, 0.0, 1.0), green * k * m.a * 0.9);
	}
	// (the painting's trees stand in what is open air to the weather, which
	// falls in front of them: they are judged by the painted sky instead)
	if (amount > 0.0 && (ground ? !sky(p) : solid(p, s))) {
		// how deep the cover is here, uneven along its length
		float deep = amount * (2.0 + 7.0 * noise(vec2(p.x, p.y * 0.35) / 7.0)) - 0.5;
		int k = 1;
		for (; k <= 9; k++)
			if (!solid(p - ivec2(0, k), s))
				break;
		// (open for a way above, so that pinholes do not fill)
		bool open = solid(p, s) && k <= 9 && !solid(p - ivec2(0, k + 2), s) && !solid(p - ivec2(0, k + 5), s);
		float cover = open ? deep - float(k) + 1.0 : 0.0;
		if (ground && cover < 1.0 && texelFetch(u_map, p, 0).b > 0.6) { // what stands against the painted sky
			for (k = 1; k <= 6; k++)
				if (sky(p - ivec2(0, k)) && !solid(p - ivec2(0, k), s)) // (open to the weather too: the sky's trace has a saucer's shine in a cave)
					break;
			if (k <= 6 && sky(p - ivec2(0, k + 1)))
				cover = max(cover, deep * 0.7 - float(k) + 1.0);
		}
		// (the background's leaves too, by the map: nowhere else in it, or its
		// painted rock and sand would be spotted)
		float leaf = ground ? texelFetch(u_map, p, 0).a * smoothstep(0.55, 0.8, texelFetch(u_map, p, 0).b) : 1.0;
		if (leaf > 0.3 && cover < 1.0) {
			float here = lum(p, s);
			// the lit top of a clump: brighter than what is just beneath it, or
			// (in the painting, whose leaves have no gaps) than what is just above
			float below = (lum(p + ivec2(0, 3), s) + lum(p + ivec2(1, 4), s)) * 0.5;
			float above = (lum(p - ivec2(0, 2), s) + lum(p - ivec2(1, 4), s)) * 0.5;
			float top = here - (ground ? min(below, above) : below) - mix(0.30, ground ? 0.03 : 0.07, amount) + (noise(vec2(p) / 5.0) - 0.5) * 0.12;
			if (ground) // (big smooth leaves, a palm's)
				top = max(top, here - min(lum(p - ivec2(1, 7), s), lum(p + ivec2(1, 7), s)) - mix(0.5, 0.16, amount) + (noise(vec2(p.x, p.y * 2.0) / 6.0) - 0.5) * 0.25);
			if (top > 0.0 && here > (ground ? 0.22 : 0.16))
				cover = max(cover, 1.0 + top * (ground ? 11.0 : 8.0));
		}
		if (cover >= 1.0) {
			vec3 white = vec3(0.988, 0.992, 1.0), shade = vec3(0.77, 0.816, 0.894); // (the lying snow's own colors: Weather.cpp)
			float t = clamp((cover - 1.0) / 2.0, 0.0, 1.0);
			c.rgb = mix(shade, white, t) * (0.96 + 0.04 * hash(vec2(p)));
		}
	}
	o_color = c * v_color;
}
