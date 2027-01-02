#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// What the seasons do to the background and to what stands in it, drawn with
// each picture as it goes into the world, so that no creature in front of it
// changes. Leaves turn in autumn, leaf by leaf: green to gold, orange and
// russet. Snow settles in winter: on the background where its map says, and
// on objects where it would, along their tops and on the lit boughs of trees.
layout(set = 2, binding = 1) uniform sampler2D u_map; // (a: leaves of the painted background, where b, water, is nothing)
layout(set = 2, binding = 2) uniform sampler2D u_snow; // the background's snow: r how deep it must be to lie here (1 never), g how bright it is (its upper five bits) and how far off (the lower three)
layout(set = 3, binding = 0) uniform Params {
	vec4 how; // how far the leaves have turned, how far they have browned (winter), 1 when the picture is the background, 1 when it has leaves, 2 when it is a plant, 3 when it is a piece of the background, with leaves where that has them
	vec4 snow; // how deep it is here (0-1), 1 when the picture is a piece of the background (0.25: scenery before it), where in it that is
	vec4 dry; // of a piece or of scenery: the row from which it is under the sea, or in the rock beside it, where no snow falls
} u;
const vec3 LUMA = vec3(0.3, 0.59, 0.11);

vec4 at(ivec2 p) {
	ivec2 s = textureSize(u_picture, 0);
	if (p.x < 0 || p.y < 0 || p.x >= s.x || p.y >= s.y) // (past the edge of a piece of the background there is more of it)
		return vec4(0.0, 0.0, 0.0, u.snow.y);
	return texelFetch(u_picture, p, 0);
}
bool solid(ivec2 p) { return at(p).a > 0.5; }
float light(ivec2 p) { vec4 c = at(p); return c.a > 0.5 ? dot(c.rgb, LUMA) : 0.0; }
float lightRound(ivec2 p, int r) { // about there
	return (light(p) + light(p + ivec2(r, 0)) + light(p - ivec2(r, 0)) + light(p + ivec2(0, r)) + light(p - ivec2(0, r))) * 0.2;
}
float greenness(vec3 c) {
	float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), sat = hi > 0.0 ? (hi - lo) / hi : 0.0;
	return smoothstep(-0.02, 0.04, c.g - max(c.r * 0.97, c.b)) * smoothstep(0.08, 0.25, sat);
}
// snow's own colors, from deep shade to full light
vec3 snowColor(float t) {
	return t < 0.45 ? mix(vec3(0.30, 0.37, 0.51), vec3(0.60, 0.68, 0.80), t / 0.45) : mix(vec3(0.60, 0.68, 0.80), vec3(0.97, 0.98, 1.0), (t - 0.45) / 0.55);
}
// the paint for some way around: what snow lies on lends it its light and a
// little of its color, so that one thing's snow is not another's
const ivec2 RING[8] = ivec2[8](ivec2(14, 0), ivec2(10, 10), ivec2(0, 14), ivec2(-10, 10), ivec2(-14, 0), ivec2(-10, -10), ivec2(0, -14), ivec2(10, -10));
vec3 around(ivec2 p) {
	vec4 sum = vec4(0.0);
	for (int i = 0; i < 16; i++) {
		vec4 c = at(p + (i < 8 ? RING[i] : RING[i - 8] / 2));
		sum += c.a > 0.5 ? vec4(c.rgb, 1.0) : vec4(0.0);
	}
	return sum.a > 0.0 ? sum.rgb / sum.a : vec3(0.3);
}
vec3 snowOver(float t, vec3 paint) {
	float l = dot(paint, LUMA);
	return snowColor(clamp(t * mix(0.74, 1.06, smoothstep(0.06, 0.45, l)), 0.0, 1.0)) * mix(vec3(1.0), clamp(paint / max(l, 0.06), 0.6, 1.35), 0.14);
}

