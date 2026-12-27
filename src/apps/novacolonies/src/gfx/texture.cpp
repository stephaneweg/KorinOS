// texture.cpp -- voir texture.h.
#include "gfx/texture.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <png.h>

Texture::~Texture ()
{
	if (id) glDeleteTextures (1, &id);
}

bool Image::load_png (const std::string &path)
{
	png_image im;
	memset (&im, 0, sizeof im);
	im.version = PNG_IMAGE_VERSION;
	if (!png_image_begin_read_from_file (&im, path.c_str ())) return false;
	im.format = PNG_FORMAT_RGBA;
	w = (int) im.width;
	h = (int) im.height;
	px.resize ((size_t) w * h * 4);
	if (!png_image_finish_read (&im, nullptr, px.data (), 0, nullptr))
	{
		png_image_free (&im);
		return false;
	}
	return true;
}

bool Image::save_png (const std::string &path) const
{
	png_image im;
	memset (&im, 0, sizeof im);
	im.version = PNG_IMAGE_VERSION;
	im.width = (png_uint_32) w;
	im.height = (png_uint_32) h;
	im.format = PNG_FORMAT_RGBA;
	return png_image_write_to_file (&im, path.c_str (), 0, px.data (), 0, nullptr) != 0;
}

namespace Tex {
static std::map<std::string, TexRef> s_cache;

static TexRef make (int w, int h)
{
	auto t = std::make_shared<Texture> ();
	t->w = w;
	t->h = h;
	glGenTextures (1, &t->id);
	glBindTexture (GL_TEXTURE_2D, t->id);
	return t;
}

void set_filter (const TexRef &t, bool linear, bool mipmaps)
{
	glBindTexture (GL_TEXTURE_2D, t->id);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? (mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR) : (mipmaps ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST));
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
}

void set_wrap (const TexRef &t, bool repeat)
{
	glBindTexture (GL_TEXTURE_2D, t->id);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
}

TexRef from_image (const Image &img, bool srgb, bool mipmaps, bool linear_filter, bool repeat)
{
	TexRef t = make (img.w, img.h);
	t->srgb = srgb;
	glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D (GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.px.data ());
	if (mipmaps) glGenerateMipmap (GL_TEXTURE_2D);
	set_filter (t, linear_filter, mipmaps);
	set_wrap (t, repeat);
	return t;
}

TexRef load (const std::string &path, bool srgb, bool mipmaps)
{
	std::string key = path + (srgb ? "#s" : "#l");
	auto it = s_cache.find (key);
	if (it != s_cache.end ()) return it->second;
	Image img;
	if (!img.load_png (path))
	{
		fprintf (stderr, "texture introuvable : %s\n", path.c_str ());
		return white ();
	}
	TexRef t = from_image (img, srgb, mipmaps);
	s_cache[key] = t;
	return t;
}

TexRef from_r8 (int w, int h, const unsigned char *data, bool linear_filter)
{
	TexRef t = make (w, h);
	glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D (GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, data);
	set_filter (t, linear_filter, false);
	set_wrap (t, false);
	return t;
}

TexRef from_rf (int w, int h, const float *data)
{
	TexRef t = make (w, h);
	glTexImage2D (GL_TEXTURE_2D, 0, GL_R16F, w, h, 0, GL_RED, GL_FLOAT, data);
	set_filter (t, true, false);
	set_wrap (t, false);
	return t;
}

void update_rf (const TexRef &t, const float *data)
{
	glBindTexture (GL_TEXTURE_2D, t->id);
	glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, t->w, t->h, GL_RED, GL_FLOAT, data);
}

static TexRef solid (unsigned char v)
{
	Image img;
	img.w = img.h = 1;
	img.px = { v, v, v, 255 };
	return from_image (img, false, false, false, true);
}

TexRef white ()
{
	static TexRef t;
	if (!t) t = solid (255);
	return t;
}

TexRef black ()
{
	static TexRef t;
	if (!t) t = solid (0);
	return t;
}
}
