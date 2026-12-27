// shader.cpp -- traduction des shaders de Godot en GLSL ES 3.0 (voir shader.h).
#include "gfx/shader.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <sstream>

static std::string s_err;
std::string Shaders::last_error () { return s_err; }

// ---------------------------------------------------------------- analyse du texte de Godot

static std::string strip_comments (const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size (); i++)
	{
		if (s[i] == '/' && i + 1 < s.size () && s[i + 1] == '/')
		{
			while (i < s.size () && s[i] != '\n') i++;
			o += '\n';
		}
		else if (s[i] == '/' && i + 1 < s.size () && s[i + 1] == '*')
		{
			i += 2;
			while (i + 1 < s.size () && !(s[i] == '*' && s[i + 1] == '/')) i++;
			i++;
		}
		else o += s[i];
	}
	return o;
}

static std::string trim (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r\n");
	if (a == std::string::npos) return "";
	size_t b = s.find_last_not_of (" \t\r\n");
	return s.substr (a, b - a + 1);
}

static std::vector<std::string> split_top (const std::string &s, char sep)
{
	std::vector<std::string> out;
	int depth = 0;
	std::string cur;
	for (char c : s)
	{
		if (c == '(' || c == '[') depth++;
		if (c == ')' || c == ']') depth--;
		if (c == sep && depth == 0)
		{
			out.push_back (trim (cur));
			cur.clear ();
		}
		else cur += c;
	}
	if (!trim (cur).empty ()) out.push_back (trim (cur));
	return out;
}

static bool is_ident (char c) { return isalnum ((unsigned char) c) || c == '_'; }

static bool has_word (const std::string &s, const std::string &w)
{
	size_t p = 0;
	while ((p = s.find (w, p)) != std::string::npos)
	{
		bool a = p == 0 || !is_ident (s[p - 1]);
		bool b = p + w.size () >= s.size () || !is_ident (s[p + w.size ()]);
		if (a && b) return true;
		p += w.size ();
	}
	return false;
}

struct Func
{
	std::string name, text, body;	// text : la fonction entière ; body : entre les accolades
};

struct Parsed
{
	std::string type;
	std::vector<std::string> modes;
	std::vector<UniformDecl> uniforms;
	std::vector<std::string> varyings;	// déclarations « [flat] type nom »
	std::vector<std::string> consts;	// déclarations globales (const, struct)
	std::vector<Func> funcs;
};

static UValue parse_default (const std::string &type, const std::string &expr)
{
	std::string e = trim (expr);
	if (e == "true") return UValue (true);
	if (e == "false") return UValue (false);
	std::vector<float> nums;
	const char *p = e.c_str ();
	while (*p)
	{
		if (isdigit ((unsigned char) *p) || ((*p == '-' || *p == '.') && (isdigit ((unsigned char) p[1]) || p[1] == '.')))
		{
			// (ne pas prendre le chiffre d'un nom comme « vec3 »)
			if (p > e.c_str () && is_ident (p[-1]) && !(p[-1] == 'e' || p[-1] == 'E'))
			{
				p++;
				continue;
			}
			char *end;
			nums.push_back (strtof (p, &end));
			p = end;
		}
		else p++;
	}
	int n = type == "vec2" ? 2 : type == "vec3" ? 3 : type == "vec4" ? 4 : 1;
	if (nums.empty ()) nums.push_back (0);
	while ((int) nums.size () < n) nums.push_back (nums.size () == 1 ? nums[0] : (n == 4 && nums.size () == 3 ? 1.0f : 0.0f));
	if (type == "int" || type == "uint") return UValue ((int) nums[0]);
	if (type == "bool") return UValue (nums[0] != 0);
	if (n == 2) return UValue (Vec2 (nums[0], nums[1]));
	if (n == 3) return UValue (Vec3 (nums[0], nums[1], nums[2]));
	if (n == 4) return UValue (Vec4 (nums[0], nums[1], nums[2], nums[3]));
	return UValue (nums[0]);
}

