// splash.cpp -- écran d'accueil et logo du jeu, portés de scripts/ui/splash_screen.gd et nova_logo.gd (version PC).
// Grande planète low-poly qui tourne dans le ciel étoilé, lune, escadrille qui passe, logo « NOVA COLONIES »
// dessiné par le code (emblème vectoriel) ; le slogan apparaît en fondu, puis l'écran s'efface sur la colonie
// qui monte. Un clic ou une touche passe à la suite. Une seule fois par lancement (pas au changement de langue).
// Le préchargement de Godot (Preloader) n'a pas d'équivalent ici : modèles et shaders se chargent à la demande.
#include "ui/splash.h"
#include "core/game.h"
#include "view/fx3d.h"
#include "view/models.h"
#include "view/planet_mesh.h"

using namespace UI;

bool SplashScreen::shown = false;

static const float HOLD = 3.6f, FADE = 0.9f, SHIP_SPEED = 7.0f;
static const Color BACKGROUND (0.02f, 0.03f, 0.07f);

// ---------------------------------------------------------------- le logo (NovaLogo, disposition « empilée »)

static const int PLANET_FACETS = 22;
static const Color LIT (0.40f, 0.80f, 1.0f), SHADE (0.07f, 0.17f, 0.38f), NIGHT (0.03f, 0.07f, 0.18f), LAND (0.24f, 0.62f, 0.52f);

static Vec2 rotated (Vec2 v, float a) { return Vec2 (v.x * std::cos (a) - v.y * std::sin (a), v.x * std::sin (a) + v.y * std::cos (a)); }
static float dot2 (Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }

// un mot du logo : police des titres, espacement des lettres (FontVariation.spacing_glyph) et contour
struct LogoWord : Control
{
	std::string text;
	int fsize;
	Color col, outline_col;
	float spacing;
	int outline = 0;

	LogoWord (const std::string &t, float size, Color c, float sp) : text (t), fsize ((int) size), col (c), spacing ((float) (int) sp)
	{
		mouse_filter = MOUSE_FILTER_IGNORE;
	}

	std::vector<std::string> glyphs () const
	{
		std::vector<std::string> out;
		for (size_t i = 0; i < text.size ();)
		{
			size_t n = 1;
			while (i + n < text.size () && ((unsigned char) text[i + n] & 0xC0) == 0x80) n++;
			out.push_back (text.substr (i, n));
			i += n;
		}
		return out;
	}

	Vec2 content_min () override
	{
		float w = 0;
		for (auto &g : glyphs ()) w += Fonts::text_width (font_title, fsize, g) + spacing;
		return Vec2 (w, Fonts::line_height (font_title, fsize));
	}

	void draw () override
	{
		float x = 0, y = Fonts::ascent (font_title, fsize);
		for (auto &g : glyphs ())
		{
			Canvas::text (font_title, fsize, Vec2 (x, y), g, col, outline, outline_col);
			x += Fonts::text_width (font_title, fsize, g) + spacing;
		}
	}
};

// l'emblème : étoiles, halo, orbite arrière, planète facettée, orbite avant et vaisseau
struct Emblem : Control
{
	float time = 0;
	Emblem () { mouse_filter = MOUSE_FILTER_IGNORE; }

	static Color face_color (Vec2 dir, Vec2 light, float edge)
	{
		float lambert = clampff (dot2 (dir, light) * 0.5f + 0.5f, 0, 1);
		return SHADE.lerp (LIT, lambert).lerp (LIT.lightened (0.15f), 0.35f * (1 - edge));
	}

	static void blob (Vec2 at, float radius, int sides, float turn, Color tint)
	{
		std::vector<Vec2> pts;
		for (int i = 0; i < sides; i++)
		{
			float a = turn + TAU_F * i / sides;
			float w = radius * (0.72f + 0.3f * std::sin (i * 2.3f + turn));
			pts.push_back (at + Vec2 (std::cos (a) * w * 1.25f, std::sin (a) * w * 0.78f));
		}
		Canvas::polygon (pts, tint.with_alpha (0.88f));
	}

