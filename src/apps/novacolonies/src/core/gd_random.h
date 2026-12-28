// gd_random.h -- le RandomNumberGenerator (PCG32, core/math/random_pcg.h) et le FastNoiseLite de Godot 4, aux mêmes
// résultats que dans le jeu Godot : une même graine donne la même galaxie et les mêmes cases.
#pragma once
#include <cmath>
#include <cstdint>
#include "FastNoiseLite.h"

struct GdRng
{
	uint64_t state = 0, inc = 0;
	static constexpr uint64_t DEFAULT_INC = 1442695040888963407ULL;
	static constexpr uint64_t DEFAULT_SEED = 12047754176567800795ULL;

	GdRng (uint64_t s = DEFAULT_SEED) { seed (s); }
	uint32_t next ()
	{
		uint64_t old = state;
		state = old * 6364136223846793005ULL + (inc | 1);
		uint32_t xs = (uint32_t) (((old >> 18u) ^ old) >> 27u);
		uint32_t rot = (uint32_t) (old >> 59u);
		return (xs >> rot) | (xs << ((-rot) & 31));
	}
	void seed (uint64_t s)
	{
		state = 0;
		inc = (DEFAULT_INC << 1u) | 1u;
		next ();
		state += s;
		next ();
	}
	uint32_t bounded (uint32_t bound)
	{
		uint32_t threshold = -bound % bound;
		for (;;)
		{
			uint32_t r = next ();
			if (r >= threshold) return r % bound;
		}
	}
	// rng.randi()
	int64_t randi () { return (int64_t) next (); }
	// rng.randf() (float de 32 bits, comme Godot)
	double randf ()
	{
		uint32_t p = next ();
		if (p == 0) return 0;
		return (double) (float) ldexpf ((float) (next () | 0x80000001u), -32 - __builtin_clz (p));
	}
	// rng.randf_range(a, b) (calcul en float, comme Godot)
	double randf_range (double a, double b) { return (double) ((float) randf () * ((float) b - (float) a) + (float) a); }
	// rng.randfn() (Box-Muller sur des float, comme Godot)
	double randfn (double mean = 0.0, double dev = 1.0)
	{
		float temp = (float) randf ();
		if (temp < 1e-5f) temp += 1e-5f;
		return mean + dev * (std::cos (6.2831853f * (float) randf ()) * std::sqrt (-2.0 * std::log (temp)));
	}
	// rng.randi_range(a, b)
	int64_t randi_range (int a, int b)
	{
		if (a == b) return a;
		return (int64_t) bounded ((uint32_t) std::abs (a - b) + 1u) + (a < b ? a : b);
	}
};

// FastNoiseLite de Godot (réglages par défaut : OpenSimplex2S, FBM 5 octaves, lacunarité 2, gain 0,5)
struct GdNoise
{
	fastnoiselite::FastNoiseLite n;
	GdNoise (int seed, float frequency, fastnoiselite::FastNoiseLite::NoiseType type = fastnoiselite::FastNoiseLite::NoiseType_OpenSimplex2S)
	{
		n.SetNoiseType (type);
		n.SetSeed (seed);
		n.SetFrequency (frequency);
		n.SetFractalType (fastnoiselite::FastNoiseLite::FractalType_FBm);
		n.SetFractalOctaves (5);
		n.SetFractalLacunarity (2);
		n.SetFractalGain (0.5f);
		n.SetFractalWeightedStrength (0);
		n.SetFractalPingPongStrength (2);
	}
	double get2 (double x, double y) const { return n.GetNoise ((float) x, (float) y); }
	double get3 (double x, double y, double z) const { return n.GetNoise ((float) x, (float) y, (float) z); }
};

// hash() d'un String de Godot (djb2 sur les points de code)
inline uint32_t gd_string_hash (const char *s)
{
	uint32_t h = 5381;
	const unsigned char *p = (const unsigned char *) s;
	while (*p)
	{
		uint32_t c = *p++;
		if (c >= 0x80)
		{
			int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
			c &= 0x3F >> n;
			for (int k = 0; k < n && *p; k++) c = c << 6 | (*p++ & 0x3F);
		}
		h = ((h << 5) + h) + c;
	}
	return h;
}

// snappedf (v, pas)
inline double snappedf (double v, double step) { return step != 0 ? std::floor (v / step + 0.5) * step : v; }
