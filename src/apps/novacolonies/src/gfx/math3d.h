// math3d.h -- vecteurs, matrices, quaternions et transformations, à la façon de Godot (Vector3, Basis,
// Transform3D) pour porter le code de vue tel quel. Y vers le haut, repère direct, caméra regardant vers -Z.
#pragma once
#include <algorithm>
#include <cmath>

struct Vec2
{
	float x = 0, y = 0;
	Vec2 () {}
	Vec2 (float a, float b) : x (a), y (b) {}
	Vec2 operator+ (Vec2 o) const { return { x + o.x, y + o.y }; }
	Vec2 operator- (Vec2 o) const { return { x - o.x, y - o.y }; }
	Vec2 operator* (float k) const { return { x * k, y * k }; }
	Vec2 operator/ (float k) const { return { x / k, y / k }; }
	Vec2 &operator+= (Vec2 o) { x += o.x; y += o.y; return *this; }
	float length () const { return std::sqrt (x * x + y * y); }
	float distance_to (Vec2 o) const { return (*this - o).length (); }
	Vec2 normalized () const { float l = length (); return l > 0 ? Vec2 (x / l, y / l) : Vec2 (); }
	float angle () const { return std::atan2 (y, x); }
	static Vec2 from_angle (float a) { return { std::cos (a), std::sin (a) }; }
	Vec2 lerp (Vec2 o, float t) const { return *this + (o - *this) * t; }
};

