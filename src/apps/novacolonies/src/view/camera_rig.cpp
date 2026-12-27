// camera_rig.cpp -- porté de scripts/view/camera_rig.gd ; aussi les entrées (input.h).
#include "view/camera_rig.h"
#include <cmath>

namespace Input {
static bool s_keys[256];
static Vec2 s_mouse;
static int s_buttons;
bool key (int hid) { return hid >= 0 && hid < 256 && s_keys[hid]; }
void set_key (int hid, bool down) { if (hid >= 0 && hid < 256) s_keys[hid] = down; }
void release_all () { for (bool &k : s_keys) k = false; s_buttons = 0; }
Vec2 mouse () { return s_mouse; }
void set_mouse (Vec2 p) { s_mouse = p; }
int buttons () { return s_buttons; }
void set_buttons (int b) { s_buttons = b; }
bool shift () { return s_keys[Key::LSHIFT] || s_keys[Key::RSHIFT]; }
}

CameraRig::CameraRig ()
{
	camera.fov = 40.0f;
	camera.zfar = 500.0f;
	apply ();
}

void CameraRig::focus (Vec3 p, bool instant)
{
	target = clamp (p);
	if (instant)
	{
		position = target;
		apply ();
	}
}

Vec3 CameraRig::clamp (Vec3 p) const
{
	Vec2 flat (p.x, p.z);
	if (flat.length () > bounds) flat = flat.normalized () * bounds;
	return Vec3 (flat.x, 0, flat.y);
}

void CameraRig::process (float delta)
{
	if (!text_focused)
	{
		Vec2 dir;
		if (Input::key (Key::W) || Input::key (Key::UP)) dir.y -= 1;
		if (Input::key (Key::S) || Input::key (Key::DOWN)) dir.y += 1;
		if (Input::key (Key::A) || Input::key (Key::LEFT)) dir.x -= 1;
		if (Input::key (Key::D) || Input::key (Key::RIGHT)) dir.x += 1;
		if (dir.x != 0 || dir.y != 0)
		{
			Vec3 v = Vec3 (dir.x, 0, dir.y).normalized ().rotated (Vec3 (0, 1, 0), yaw);
			target = clamp (target + v * distance * 0.9f * delta);
		}
	}
	position = position.lerp (target, 1.0f - std::exp (-12.0f * delta));
	yaw = lerp_angle (yaw, target_yaw, 1.0f - std::exp (-9.0f * delta));
	pitch = lerpff (pitch, target_pitch, 1.0f - std::exp (-9.0f * delta));
	distance = lerpff (distance, target_distance, 1.0f - std::exp (-10.0f * delta));
	apply ();
}

void CameraRig::apply ()
{
	Basis b = Basis (Vec3 (0, 1, 0), yaw) * Basis (Vec3 (1, 0, 0), pitch);
	camera.xf = Transform (b, position + b.xform (Vec3 (0, 0, distance)));
}

void CameraRig::zoom (float factor) { target_distance = clampff (target_distance * factor, MIN_DIST, MAX_DIST); }

// zoom en gardant le point visé sous le curseur (approximation)
void CameraRig::zoom_at (float factor, Vec2 screen)
{
	float old = target_distance;
	zoom (factor);
	float ratio = 1.0f - target_distance / old;
	Vec3 p = ground_point (screen);
	target = clamp (target + (p - position) * ratio);
}

void CameraRig::rotate_step (float direction) { target_yaw += direction * PI_F / 6.0f; }

void CameraRig::tilt (float direction) { target_pitch = clampff (target_pitch + direction * deg2rad (8.0f), MIN_PITCH, MAX_PITCH); }

void CameraRig::orbit (Vec2 relative)
{
	target_yaw -= relative.x * 0.008f;
	target_pitch = clampff (target_pitch - relative.y * 0.005f, MIN_PITCH, MAX_PITCH);
	yaw = target_yaw;
	pitch = lerpff (pitch, target_pitch, 0.5f);
}

Vec3 CameraRig::ground_point (Vec2 screen) const
{
	Vec3 from, dir;
	camera.ray (screen.x, screen.y, view_w, view_h, from, dir);
	if (std::fabs (dir.y) < 0.0001f) return target;
	return from + dir * (-from.y / dir.y);
}

// déplacement « attrapé » : le point du sol saisi reste sous le curseur
void CameraRig::drag_pan (Vec3 grabbed, Vec2 screen)
{
	Vec3 delta = grabbed - ground_point (screen);
	delta.y = 0;
	position = clamp (position + delta);
	target = position;
	apply ();
}

bool CameraRig::handle_input (const InputEvent &e)
{
	if (e.type == InputEvent::MOUSE_BUTTON && e.pressed)
	{
		if (e.button == MB_WHEEL_UP)
		{
			zoom_at (0.88f, e.pos);
			return true;
		}
		if (e.button == MB_WHEEL_DOWN)
		{
			zoom_at (1.0f / 0.88f, e.pos);
			return true;
		}
	}
	else if (e.type == InputEvent::KEY && e.pressed)
	{
		switch (e.key)
		{
		case Key::Q: rotate_step (-1); return true;
		case Key::E: rotate_step (1); return true;
		case Key::R: tilt (-1); return true;
		case Key::F: tilt (1); return true;
		case Key::EQUAL:
		case Key::KP_PLUS: zoom (0.85f); return true;
		case Key::MINUS:
		case Key::KP_MINUS:
		case Key::N6: zoom (1.0f / 0.85f); return true;
		case Key::HOME: focus (Vec3 ()); return true;
		}
	}
	return false;
}
