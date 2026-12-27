shader_type spatial;
render_mode blend_mix, depth_draw_never, cull_back, unshaded, shadows_disabled, fog_disabled;

// Bâtiment en chantier, partie restant à construire : hologramme translucide au-dessus de `cut_y`.
uniform float cut_y = 1000.0;
uniform vec3 tint : source_color = vec3(0.35, 0.78, 1.0);
uniform vec3 front_color : source_color = vec3(1.0, 0.72, 0.3);

varying vec3 world_pos;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	float above = world_pos.y - cut_y;
	if (above <= 0.0) {
		discard;
	}
	float fresnel = pow(1.0 - clamp(abs(dot(NORMAL, VIEW)), 0.0, 1.0), 2.0);
	float scan = smoothstep(0.75, 1.0, fract(world_pos.y * 7.0 - TIME * 0.8));
	// Liseré doré fin juste au-dessus du front de construction, hologramme bleu au-delà.
	float near = 1.0 - smoothstep(0.0, 0.1, above);
	ALBEDO = mix(tint, front_color, near);
	ALPHA = clamp(0.12 + fresnel * 0.5 + scan * 0.14 + near * 0.45, 0.0, 0.85);
}