static bool parse (const std::string &src, Parsed &out)
{
	std::string s = strip_comments (src);
	size_t i = 0;
	while (i < s.size ())
	{
		while (i < s.size () && isspace ((unsigned char) s[i])) i++;
		if (i >= s.size ()) break;
		// une instruction ou une fonction
		size_t start = i;
		int depth = 0;
		bool func = false;
		size_t brace = std::string::npos;
		for (; i < s.size (); i++)
		{
			char c = s[i];
			if (c == '(') depth++;
			else if (c == ')') depth--;
			else if (c == '{' && depth == 0)
			{
				// une fonction (ou un struct) : jusqu'à l'accolade fermante
				func = true;
				brace = i;
				int bd = 0;
				for (; i < s.size (); i++)
				{
					if (s[i] == '{') bd++;
					else if (s[i] == '}' && --bd == 0) break;
				}
				i++;
				// « struct X { ... }; »
				size_t j = i;
				while (j < s.size () && isspace ((unsigned char) s[j])) j++;
				if (j < s.size () && s[j] == ';') i = j + 1;
				break;
			}
			else if (c == ';' && depth == 0)
			{
				i++;
				break;
			}
		}
		std::string stmt = trim (s.substr (start, i - start));
		if (func)
		{
			std::string head = trim (s.substr (start, brace - start));
			if (head.compare (0, 7, "struct ") == 0)
			{
				out.consts.push_back (stmt);
				continue;
			}
			Func f;
			size_t paren = head.find ('(');
			std::string pre = trim (head.substr (0, paren));
			size_t sp = pre.find_last_of (" \t");
			f.name = sp == std::string::npos ? pre : pre.substr (sp + 1);
			f.text = stmt;
			size_t b0 = stmt.find ('{'), b1 = stmt.rfind ('}');
			f.body = stmt.substr (b0 + 1, b1 - b0 - 1);
			out.funcs.push_back (f);
			continue;
		}
		if (!stmt.empty () && stmt.back () == ';') stmt.pop_back ();
		stmt = trim (stmt);
		if (stmt.compare (0, 11, "shader_type") == 0) out.type = trim (stmt.substr (11));
		else if (stmt.compare (0, 11, "render_mode") == 0)
		{
			for (auto &m : split_top (stmt.substr (11), ',')) out.modes.push_back (m);
		}
		else if (stmt.find ("uniform ") != std::string::npos && stmt.find ("uniform ") < 16)
		{
			std::string u = stmt.substr (stmt.find ("uniform ") + 8);
			UniformDecl d;
			std::string def;
			size_t eq = std::string::npos;
			{
				int dd = 0;
				for (size_t k = 0; k < u.size (); k++)
				{
					if (u[k] == '(') dd++;
					else if (u[k] == ')') dd--;
					else if (u[k] == '=' && dd == 0) { eq = k; break; }
				}
			}
			if (eq != std::string::npos)
			{
				def = u.substr (eq + 1);
				u = u.substr (0, eq);
			}
			std::string hints;
			size_t colon = u.find (':');
			if (colon != std::string::npos)
			{
				hints = u.substr (colon + 1);
				u = u.substr (0, colon);
			}
			std::istringstream is (trim (u));
			std::string a, b, c;
			is >> a >> b >> c;
			// (précision facultative : « uniform highp float x »)
			if (a == "highp" || a == "mediump" || a == "lowp") { a = b; b = c; }
			d.type = a;
			d.name = b;
			d.sampler = a.compare (0, 7, "sampler") == 0;
			for (auto &h : split_top (hints, ','))
			{
				if (h == "source_color") d.color = true;
				else if (h == "filter_nearest" || h == "filter_nearest_mipmap") { d.nearest = true; d.filter_linear = false; d.mipmap = h.find ("mipmap") != std::string::npos; }
				else if (h == "filter_linear") { d.filter_linear = true; d.mipmap = false; }
				else if (h == "filter_linear_mipmap" || h == "filter_linear_mipmap_anisotropic") { d.filter_linear = true; d.mipmap = true; }
				else if (h == "repeat_disable") d.repeat = false;
				else if (h == "repeat_enable") d.repeat = true;
				else if (h == "hint_default_black") d.def_tex = 1;
			}
			if (!d.sampler) d.def = def.empty () ? parse_default (d.type, "0") : parse_default (d.type, def);
			out.uniforms.push_back (d);
		}
		else if (stmt.compare (0, 8, "varying ") == 0) out.varyings.push_back (trim (stmt.substr (8)));
		else if (!stmt.empty ()) out.consts.push_back (stmt + ";");
	}
	return true;
}

