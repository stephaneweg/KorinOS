shader_type spatial;
render_mode unshaded, cull_disabled, shadows_disabled;

// Fond du plateau de la console AR en mode galaxie : ciel étoilé posé au ras du plateau (demande
// utilisateur), en unités du monde (il défile avec la galaxie), découpé aux bords du plateau.
// Hachage sans sin (précision en float 32 bits, voir cloud_veil.gdshader). Couleurs en linéaire.
#include "res://addons/diorama/shaders/diorama_clip.gdshaderinc"

varying vec3 world_pos;

float hash12(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

vec2 hash22(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.xx + p3.yz) * p3.zy);
}

float value_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), u.x),
		mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), u.x), u.y);
}

// Une étoile au plus par cellule, décalée au hasard ; renvoie l'intensité (couleur dans `tint`).
// `aa` : largeur d'un pixel en unités du monde (dérivées calculées hors de la boucle à branches, sinon
// lignes aux bords des cellules).
float star_layer(vec2 p, float cell, float density, float radius, float aa, out vec3 tint) {
	vec2 q = p / cell;
	vec2 id = floor(q);
	float best = 0.0;
	tint = vec3(1.0);
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			vec2 c = id + vec2(float(x), float(y));
			float h = hash12(c + 7.13);
			if (h > density) {
				continue;
			}
			vec2 center = (c + 0.15 + 0.7 * hash22(c)) * cell;
			float r = radius * (0.45 + 0.9 * hash12(c + 3.7));
			float d = length(p - center);
			float s = (1.0 - smoothstep(r - aa, r + aa, d)) * min(1.0, r / aa);
			float glow = exp(-d * d / (r * r * 6.0)) * 0.25;
			float v = max(s, glow);
			if (v > best) {
				best = v;
				float t = hash12(c + 11.9);
				tint = t < 0.2 ? vec3(0.55, 0.7, 1.0) : (t > 0.85 ? vec3(1.0, 0.8, 0.55) : vec3(0.95, 0.95, 1.0));
			}
		}
	}
	return best;
}

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	if (diorama_is_clipped(world_pos)) {
		discard;
	}
	vec2 p = world_pos.xz;
	// Fond bleu nuit et nébuleuses discrètes.
	float n = value_noise(p * 0.035) * 0.6 + value_noise(p * 0.09) * 0.4;
	float neb = smoothstep(0.45, 0.85, n);
	vec3 col = vec3(0.006, 0.009, 0.022);
	col += mix(vec3(0.03, 0.012, 0.06), vec3(0.0, 0.035, 0.06), value_noise(p * 0.02 + 40.0)) * neb;
	float aa = max(length(fwidth(p)) * 0.7, 1e-4);
	vec3 tint;
	float s1 = star_layer(p, 4.0, 0.18, 0.15, aa, tint);
	col += tint * s1 * 1.0;
	float s2 = star_layer(p + 91.0, 2.2, 0.1, 0.08, aa, tint);
	col += tint * s2 * 0.4;
	ALBEDO = col;
}