struct Vec3
{
	float x = 0, y = 0, z = 0;
	Vec3 () {}
	Vec3 (float a, float b, float c) : x (a), y (b), z (c) {}
	float &operator[] (int i) { return i == 0 ? x : i == 1 ? y : z; }
	float operator[] (int i) const { return i == 0 ? x : i == 1 ? y : z; }
	Vec3 operator+ (Vec3 o) const { return { x + o.x, y + o.y, z + o.z }; }
	Vec3 operator- (Vec3 o) const { return { x - o.x, y - o.y, z - o.z }; }
	Vec3 operator- () const { return { -x, -y, -z }; }
	Vec3 operator* (float k) const { return { x * k, y * k, z * k }; }
	Vec3 operator* (Vec3 o) const { return { x * o.x, y * o.y, z * o.z }; }
	Vec3 operator/ (float k) const { return { x / k, y / k, z / k }; }
	Vec3 &operator+= (Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
	Vec3 &operator-= (Vec3 o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
	Vec3 &operator*= (float k) { x *= k; y *= k; z *= k; return *this; }
	bool operator== (Vec3 o) const { return x == o.x && y == o.y && z == o.z; }
	float dot (Vec3 o) const { return x * o.x + y * o.y + z * o.z; }
	Vec3 cross (Vec3 o) const { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
	float length () const { return std::sqrt (x * x + y * y + z * z); }
	float length_squared () const { return x * x + y * y + z * z; }
	float distance_to (Vec3 o) const { return (*this - o).length (); }
	Vec3 normalized () const { float l = length (); return l > 0 ? Vec3 (x / l, y / l, z / l) : Vec3 (); }
	Vec3 lerp (Vec3 o, float t) const { return *this + (o - *this) * t; }
	Vec3 rotated (Vec3 axis, float angle) const;	// comme Vector3.rotated
	Vec3 abs () const { return { std::fabs (x), std::fabs (y), std::fabs (z) }; }
	static Vec3 ONE () { return { 1, 1, 1 }; }
	static Vec3 UP () { return { 0, 1, 0 }; }
};
inline Vec3 operator* (float k, Vec3 v) { return v * k; }

struct Vec4
{
	float x = 0, y = 0, z = 0, w = 0;
	Vec4 () {}
	Vec4 (float a, float b, float c, float d) : x (a), y (b), z (c), w (d) {}
	Vec4 (Vec3 v, float d) : x (v.x), y (v.y), z (v.z), w (d) {}
	Vec3 xyz () const { return { x, y, z }; }
};

// Color de Godot : composantes en sRGB (0..1, ou plus pour la lumière)
struct Color
{
	float r = 1, g = 1, b = 1, a = 1;
	Color () {}
	Color (float r_, float g_, float b_, float a_ = 1) : r (r_), g (g_), b (b_), a (a_) {}
	static Color hex (unsigned rgb, float a = 1) { return { ((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a }; }
	static Color html (const char *s);	// « #RRGGBB » ou « RRGGBB(AA) »
	Color operator* (float k) const { return { r * k, g * k, b * k, a }; }
	Color operator* (Color o) const { return { r * o.r, g * o.g, b * o.b, a * o.a }; }
	Color operator+ (Color o) const { return { r + o.r, g + o.g, b + o.b, a }; }
	Color lerp (Color o, float t) const { return { r + (o.r - r) * t, g + (o.g - g) * t, b + (o.b - b) * t, a + (o.a - a) * t }; }
	Color lightened (float k) const { return { r + (1 - r) * k, g + (1 - g) * k, b + (1 - b) * k, a }; }
	Color darkened (float k) const { return { r * (1 - k), g * (1 - k), b * (1 - k), a }; }
	Color with_alpha (float na) const { return { r, g, b, na }; }
	Vec3 rgb () const { return { r, g, b }; }
	Vec3 linear () const;	// sRGB -> linéaire (source_color)
	unsigned to_rgb () const;	// 0xRRGGBB
};
float srgb_to_linear (float c);
float linear_to_srgb (float c);

struct Quat
{
	float x = 0, y = 0, z = 0, w = 1;
	Quat () {}
	Quat (float a, float b, float c, float d) : x (a), y (b), z (c), w (d) {}
	static Quat axis_angle (Vec3 axis, float angle);
	static Quat between (Vec3 from, Vec3 to);	// Quaternion(from, to) de Godot (vecteurs unitaires)
	Quat operator* (Quat o) const;
	Vec3 rotate (Vec3 v) const;
	Quat normalized () const;
	Quat slerp (Quat o, float t) const;
};

// Basis de Godot : trois colonnes (axes x, y, z)
struct Basis
{
	Vec3 c[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
	Basis () {}
	Basis (Vec3 x, Vec3 y, Vec3 z) { c[0] = x; c[1] = y; c[2] = z; }
	explicit Basis (Quat q);
	Basis (Vec3 axis, float angle) : Basis (Quat::axis_angle (axis, angle)) {}
	static Basis from_scale (Vec3 s) { return Basis ({ s.x, 0, 0 }, { 0, s.y, 0 }, { 0, 0, s.z }); }
	static Basis from_euler (Vec3 e);	// ordre YXZ, comme Node3D.rotation
	static Basis looking_at (Vec3 dir, Vec3 up = Vec3 (0, 1, 0));
	Vec3 xform (Vec3 v) const { return c[0] * v.x + c[1] * v.y + c[2] * v.z; }
	Basis operator* (const Basis &o) const { return Basis (xform (o.c[0]), xform (o.c[1]), xform (o.c[2])); }
	Basis transposed () const;
	Basis inverse () const;
	Basis orthonormalized () const;
	Vec3 get_scale () const { return { c[0].length (), c[1].length (), c[2].length () }; }
	Basis scaled_local (Vec3 s) const { return Basis (c[0] * s.x, c[1] * s.y, c[2] * s.z); }
	Quat get_quat () const;
};

struct Transform
{
	Basis basis;
	Vec3 origin;
	Transform () {}
	Transform (const Basis &b, Vec3 o) : basis (b), origin (o) {}
	Vec3 xform (Vec3 v) const { return basis.xform (v) + origin; }
	Transform operator* (const Transform &o) const { return Transform (basis * o.basis, xform (o.origin)); }
	Transform affine_inverse () const;
	static Transform looking_at (Vec3 eye, Vec3 target, Vec3 up = Vec3 (0, 1, 0));
	static Transform trs (Vec3 pos, Vec3 euler_rad, Vec3 scale);
	void to_gl (float *m16) const;	// matrice 4×4 en colonnes
};

struct Mat4
{
	float m[16];	// en colonnes, comme OpenGL
	Mat4 () { for (int i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1.f : 0.f; }
	static Mat4 from (const Transform &t) { Mat4 r; t.to_gl (r.m); return r; }
	static Mat4 perspective (float fovy_deg, float aspect, float znear, float zfar);
	static Mat4 ortho (float l, float r, float b, float t, float n, float f);
	Mat4 operator* (const Mat4 &o) const;
	Vec4 operator* (Vec4 v) const;
	Mat4 inverse () const;
};

struct AABB
{
	Vec3 pos, size;
	bool empty = true;
	void expand (Vec3 p);
	void merge (const AABB &o);
	Vec3 center () const { return pos + size * 0.5f; }
	Vec3 end () const { return pos + size; }
	AABB transformed (const Transform &t) const;
};

constexpr float PI_F = 3.14159265358979f;
constexpr float TAU_F = 6.28318530717959f;
inline float deg2rad (float d) { return d * PI_F / 180.f; }
inline float clampff (float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float lerpff (float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstepf (float a, float b, float x)
{
	if (a == b) return x < a ? 0.f : 1.f;
	float t = clampff ((x - a) / (b - a), 0.f, 1.f);
	return t * t * (3.f - 2.f * t);
}
float move_toward (float from, float to, float delta);
float lerp_angle (float from, float to, float t);
// courbes des Tween de Godot
float ease_out_cubic (float t);
float ease_in_out_sine (float t);
float ease_out_back (float t);
float ease_in_cubic (float t);
