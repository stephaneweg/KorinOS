// models.cpp -- voir models.h.
#include "gfx/models.h"
#include <cstdio>
#include <cstring>
#include <map>
#include "core/common.h"

namespace Models3D {

static std::string dir_of (const std::string &p)
{
	size_t s = p.find_last_of ('/');
	return s == std::string::npos ? "." : p.substr (0, s);
}

NodeRef clone (const NodeRef &n)
{
	auto c = std::make_shared<Node3D> ();
	c->name = n->name;
	c->position = n->position;
	c->rotation = n->rotation;
	c->scale = n->scale;
	c->use_basis = n->use_basis;
	c->basis = n->basis;
	c->visible = n->visible;
	c->mesh = n->mesh;
	c->material_override = n->material_override;
	c->material_overlay = n->material_overlay;
	c->meta = n->meta;
	c->surface_override = n->surface_override;
	c->cast_shadow = n->cast_shadow;
	c->transparency = n->transparency;
	c->layer = n->layer;
	c->light = n->light;
	c->light_color = n->light_color;
	c->light_energy = n->light_energy;
	c->omni_range = n->omni_range;
	c->meta_spin_axis = n->meta_spin_axis;
	c->meta_spin = n->meta_spin;
	c->meta_bob = n->meta_bob;
	c->spin_axis = n->spin_axis;
	c->spin_speed = n->spin_speed;
	c->bob = n->bob;
	if (n->label) c->label = std::make_unique<Label3D> (*n->label);
	for (auto &ch : n->children) c->add_child (clone (ch));
	return c;
}

// ---------------------------------------------------------------- glTF

struct GltfData
{
	Var doc;
	std::vector<std::string> buffers;
	std::string dir;
	std::vector<MatRef> mats;
	std::vector<MeshRef> meshes;
};

static const unsigned char *accessor (GltfData &g, int idx, int &count, int &comps, int &ctype, int &stride)
{
	const Var &a = g.doc ("accessors").at (idx);
	const Var &bv = g.doc ("bufferViews").at (a ("bufferView").ii ());
	const std::string &buf = g.buffers[bv ("buffer").ii ()];
	count = a ("count").ii ();
	ctype = a ("componentType").ii ();
	std::string t = a ("type").s ();
	comps = t == "SCALAR" ? 1 : t == "VEC2" ? 2 : t == "VEC3" ? 3 : t == "VEC4" ? 4 : t == "MAT4" ? 16 : 1;
	int csize = ctype == 5126 || ctype == 5125 ? 4 : ctype == 5123 || ctype == 5122 ? 2 : 1;
	stride = bv.get ("byteStride", comps * csize).ii ();
	size_t off = (size_t) bv.get ("byteOffset", 0).i () + (size_t) a.get ("byteOffset", 0).i ();
	if (off >= buf.size ()) return nullptr;
	return (const unsigned char *) buf.data () + off;
}

static float read_comp (const unsigned char *p, int ctype, bool normalized)
{
	switch (ctype)
	{
	case 5126: { float f; memcpy (&f, p, 4); return f; }
	case 5121: return normalized ? *p / 255.f : *p;
	case 5123: { unsigned short s; memcpy (&s, p, 2); return normalized ? s / 65535.f : s; }
	case 5125: { unsigned v; memcpy (&v, p, 4); return (float) v; }
	case 5120: return normalized ? std::max (-1.f, *(const signed char *) p / 127.f) : *(const signed char *) p;
	case 5122: { short s; memcpy (&s, p, 2); return normalized ? std::max (-1.f, s / 32767.f) : s; }
	}
	return 0;
}

static MatRef gltf_material (GltfData &g, int idx)
{
	StdMat sm;
	if (idx < 0) return sm.make ();
	const Var &m = g.doc ("materials").at (idx);
	const Var &pbr = m ("pbrMetallicRoughness");
	if (pbr.has ("baseColorFactor"))
	{
		const Var &c = pbr ("baseColorFactor");
		// (glTF : facteurs linéaires ; Godot les convertit en sRGB pour Color)
		sm.albedo = Color (linear_to_srgb (c.at (0).f ()), linear_to_srgb (c.at (1).f ()), linear_to_srgb (c.at (2).f ()), c.at (3).f ());
	}
	sm.metallic = pbr.get ("metallicFactor", 1.0).f ();
	sm.roughness = pbr.get ("roughnessFactor", 1.0).f ();
	if (pbr.has ("baseColorTexture"))
	{
		int ti = pbr ("baseColorTexture") ("index").ii ();
		int src = g.doc ("textures").at (ti) ("source").ii ();
		std::string uri = g.doc ("images").at (src) ("uri").s ();
		sm.albedo_tex = Tex::load (g.dir + "/" + uri, true, true);
	}
	if (m.has ("emissiveFactor"))
	{
		const Var &e = m ("emissiveFactor");
		if (e.at (0).f () + e.at (1).f () + e.at (2).f () > 0)
		{
			sm.emission_on = true;
			sm.emission = Color (linear_to_srgb (e.at (0).f ()), linear_to_srgb (e.at (1).f ()), linear_to_srgb (e.at (2).f ()));
		}
	}
	std::string mode = m.get ("alphaMode", "OPAQUE").s ();
	if (mode == "BLEND") sm.transparent = true;
	else if (mode == "MASK")
	{
		sm.alpha_scissor = true;
		sm.alpha_scissor_threshold = m.get ("alphaCutoff", 0.5).f ();
	}
	if (m.get ("doubleSided", false).b ()) sm.cull_disabled = true;
	return sm.make ();
}

static MeshRef gltf_mesh (GltfData &g, int idx)
{
	const Var &mesh = g.doc ("meshes").at (idx);
	MeshBuilder b;
	for (auto &prim : mesh ("primitives").arr ())
	{
		int mi = prim.get ("material", -1).ii ();
		b.begin (mi >= 0 && mi < (int) g.mats.size () ? g.mats[mi] : gltf_material (g, -1));
		const Var &attr = prim ("attributes");
		int n, comps, ctype, stride;
		const unsigned char *pp = accessor (g, attr ("POSITION").ii (), n, comps, ctype, stride);
		if (!pp) continue;
		uint32_t base = (uint32_t) b.v.size ();
		for (int i = 0; i < n; i++)
		{
			Vertex v;
			const unsigned char *q = pp + (size_t) i * stride;
			v.p = Vec3 (read_comp (q, ctype, false), read_comp (q + 4, ctype, false), read_comp (q + 8, ctype, false));
			b.v.push_back (v);
		}
		auto fill = [&] (const char *name, int ncomp, auto setter) {
			if (!attr.has (name)) return;
			int cn, cc, ct, cs;
			bool norm = true;
			const unsigned char *p = accessor (g, attr (name).ii (), cn, cc, ct, cs);
			if (!p) return;
			int csize = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
			for (int i = 0; i < cn && i < n; i++)
			{
				float f[4] = { 0, 0, 0, 1 };
				for (int k = 0; k < std::min (cc, ncomp); k++) f[k] = read_comp (p + (size_t) i * cs + k * csize, ct, norm);
				setter (b.v[base + i], f);
			}
		};
		fill ("NORMAL", 3, [] (Vertex &v, float *f) { v.n = Vec3 (f[0], f[1], f[2]); });
		fill ("TEXCOORD_0", 2, [] (Vertex &v, float *f) { v.uv = Vec2 (f[0], f[1]); });
		fill ("COLOR_0", 4, [] (Vertex &v, float *f) { v.c = Vec4 (f[0], f[1], f[2], f[3]); });
		if (prim.has ("indices"))
		{
			int in, ic, it, is;
			const unsigned char *ip = accessor (g, prim ("indices").ii (), in, ic, it, is);
			for (int i = 0; ip && i + 2 < in; i += 3)
			{
				uint32_t a = (uint32_t) read_comp (ip + (size_t) i * is, it, false);
				uint32_t c1 = (uint32_t) read_comp (ip + (size_t) (i + 1) * is, it, false);
				uint32_t c2 = (uint32_t) read_comp (ip + (size_t) (i + 2) * is, it, false);
				b.tri (base + a, base + c2, base + c1);	// (sens de Godot)
			}
		}
		else
			for (int i = 0; i + 2 < n; i += 3) b.tri (base + i, base + i + 2, base + i + 1);
	}
	return b.build ();
}

static NodeRef gltf_node (GltfData &g, int idx)
{
	const Var &nd = g.doc ("nodes").at (idx);
	auto n = Node3D::make (nd.get ("name", "").s ());
	if (nd.has ("matrix"))
	{
		const Var &m = nd ("matrix");
		Transform t (Basis (Vec3 (m.at (0).f (), m.at (1).f (), m.at (2).f ()), Vec3 (m.at (4).f (), m.at (5).f (), m.at (6).f ()), Vec3 (m.at (8).f (), m.at (9).f (), m.at (10).f ())),
			Vec3 (m.at (12).f (), m.at (13).f (), m.at (14).f ()));
		n->set_transform (t);
	}
	else
	{
		Vec3 tr, sc (1, 1, 1);
		Quat q;
		if (nd.has ("translation")) tr = Vec3 (nd ("translation").at (0).f (), nd ("translation").at (1).f (), nd ("translation").at (2).f ());
		if (nd.has ("scale")) sc = Vec3 (nd ("scale").at (0).f (), nd ("scale").at (1).f (), nd ("scale").at (2).f ());
		if (nd.has ("rotation")) q = Quat (nd ("rotation").at (0).f (), nd ("rotation").at (1).f (), nd ("rotation").at (2).f (), nd ("rotation").at (3).f ());
		n->set_transform (Transform (Basis (q).scaled_local (sc), tr));
	}
	if (nd.has ("mesh"))
	{
		int mi = nd ("mesh").ii ();
		if (mi < (int) g.meshes.size ()) n->mesh = g.meshes[mi];
	}
	for (auto &c : nd ("children").arr ()) n->add_child (gltf_node (g, c.ii ()));
	return n;
}

static std::map<std::string, NodeRef> s_gltf;

NodeRef gltf (const std::string &path)
{
	auto it = s_gltf.find (path);
	if (it != s_gltf.end ()) return clone (it->second);
	GltfData g;
	g.dir = dir_of (path);
	bool ok;
	g.doc = json_parse (read_text (path, &ok));
	auto root = Node3D::make (path.substr (path.find_last_of ('/') + 1));
	if (!ok || !g.doc.is_dict ())
	{
		fprintf (stderr, "modèle introuvable : %s\n", path.c_str ());
		s_gltf[path] = root;
		return clone (root);
	}
	for (auto &b : g.doc ("buffers").arr ())
	{
		std::string uri = b ("uri").s ();
		g.buffers.push_back (read_text (g.dir + "/" + uri));
	}
	for (int i = 0; i < g.doc ("materials").size (); i++) g.mats.push_back (gltf_material (g, i));
	for (int i = 0; i < g.doc ("meshes").size (); i++) g.meshes.push_back (gltf_mesh (g, i));
	int scene = g.doc.get ("scene", 0).ii ();
	for (auto &n : g.doc ("scenes").at (scene) ("nodes").arr ()) root->add_child (gltf_node (g, n.ii ()));
	s_gltf[path] = root;
	return clone (root);
}

// ---------------------------------------------------------------- OBJ

static std::map<std::string, MeshRef> s_obj;

MeshRef obj (const std::string &path)
{
	auto it = s_obj.find (path);
	if (it != s_obj.end ()) return it->second;
	std::string dir = dir_of (path);
	std::map<std::string, MatRef> mats;
	std::vector<Vec3> P, N;
	std::vector<Vec2> T;
	MeshBuilder b;
	std::map<std::string, std::vector<std::vector<int>>> faces_by_mat;	// (rangées par matériau : une surface chacun)
	std::vector<std::string> order;
	std::string cur = "";
	auto load_mtl = [&] (const std::string &file) {
		std::string text = read_text (dir + "/" + file);
		std::string name;
		StdMat sm;
		auto flush = [&] () {
			if (!name.empty ()) mats[name] = sm.make ();
		};
		for (auto &raw : split (text, "\n"))
		{
			std::string l = strip (raw);
			if (starts_with (l, "newmtl "))
			{
				flush ();
				name = strip (l.substr (7));
				sm = StdMat ();
				sm.roughness = 1.0f;
			}
			else if (starts_with (l, "Kd "))
			{
				float r = 1, gg = 1, bb = 1;
				sscanf (l.c_str () + 3, "%f %f %f", &r, &gg, &bb);
				sm.albedo = Color (r, gg, bb, sm.albedo.a);
			}
			else if (starts_with (l, "d "))
			{
				float d = 1;
				sscanf (l.c_str () + 2, "%f", &d);
				sm.albedo.a = d;
				if (d < 0.999f) sm.transparent = true;
			}
			else if (starts_with (l, "Ke "))
			{
				float r = 0, gg = 0, bb = 0;
				sscanf (l.c_str () + 3, "%f %f %f", &r, &gg, &bb);
				if (r + gg + bb > 0)
				{
					sm.emission_on = true;
					sm.emission = Color (r, gg, bb);
				}
			}
		}
		flush ();
	};
	std::string text = read_text (path);
	for (auto &raw : split (text, "\n"))
	{
		std::string l = strip (raw);
		if (l.size () < 2) continue;
		if (l[0] == 'v' && l[1] == ' ')
		{
			Vec3 v;
			sscanf (l.c_str () + 2, "%f %f %f", &v.x, &v.y, &v.z);
			P.push_back (v);
		}
		else if (l[0] == 'v' && l[1] == 'n')
		{
			Vec3 v;
			sscanf (l.c_str () + 3, "%f %f %f", &v.x, &v.y, &v.z);
			N.push_back (v);
		}
		else if (l[0] == 'v' && l[1] == 't')
		{
			Vec2 v;
			sscanf (l.c_str () + 3, "%f %f", &v.x, &v.y);
			T.push_back (Vec2 (v.x, 1 - v.y));
		}
		else if (starts_with (l, "mtllib ")) load_mtl (strip (l.substr (7)));
		else if (starts_with (l, "usemtl "))
		{
			cur = strip (l.substr (7));
			if (!faces_by_mat.count (cur)) order.push_back (cur);
			faces_by_mat[cur];
		}
		else if (l[0] == 'f' && l[1] == ' ')
		{
			std::vector<int> f;	// triplets p, t, n
			for (auto &tok : split (strip (l.substr (2)), " "))
			{
				if (tok.empty ()) continue;
				int p = 0, t = 0, n = 0;
				auto parts = split (tok, "/");
				p = atoi (parts[0].c_str ());
				if (parts.size () > 1 && !parts[1].empty ()) t = atoi (parts[1].c_str ());
				if (parts.size () > 2 && !parts[2].empty ()) n = atoi (parts[2].c_str ());
				if (p < 0) p = (int) P.size () + p + 1;
				if (t < 0) t = (int) T.size () + t + 1;
				if (n < 0) n = (int) N.size () + n + 1;
				f.push_back (p);
				f.push_back (t);
				f.push_back (n);
			}
			if (!faces_by_mat.count (cur)) order.push_back (cur);
			faces_by_mat[cur].push_back (f);
		}
	}
	for (auto &mname : order)
	{
		auto mit = mats.find (mname);
		b.begin (mit != mats.end () ? mit->second : StdMat ().make ());
		for (auto &f : faces_by_mat[mname])
		{
			int nv = (int) f.size () / 3;
			std::vector<uint32_t> ids;
			for (int k = 0; k < nv; k++)
			{
				Vertex v;
				int p = f[k * 3], t = f[k * 3 + 1], n = f[k * 3 + 2];
				if (p > 0 && p <= (int) P.size ()) v.p = P[p - 1];
				if (t > 0 && t <= (int) T.size ()) v.uv = T[t - 1];
				if (n > 0 && n <= (int) N.size ()) v.n = N[n - 1];
				ids.push_back (b.add (v));
			}
			// éventail, dans le sens de Godot
			for (int k = 1; k + 1 < nv; k++) b.tri (ids[0], ids[k + 1], ids[k]);
			if (N.empty () && nv >= 3)
			{
				Vec3 nn = (b.v[ids[2]].p - b.v[ids[0]].p).cross (b.v[ids[1]].p - b.v[ids[0]].p).normalized ();
				(void) nn;
			}
		}
	}
	MeshRef m = b.build ();
	s_obj[path] = m;
	return m;
}
}
