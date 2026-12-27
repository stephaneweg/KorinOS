shader_type sky;

uniform vec3 top_color : source_color = vec3(0.01, 0.012, 0.04);
uniform vec3 horizon_color : source_color = vec3(0.07, 0.08, 0.2);
uniform vec3 nebula_color : source_color = vec3(0.35, 0.12, 0.45);

float hash13(vec3 p) {
	p = fract(p * 0.1031);
	p += dot(p, p.zyx + 31.32);
	return fract((p.x + p.y) * p.z);
}

void sky() {
	vec3 d = EYEDIR;
	vec3 col = mix(horizon_color, top_color, clamp(abs(d.y) * 1.4, 0.0, 1.0));
	float neb = sin(d.x * 3.0 + d.z * 2.0) * sin(d.y * 4.0 - d.x * 1.5);
	col += nebula_color * smoothstep(0.4, 1.0, neb) * 0.25;
	vec3 cell = floor(d * 260.0);
	float h = hash13(cell);
	if (h > 0.996) {
		float tw = 0.6 + 0.4 * sin(TIME * 2.0 + h * 100.0);
		col += vec3(0.85, 0.9, 1.0) * (h - 0.996) * 250.0 * tw;
	}
	COLOR = col;
}