	void planet (Vec2 c, float r)
	{
		Vec2 light = Vec2 (-0.55f, -0.6f).normalized ();
		std::vector<Vec2> points, inner;
		std::vector<Color> colors, inner_colors;
		for (int i = 0; i <= PLANET_FACETS; i++)
		{
			float a = TAU_F * i / PLANET_FACETS;
			Vec2 dir (std::cos (a), std::sin (a));
			points.push_back (c + dir * r * (0.97f + 0.03f * std::sin (i * 2.7f)));
			colors.push_back (face_color (dir, light, 1.0f));
		}
		// deux couronnes de facettes : un disque intérieur puis des quadrilatères vers le bord
		for (int i = 0; i <= PLANET_FACETS; i++)
		{
			inner.push_back (c + (points[i] - c) * 0.46f);
			inner_colors.push_back (face_color ((points[i] - c).normalized (), light, 0.3f));
		}
		Canvas::polygon_colors (std::vector<Vec2> (inner.begin (), inner.begin () + PLANET_FACETS),
			std::vector<Color> (inner_colors.begin (), inner_colors.begin () + PLANET_FACETS));
		for (int i = 0; i < PLANET_FACETS; i++)
			Canvas::polygon_colors ({ inner[i], points[i], points[i + 1], inner[i + 1] }, { inner_colors[i], colors[i], colors[i + 1], inner_colors[i + 1] });
		// continents : trois taches vertes aplaties, du côté éclairé
		blob (c + Vec2 (-r * 0.36f, -r * 0.2f), r * 0.34f, 7, 0.0f, LAND.lightened (0.12f));
		blob (c + Vec2 (r * 0.08f, r * 0.33f), r * 0.26f, 6, 1.7f, LAND.darkened (0.12f));
		blob (c + Vec2 (r * 0.33f, -r * 0.42f), r * 0.18f, 5, 0.8f, LAND);
		// croissant de nuit : la calotte au-delà du terminateur
		Vec2 night = light * -1.0f;
		Vec2 edge (night.y, -night.x);
		std::vector<Vec2> shape;
		for (int i = 0; i < 17; i++)
		{
			float a = std::atan2 (edge.y, edge.x) + PI_F * i / 16.0f;
			shape.push_back (c + Vec2 (std::cos (a), std::sin (a)) * r * 0.99f);
		}
		for (int i = 16; i >= 0; i--)
		{
			float u = PI_F * i / 16.0f;
			shape.push_back (c + (edge * std::cos (u) + night * 0.34f * std::sin (u)) * r * 0.99f);
		}
		Canvas::polygon (shape, NIGHT.with_alpha (0.62f));
		// lueur du bord éclairé
		std::vector<Vec2> rim;
		for (int i = 0; i < 15; i++)
		{
			float a = std::atan2 (light.y, light.x) - PI_F * 0.5f + PI_F * i / 14.0f;
			rim.push_back (c + Vec2 (std::cos (a), std::sin (a)) * r * 0.97f);
		}
		Canvas::polyline (rim, LIT.lightened (0.5f).with_alpha (0.75f), r * 0.05f, false, true);
	}

	// orbite dorée inclinée : la moitié arrière passe derrière la planète, l'avant devant, avec un petit vaisseau
	void orbit (Vec2 c, float r, bool front, float t)
	{
		float rx = r * 1.52f, ry = r * 0.52f, tilt = -0.42f;
		std::vector<Vec2> pts;
		int from = front ? 0 : 18;
		for (int i = 0; i < 19; i++)
		{
			float a = PI_F * (from + i) / 18.0f;
			pts.push_back (c + rotated (Vec2 (std::cos (a) * rx, std::sin (a) * ry), tilt));
		}
		Canvas::polyline (pts, GOLD.with_alpha (front ? 0.95f : 0.45f), r * 0.055f, false, true);
		if (!front) return;
		float a = PI_F * (t * 0.22f - std::floor (t * 0.22f));
		Vec2 at = c + rotated (Vec2 (std::cos (a) * rx, std::sin (a) * ry), tilt);
		Vec2 dir = rotated (Vec2 (-std::sin (a) * rx, std::cos (a) * ry), tilt).normalized ();
		Vec2 side (-dir.y, dir.x);
		float s = r * 0.17f;
		Canvas::polygon ({ at + dir * s, at - dir * s * 0.7f + side * s * 0.55f, at - dir * s * 0.7f - side * s * 0.55f }, TEXT);
		Canvas::circle (at - dir * s * 0.82f, s * 0.3f, CYAN.with_alpha (0.85f));
	}

	// quelques étoiles à quatre branches autour de l'emblème
	static void stars (Vec2 c, float r, float t)
	{
		const Vec2 seeds[5] = { Vec2 (-1.05f, -0.78f), Vec2 (1.12f, -0.52f), Vec2 (-0.86f, 0.95f), Vec2 (1.0f, 0.86f), Vec2 (0.2f, -1.12f) };
		for (int i = 0; i < 5; i++)
		{
			Vec2 at = c + seeds[i] * r;
			float pulse = 0.75f + 0.25f * std::sin (t * 1.7f + i);
			float s = r * (0.07f + 0.03f * (i % 3)) * pulse;
			Color col = TEXT.with_alpha (0.85f);
			Canvas::polygon ({ at + Vec2 (0, -s), at + Vec2 (s * 0.28f, 0), at + Vec2 (0, s), at + Vec2 (-s * 0.28f, 0) }, col);
			Canvas::polygon ({ at + Vec2 (-s, 0), at + Vec2 (0, -s * 0.28f), at + Vec2 (s, 0), at + Vec2 (0, s * 0.28f) }, col);
		}
	}

