shader_type spatial;
render_mode diffuse_lambert, specular_schlick_ggx;

// Vaisseaux CraftPix : texture palette 64×64 en 4 bandes horizontales de 16 px (noir, couleur du camp,
// gris foncé, gris). La bande « couleur » (lignes 14 à 29) est remplacée par `accent` pour teindre chaque
// camp à nos couleurs (joueur, pirates, empires) et rendue émissive (lueur + bloom) ; la coque est un
// peu assombrie (`darken`, retour utilisateur : « un poil plus foncé, mais plus de bloom »).
// Sans pow ni sin (GPU du Quest).
uniform sampler2D palette : source_color, filter_nearest, repeat_enable;
uniform vec3 accent : source_color = vec3(0.25, 0.65, 1.0);
uniform float darken = 0.82;
uniform float accent_albedo = 0.55;
uniform float accent_glow = 1.3;

void fragment() {
	vec3 base = texture(palette, UV).rgb;
	float v = fract(UV.y);
	float band = step(14.0 / 64.0, v) * (1.0 - step(30.0 / 64.0, v));
	ALBEDO = mix(base * darken, accent * accent_albedo, band);
	ROUGHNESS = mix(0.7, 0.4, band);
	METALLIC = 0.1;
	EMISSION = accent * band * accent_glow;
}