// ---------------------------------------------------------------- génération

static const char *VS_HEAD = R"(#version 300 es
precision highp float;
precision highp int;
layout(location = 0) in vec3 nc_a_pos;
layout(location = 1) in vec3 nc_a_normal;
layout(location = 2) in vec2 nc_a_uv;
layout(location = 3) in vec4 nc_a_color;
uniform mat4 MODEL_MATRIX;
uniform mat4 VIEW_MATRIX;
uniform mat4 INV_VIEW_MATRIX;
uniform mat4 PROJECTION_MATRIX;
uniform mat3 nc_normal_matrix;
uniform float TIME;
uniform vec2 VIEWPORT_SIZE;
uniform vec3 CAMERA_POSITION_WORLD;
uniform vec4 nc_color_mul;
out vec3 nc_v_vertex;
out vec3 nc_v_normal;
out vec2 nc_v_uv;
out vec4 nc_v_color;
)";

static const char *FS_HEAD = R"(#version 300 es
precision highp float;
precision highp int;
uniform mat4 MODEL_MATRIX;
uniform mat4 VIEW_MATRIX;
uniform mat4 INV_VIEW_MATRIX;
uniform mat4 PROJECTION_MATRIX;
uniform float TIME;
uniform vec2 VIEWPORT_SIZE;
uniform vec3 CAMERA_POSITION_WORLD;
uniform float nc_alpha_mul;
in vec3 nc_v_vertex;
in vec3 nc_v_normal;
in vec2 nc_v_uv;
in vec4 nc_v_color;
out vec4 nc_frag;
)";

// l'éclairage commun (espace vue), comme le rendu Forward+ de Godot en plus simple
static const char *FS_LIGHT = R"(
uniform vec3 nc_sun_dir;
uniform vec3 nc_sun_color;
uniform vec3 nc_fill_dir;
uniform vec3 nc_fill_color;
uniform vec3 nc_ambient;
uniform mat4 nc_shadow_mat;
uniform highp sampler2DShadow nc_shadow_map;
uniform float nc_shadow_on;
uniform int nc_omni_count;
uniform vec4 nc_omni_pos[8];
uniform vec4 nc_omni_color[8];
float nc_shadow (vec3 vpos, vec3 n)
{
	if (nc_shadow_on < 0.5) return 1.0;
	vec4 sp = nc_shadow_mat * vec4 (vpos + n * 0.04, 1.0);
	vec3 p = sp.xyz / sp.w * 0.5 + 0.5;
	if (p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0 || p.z > 1.0) return 1.0;
	float texel = 1.0 / float (textureSize (nc_shadow_map, 0).x);
	float s = 0.0;
	for (int y = -1; y <= 1; y++)
		for (int x = -1; x <= 1; x++)
			s += texture (nc_shadow_map, vec3 (p.xy + vec2 (float (x), float (y)) * texel * 1.25, p.z - 0.0015));
	return s / 9.0;
}
void nc_one_light (vec3 L, vec3 lc, vec3 N, vec3 V, vec3 albedo, float rough, float metal, vec3 f0, float rim, float rim_tint, bool spec_on, inout vec3 diff, inout vec3 spec)
{
	float NdL = max (dot (N, L), 0.0);
	float NdV = max (dot (N, V), 1e-4);
	diff += lc * NdL;
	if (rim > 0.0)
	{
		float rim_light = pow (max (1e-4, 1.0 - NdV), max (0.0, (1.0 - rough) * 16.0));
		diff += rim_light * rim * mix (vec3 (1.0), albedo, rim_tint) * lc;
	}
	if (spec_on && NdL > 0.0)
	{
		vec3 H = normalize (L + V);
		float NdH = max (dot (N, H), 0.0);
		float a = max (rough * rough, 0.002);
		float a2 = a * a;
		float d = NdH * NdH * (a2 - 1.0) + 1.0;
		float D = a2 / (3.14159265 * d * d);
		float k = a * 0.5;
		float Vis = 0.25 / ((NdL * (1.0 - k) + k) * (NdV * (1.0 - k) + k));
		vec3 F = f0 + (1.0 - f0) * pow (1.0 - max (dot (V, H), 0.0), 5.0);
		spec += lc * (D * Vis * NdL * 3.14159265) * F;
	}
}
)";