	void draw () override
	{
		float side = std::min (size.x, size.y);
		Vec2 c (side * 0.5f, side * 0.5f);
		float r = side * 0.37f;
		stars (c, r, time);
		// halo : quelques disques de plus en plus transparents
		for (int i = 0; i < 14; i++)
		{
			float f = i / 13.0f;
			Canvas::circle (c, r * (1.01f + f * 0.36f), Color (LIT.r, LIT.g, LIT.b, 0.05f * (1 - f)));
		}
		orbit (c, r, false, time);
		planet (c, r);
		orbit (c, r, true, time);
	}
};

// le logo empilé : emblème, « NOVA », « COLONIES », slogan
static std::shared_ptr<VBoxContainer> make_logo (float emblem, std::shared_ptr<Emblem> &em, std::shared_ptr<LogoWord> &tagline)
{
	auto box = vbox ((int) (emblem * 0.02f));
	box->alignment = ALIGN_CENTER;
	box->mouse_filter = MOUSE_FILTER_IGNORE;
	em = mk<Emblem> ();
	em->custom_min = Vec2 (emblem, emblem);
	box->add_child (em);
	auto text = vbox ((int) (-emblem * 0.03f));
	text->mouse_filter = MOUSE_FILTER_IGNORE;
	auto nova = mk<LogoWord> ("NOVA", emblem * 0.5f, TEXT, emblem * 0.09f);
	nova->outline_col = Color (0.1f, 0.45f, 0.85f, 0.9f);
	nova->outline = (int) (emblem * 0.05f);
	text->add_child (nova);
	auto colonies = mk<LogoWord> ("COLONIES", emblem * 0.215f, CYAN, emblem * 0.075f);
	colonies->outline_col = Color (0.02f, 0.08f, 0.2f, 0.9f);
	colonies->outline = (int) (emblem * 0.045f);
	text->add_child (colonies);
	text->add_child (spacer (0, emblem * 0.09f));
	tagline = mk<LogoWord> (tr ("Bâtissez. Explorez. Conquérez."), emblem * 0.09f, GOLD, emblem * 0.014f);
	tagline->outline_col = Color (0.1f, 0.05f, 0.0f, 0.85f);
	tagline->outline = (int) (emblem * 0.022f);
	text->add_child (tagline);
	box->add_child (text);
	return box;
}

// ---------------------------------------------------------------- l'écran d'accueil

struct Splash : SplashScreen
{
	NodeRef world, planet, moon;
	struct Ship { NodeRef node; Vec3 offset; };
	std::vector<Ship> ships;
	Environment env;
	Camera cam;
	RenderTarget rt;
	std::shared_ptr<VBoxContainer> title_box;
	std::shared_ptr<Emblem> emblem;
	std::shared_ptr<LogoWord> tagline;
	float time = 0, fade = 0;
	bool hold_forever = false;
	std::function<void ()> finished;

	Splash (bool hold, std::function<void ()> on_finished) : hold_forever (hold), finished (std::move (on_finished))
	{
		shown = true;
		mouse_filter = MOUSE_FILTER_STOP;
		build_world ();
		title_box = make_logo (290.0f, emblem, tagline);
		add_child (title_box);
		update (0);
		process = [this] (Control &, float dt) { step (dt); };
	}

