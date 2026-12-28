// math3d.cpp -- voir math3d.h.
#include "gfx/math3d.h"
#include <cstdlib>
#include <cstring>

Vec3 Vec3::rotated (Vec3 axis, float angle) const { return Basis (axis.normalized (), angle).xform (*this); }

float srgb_to_linear (float c) { return c <= 0.04045f ? c / 12.92f : std::pow ((c + 0.055f) / 1.055f, 2.4f); }
float linear_to_srgb (float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow (c, 1.f / 2.4f) - 0.055f; }

Color Color::html (const char *s)
{
	if (*s == '#') s++;
	unsigned v = (unsigned) strtoul (s, nullptr, 16);
	if (strlen (s) >= 8) return { ((v >> 24) & 255) / 255.f, ((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f };
	return hex (v);
}

Vec3 Color::linear () const { return { srgb_to_linear (r), srgb_to_linear (g), srgb_to_linear (b) }; }

unsigned Color::to_rgb () const
{
	auto c = [] (float v) { return (unsigned) std::lround (clampff (v, 0, 1) * 255.f); };
	return c (r) << 16 | c (g) << 8 | c (b);
}

// ---------------------------------------------------------------- Quat

Quat Quat::axis_angle (Vec3 a, float angle)
{
	float s = std::sin (angle * 0.5f);
	return Quat (a.x * s, a.y * s, a.z * s, std::cos (angle * 0.5f));
}

Quat Quat::between (Vec3 from, Vec3 to)
{
	Vec3 c = from.cross (to);
	float d = from.dot (to);
	if (d < -0.999999f)
	{
		Vec3 axis = Vec3 (1, 0, 0).cross (from);
		if (axis.length () < 1e-4f) axis = Vec3 (0, 1, 0).cross (from);
		return axis_angle (axis.normalized (), PI_F);
	}
	float s = std::sqrt ((1.f + d) * 2.f);
	float rs = 1.f / s;
	return Quat (c.x * rs, c.y * rs, c.z * rs, s * 0.5f);
}

Quat Quat::operator* (Quat o) const
{
	return Quat (w * o.x + x * o.w + y * o.z - z * o.y, w * o.y + y * o.w + z * o.x - x * o.z, w * o.z + z * o.w + x * o.y - y * o.x,
		w * o.w - x * o.x - y * o.y - z * o.z);
}

Vec3 Quat::rotate (Vec3 v) const { return Basis (*this).xform (v); }

Quat Quat::normalized () const
{
	float l = std::sqrt (x * x + y * y + z * z + w * w);
	return l > 0 ? Quat (x / l, y / l, z / l, w / l) : Quat ();
}

Quat Quat::slerp (Quat o, float t) const
{
	float d = x * o.x + y * o.y + z * o.z + w * o.w;
	if (d < 0)
	{
		o = Quat (-o.x, -o.y, -o.z, -o.w);
		d = -d;
	}
	if (d > 0.9995f) return Quat (x + (o.x - x) * t, y + (o.y - y) * t, z + (o.z - z) * t, w + (o.w - w) * t).normalized ();
	float th = std::acos (d), s = std::sin (th);
	float a = std::sin ((1 - t) * th) / s, b = std::sin (t * th) / s;
	return Quat (x * a + o.x * b, y * a + o.y * b, z * a + o.z * b, w * a + o.w * b);
}

// ---------------------------------------------------------------- Basis

Basis::Basis (Quat q)
{
	float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
	float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
	c[0] = Vec3 (1 - 2 * (yy + zz), 2 * (xy + wz), 2 * (xz - wy));
	c[1] = Vec3 (2 * (xy - wz), 1 - 2 * (xx + zz), 2 * (yz + wx));
	c[2] = Vec3 (2 * (xz + wy), 2 * (yz - wx), 1 - 2 * (xx + yy));
}

Basis Basis::from_euler (Vec3 e)
{
	// Godot : rotation = Y * X * Z
	return Basis (Vec3 (0, 1, 0), e.y) * Basis (Vec3 (1, 0, 0), e.x) * Basis (Vec3 (0, 0, 1), e.z);
}

Basis Basis::looking_at (Vec3 dir, Vec3 up)
{
	Vec3 z = (-dir).normalized ();
	Vec3 x = up.cross (z);
	if (x.length () < 1e-5f) x = Vec3 (1, 0, 0).cross (z);
	x = x.normalized ();
	Vec3 y = z.cross (x);
	return Basis (x, y, z);
}

Basis Basis::transposed () const
{
	return Basis (Vec3 (c[0].x, c[1].x, c[2].x), Vec3 (c[0].y, c[1].y, c[2].y), Vec3 (c[0].z, c[1].z, c[2].z));
}

Basis Basis::inverse () const
{
	Vec3 a = c[0], b = c[1], d = c[2];
	Vec3 r0 = b.cross (d), r1 = d.cross (a), r2 = a.cross (b);
	float det = a.dot (r0);
	if (std::fabs (det) < 1e-12f) return Basis ();
	float id = 1.f / det;
	// lignes de l'inverse = r0, r1, r2
	return Basis (r0 * id, r1 * id, r2 * id).transposed ();
}

Basis Basis::orthonormalized () const
{
	Vec3 x = c[0].normalized ();
	Vec3 y = (c[1] - x * x.dot (c[1])).normalized ();
	Vec3 z = x.cross (y);
	return Basis (x, y, z);
}

Quat Basis::get_quat () const
{
	Basis o = orthonormalized ();
	float m00 = o.c[0].x, m11 = o.c[1].y, m22 = o.c[2].z;
	float tr = m00 + m11 + m22;
	Quat q;
	if (tr > 0)
	{
		float s = std::sqrt (tr + 1.f) * 2;
		q = Quat ((o.c[1].z - o.c[2].y) / s, (o.c[2].x - o.c[0].z) / s, (o.c[0].y - o.c[1].x) / s, 0.25f * s);
	}
	else if (m00 > m11 && m00 > m22)
	{
		float s = std::sqrt (1.f + m00 - m11 - m22) * 2;
		q = Quat (0.25f * s, (o.c[1].x + o.c[0].y) / s, (o.c[2].x + o.c[0].z) / s, (o.c[1].z - o.c[2].y) / s);
	}
	else if (m11 > m22)
	{
		float s = std::sqrt (1.f + m11 - m00 - m22) * 2;
		q = Quat ((o.c[1].x + o.c[0].y) / s, 0.25f * s, (o.c[2].y + o.c[1].z) / s, (o.c[2].x - o.c[0].z) / s);
	}
	else
	{
		float s = std::sqrt (1.f + m22 - m00 - m11) * 2;
		q = Quat ((o.c[2].x + o.c[0].z) / s, (o.c[2].y + o.c[1].z) / s, 0.25f * s, (o.c[0].y - o.c[1].x) / s);
	}
	return q.normalized ();
}

// ---------------------------------------------------------------- Transform

Transform Transform::affine_inverse () const
{
	Basis bi = basis.inverse ();
	return Transform (bi, bi.xform (-origin));
}

Transform Transform::looking_at (Vec3 eye, Vec3 target, Vec3 up)
{
	return Transform (Basis::looking_at (target - eye, up), eye);
}

Transform Transform::trs (Vec3 pos, Vec3 e, Vec3 s)
{
	return Transform (Basis::from_euler (e).scaled_local (s), pos);
}

void Transform::to_gl (float *m) const
{
	for (int i = 0; i < 3; i++)
	{
		m[i * 4 + 0] = basis.c[i].x;
		m[i * 4 + 1] = basis.c[i].y;
		m[i * 4 + 2] = basis.c[i].z;
		m[i * 4 + 3] = 0;
	}
	m[12] = origin.x;
	m[13] = origin.y;
	m[14] = origin.z;
	m[15] = 1;
}

// ---------------------------------------------------------------- Mat4

Mat4 Mat4::perspective (float fovy, float aspect, float n, float f)
{
	Mat4 r;
	float t = 1.f / std::tan (deg2rad (fovy) * 0.5f);
	memset (r.m, 0, sizeof r.m);
	r.m[0] = t / aspect;
	r.m[5] = t;
	r.m[10] = (f + n) / (n - f);
	r.m[11] = -1;
	r.m[14] = 2 * f * n / (n - f);
	return r;
}

Mat4 Mat4::ortho (float l, float rr, float b, float t, float n, float f)
{
	Mat4 r;
	r.m[0] = 2 / (rr - l);
	r.m[5] = 2 / (t - b);
	r.m[10] = -2 / (f - n);
	r.m[12] = -(rr + l) / (rr - l);
	r.m[13] = -(t + b) / (t - b);
	r.m[14] = -(f + n) / (f - n);
	return r;
}

Mat4 Mat4::operator* (const Mat4 &o) const
{
	Mat4 r;
	for (int c = 0; c < 4; c++)
		for (int rr = 0; rr < 4; rr++)
		{
			float s = 0;
			for (int k = 0; k < 4; k++) s += m[k * 4 + rr] * o.m[c * 4 + k];
			r.m[c * 4 + rr] = s;
		}
	return r;
}

Vec4 Mat4::operator* (Vec4 v) const
{
	return Vec4 (m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w, m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
		m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w, m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w);
}

Mat4 Mat4::inverse () const
{
	const float *a = m;
	float inv[16];
	inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
	inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
	inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
	inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
	inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
	inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
	inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
	inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
	inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
	inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
	inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
	inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
	inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
	inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
	inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
	inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
	float det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
	Mat4 r;
	if (std::fabs (det) < 1e-20f) return r;
	for (int i = 0; i < 16; i++) r.m[i] = inv[i] / det;
	return r;
}

// ---------------------------------------------------------------- AABB

void AABB::expand (Vec3 p)
{
	if (empty)
	{
		pos = p;
		size = Vec3 ();
		empty = false;
		return;
	}
	Vec3 e = end ();
	pos = Vec3 (std::min (pos.x, p.x), std::min (pos.y, p.y), std::min (pos.z, p.z));
	e = Vec3 (std::max (e.x, p.x), std::max (e.y, p.y), std::max (e.z, p.z));
	size = e - pos;
}

void AABB::merge (const AABB &o)
{
	if (o.empty) return;
	expand (o.pos);
	expand (o.end ());
}

AABB AABB::transformed (const Transform &t) const
{
	AABB r;
	if (empty) return r;
	for (int i = 0; i < 8; i++)
	{
		Vec3 p (i & 1 ? pos.x + size.x : pos.x, i & 2 ? pos.y + size.y : pos.y, i & 4 ? pos.z + size.z : pos.z);
		r.expand (t.xform (p));
	}
	return r;
}

float move_toward (float from, float to, float delta)
{
	return std::fabs (to - from) <= delta ? to : from + (to > from ? delta : -delta);
}

float lerp_angle (float from, float to, float t)
{
	float d = std::fmod (to - from, TAU_F);
	float dist = std::fmod (2.f * d, TAU_F) - d;
	return from + dist * t;
}

float ease_out_cubic (float t) { t -= 1; return t * t * t + 1; }
float ease_in_cubic (float t) { return t * t * t; }
float ease_in_out_sine (float t) { return -(std::cos (PI_F * t) - 1) / 2; }
float ease_out_back (float t)
{
	const float c1 = 1.70158f, c3 = c1 + 1;
	t -= 1;
	return 1 + c3 * t * t * t + c1 * t * t;
}
