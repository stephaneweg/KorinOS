shader_type spatial;
// Planète sculptée (PlanetMesh), rendu mat façon figurine : couleurs de sommet (linéaires) fondues,
// normales lissées, aucun reflet ni liseré. Grain fin de roche / sol en espace objet : moucheture de la
// couleur + léger relief (normale perturbée par le gradient analytique du bruit), estompé quand le grain
// devient plus petit qu'un pixel (pas de scintillement au loin). UV.x = part de grain (mers plus lisses).
// Alpha = 1 - lueur (lave uniquement, discrète).
render_mode diffuse_lambert, specular_disabled;

uniform float glow = 1.1;
// Fréquence du grain (par unité de rayon) et intensités (couleur, relief en unités de rayon).
uniform float grain_freq = 70.0;
uniform float grain_color = 0.22;
uniform float grain_bump = 0.003;

const mat3 ROT = mat3(vec3(0.00, 0.80, 0.60), vec3(-0.80, 0.36, -0.48), vec3(-0.60, -0.48, 0.64));

varying vec3 obj_pos;
varying float obj_scale;

// Hachage sans sin (la version fract(sin()) perd sa précision sur GPU : aplats).
float hash3(vec3 p) {
	p = fract(p * 0.1031);
	p += dot(p, p.zyx + 31.32);
	return fract((p.x + p.y) * p.z);
}

// Bruit de valeur 3D : x = valeur (0..1), yzw = gradient.
vec4 vnoise_d(vec3 p) {
	vec3 i = floor(p);
	vec3 f = fract(p);
	vec3 u = f * f * (3.0 - 2.0 * f);
	vec3 du = 6.0 * f * (1.0 - f);
	float a = hash3(i);
	float b = hash3(i + vec3(1.0, 0.0, 0.0));
	float c = hash3(i + vec3(0.0, 1.0, 0.0));
	float d = hash3(i + vec3(1.0, 1.0, 0.0));
	float e = hash3(i + vec3(0.0, 0.0, 1.0));
	float f1 = hash3(i + vec3(1.0, 0.0, 1.0));
	float g = hash3(i + vec3(0.0, 1.0, 1.0));
	float h = hash3(i + vec3(1.0, 1.0, 1.0));
	float k1 = b - a;
	float k2 = c - a;
	float k3 = e - a;
	float k4 = a - b - c + d;
	float k5 = a - c - e + g;
	float k6 = a - b - e + f1;
	float k7 = -a + b + c - d + e - f1 - g + h;
	float v = a + k1 * u.x + k2 * u.y + k3 * u.z + k4 * u.x * u.y + k5 * u.y * u.z + k6 * u.z * u.x
		+ k7 * u.x * u.y * u.z;
	vec3 grad = du * vec3(
		k1 + k4 * u.y + k6 * u.z + k7 * u.y * u.z,
		k2 + k5 * u.z + k4 * u.x + k7 * u.z * u.x,
		k3 + k6 * u.x + k5 * u.y + k7 * u.x * u.y);
	return vec4(v, grad);
}

void vertex() {
	obj_pos = VERTEX;
	obj_scale = length((MODELVIEW_MATRIX * vec4(1.0, 0.0, 0.0, 0.0)).xyz);
}

void fragment() {
	vec3 p = obj_pos * grain_freq;
	// Taille d'un pixel en cellules de grain : au-delà de ~0,5 le grain s'efface.
	float px = length(fwidth(p));
	float fade = (1.0 - smoothstep(0.35, 0.9, px)) * UV.x;
	float fine = 1.0 - smoothstep(0.35, 0.9, px * 2.3);
	vec4 n1 = vnoise_d(p);
	// 2e octave dans un repère tourné (moins d'alignements sur les axes du réseau).
	vec4 n2 = vnoise_d(ROT * p * 2.3 + 17.0);
	// Grain centré sur 0 et son gradient (par unité de rayon).
	float g = ((n1.x - 0.5) * 0.65 + (n2.x - 0.5) * 0.35 * fine) * fade;
	vec3 dg = (n1.yzw * 0.65 + transpose(ROT) * n2.yzw * (0.35 * 2.3) * fine) * (fade * grain_freq);

	vec3 col = COLOR.rgb * (1.0 + g * grain_color * 2.0);
	ALBEDO = col;
	ROUGHNESS = 1.0;
	METALLIC = 0.0;
	EMISSION = col * (1.0 - COLOR.a) * glow;

	// Relief du grain : gradient objet → vue (échelle uniforme), part tangente retirée de la normale.
	vec3 gv = mat3(VIEW_MATRIX) * (mat3(MODEL_MATRIX) * (dg * grain_bump)) / max(obj_scale, 1e-6);
	vec3 n = normalize(NORMAL);
	NORMAL = normalize(n - (gv - dot(gv, n) * n));
}
