// scene.h -- un graphe de scène à la façon de Godot : Node3D (position, rotation en radians ordre YXZ, échelle ou
// base explicite), MeshInstance3D (maillage, matériau imposé ou par surface), OmniLight3D, CPUParticles3D, Label3D.
// Les nœuds sont partagés (NodeRef) ; queue_free les retire de leur parent à la fin de l'image.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "gfx/math3d.h"
#include "gfx/mesh.h"

struct Node3D;
using NodeRef = std::shared_ptr<Node3D>;

struct Particles
{
	// CPUParticles3D (ce que le jeu en utilise)
	int amount = 8;
	float lifetime = 1.0f, explosiveness = 0.0f, randomness = 0.0f;
	bool one_shot = false, emitting = true, local_coords = true;
	MeshRef mesh;
	MatRef material;
	Vec3 direction = Vec3 (1, 0, 0);
	float spread = 45.0f;	// degrés
	float vel_min = 0, vel_max = 0;
	Vec3 gravity = Vec3 (0, -9.8f, 0);
	float scale_min = 1, scale_max = 1;
	float damping_min = 0, damping_max = 0;
	std::vector<Color> ramp;	// dégradé de couleur sur la vie (uniforme)
	std::vector<float> scale_curve;	// échelle sur la vie (points uniformes), vide : 1
	float emission_sphere = 0.0f;	// rayon de la sphère d'émission
	Color color = Color (1, 1, 1, 1);
	// état
	struct P { Vec3 pos, vel; float age = -1, life = 1, scale = 1, damping = 0; };
	std::vector<P> parts;
	float time = 0, emit_acc = 0;
	bool started = false;
	void restart () { parts.clear (); time = 0; emit_acc = 0; started = false; emitting = true; }
};

struct Label3D
{
	std::string text;
	int font_size = 32;
	float pixel_size = 0.005f;
	Color modulate = Color (1, 1, 1, 1);
	Color outline = Color (0, 0, 0, 1);
	int outline_size = 12;
	Vec2 offset;		// décalage en pixels
	bool no_depth_test = true;
	bool fixed_size = true;
	bool bold = false;
};

struct Node3D : std::enable_shared_from_this<Node3D>
{
	std::string name;
	Vec3 position;
	Vec3 rotation;			// radians, ordre YXZ (Node3D.rotation)
	Vec3 scale = Vec3 (1, 1, 1);
	bool use_basis = false;		// base explicite (transform / basis affectés)
	Basis basis;
	bool visible = true;
	Node3D *parent = nullptr;
	std::vector<NodeRef> children;
	bool freed = false;

	// MeshInstance3D
	MeshRef mesh;
	MatRef material_override;
	MatRef material_overlay;		// passe dessinée par-dessus (GeometryInstance3D.material_overlay)
	std::vector<MatRef> surface_override;
	bool cast_shadow = true;
	float transparency = 0.0f;	// GeometryInstance3D.transparency
	int layer = 1;			// couches de rendu (1 : monde)
	std::vector<std::pair<std::string, UValue>> instance_params;	// « instance uniform »

	// OmniLight3D
	bool light = false;
	Color light_color = Color (1, 1, 1);
	float light_energy = 1.0f, omni_range = 5.0f;

	std::unique_ptr<Particles> particles;
	std::unique_ptr<Label3D> label;

	// méta du jeu (set_meta de Godot) : rotation continue et flottement déclarés, activés par BaseView
	Vec3 meta_spin_axis;
	float meta_spin = 0;
	bool meta_bob = false;
	// rotation continue et flottement actifs
	Vec3 spin_axis;
	float spin_speed = 0;
	bool bob = false;
	float bob_phase = 0;
	Vec3 bob_base;
	bool bob_init = false;

	std::map<std::string, float> meta;	// métadonnées numériques (set_meta)
	// logique attachée (équivalent d'un _process par nœud)
	std::function<void (Node3D &, float)> process;

	// état calculé par le rendu
	Transform global;

	Transform local () const;
	void set_transform (const Transform &t) { basis = t.basis; position = t.origin; use_basis = true; }
	void set_basis (const Basis &b) { basis = b; use_basis = true; }
	Transform global_transform () const;	// calculé en remontant les parents
	Vec3 global_position () const { return global_transform ().origin; }
	void set_global_position (Vec3 p);
	void look_at (Vec3 target, Vec3 up = Vec3 (0, 1, 0));	// -Z vers la cible (espace global)
	void rotate_y (float a);
	void add_child (const NodeRef &c);
	void remove_child (Node3D *c);
	void clear_children ();
	void queue_free () { freed = true; }
	NodeRef find (const std::string &n);		// premier descendant de ce nom
	void each (const std::function<void (Node3D &)> &f);	// ce nœud et tous ses descendants
	AABB visual_aabb ();				// boîte des maillages, dans le repère de ce nœud
	bool visible_in_tree () const;
	static NodeRef make (const std::string &name = "");
	static NodeRef mesh_instance (MeshRef m, MatRef mat = nullptr);
	static NodeRef omni (Color c, float energy, float range);
};

// Les Tween de Godot : interpolations de valeurs par le temps, enchaînées ou en parallèle.
// courbes : TRANS_* et EASE_* de Godot
namespace Ease { enum : int { LINEAR, OUT_CUBIC, IN_CUBIC, IN_OUT_SINE, OUT_BACK, OUT_SINE, IN_QUAD, OUT_QUAD, IN_OUT_QUAD, IN_SINE, OUT_EXPO }; }

struct Tween
{
	struct Step
	{
		float *target = nullptr;
		float from = 0, to = 0;
		bool from_current = true;
		float duration = 0, delay = 0;
		int ease = 0;		// Ease::*
		std::function<void ()> callback;
		std::function<void (float)> method;	// tween_method
		bool parallel = false;
		bool started = false;
		float t = 0;
	};
	std::vector<Step> steps;
	size_t cur = 0;
	bool killed = false;
	std::weak_ptr<Node3D> owner;
	bool has_owner = false;
	Tween &prop (float *target, float to, float duration, int ease = 0);
	Tween &prop_from (float *target, float from, float to, float duration, int ease = 0);
	Tween &method (std::function<void (float)> f, float from, float to, float duration, int ease = 0);
	Tween &interval (float duration);
	Tween &callback (std::function<void ()> f);
	Tween &parallel ();	// l'étape suivante part avec la précédente
	Tween &delay (float d);	// retard de la dernière étape
	void kill () { killed = true; }
	bool step (float dt);	// faux : terminé
};
using TweenRef = std::shared_ptr<Tween>;

namespace Tweens {
TweenRef create (const NodeRef &owner = nullptr);
void update (float dt);
void clear ();
}

// mise à jour de la logique de la scène : process, rotations, flottement, particules ; nœuds libérés retirés
void scene_update (Node3D &root, float dt, float time);
