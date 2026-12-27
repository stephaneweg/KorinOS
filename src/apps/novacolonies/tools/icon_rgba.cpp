// icon_rgba.cpp -- une image PNG -> l'icône d'une app de Korin (icon.rgba), au format de tools/craft/icon_rgba.py
// du dépôt de Korin : 'ARIC', u16 version 1, u16 n ; n entrées (u16 côté, u16 0, u32 décalage) ; puis les pixels de
// chaque taille, 0xAARRGGBB petit-boutistes, alpha prémultiplié. Réduction par moyenne de zone (pas de PIL ici).
//   g++ -O2 tools/icon_rgba.cpp -lpng16 -lz -o /tmp/icon_rgba && /tmp/icon_rgba image.png icon.rgba
#include <png.h>
#include <cstdint>
#include <cstdio>
#include <vector>

int main (int argc, char **argv)
{
	if (argc < 3) { fprintf (stderr, "usage : icon_rgba image.png icon.rgba\n"); return 1; }
	png_image img = {};
	img.version = PNG_IMAGE_VERSION;
	if (!png_image_begin_read_from_file (&img, argv[1])) { fprintf (stderr, "%s illisible\n", argv[1]); return 1; }
	img.format = PNG_FORMAT_RGBA;
	std::vector<uint8_t> src (PNG_IMAGE_SIZE (img));
	if (!png_image_finish_read (&img, nullptr, src.data (), 0, nullptr)) return 1;
	int W = img.width, H = img.height;
	const int sizes[] = { 16, 20, 24, 26, 30, 32, 36, 38, 40, 44, 48, 64 };
	const int n = sizeof sizes / sizeof sizes[0];
	std::vector<uint8_t> out = { 'A', 'R', 'I', 'C', 1, 0, (uint8_t) n, 0 };
	auto put16 = [&] (unsigned v) { out.push_back (v & 255); out.push_back (v >> 8); };
	auto put32 = [&] (uint32_t v) { for (int i = 0; i < 4; i++) out.push_back ((v >> (8 * i)) & 255); };
	uint32_t off = 8 + 8 * n;
	for (int s : sizes) { put16 (s); put16 (0); put32 (off); off += s * s * 4; }
	for (int s : sizes)
		for (int y = 0; y < s; y++)
			for (int x = 0; x < s; x++)
			{
				// moyenne de la zone source, en couleurs prémultipliées
				int x0 = x * W / s, x1 = (x + 1) * W / s, y0 = y * H / s, y1 = (y + 1) * H / s;
				double r = 0, g = 0, b = 0, a = 0;
				int cnt = 0;
				for (int yy = y0; yy < y1; yy++)
					for (int xx = x0; xx < x1; xx++)
					{
						const uint8_t *p = &src[(yy * W + xx) * 4];
						double al = p[3] / 255.0;
						r += p[0] * al; g += p[1] * al; b += p[2] * al; a += p[3];
						cnt++;
					}
				if (!cnt) cnt = 1;
				uint32_t A = (uint32_t) (a / cnt + 0.5), R = (uint32_t) (r / cnt + 0.5), G = (uint32_t) (g / cnt + 0.5), B = (uint32_t) (b / cnt + 0.5);
				put32 ((A << 24) | (R << 16) | (G << 8) | B);
			}
	FILE *f = fopen (argv[2], "wb");
	if (!f) return 1;
	fwrite (out.data (), 1, out.size (), f);
	fclose (f);
	return 0;
}