static std::string gen_uniform_decl (const UniformDecl &u)
{
	return "uniform " + std::string (u.sampler ? "highp " : "") + u.type + " " + u.name + ";\n";
}

static std::string translate_body (std::string b)
{
	// les fonctions de Godot sans équivalent direct
	return b;
}

// fonctions utilisées par un texte (au fil des appels)
static void used_funcs (const Parsed &p, const std::string &text, std::set<std::string> &out)
{
	for (auto &f : p.funcs)
	{
		if (f.name == "vertex" || f.name == "fragment" || f.name == "light" || f.name == "sky") continue;
		if (out.count (f.name)) continue;
		if (has_word (text, f.name))
		{
			out.insert (f.name);
			used_funcs (p, f.text, out);
		}
	}
}

static std::string funcs_for (const Parsed &p, const std::string &body)
{
	std::set<std::string> need;
	used_funcs (p, body, need);
	std::string o;
	for (auto &f : p.funcs)
		if (need.count (f.name)) o += translate_body (f.text) + "\n";
	return o;
}

static const Func *find_func (const Parsed &p, const char *n)
{
	for (auto &f : p.funcs)
		if (f.name == n) return &f;
	return nullptr;
}

static GLuint compile_stage (GLenum type, const std::string &src, const std::string &name)
{
	GLuint sh = glCreateShader (type);
	const char *c = src.c_str ();
	glShaderSource (sh, 1, &c, nullptr);
	glCompileShader (sh);
	GLint ok = 0;
	glGetShaderiv (sh, GL_COMPILE_STATUS, &ok);
	if (!ok)
	{
		char log[4096];
		glGetShaderInfoLog (sh, sizeof log, nullptr, log);
		s_err = name + " : " + log;
		fprintf (stderr, "shader %s (%s) :\n%s\n", name.c_str (), type == GL_VERTEX_SHADER ? "sommets" : "fragments", log);
		// le source numéroté, pour retrouver la ligne
		int line = 1;
		std::istringstream is (src);
		std::string l;
		while (std::getline (is, l)) fprintf (stderr, "%4d  %s\n", line++, l.c_str ());
		glDeleteShader (sh);
		return 0;
	}
	return sh;
}

static GLuint link (const std::string &vs, const std::string &fs, const std::string &name)
{
	GLuint v = compile_stage (GL_VERTEX_SHADER, vs, name);
	GLuint f = compile_stage (GL_FRAGMENT_SHADER, fs, name);
	if (!v || !f) return 0;
	GLuint p = glCreateProgram ();
	glAttachShader (p, v);
	glAttachShader (p, f);
	glLinkProgram (p);
	glDeleteShader (v);
	glDeleteShader (f);
	GLint ok = 0;
	glGetProgramiv (p, GL_LINK_STATUS, &ok);
	if (!ok)
	{
		char log[4096];
		glGetProgramInfoLog (p, sizeof log, nullptr, log);
		s_err = name + " : " + log;
		fprintf (stderr, "shader %s (édition) : %s\n", name.c_str (), log);
		glDeleteProgram (p);
		return 0;
	}
	return p;
}

