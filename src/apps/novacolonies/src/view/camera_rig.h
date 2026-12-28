// camera_rig.h -- caméra orbitale (porté de scripts/view/camera_rig.gd) : bouton du milieu pour déplacer, clic droit
// pour pivoter et incliner, molette pour zoomer vers le curseur ; ZQSD/WASD/flèches, A/E pivoter, R/F incliner, +/-.
#pragma once
#include "gfx/renderer.h"
#include "view/input.h"

struct CameraRig
{
	static constexpr float MIN_DIST = 7.0f, MAX_DIST = 48.0f;
	static constexpr float MIN_PITCH = -1.43f, MAX_PITCH = -0.45f;
	Camera camera;
	Vec3 position;		// le pivot (Node3D CameraRig)
	Vec3 target;
	float yaw = 0, target_yaw = 0;
	float pitch = deg2rad (-54.0f), target_pitch = deg2rad (-54.0f);
	float distance = 24.0f, target_distance = 24.0f;
	float bounds = 14.0f;
	int view_w = 1280, view_h = 720;	// taille de la vue (rayons)
	bool text_focused = false;

	CameraRig ();
	void focus (Vec3 p, bool instant = false);
	Vec3 clamp (Vec3 p) const;
	void process (float delta);
	void apply ();
	void zoom (float factor);
	void zoom_at (float factor, Vec2 screen);
	void rotate_step (float direction);
	void tilt (float direction);
	void orbit (Vec2 relative);
	Vec3 ground_point (Vec2 screen) const;
	void drag_pan (Vec3 grabbed, Vec2 screen);
	bool handle_input (const InputEvent &e);
};