// the background: where the map says, lit as the paint beneath it is
vec4 painted(vec4 c, ivec2 p, ivec2 from) {
	ivec2 s = textureSize(u_snow, 0);
	ivec2 w = p + from;
	if (w.y < 0 || w.y >= s.y)
		return c;
	vec2 m = texelFetch(u_snow, ivec2((w.x + s.x) % s.x, w.y), 0).rg;
	// (thin at first, with the ground showing through)
	float cover = smoothstep(m.r - 0.05, m.r + 0.05, u.snow.x) * step(m.r, 0.998) * (0.7 + 0.3 * smoothstep(0.0, 0.3, u.snow.x - m.r));
	if (cover <= 0.0)
		return c;
	int look = int(m.g * 255.0 + 0.5);
	float bright = float(look >> 3) / 31.0, far = float(look & 7) / 7.0;
	vec3 paint = around(p);
	float relief = light(p) - dot(paint, LUMA);
	float t = clamp(bright + clamp(relief * 1.7, -0.42, 0.25) * (1.0 - 0.4 * far) + (noise(vec2(w) / 3.0) - 0.5) * 0.06, 0.0, 1.0);
	// (far off, the air between dulls it toward the painting's own haze)
	vec3 snow = mix(snowOver(t, paint), mix(vec3(0.52, 0.60, 0.74), paint, 0.45), far * 0.48);
	return vec4(mix(c.rgb, snow, cover * (1.0 - 0.15 * far)), c.a);
}

// an object: a cap along what faces up, and the lit tops of its leaves
vec4 snowed(vec4 c, ivec2 p, float green) {
	float deep = u.snow.x;
	if (c.a < 0.5 || (u.snow.y > 0.1 && float(p.y) >= u.dry.x))
		return c;
	ivec2 s = textureSize(u_picture, 0);
	vec2 q = vec2(p);
	// how far down from its own top edge, as far as the deepest cap goes
	float cap = deep * (2.5 + 5.5 * noise(vec2(q.x / 9.0, q.y / 24.0)));
	int k = 1;
	for (; k <= 8; k++)
		if (!solid(p - ivec2(0, k)))
			break;
	// (open for a way above, so that pinholes do not fill, nor glass, which is
	// drawn with every other or third pixel see-through; and with something
	// under it to lie on, so that ropes and railings stay thin)
	bool open = k <= 8 && !solid(p - ivec2(0, k + 1)) && !solid(p - ivec2(0, k + 2)) && !solid(p - ivec2(0, k + 3)) && !solid(p - ivec2(0, k + 5)) &&
		!solid(p - ivec2(1, k + 2)) && !solid(p - ivec2(-1, k + 2)) && !solid(p - ivec2(1, k + 3)) && !solid(p - ivec2(-1, k + 3));
	int under = 0;
	for (int i = 1; i <= 6; i++)
		under += solid(p + ivec2(0, i)) ? 1 : 0;
	// (nor where scenery was cut off flat from the rest of the painting, nor in
	// the black of a cave)
	if (u.snow.y > 0.1 && p.y < 8 && solid(ivec2(p.x - 12, 0)) && solid(ivec2(p.x + 12, 0)))
		open = false;
	open = open && max(light(p), lightRound(p + ivec2(0, 4), 2)) > 0.035;
	float cover = open && under > 1 ? clamp(cap * (0.35 + 0.65 * float(under) / 6.0) - float(k) + 1.0, 0.0, 1.0) * smoothstep(0.02, 0.12, deep) : 0.0;
	float t = 0.90 - 0.50 * smoothstep(0.3, 1.0, float(k) / max(cap, 1.0));
	// leaves: whole boughs, heaped in patches, most on the crown
	int holes = green > 0.05 ? 0 : 9; // (not glass, as above)
	for (int y = -3; y <= 3 && holes < 2; y++) {
		bool a = solid(p + ivec2(-3, y)), b = solid(p + ivec2(-2, y));
		for (int x = -1; x <= 3; x++) {
			bool c_ = solid(p + ivec2(x, y));
			holes += a && !b && c_ ? 1 : 0;
			a = b;
			b = c_;
		}
	}
	if (holes < 2) {
		float crown = 1.0 - 0.5 * smoothstep(60.0, 500.0, q.y);
		float patch_ = noise(q / 26.0) - 0.5, grain = noise(q / 4.0) - 0.5;
		float l = light(p);
		float leaf = l - min(light(p - ivec2(0, 3)), lightRound(p, 3));
		float one = smoothstep(0.0, 0.06, leaf - 0.095 + 0.05 * deep + 0.055 * crown + grain * 0.06 + patch_ * 0.10) * smoothstep(0.08, 0.20, l);
		float bough = lightRound(p, 3) - lightRound(p - ivec2(0, 9), 3);
		float heap = smoothstep(0.015, 0.07, bough - 0.06 + 0.05 * deep + 0.03 * crown + patch_ * 0.08) * smoothstep(0.05, 0.14, l) * 0.9;
		float lies = max(one, heap) * green * (0.35 + 0.65 * crown) * smoothstep(0.05, 0.5, deep + patch_ * 0.4);
		if (lies > cover) {
			cover = lies;
			t = clamp(0.54 + leaf * 1.8 + bough, 0.25, 0.95);
		}
	}
	return cover > 0.0 ? vec4(mix(c.rgb, snowOver(t, around(p)), cover), c.a) : c;
}