static ShaderRef build_spatial (const Parsed &p, const std::string &name)
{
	auto sh = std::make_shared<GdShader> ();
	sh->name = name;
	sh->uniforms = p.uniforms;
	for (auto &m : p.modes)
	{
		if (m == "unshaded") sh->unshaded = true;
		else if (m == "shadows_disabled") sh->shadows_disabled = true;
		else if (m == "specular_disabled") sh->specular_disabled = true;
		else if (m == "depth_test_disabled") sh->depth_test_disabled = true;
		else if (m == "blend_add") sh->blend = GdShader::ADD;
		else if (m == "blend_sub") sh->blend = GdShader::SUB;
		else if (m == "blend_mul") sh->blend = GdShader::MUL;
		else if (m == "blend_premul_alpha") sh->blend = GdShader::PREMUL;
		else if (m == "cull_disabled") sh->cull = GdShader::NONE;
		else if (m == "cull_front") sh->cull = GdShader::FRONT;
		else if (m == "cull_back") sh->cull = GdShader::BACK;
		else if (m == "depth_draw_never") sh->depth = GdShader::NEVER;
		else if (m == "depth_draw_always") sh->depth = GdShader::ALWAYS;
	}
	const Func *vf = find_func (p, "vertex"), *ff = find_func (p, "fragment");
	std::string vbody = vf ? vf->body : "", fbody = ff ? ff->body : "";
	sh->writes_alpha = has_word (fbody, "ALPHA");
	sh->uses_discard = has_word (fbody, "discard");
	std::string decls;
	for (auto &u : p.uniforms) decls += gen_uniform_decl (u);
	std::string consts;
	for (auto &c : p.consts) consts += c + "\n";
	// ---- sommets
	std::string vs = VS_HEAD + decls + consts;
	for (auto &v : p.varyings) vs += "out " + v + ";\n";
	vs += funcs_for (p, vbody);
	vs += R"(
void main ()
{
	vec3 VERTEX = nc_a_pos;
	vec3 NORMAL = nc_a_normal;
	vec2 UV = nc_a_uv;
	vec2 UV2 = nc_a_uv;
	vec4 COLOR = nc_a_color * nc_color_mul;
	mat4 MODELVIEW_MATRIX = VIEW_MATRIX * MODEL_MATRIX;
	vec3 NODE_POSITION_WORLD = MODEL_MATRIX[3].xyz;
	vec4 INSTANCE_CUSTOM = vec4 (0.0);
	{
)" + vbody + R"(
	}
	vec4 nc_vv = MODELVIEW_MATRIX * vec4 (VERTEX, 1.0);
	nc_v_vertex = nc_vv.xyz;
	nc_v_normal = nc_normal_matrix * NORMAL;
	nc_v_uv = UV;
	nc_v_color = COLOR;
	gl_Position = PROJECTION_MATRIX * nc_vv;
}
)";
	// ---- fragments
	std::string fs_common = FS_HEAD + decls + consts;
	for (auto &v : p.varyings) fs_common += "in " + v + ";\n";
	fs_common += funcs_for (p, fbody);
	std::string fs_main_head = R"(