	void build_world ()
	{
		world = Node3D::make ("splash");
		env.sky = std::make_shared<Material> ();
		env.sky->shader = Shaders::load (res ("res://shaders/sky.gdshader"));
		env.ambient = Color (0.35f, 0.4f, 0.62f);
		env.ambient_energy = 0.3f;
		env.exposure = 1.0f;
		env.glow_intensity = 1.0f;
		env.saturation = 1.2f;
		env.contrast = 1.0f;
		env.shadows = false;
		// soleil derrière la planète, à gauche : croissant éclairé et terminateur, face nuit dans l'ombre
		env.sun_rot_deg = Vec3 (-22, -112, 0);
		env.sun_energy = 1.7f;
		env.sun_color = Color (1.0f, 0.9f, 0.78f);
		env.fill_rot_deg = Vec3 (-10, 150, 0);
		env.fill_energy = 0.55f;
		env.fill_color = Color (0.45f, 0.6f, 1.0f);
		planet = PlanetMesh::create ("lush", 7, 62.0f, 6);
		planet->position = Vec3 (46, -44, -150);
		world->add_child (planet);
		auto halo_mat = std::make_shared<Material> ();
		halo_mat->shader = Shaders::load (res ("res://shaders/atmosphere.gdshader"));
		NodeRef halo = Node3D::mesh_instance (Prim::sphere (66.0f, 132.0f, 64, 32), halo_mat);
		halo->cast_shadow = false;
		halo->position = planet->position;
		world->add_child (halo);
		moon = PlanetMesh::create ("ice", 21, 6.0f, 4);
		moon->position = Vec3 (-6, 38, -170);
		world->add_child (moon);
		// escadrille : elle traverse l'écran de gauche à droite
		const std::pair<const char *, Vec3> squadron[4] = { { "cruiser", Vec3 (0, 0, 0) }, { "fighter", Vec3 (-7.0f, 2.2f, 3.0f) },
			{ "fighter", Vec3 (-8.0f, -2.4f, -2.0f) }, { "heavy_fighter", Vec3 (-15.0f, 0.6f, 1.0f) } };
		for (auto &s : squadron)
		{
			NodeRef ship = Models::ship (s.first);
			NodeRef glow = Node3D::mesh_instance (Prim::sphere (0.35f, 0.7f), Fx3D::mat ("add", Color (0.45f, 0.85f, 1.0f)));
			glow->cast_shadow = false;
			glow->position = Vec3 (1.6f, 0, 0);	// moteurs vers +X : la lueur derrière le vaisseau
			ship->add_child (glow);
			world->add_child (ship);
			ships.push_back ({ ship, s.second });
		}
		cam.fov = 42;
		cam.zfar = 1000;
	}

	// planète et lune qui tournent, escadrille qui traverse, titre qui respire
	void update (float t)
	{
		planet->rotation = Vec3 (deg2rad (14), t * 0.05f, deg2rad (-10));
		moon->rotation.y = -t * 0.12f;
		for (auto &s : ships)
		{
			s.node->position = Vec3 (-34, 13, -62) + s.offset + Vec3 (SHIP_SPEED * t, 0.35f * t, 1.1f * t);
			s.node->rotation = Vec3 (0, PI_F + 0.18f, -0.12f);
		}
		emblem->time = t;
		title_box->modulate = Color (1, 1, 1, 0.9f + 0.1f * std::sin (t * 2.2f));
		// slogan traduit : absent de l'image de démarrage, il apparaît en fondu
		tagline->modulate.a = clampff ((t - 0.3f) / 0.6f, 0, 1);
		// à gauche, centré en hauteur
		Vec2 box = title_box->get_combined_minimum_size ();
		title_box->set_anchors_preset (PRESET_CENTER_LEFT);
		title_box->offset[0] = 110.0f;
		title_box->offset[2] = 110.0f + box.x;
		title_box->offset[1] = -box.y * 0.5f;
		title_box->offset[3] = box.y * 0.5f;
	}

	void step (float dt)
	{
		if (leaving)
		{
			fade += dt;
			modulate.a = 1.0f - ease_in_out_sine (clampff (fade / FADE, 0, 1));
			if (fade >= FADE) queue_free ();
		}
		if (hold_forever) return;	// image figée (capture de l'image de démarrage)
		time += dt;
		update (time);
		scene_update (*world, dt, time);
		if (!leaving && time >= HOLD) leave ();
	}

	// passe à la suite : fondu vers la colonie (la montée des cases commence en même temps)
	void leave () override
	{
		if (leaving || hold_forever) return;
		leaving = true;
		if (finished) finished ();
	}

	void prerender () override
	{
		if (freed) return;
		int w = std::max (8, (int) std::lround (size.x * ui_scale ())), h = std::max (8, (int) std::lround (size.y * ui_scale ()));
		rt.ensure (w, h, false, false);
		Renderer::render (*world, cam, env, rt, time);
	}

	void draw () override
	{
		Canvas::rect (Rect2 (Vec2 (), size), BACKGROUND);
		if (rt.color) Canvas::texture_id (rt.color, Rect2 (Vec2 (), size), Color (1, 1, 1, 1), true);
	}

	bool gui_input (const InputEvent &e) override
	{
		if (e.type == InputEvent::MOUSE_BUTTON && e.pressed) leave ();
		return true;
	}
};

std::shared_ptr<SplashScreen> make_splash (bool hold, std::function<void ()> finished) { return mk<Splash> (hold, std::move (finished)); }
