// texture.h -- textures GL : PNG (libpng), images faites en mémoire, cible de rendu.
#pragma once
#include <GLES3/gl3.h>
#include <memory>
#include <string>
#include <vector>

struct Texture
{
	GLuint id = 0;
	int w = 0, h = 0;
	bool srgb = false;
	~Texture ();
};
using TexRef = std::shared_ptr<Texture>;

struct Image
{
	int w = 0, h = 0;
	std::vector<unsigned char> px;	// RGBA8, ligne du haut d'abord
	bool load_png (const std::string &path);
	bool save_png (const std::string &path) const;
};

namespace Tex {
// PNG du disque ; srgb : couleur (convertie en linéaire par le GPU), sinon données ; mise en cache par chemin
TexRef load (const std::string &path, bool srgb = true, bool mipmaps = true);
TexRef from_image (const Image &img, bool srgb, bool mipmaps, bool linear_filter = true, bool repeat = true);
TexRef from_r8 (int w, int h, const unsigned char *data, bool linear_filter = true);
TexRef from_rf (int w, int h, const float *data);	// masque flottant (comme FORMAT_RF)
void update_rf (const TexRef &t, const float *data);
TexRef white ();
TexRef black ();
void set_filter (const TexRef &t, bool linear, bool mipmaps);
void set_wrap (const TexRef &t, bool repeat);
}