void main ()
{
	vec3 VERTEX = nc_v_vertex;
	vec3 VIEW = normalize (-nc_v_vertex);
	vec3 NORMAL = normalize (nc_v_normal) * (gl_FrontFacing ? 1.0 : -1.0);
	vec2 UV = nc_v_uv;
	vec2 UV2 = nc_v_uv;
	vec4 COLOR = nc_v_color;
	bool FRONT_FACING = gl_FrontFacing;
	vec4 FRAGCOORD = gl_FragCoord;
	vec2 SCREEN_UV = gl_FragCoord.xy / VIEWPORT_SIZE;
	vec3 NODE_POSITION_WORLD = MODEL_MATRIX[3].xyz;
	mat4 MODELVIEW_MATRIX = VIEW_MATRIX * MODEL_MATRIX;
	vec3 ALBEDO = vec3 (1.0);
	float ALPHA = 1.0;
	float ROUGHNESS = 1.0;
	float METALLIC = 0.0;
	float SPECULAR = 0.5;
	vec3 EMISSION = vec3 (0.0);
	float RIM = 0.0;
	float RIM_TINT = 0.5;
	float AO = 1.0;
	float ALPHA_SCISSOR_THRESHOLD = -1.0;
	vec3 BACKLIGHT = vec3 (0.0);
	{
)" + fbody + R"(
	}
)";
	std::string fs = fs_common + FS_LIGHT + fs_main_head;
	if (sh->unshaded) fs += "	vec3 nc_col = ALBEDO;\n";
	else
	{
		fs += R"(
	vec3 N = normalize (NORMAL);
	vec3 V = VIEW;
	vec3 f0 = mix (vec3 (0.16 * SPECULAR * SPECULAR), ALBEDO, METALLIC);
	vec3 nc_diff = vec3 (0.0), nc_spec = vec3 (0.0);
	float nc_sh = nc_shadow (nc_v_vertex, N);
)";
		std::string spec_on = sh->specular_disabled ? "false" : "true";
		fs += "	nc_one_light (nc_sun_dir, nc_sun_color * nc_sh, N, V, ALBEDO, ROUGHNESS, METALLIC, f0, RIM, RIM_TINT, " + spec_on + ", nc_diff, nc_spec);\n";
		fs += "	nc_one_light (nc_fill_dir, nc_fill_color, N, V, ALBEDO, ROUGHNESS, METALLIC, f0, RIM, RIM_TINT, " + spec_on + ", nc_diff, nc_spec);\n";
		fs += R"(
	for (int i = 0; i < 8; i++)
	{
		if (i >= nc_omni_count) break;
		vec3 d = nc_omni_pos[i].xyz - nc_v_vertex;
		float dist = length (d);
		float range = nc_omni_pos[i].w;
		if (dist >= range) continue;
		float att = pow (max (1.0 - pow (dist / range, 4.0), 0.0), 2.0) / max (dist, 0.0001);	// omni_attenuation 1 de Godot : 1/d
		nc_one_light (d / max (dist, 1e-4), nc_omni_color[i].rgb * att, N, V, ALBEDO, ROUGHNESS, METALLIC, f0, RIM, RIM_TINT, )" + spec_on + R"(, nc_diff, nc_spec);
	}
	vec3 nc_amb = nc_ambient * AO;
	vec3 nc_col = ALBEDO * (1.0 - METALLIC) * (nc_diff + nc_amb) + nc_spec + nc_amb * f0 * 0.35 + EMISSION;
)";
	}
	fs += "	if (ALPHA_SCISSOR_THRESHOLD >= 0.0 && ALPHA < ALPHA_SCISSOR_THRESHOLD) discard;\n";
	fs += "	nc_frag = vec4 (nc_col, clamp (ALPHA * nc_alpha_mul, 0.0, 1.0));\n}\n";
	// ---- passe de profondeur (ombres) : le même corps (discard compris), sans éclairage
	std::string dfs = fs_common + fs_main_head + "	if (ALPHA_SCISSOR_THRESHOLD >= 0.0 && ALPHA < ALPHA_SCISSOR_THRESHOLD) discard;\n	nc_frag = vec4 (1.0);\n}\n";
	sh->prog = link (vs, fs, name);
	sh->depth_prog = sh->prog ? link (vs, dfs, name + " (ombre)") : 0;
	sh->ok = sh->prog != 0;
	return sh;
}

