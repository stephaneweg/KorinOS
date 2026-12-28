shader_type spatial;
render_mode cull_disabled, diffuse_burley, specular_schlick_ggx;

// Couleur de la case (multipliée par la couleur de sommet, utilisée par l'anneau extérieur fusionné).
instance uniform vec3 tint : source_color = vec3(1.0);
instance uniform float highlight = 0.0;
instance uniform float fog = 0.0;
instance uniform float water = 0.0;
instance uniform float emission = 0.0;
instance uniform float frontier = 0.0;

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
	vec3 col = COLOR.rgb * tint;
	float top = step(0.5, face_up);
	float n = vnoise(world_pos.xz * 1.7) * 0.6 + vnoise(world_pos.xz * 5.3) * 0.4;
	float edge = smoothstep(0.78, 1.0, length(local_pos.xz) / hex_radius);

	if (top > 0.5) {
		col *= 0.9 + 0.2 * n;
		col *= mix(1.0, 0.82, edge);
	} else {
		// Flancs : plus sombres et dégradé vers le bas.
		col *= mix(0.35, 0.72, clamp(1.0 + local_pos.y * 0.6, 0.0, 1.0));
	}

	float rough = 0.92;
	float spec = 0.25;
	vec3 emit = vec3(0.0);
	if (water > 0.5 && top > 0.5) {
		float w = vnoise(world_pos.xz * 1.2 + vec2(TIME * 0.25, TIME * 0.18));
		float w2 = vnoise(world_pos.xz * 3.1 - vec2(TIME * 0.4, 0.0));
		col = mix(col * 0.75, col * 1.25, w * 0.7 + w2 * 0.3);
		col += vec3(0.25) * smoothstep(0.72, 0.9, w2) * (1.0 - emission);
		rough = 0.12;
		spec = 0.7;
		emit = col * emission * (0.55 + 0.45 * w);
	}

	// Brouillard de guerre.
	vec3 fog_col = vec3(0.05, 0.06, 0.11) + vec3(0.05, 0.05, 0.08) * vnoise(world_pos.xz * 0.6 + TIME * 0.05);
	col = mix(col, fog_col, clamp(fog, 0.0, 1.0) * 0.82);
	emit *= 1.0 - fog;

	// Cases explorables : liseré doré pulsant.
	float pulse = 0.5 + 0.5 * sin(TIME * 3.0);
	emit += vec3(1.0, 0.62, 0.15) * frontier * edge * top * (0.25 + 0.35 * pulse);
	// Survol.
	emit += vec3(1.0, 0.72, 0.28) * highlight * top * (0.12 + 0.35 * edge);

	ALBEDO = col;
	ROUGHNESS = rough;
	SPECULAR = spec;
	EMISSION = emit;
}
