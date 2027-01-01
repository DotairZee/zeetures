#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// The glow, second step: spread along one direction (drawn twice, across
// and down, near at a quarter of the size and far at a sixteenth)
layout(set = 3, binding = 0) uniform Params {
	vec4 step; // one pixel along the direction, in the picture's 0-1
} u;
void main() {
	vec3 sum = texture(u_picture, v_uv).rgb * 0.1621;
	float w[4] = float[4](0.2886, 0.0975, 0.0262, 0.0067); // (a bell curve, two pixels at a read)
	float at[4] = float[4](1.4466, 3.3762, 5.3083, 7.2441);
	for (int i = 0; i < 4; i++)
		sum += (texture(u_picture, v_uv + u.step.xy * at[i]).rgb + texture(u_picture, v_uv - u.step.xy * at[i]).rgb) * w[i];
	o_color = vec4(sum, 1.0) * v_color; // (v_color: see build.py)
}