static ShaderRef build_sky (const Parsed &p, const std::string &name)
{
	auto sh = std::make_shared<GdShader> ();
	sh->name = name;
	sh->sky = true;
	sh->uniforms = p.uniforms;
	sh->depth_test_disabled = true;
	const Func *sf = find_func (p, "sky");
	std::string body = sf ? sf->body : "";
	std::string decls;
	for (auto &u : p.uniforms) decls += gen_uniform_decl (u);
	std::string consts;
	for (auto &c : p.consts) consts += c + "\n";
	std::string vs = R"(#version 300 es
precision highp float;
layout(location = 0) in vec3 nc_a_pos;
out vec2 nc_ndc;
void main () { nc_ndc = nc_a_pos.xy; gl_Position = vec4 (nc_a_pos.xy, 0.9999, 1.0); }
)";
	std::string fs = std::string (R"(#version 300 es
precision highp float;
uniform mat4 nc_inv_viewproj;
uniform vec3 CAMERA_POSITION_WORLD;
uniform float TIME;
uniform vec2 VIEWPORT_SIZE;
in vec2 nc_ndc;
out vec4 nc_frag;
)") + decls + consts + funcs_for (p, body) + R"(
void main ()
{
	vec4 nc_p = nc_inv_viewproj * vec4 (nc_ndc, 1.0, 1.0);
	vec3 EYEDIR = normalize (nc_p.xyz / nc_p.w - CAMERA_POSITION_WORLD);
	vec3 COLOR = vec3 (0.0);
	float ALPHA = 1.0;
	vec2 SCREEN_UV = gl_FragCoord.xy / VIEWPORT_SIZE;
	{
)" + body + R"(
	}
	nc_frag = vec4 (COLOR, 1.0);
}
)";
	sh->prog = link (vs, fs, name);
	sh->ok = sh->prog != 0;
	return sh;
}

static std::map<std::string, ShaderRef> s_by_path, s_by_code;

ShaderRef Shaders::compile (const std::string &code, const std::string &name)
{
	auto it = s_by_code.find (code);
	if (it != s_by_code.end ()) return it->second;
	Parsed p;
	parse (code, p);
	ShaderRef sh = p.type == "sky" ? build_sky (p, name) : build_spatial (p, name);
	s_by_code[code] = sh;
	return sh;
}

ShaderRef Shaders::load (const std::string &path)
{
	auto it = s_by_path.find (path);
	if (it != s_by_path.end ()) return it->second;
	FILE *f = fopen (path.c_str (), "rb");
	std::string code;
	if (f)
	{
		char b[8192];
		size_t n;
		while ((n = fread (b, 1, sizeof b, f)) > 0) code.append (b, n);
		fclose (f);
	}
	else fprintf (stderr, "shader introuvable : %s\n", path.c_str ());
	std::string name = path.substr (path.find_last_of ('/') + 1);
	ShaderRef sh = compile (code, name);
	s_by_path[path] = sh;
	return sh;
}

GLint GdShader::uloc (const std::string &n, bool depth_pass)
{
	auto &m = depth_pass ? depth_loc : loc;
	auto it = m.find (n);
	if (it != m.end ()) return it->second;
	GLint l = glGetUniformLocation (depth_pass ? depth_prog : prog, n.c_str ());
	m[n] = l;
	return l;
}

const UniformDecl *GdShader::decl (const std::string &n) const
{
	for (auto &u : uniforms)
		if (u.name == n) return &u;
	return nullptr;
}

// ---------------------------------------------------------------- matériaux

void Material::set_color (const std::string &n, Color c, bool with_alpha)
{
	if (with_alpha) params[n] = UValue (Vec4 (c.r, c.g, c.b, c.a));
	else params[n] = UValue (Vec3 (c.r, c.g, c.b));
}

