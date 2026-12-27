shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_disabled, diffuse_burley, specular_schlick_ggx;

// Bâtiment en chantier, partie déjà construite : reprend l'essentiel d'un StandardMaterial3D
// et supprime tout ce qui dépasse la hauteur de chantier `cut_y` (coordonnée Y monde).
// L'intérieur découvert par la coupe (faces arrière) est assombri ; un liseré doré marque le front.
uniform float cut_y = 1000.0;
uniform vec4 albedo : source_color = vec4(1.0);
uniform sampler2D albedo_tex : source_color, hint_default_white, filter_linear_mipmap, repeat_enable;
uniform float roughness = 0.8;
uniform float metallic = 0.0;
uniform vec3 emission : source_color = vec3(0.0);
uniform float emission_energy = 0.0;
uniform vec3 uv1_scale = vec3(1.0);
uniform vec3 uv1_offset = vec3(0.0);
uniform bool use_vertex_color = false;

varying float world_y;

void vertex() {
	UV = UV * uv1_scale.xy + uv1_offset.xy;
	world_y = (MODEL_MATRIX * vec4(VERTEX, 1.0)).y;
}

void fragment() {
	if (world_y > cut_y) {
		discard;
	}
	vec3 col = albedo.rgb * texture(albedo_tex, UV).rgb;
	if (use_vertex_color) {
		col *= COLOR.rgb;
	}
	if (!FRONT_FACING) {
		col *= 0.45;
	}
	ALBEDO = col;
	ROUGHNESS = roughness;
	METALLIC = metallic;
	float front = 1.0 - smoothstep(0.0, 0.05, cut_y - world_y);
	EMISSION = emission * emission_energy + vec3(1.0, 0.68, 0.22) * front * 3.0;
}
