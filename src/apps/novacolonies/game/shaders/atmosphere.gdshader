shader_type spatial;
render_mode unshaded, blend_add, depth_draw_never, cull_back, shadows_disabled, fog_disabled;

// Halo d'atmosphère d'une planète (écran d'accueil) : sphère un peu plus grande, lumineuse au bord.
uniform vec4 color : source_color = vec4(0.35, 0.65, 1.0, 1.0);
uniform float power = 3.0;
uniform float strength = 1.4;

void fragment() {
	float rim = 1.0 - clamp(dot(normalize(NORMAL), normalize(VIEW)), 0.0, 1.0);
	ALBEDO = color.rgb * pow(rim, power) * strength;
}