float Material::getf (const std::string &n, float def) const
{
	auto it = params.find (n);
	if (it != params.end () && it->second.t == UValue::F) return it->second.f[0];
	if (shader)
		if (auto d = shader->decl (n))
			if (d->def.t == UValue::F) return d->def.f[0];
	return def;
}

static std::string ftos (float v)
{
	char b[32];
	snprintf (b, sizeof b, "%.6f", v);
	return b;
}

// StandardMaterial3D : un gdshader généré selon les options, les valeurs en paramètres
MatRef StdMat::make () const
{
	std::string modes;
	auto mode = [&] (const char *m) { modes += modes.empty () ? m : std::string (", ") + m; };
	if (unshaded) mode ("unshaded");
	if (cull_disabled) mode ("cull_disabled");
	if (no_depth_test) mode ("depth_test_disabled");
	if (transparent) mode ("depth_draw_opaque");
	std::string code = "shader_type spatial;\n";
	if (!modes.empty ()) code += "render_mode " + modes + ";\n";
	code += "uniform vec4 albedo : source_color = vec4(1.0);\n";
	if (albedo_tex) code += "uniform sampler2D albedo_tex : source_color, filter_linear_mipmap, repeat_enable;\n";
	code += "uniform float roughness = 1.0;\nuniform float metallic = 0.0;\nuniform float specular = 0.5;\n";
	code += "uniform vec3 emission : source_color = vec3(0.0);\nuniform float emission_energy = 1.0;\n";
	code += "uniform float rim = 0.0;\nuniform float rim_tint = 0.5;\nuniform vec2 uv1_scale = vec2(1.0);\nuniform vec2 uv1_offset = vec2(0.0);\n";
	code += "void vertex() {\n\tUV = UV * uv1_scale + uv1_offset;\n";
	if (billboard) code += "\tMODELVIEW_MATRIX = VIEW_MATRIX * mat4(INV_VIEW_MATRIX[0], INV_VIEW_MATRIX[1], INV_VIEW_MATRIX[2], MODEL_MATRIX[3]);\n";
	code += "}\nvoid fragment() {\n\tvec4 a = albedo;\n";
	if (albedo_tex) code += "\ta *= texture(albedo_tex, UV);\n";
	if (vertex_color) code += vertex_color_srgb ? "\ta *= vec4(pow(COLOR.rgb, vec3(2.2)), COLOR.a);\n" : "\ta *= COLOR;\n";
	code += "\tALBEDO = a.rgb;\n";
	if (transparent) code += "\tALPHA = a.a;\n";
	if (alpha_scissor) code += "\tALPHA = a.a;\n\tALPHA_SCISSOR_THRESHOLD = " + ftos (alpha_scissor_threshold) + ";\n";
	code += "\tROUGHNESS = roughness;\n\tMETALLIC = metallic;\n\tSPECULAR = specular;\n";
	if (emission_on) code += "\tEMISSION = emission * emission_energy;\n";
	if (rim_on) code += "\tRIM = rim;\n\tRIM_TINT = rim_tint;\n";
	code += "}\n";
	auto m = std::make_shared<Material> ();
	// (alpha_scissor sans transparence : pas de mélange, mais ALPHA écrit ; le rendu le traite comme opaque)
	m->shader = Shaders::compile (code, "StandardMaterial3D");
	if (alpha_scissor && !transparent) m->shader->writes_alpha = false;
	m->set_color ("albedo", albedo, true);
	if (albedo_tex) m->set ("albedo_tex", albedo_tex);
	m->set ("roughness", roughness);
	m->set ("metallic", metallic);
	m->set ("specular", specular);
	m->set_color ("emission", emission, false);
	m->set ("emission_energy", emission_energy);
	m->set ("rim", rim_on ? rim : 0.0f);
	m->set ("rim_tint", rim_tint);
	m->set ("uv1_scale", uv_scale);
	m->set ("uv1_offset", uv_offset);
	m->std_src = std::make_shared<StdMat> (*this);
	return m;
}

MatRef std_material (const StdMat &m) { return m.make (); }
