shader_type spatial;
render_mode unshaded, cull_disabled, shadows_disabled;

// Liseré et anneaux de la colonie posée sur la console AR : couleur unie, découpée aux bords du plateau.
#include "res://addons/diorama/shaders/diorama_clip.gdshaderinc"

uniform vec4 color : source_color = vec4(0.35, 0.9, 1.0, 1.0);
uniform float energy = 1.0;

varying vec3 world_pos;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	if (diorama_is_clipped(world_pos)) {
		discard;
	}
	ALBEDO = color.rgb * energy;
}
