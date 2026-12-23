// The tuner: the note you're playing, from the clean guitar. Finds the shortest stretch of sound that repeats
// (McLeod's pitch method), from a 5-string bass's low B (31 Hz) to high up a ukulele.
#pragma once
#include "dsp.h"
#include <atomic>

namespace noodle
{
struct Pitch { float hz = 0, sure = 0; };

class Tuner
{
public:
	void prepare (double sr)
	{
		step = std::max (1, (int)std::round (sr / 12000)); rate = sr / step; lp1.lowpass (1600, sr); lp2.lowpass (1600, sr); lp1.reset (); lp2.reset ();
		phase = 0; for (auto& v : ring) v.store (0, std::memory_order_relaxed);
		head.store (0);
	}
	// audio thread
	void feed (const float* x, int n)
	{
		uint32_t h = head.load (std::memory_order_relaxed);
		for (int i = 0; i < n; i++)
		{
			const float v = lp2.tick (lp1.tick (x[i]));
			if (++phase >= step) { phase = 0; ring[h & (N - 1)].store (v, std::memory_order_relaxed); h++; }
		}
		head.store (h, std::memory_order_release);
	}
	// any other thread
	Pitch read () const
	{
		constexpr int W = 2048; // about 170 ms
		static thread_local float x[W], nsdf[W / 2];
		const uint32_t h = head.load (std::memory_order_acquire);
		float peak = 0;
		for (int i = 0; i < W; i++) { x[i] = ring[(h - W + (uint32_t)i) & (N - 1)].load (std::memory_order_relaxed); peak = std::max (peak, std::fabs (x[i])); }
		if (peak < 0.0015f) return {};
		const int maxLag = std::min (W / 2 - 2, (int)(rate / 27)), minLag = std::max (3, (int)(rate / 1100));
		for (int t = 0; t <= maxLag; t++)
		{
			double a = 0, m = 0;
			for (int i = 0; i + t < W; i++) { a += x[i] * x[i + t]; m += x[i] * x[i] + x[i + t] * x[i + t]; }
			nsdf[t] = m > 0 ? (float)(2 * a / m) : 0;
		}
		// the peaks after it first dips below zero; the first about as good as the best is the note
		int t = 1; while (t < maxLag && nsdf[t] > 0) t++;
		struct Pk { float at, v; } pk[64]; int np = 0; float best = 0;
		while (t < maxLag && np < 64)
		{
			while (t < maxLag && nsdf[t] <= 0) t++;
			int top = t;
			while (t < maxLag && nsdf[t] > 0) { if (nsdf[t] > nsdf[top]) top = t; t++; }
			if (top <= minLag || top >= maxLag - 1) continue;
			const float l = nsdf[top - 1], c = nsdf[top], r = nsdf[top + 1], den = l - 2 * c + r, d = std::fabs (den) > 1e-9f ? 0.5f * (l - r) / den : 0;
			pk[np++] = {(float)top + d, c - 0.25f * (l - r) * d}; best = std::max (best, pk[np - 1].v);
		}
		for (int k = 0; k < np; k++) if (pk[k].v >= best * 0.93f && pk[k].v > 0.6f) return {(float)(rate / pk[k].at), pk[k].v};
		return {};
	}

private:
	static constexpr uint32_t N = 8192;
	std::atomic<float> ring[N] {};
	std::atomic<uint32_t> head {0};
	Biquad lp1, lp2;
	int step = 4, phase = 0;
	double rate = 12000;
};
} // namespace noodle