void main() {
	vec4 c = texture(u_picture, v_uv), was = c;
	vec2 p = floor(v_uv * vec2(textureSize(u_picture, 0)));
	bool ground = u.how.z > 0.5;
	bool cut = u.how.w > 2.5, plant = u.how.w > 1.5 && !cut;
	vec2 q = cut ? p + u.snow.zw : p; // (where in the background, so that both turn alike)
	float green = greenness(c.rgb);
	if (u.how.x > 0.0 && u.how.w > 0.5) {
		vec4 m = ground ? texture(u_map, v_uv) : cut ? texture(u_map, (q + 0.5) / (2.0 * vec2(textureSize(u_map, 0)))) : vec4(0.0, 0.0, 0.0, 1.0);
		float leaf = m.a * step(m.b, 0.01); // (under water it is the sand)
		// (whole boughs first, then the leaves between them)
		float turned = smoothstep(0.0, 0.3, u.how.x * 1.35 - noise(q / 38.0) * 0.7 - noise(q / 7.0) * 0.3);
		float kind = noise(q / 60.0 + 7.0) * 0.7 + noise(q / 9.0) * 0.3;
		vec3 dead = mix(vec3(1.02, 0.84, 0.26), vec3(0.98, 0.50, 0.20), smoothstep(0.3, 0.55, kind));
		dead = mix(dead, vec3(0.80, 0.33, 0.20), smoothstep(0.58, 0.75, kind));
		dead = mix(dead, vec3(0.74, 0.54, 0.36), u.how.y * 0.7);
		c.rgb = mix(c.rgb, clamp(dead * c.g * 1.02, 0.0, 1.0), green * turned * leaf * 0.9);
	}
	if (u.snow.x > 0.0)
	{
		float hi = max(was.r, max(was.g, was.b)), sat = hi > 0.0 ? (hi - min(was.r, min(was.g, was.b))) / hi : 0.0;
		// (olive and yellow leaves, too, and the brown bushes of the desert)
		if (!plant && !ground && u.snow.y < 0.5) // (bronze and gray metal are a little green)
			green *= (cut ? 0.0 : step(0.5, u.how.w)) * smoothstep(0.02, 0.06, was.g - max(was.r * 1.02, was.b)) * smoothstep(0.12, 0.3, sat);
		if (plant)
			green = max(green, smoothstep(0.90, 0.97, was.g / max(was.r, 0.01)) * step(was.b * 1.1, was.g) * smoothstep(0.35, 0.55, sat));
		if (plant)
			green = max(green, 0.8 * smoothstep(0.15, 0.3, sat) * step(was.b * 1.1, was.r));
		c = ground || u.snow.y > 0.5 ? painted(c, ivec2(p), ivec2(u.snow.zw)) : snowed(c, ivec2(p), green);
	}
	o_color = c * v_color;
}
