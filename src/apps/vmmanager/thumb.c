/*
 * thumb.c -- Machines virtuelles : la miniature de l'écran (thumb.h).
 */
#include "thumb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* un entier du texte de l'en-tête PPM (les commentaires « # » sautés) -> -1 : fin */
static long ppm_int (const unsigned char *b, size_t n, size_t *at)
{
	size_t i = *at;
	for (;;)
	{
		while (i < n && (b[i] == ' ' || b[i] == '\t' || b[i] == '\r' || b[i] == '\n'))
			i++;
		if (i < n && b[i] == '#')
		{
			while (i < n && b[i] != '\n')
				i++;
			continue;
		}
		break;
	}
	if (i >= n || b[i] < '0' || b[i] > '9')
		return -1;
	long v = 0;
	while (i < n && b[i] >= '0' && b[i] <= '9' && v < 100000)
		v = v * 10 + (b[i++] - '0');
	*at = i;
	return v;
}

static void le16 (unsigned char *p, unsigned v) { p[0] = (unsigned char) v; p[1] = (unsigned char) (v >> 8); }
static void le32 (unsigned char *p, unsigned v) { le16 (p, v & 0xFFFF); le16 (p + 2, v >> 16); }

unsigned char *thumb_ppm_to_bmp (const char *path, int maxw, int maxh, size_t *bytes, int *w, int *h, int *sw, int *sh)
{
	FILE *f = fopen (path, "rb");
	if (!f)
		return 0;
	fseek (f, 0, SEEK_END);
	long size = ftell (f);
	fseek (f, 0, SEEK_SET);
	if (size < 16 || size > 64l * 1024 * 1024)
	{
		fclose (f);
		return 0;
	}
	unsigned char *b = (unsigned char *) malloc ((size_t) size);
	size_t n = b ? fread (b, 1, (size_t) size, f) : 0;
	fclose (f);
	if (!b || n < 16 || b[0] != 'P' || b[1] != '6')
	{
		free (b);
		return 0;
	}
	size_t at = 2;
	long iw = ppm_int (b, n, &at), ih = ppm_int (b, n, &at), mx = ppm_int (b, n, &at);
	at++;					/* (un blanc, puis les pixels) */
	if (iw <= 0 || ih <= 0 || mx != 255 || at + (size_t) (iw * ih * 3) > n || maxw <= 0 || maxh <= 0)
	{
		free (b);
		return 0;
	}
	const unsigned char *px = b + at;
	/* la taille de la miniature : dans maxw × maxh, proportions gardées, jamais agrandie */
	long tw = maxw, th = ih * maxw / iw;
	if (th > maxh)
	{
		th = maxh;
		tw = iw * maxh / ih;
	}
	if (tw > iw) { tw = iw; th = ih; }
	if (tw < 1) tw = 1;
	if (th < 1) th = 1;
	size_t row = ((size_t) tw * 3 + 3) & ~(size_t) 3;
	size_t total = 54 + row * (size_t) th;
	unsigned char *o = (unsigned char *) calloc (1, total);
	if (!o)
	{
		free (b);
		return 0;
	}
	o[0] = 'B';
	o[1] = 'M';
	le32 (o + 2, (unsigned) total);
	le32 (o + 10, 54);
	le32 (o + 14, 40);
	le32 (o + 18, (unsigned) tw);
	le32 (o + 22, (unsigned) th);		/* (positif : les lignes de bas en haut) */
	le16 (o + 26, 1);
	le16 (o + 28, 24);
	le32 (o + 34, (unsigned) (row * (size_t) th));
	/* chaque point : la moyenne du bloc de l'écran qu'il couvre */
	for (long y = 0; y < th; y++)
	{
		long y0 = y * ih / th, y1 = (y + 1) * ih / th;
		if (y1 <= y0) y1 = y0 + 1;
		unsigned char *d = o + 54 + row * (size_t) (th - 1 - y);
		for (long x = 0; x < tw; x++)
		{
			long x0 = x * iw / tw, x1 = (x + 1) * iw / tw;
			if (x1 <= x0) x1 = x0 + 1;
			/* (au plus 4 × 4 échantillons par point : assez pour une miniature, et rapide) */
			long sy = (y1 - y0 + 3) / 4, sx = (x1 - x0 + 3) / 4;
			if (sy < 1) sy = 1;
			if (sx < 1) sx = 1;
			unsigned long r = 0, g = 0, bl = 0, k = 0;
			for (long yy = y0; yy < y1; yy += sy)
				for (long xx = x0; xx < x1; xx += sx)
				{
					const unsigned char *s = px + ((size_t) yy * (size_t) iw + (size_t) xx) * 3;
					r += s[0];
					g += s[1];
					bl += s[2];
					k++;
				}
			d[x * 3] = (unsigned char) (bl / k);
			d[x * 3 + 1] = (unsigned char) (g / k);
			d[x * 3 + 2] = (unsigned char) (r / k);
		}
	}
	free (b);
	*bytes = total;
	*w = (int) tw;
	*h = (int) th;
	if (sw) *sw = (int) iw;
	if (sh) *sh = (int) ih;
	return o;
}
