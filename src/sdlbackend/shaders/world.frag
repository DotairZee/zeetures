#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// Effects over the finished picture of the world (not the kits or toolbar).
vec3 at(vec2 uv) {
	return texture(u_picture, clamp(uv, vec2(0.0), vec2(1.0))).rgb;
}
vec4 mapAt(vec2 uv) {
	vec2 w = u.view.xy + uv * u.size.xy;
	w.x = mod(w.x, u.size.z);
	return w.y < 0.0 || w.y >= u.size.w ? vec4(0.0) : texelFetch(u_map, ivec2(w), 0);
}
// light that shines: bright for its surroundings, and warm or vivid
vec3 shine(vec3 c) {
	float top = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));
	return c * smoothstep(mix(0.70, 0.50, u.how.w), mix(1.0, 0.85, u.how.w), top) * mix(0.25, 1.0, smoothstep(0.15, 0.6, top - low));
}
float caustic(vec2 w, float t) {
	// two sets of wandering ripples; light gathers where they cross
	vec2 q = w / 34.0;
	q += 0.45 * vec2(sin(q.y * 1.7 + t * 0.7), cos(q.x * 1.3 - t * 0.6));
	float a = abs(noise(q + vec2(t * 0.25, t * 0.12)) * 2.0 - 1.0);
	float b = abs(noise(q * 1.7 - vec2(t * 0.20, t * 0.17) + 9.0) * 2.0 - 1.0);
	return pow(1.0 - a, 6.0) * 0.8 + pow(1.0 - b, 6.0) * 0.45;
}
void main() {
	int effect = int(u.how.x + 0.5);
	float k = u.how.y, t = u.view.w;
	vec2 px = v_uv * u.size.xy; // in the world's pixels, from the view's corner
	vec3 c = at(v_uv);
	if (effect == 1) { // glow: light spilling from what shines
		vec3 near = vec3(0.0), far = vec3(0.0);
		float nearAll = 0.0;
		for (int i = 0; i < 48; i++) {
			float r = sqrt((float(i) + 0.5) / 48.0), a = float(i) * 2.39996;
			vec2 d = vec2(cos(a), sin(a)) * r;
			float w = exp(-3.0 * r * r);
			near += shine(at((px + d * 16.0) / u.size.xy)) * w;
			far += shine(at((px + d * 90.0) / u.size.xy)) * w;
			nearAll += w;
		}
		vec3 spill = (near / nearAll * 0.45 + far / nearAll * 0.75) * k * mix(0.5, 1.0, u.how.w);
		c = 1.0 - (1.0 - c) * (1.0 - clamp(spill, 0.0, 0.9)); // (screen: it never burns out)
	} else if (effect == 2) { // light playing through the water (more.x: and a ripple)
		vec4 m = mapAt(v_uv);
		if (m.r > 0.01) {
			vec2 w = u.view.xy + px;
			if (u.more.x > 0.0)
				c = at((px + u.more.x * vec2(sin(w.y * 0.11 + t * 1.9) * 1.6, sin(w.x * 0.07 + t * 1.4) * 0.8)) / u.size.xy);
			float depth = 1.0 - m.r; // (0 at the surface, 1 far down)
			float light = caustic(w * vec2(1.0, 1.6), t) * (1.0 - 0.75 * depth);
			float shaft = noise(vec2((w.x + w.y * 0.45) / 26.0 + t * 0.10, t * 0.15)) * noise(vec2((w.x + w.y * 0.45) / 61.0 - t * 0.06, 3.0));
			shaft = smoothstep(0.22, 0.6, shaft) * (1.0 - depth);
			c *= 1.0 + k * smoothstep(0.0, 0.03, depth) * (0.40 * light + 0.50 * shaft) * mix(1.0, 0.3, u.how.w);
		}
	} else if (effect == 3) { // an old monitor
		vec2 q = v_uv * 2.0 - 1.0;
		vec2 dots = gl_FragCoord.xy;
		vec2 uv = v_uv + q * 0.0006 * vec2(1.0, 0.0);
		c = vec3(at(uv + vec2(0.35, 0.0) / u.size.xy).r, c.g, at(uv - vec2(0.35, 0.0) / u.size.xy).b);
		float line = 0.5 + 0.5 * cos(6.28318 * px.y); // (a dark line between each of the world's rows)
		float glow = dot(c, vec3(0.3, 0.59, 0.11));
		c *= mix(1.0, mix(0.62 + 0.38 * line, 1.0, glow * 0.5), k);
		int s = int(mod(dots.x, 3.0));
		c *= mix(vec3(1.0), vec3(s == 0 ? 1.12 : 0.92, s == 1 ? 1.12 : 0.92, s == 2 ? 1.12 : 0.92), k * 0.8);
		c *= 1.0 + 0.18 * k;
		c *= mix(1.0, 1.0 - 0.22 * dot(q * q, q * q), k);
	} else if (effect == 4) { // sharp zoom: each pixel a clean square, its edges smoothed by one screen pixel
		vec2 w = fwidth(px), q = px - 0.5, i = floor(q), f = q - i;
		f = clamp((f - 0.5) / max(w, vec2(1e-4)) + 0.5, 0.0, 1.0);
		c = at((i + 0.5 + f) / u.size.xy);
	} else if (effect == 5) { // mist lying low and drifting
		vec2 w = u.view.xy + px;
		float m = mapAt(v_uv).b;
		float f = noise(vec2(w.x / 190.0 + t * 0.10, w.y / 70.0)) * 0.6 + noise(vec2(w.x / 75.0 - t * 0.07, w.y / 34.0 + 5.0)) * 0.4;
		c = mix(c, vec3(0.80, 0.84, 0.88) * mix(1.0, 0.45, u.how.w), clamp(f * 1.5 - 0.25, 0.0, 1.0) * k * m);
	}
	o_color = vec4(c, 1.0) * v_color;
}
