// The finished picture of the world, and where in the world it is
layout(set = 2, binding = 1) uniform sampler2D u_map; // the background's, half its size: r depth under water, g how far outdoors, b water, a leaves, and under water the sand that light falls on, from its far edge to its near one
layout(set = 3, binding = 0) uniform Params {
	vec4 view; // the view's left and top in the background, seconds, where the water's surface is
	vec4 size; // the picture's width and height, the background's
	vec4 how; // the water's light (0-1), the glow (0-1), the night's darkness (0-1), how many of these:
	vec4 sun; // the light in the water, by the time of day: its color, how strong its ripples
	vec4 rays; // its rays: how they slant, how strong, how fast all of it fades with depth, how much of the color is added to dark water
	vec4 sky; // the weather on the water: how choppy, how hard the rain falls on it
	vec4 keep[16]; // what stays as drawn (speech bubbles): left, top, right, bottom in the picture
} u;
vec4 mapAt(vec2 px) {
	vec2 w = (u.view.xy + px) / u.size.zw;
	return w.y < 0.0 || w.y >= 1.0 ? vec4(0.0) : texture(u_map, w); // (it repeats across: the world is round)
}
bool kept(vec2 px) {
	int n = int(u.how.w + 0.5);
	for (int i = 0; i < n; i++)
		if (px.x >= u.keep[i].x && px.y >= u.keep[i].y && px.x < u.keep[i].z && px.y < u.keep[i].w)
			return true;
	return false;
}
