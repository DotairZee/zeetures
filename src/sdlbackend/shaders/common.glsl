// The shader trial (branch shaders): what every shader here shares. SDL's GPU
// renderer fixes the slots: the picture drawn is sampler 0, our own textures
// follow it, and the uniforms are set 3.
layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 2, binding = 0) uniform sampler2D u_picture;
// the whole background's map, a pixel a pixel: r water (1 at its surface,
// less the deeper, 0 none), g open to falling snow, b how far outdoors, a leaves
layout(set = 2, binding = 1) uniform sampler2D u_map;
layout(set = 3, binding = 0) uniform Params {
	vec4 view; // the view's left and top in the map, its zoom, seconds
	vec4 size; // the picture's width and height, the map's width and height
	vec4 how; // the effect, its strength (0-1), 1 when the picture is the background, the night's darkness (0-1)
	vec4 more;
} u;

float hash(vec2 p) {
	p = fract(p * vec2(0.1031, 0.1030));
	p += dot(p, p.yx + 33.33);
	return fract((p.x + p.y) * p.x);
}
float noise(vec2 p) {
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
