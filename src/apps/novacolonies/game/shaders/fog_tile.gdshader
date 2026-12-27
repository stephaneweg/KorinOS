shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back, unshaded, shadows_disabled;

// Case non révélée : hexagone holographique translucide.
instance uniform vec3 tint : source_color = vec3(1.0);
instance uniform float highlight = 0.0;
instance uniform float frontier = 0.0;
instance uniform float fog = 1.0;
instance uniform float water = 0.0;
instance uniform float emission = 0.0;

uniform float hex_radius = 1.28;

varying vec3 world_pos;
varying vec3 local_pos;
varying float face_up;

// Hachage sans sin : le sin de grands nombres déborde en précision moyenne sur GPU mobile (Quest).
float hash(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

float vnoise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	local_pos = VERTEX;
	face_up = NORMAL.y;
}

void fragment() {
	float top = step(0.5, face_up);
	float r = length(local_pos.xz) / hex_radius;
	float edge = smoothstep(0.78, 0.97, r);
	float n = vnoise(world_pos.xz * 0.8 + vec2(TIME * 0.05, TIME * 0.03));
	float unused = (fog + water + emission) * 0.0;

	vec3 base = mix(vec3(0.14, 0.22, 0.4), tint * COLOR.rgb, 0.3);
	vec3 col = base * (0.75 + 0.5 * n) + unused;
	// Discret : le voile de nuages (cloud_veil) porte l'essentiel du brouillard.
	float alpha = top > 0.5 ? mix(0.14, 0.32, edge) : 0.08 * clamp(1.0 + local_pos.y * 0.7, 0.0, 1.0);
	col += vec3(0.4, 0.68, 1.0) * edge * top * 0.15;

	float pulse = 0.5 + 0.5 * sin(TIME * 3.0);
	col += vec3(1.0, 0.62, 0.18) * frontier * edge * top * (0.7 + 0.7 * pulse);
	alpha = max(alpha, frontier * edge * top * 0.9);
	col += vec3(1.0, 0.78, 0.35) * highlight * top * 0.35;
	alpha = max(alpha, highlight * top * 0.55);

	ALBEDO = col;
	ALPHA = clamp(alpha * COLOR.a, 0.0, 1.0);
}
