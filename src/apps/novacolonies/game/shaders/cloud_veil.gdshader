shader_type spatial;
render_mode blend_mix, depth_draw_never, cull_disabled, unshaded, shadows_disabled, fog_disabled;

// Voile de nuages continu au-dessus de la colonie.
// mask_old / mask_new : 1 = zone révélée (trou dans le voile), 0 = brouillard.
// `reveal` fond de l'ancien masque vers le nouveau quand une case est découverte.
uniform sampler2D mask_old : filter_linear, repeat_disable;
uniform sampler2D mask_new : filter_linear, repeat_disable;
uniform float reveal = 1.0;
uniform float half_size = 30.0;
uniform float density = 0.7;
uniform float seed_offset = 0.0;
// Estompage au bord du voile, en fraction de half_size (plus serré en réalité mixte).
uniform float fade_start = 0.72;
uniform float fade_end = 0.98;
uniform vec3 light_color : source_color = vec3(0.97, 0.98, 1.0);
uniform vec3 shade_color : source_color = vec3(0.5, 0.56, 0.76);

varying vec3 world_pos;

// Hachage sans sin() : reste précis en float 32 bits pour de grandes coordonnées
// (fract(sin(x) * 43758) donne des aplats rectangulaires sur GPU).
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

float fbm(vec2 p) {
	float v = 0.0;
	float a = 0.5;
	for (int i = 0; i < 5; i++) {
		v += a * vnoise(p);
		p = p * 2.03 + vec2(1.7, 9.2);
		a *= 0.5;
	}
	return v;
}

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	vec2 p = world_pos.xz;
	float t = TIME * 0.025;
	// Le bruit déforme la lecture du masque : bords des trous organiques et mouvants.
	vec2 warp = vec2(fbm(p * 0.11 + vec2(t, seed_offset)), fbm(p * 0.11 + vec2(seed_offset + 4.3, -t))) - 0.48;
	vec2 uv = (p + warp * 3.0) / (2.0 * half_size) + 0.5;
	float m = mix(texture(mask_old, uv).r, texture(mask_new, uv).r, reveal);
	float detail = fbm(p * 0.32 + vec2(-t * 2.0, t * 0.8) + seed_offset * 1.7);
	float body = fbm(p * 0.075 + vec2(t * 1.3, t * 0.6) - seed_offset * 2.3);
	// Le voile se dissipe dès que le masque commence à s'ouvrir (dilate le territoire).
	float cover = 1.0 - smoothstep(0.08, 0.55, m + (detail - 0.48) * 0.3);
	float puffs = smoothstep(0.2, 0.7, body + (detail - 0.48) * 0.6);
	float fade = 1.0 - smoothstep(half_size * fade_start, half_size * fade_end, length(p));
	float light = clamp(0.5 + (detail - 0.48) * 1.1 + (body - 0.48) * 0.8, 0.0, 1.0);
	ALBEDO = mix(shade_color, light_color, light);
	ALPHA = clamp(cover * mix(0.45, 1.0, puffs) * density * fade, 0.0, 1.0);
}
