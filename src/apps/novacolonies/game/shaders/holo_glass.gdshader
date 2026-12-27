shader_type spatial;
render_mode blend_mix, depth_draw_never, cull_disabled, unshaded, shadows_disabled, fog_disabled;

// Plaque de verre (version AR), dans l'esprit du verre du projet MRTactical : teinte ardoise très
// transparente et liseré de Fresnel aux angles rasants ; s'y ajoutent un fin biseau lumineux sur le
// pourtour, deux reflets obliques doux, un léger dépoli et un dégradé plus clair en haut.
// L'interface 2D (SubViewport) est posée par-dessus le verre.
uniform sampler2D ui_tex : source_color, filter_linear;
uniform bool show_glass = true;
uniform vec3 base_color : source_color = vec3(0.30, 0.40, 0.47);
uniform float base_alpha = 0.14;
uniform vec3 edge_color : source_color = vec3(0.62, 0.80, 0.95);
uniform float edge_alpha = 0.16;
uniform float edge_glow = 1.1;
uniform float fresnel_power = 1.84;
// Largeur du biseau, en fraction de la plus petite dimension du panneau.
uniform float bevel = 0.012;
// Largeur / hauteur du panneau, pour un biseau d'épaisseur constante.
uniform vec2 aspect = vec2(2.0, 1.0);
uniform float sheen = 0.09;
uniform float opacity = 1.0;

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

void fragment() {
	vec4 ui = texture(ui_tex, UV);
	vec3 glass = vec3(0.0);
	float glass_a = 0.0;
	if (show_glass) {
		float fres = pow(1.0 - clamp(abs(dot(NORMAL, VIEW)), 0.0, 1.0), fresnel_power);
		vec2 to_edge = min(UV, 1.0 - UV) * aspect / min(aspect.x, aspect.y);
		float d = min(to_edge.x, to_edge.y);
		float rim = 1.0 - smoothstep(0.0, bevel, d);
		float inner = smoothstep(bevel * 1.6, bevel * 2.2, d) * (1.0 - smoothstep(bevel * 2.2, bevel * 3.0, d));
		float diag = UV.x * 0.55 + (1.0 - UV.y);
		// Carrés explicites : pow() d'un nombre négatif est indéfini en GLSL (NaN sur GPU mobile).
		float s1 = (diag - 0.62) * 6.0;
		float s2 = (diag - 0.86) * 16.0;
		float streaks = exp(-s1 * s1) + 0.6 * exp(-s2 * s2);
		float frost = vnoise(UV * aspect * 90.0) * 0.035;
		float gradient = mix(1.18, 0.82, UV.y);
		glass = base_color * gradient + edge_color * (fres * edge_glow + rim * 0.9 + inner * 0.3) + vec3(streaks * sheen);
		glass_a = base_alpha + fres * edge_alpha + rim * 0.45 + inner * 0.1 + streaks * sheen * 0.8 + frost;
	}
	ALBEDO = mix(glass, ui.rgb, ui.a);
	ALPHA = clamp((ui.a + glass_a * (1.0 - ui.a)) * opacity, 0.0, 1.0);
}
