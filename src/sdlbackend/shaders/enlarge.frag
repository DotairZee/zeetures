#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// The world zoomed in, first step: enlarged by a Catmull-Rom curve, which
// keeps edges that plain blending smears. Sixteen pixels count; each read
// blends up to four of them (the corners, one part in a hundred, are left out).
layout(set = 3, binding = 0) uniform Params {
	vec4 size; // the small picture's width and height
} u;
void main() {
	vec2 at = v_uv * u.size.xy, mid = floor(at - 0.5) + 0.5, f = at - mid;
	vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
	vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
	vec2 p0 = (mid - 1.0) / u.size.xy, p12 = (mid + w2 / w12) / u.size.xy, p3 = (mid + 2.0) / u.size.xy;
	vec3 c = texture(u_picture, p12).rgb * (w12.x * w12.y)
		+ texture(u_picture, vec2(p12.x, p0.y)).rgb * (w12.x * w0.y) + texture(u_picture, vec2(p0.x, p12.y)).rgb * (w0.x * w12.y)
		+ texture(u_picture, vec2(p3.x, p12.y)).rgb * (w3.x * w12.y) + texture(u_picture, vec2(p12.x, p3.y)).rgb * (w12.x * w3.y);
	c /= w12.x * w12.y + w12.x * (w0.y + w3.y) + w12.y * (w0.x + w3.x);
	o_color = vec4(clamp(c, 0.0, 1.0), 1.0) * v_color;
}
