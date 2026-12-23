// Noodle: the small effects. Each has prepare(sampleRate), set…() (once a block) and process (in place).
// Nothing here allocates while playing.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace noodle
{
constexpr float kPi = 3.14159265358979f;
inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1e-9f)); }
// Tiny numbers a dying echo leaves behind are slow on some processors: gone.
inline float tidy (float x) { return std::fabs (x) < 1e-15f ? 0.0f : x; }

// A value that glides to where it's set, so a knob makes no zipper noise.
struct Glide
{
	float now = 0, to = 0, k = 0.002f;
	void prepare (double sr, float seconds = 0.015f) { k = 1.0f - std::exp (-1.0f / (float)(sr * seconds)); }
	void set (float v) { to = v; }
	void jump (float v) { now = to = v; }
	float next () { return now += (to - now) * k; }
};

struct Biquad
{
	float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
	void reset () { z1 = z2 = 0; }
	float tick (float x)
	{
		const float y = b0 * x + z1;
		z1 = tidy (b1 * x - a1 * y + z2);
		z2 = tidy (b2 * x - a2 * y);
		return y;
	}
	void put (double B0, double B1, double B2, double A0, double A1, double A2)
	{
		b0 = (float)(B0 / A0); b1 = (float)(B1 / A0); b2 = (float)(B2 / A0); a1 = (float)(A1 / A0); a2 = (float)(A2 / A0);
	}
	static double clampHz (double hz, double sr) { return std::min (std::max (hz, 10.0), sr * 0.45); }
	void highpass (double hz, double sr, double q = 0.7071)
	{
		const double w = 2 * 3.14159265358979 * clampHz (hz, sr) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
		put ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
	}
	void lowpass (double hz, double sr, double q = 0.7071)
	{
		const double w = 2 * 3.14159265358979 * clampHz (hz, sr) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
		put ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
	}
	void bell (double hz, double sr, double db, double q)
	{
		const double A = std::pow (10.0, db / 40), w = 2 * 3.14159265358979 * clampHz (hz, sr) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
		put (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
	}
	void lowshelf (double hz, double sr, double db)
	{
		const double A = std::pow (10.0, db / 40), w = 2 * 3.14159265358979 * clampHz (hz, sr) / sr, c = std::cos (w), s = std::sin (w) * 0.7071 * std::sqrt (A) * 2 * 0.7071;
		put (A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s), (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
	}
	void highshelf (double hz, double sr, double db)
	{
		const double A = std::pow (10.0, db / 40), w = 2 * 3.14159265358979 * clampHz (hz, sr) / sr, c = std::cos (w), s = std::sin (w) * 0.7071 * std::sqrt (A) * 2 * 0.7071;
		put (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s), (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
	}
};

// Distortion makes tones above what the sample rate can hold; they'd fold back as harsh whistles. So it's
// done at four times the rate, and what doesn't fit is filtered off. Adds 0.3 ms.
class Oversampler
{
public:
	static constexpr int R = 4, T = 16; // times; taps for each phase
	Oversampler ()
	{
		const int n = R * T;
		double sum = 0;
		for (int i = 0; i < n; i++)
		{
			const double x = i - (n - 1) / 2.0, w = 0.42 - 0.5 * std::cos (2 * 3.14159265358979 * (i + 0.5) / n) + 0.08 * std::cos (4 * 3.14159265358979 * (i + 0.5) / n);
			h[i] = (float)(std::sin (3.14159265358979 * x * 0.92 / R) / (3.14159265358979 * x) * w);
			sum += h[i];
		}
		for (auto& v : h) v = (float)(v / sum);
	}
	void reset () { up.fill (0); down.fill (0); pu = pd = 0; }
	template <class F> float tick (float x, F&& f)
	{
		pu = (pu + T - 1) % T;
		up[pu] = up[pu + T] = x;
		float out = 0;
		for (int r = 0; r < R; r++)
		{
			float v = 0;
			for (int k = 0; k < T; k++) v += up[pu + k] * h[k * R + r];
			pd = (pd + R * T - 1) % (R * T);
			down[pd] = down[pd + R * T] = f (v * R);
		}
		for (int k = 0; k < R * T; k++) out += down[pd + k] * h[k];
		return out;
	}

private:
	std::array<float, R * T> h {};
	std::array<float, 2 * T> up {};
	std::array<float, 2 * R * T> down {};
	int pu = 0, pd = 0;
};

// Quiet between notes. Opens at the threshold, closes 6 dB under it, so a dying note doesn't chatter.
class Gate
{
public:
	void prepare (double r) { sr = r; env = 0; g = 0; open = false; }
	// threshold 0…10 (−80…−30 dB), release 0…10 (20…600 ms)
	void set (float threshold, float release) { on = dbToGain (-80 + threshold * 5); off = on * 0.5f; rel = 1 - std::exp (-1.0f / (float)(sr * (0.02 + release * 0.058))); }
	// The gate listens to the clean guitar (key) and turns the sound down before the amp.
	void process (const float* key, float* x, int n)
	{
		const float a = 1 - std::exp (-1.0f / (float)(sr * 0.0005)), d = 1 - std::exp (-1.0f / (float)(sr * 0.03)), up = 1 - std::exp (-1.0f / (float)(sr * 0.001));
		for (int i = 0; i < n; i++)
		{
			const float v = std::fabs (key[i]);
			env += (v - env) * (v > env ? a : d);
			if (env > on) open = true; else if (env < off) open = false;
			g += ((open ? 1.0f : 0.0f) - g) * (open ? up : rel);
			x[i] *= g;
		}
	}
	float gain () const { return g; }

private:
	double sr = 48000;
	float on = 0, off = 0, rel = 0.001f, env = 0, g = 0;
	bool open = false;
};

// An overdrive pedal: the lows kept out of the clipping (so it stays tight), then a tone and a level.
class Drive
{
public:
	void prepare (double r) { sr = r; os.reset (); hp.highpass (650, sr, 0.5); hp.reset (); dc.highpass (25, sr); dc.reset (); lp = 0; gain.prepare (r); level.prepare (r); }
	void set (float drive, float tone, float lvl)
	{
		gain.set (dbToGain (6 + drive * 3.6f));
		level.set (dbToGain (-12 + lvl * 2.4f) * dbToGain (-drive * 0.9f));
		lpK = 1 - std::exp (-2 * kPi * std::min (700.0f * std::pow (12.0f, tone / 10), (float)sr * 0.45f) / (float)sr);
	}
	void process (float* x, int n)
	{
		for (int i = 0; i < n; i++)
		{
			const float g = gain.next (), low = x[i], hi = hp.tick (x[i]);
			float y = os.tick (hi * g, [] (float v) { return v >= 0 ? std::tanh (v) : std::tanh (v * 0.8f) * 1.1f; });
			y = y * 0.6f + low * 0.9f;
			lp += (y - lp) * lpK;
			x[i] = dc.tick (lp) * level.next ();
		}
	}

private:
	double sr = 48000;
	Oversampler os;
	Biquad hp, dc;
	Glide gain, level;
	float lp = 0, lpK = 0.5f;
};

// The amp's tone knobs (5 = as the amp is).
class Tone
{
public:
	void prepare (double r) { sr = r; for (auto* f : {&lo, &mid, &hi}) f->reset (); b = m = t = -1; }
	void set (float bass, float middle, float treble)
	{
		if (bass != b) lo.lowshelf (140, sr, ((b = bass) - 5) * 2.6);
		if (middle != m) mid.bell (650, sr, ((m = middle) - 5) * 2.4, 0.7);
		if (treble != t) hi.highshelf (2600, sr, ((t = treble) - 5) * 2.6);
	}
	void process (float* x, int n) { for (int i = 0; i < n; i++) x[i] = hi.tick (mid.tick (lo.tick (x[i]))); }

private:
	double sr = 48000;
	Biquad lo, mid, hi;
	float b = -1, m = -1, t = -1;
};

// Noodle's own amps, for when no capture is loaded: two tube-like stages with the filters between them that
// give each its character.
class BuiltInAmp
{
public:
	enum Voice { Clean, Crunch, Lead, Bass, Acoustic, kVoices };
	void prepare (double r)
	{
		sr = r; voice = -1;
		for (auto* f : {&pre, &shape, &between, &post, &dc}) f->reset ();
		os.reset (); g1.prepare (r); g2.prepare (r); out.prepare (r);
	}
	void set (int v, float input)
	{
		static const struct { float pre, shapeHz, shapeDb, betweenHz, topHz, g1, span, g2, out; } V[kVoices] = {
			{70, 500, -3, 60, 7500, 2, 18, -6, 5},     // clean
			{110, 800, 3, 130, 6800, 14, 26, 6, -9},   // crunch
			{140, 900, 5, 180, 6200, 24, 26, 16, -10}, // lead
			{30, 700, -2, 28, 5200, 4, 22, -4, 0},    // bass
			{60, 1000, 0, 40, 14000, 0, 12, -14, 17},   // acoustic
		};
		v = std::min (std::max (v, 0), (int)kVoices - 1);
		const auto& c = V[v];
		if (v != voice)
		{
			voice = v;
			pre.highpass (c.pre, sr); shape.bell (c.shapeHz, sr, c.shapeDb, 0.7); between.highpass (c.betweenHz, sr); post.lowpass (c.topHz, sr); dc.highpass (20, sr);
		}
		const float k = input / 10;
		g1.set (dbToGain (c.g1 + c.span * k)); g2.set (dbToGain (c.g2 + 6 * k)); out.set (dbToGain (c.out - 7 * k));
	}
	void process (float* x, int n)
	{
		for (int i = 0; i < n; i++)
		{
			const float a = g1.next (), b = g2.next ();
			float s = shape.tick (pre.tick (x[i])) * a;
			// a stage leans to one side, as a tube does: warmer, even overtones
			s = os.tick (s, [this, b] (float v) {
				const float one = std::tanh (v + 0.18f) - 0.178f;
				last += (one - last) * 0.985f; // (its own small capacitor: softens the very top)
				return std::tanh (last * b * 1.4f) * 0.75f;
			});
			x[i] = dc.tick (post.tick (between.tick (s))) * out.next () * 0.55f;
		}
	}

private:
	double sr = 48000;
	int voice = -1;
	Biquad pre, shape, between, post, dc;
	Oversampler os;
	Glide g1, g2, out;
	float last = 0;
};

// A plain speaker cabinet, for when no cabinet file is loaded.
class BuiltInCab
{
public:
	void prepare (double r)
	{
		f[0].highpass (75, r, 0.9); f[1].bell (120, r, 3, 1.1); f[2].bell (420, r, -4, 0.9); f[3].bell (2600, r, 6, 1.0); f[4].lowpass (4700, r, 0.85); f[5].lowpass (6500, r, 0.7);
		for (auto& b : f) b.reset ();
	}
	void process (float* x, int n) { for (int i = 0; i < n; i++) { float v = x[i]; for (auto& b : f) v = b.tick (v); x[i] = v * 0.8f; } }

private:
	std::array<Biquad, 6> f;
};

class Cuts
{
public:
	void prepare (double r) { sr = r; lo.reset (); hi.reset (); a = b = -1; }
	// lowCut 0…10 (off, then up to 300 Hz), highCut 0…10 (2 kHz up to off)
	void set (float low, float high)
	{
		if (low != a) lo.highpass (low < 0.05f ? 10 : 30 * std::pow (10.0, low / 10), sr), a = low;
		if (high != b) hi.lowpass (high > 9.95f ? sr * 0.45 : 2000 * std::pow (8.0, high / 10), sr), b = high;
	}
	void process (float* x, int n) { for (int i = 0; i < n; i++) x[i] = hi.tick (lo.tick (x[i])); }

private:
	double sr = 48000;
	Biquad lo, hi;
	float a = -1, b = -1;
};

class Delay
{
public:
	void prepare (double r) { sr = r; buf.assign ((size_t)(r * 2.1) + 8, 0.0f); w = 0; lp = hp = 0; time.prepare (r, 0.12f); fb.prepare (r); mix.prepare (r); first = true; }
	void set (float ms, float repeats, float m)
	{
		time.set (std::min (std::max (ms, 20.0f), 2000.0f) * (float)sr / 1000);
		if (first) time.jump (time.to), first = false;
		fb.set (repeats * 0.085f); mix.set (m / 10);
	}
	// in: mono; the repeats are added to both sides
	void process (const float* in, float* L, float* R, int n)
	{
		const int N = (int)buf.size ();
		for (int i = 0; i < n; i++)
		{
			const float d = time.next (), at = (float)w - d + (float)N;
			const int k = (int)at; const float f = at - (float)k;
			const float y = buf[k % N] * (1 - f) + buf[(k + 1) % N] * f;
			lp += (y - lp) * 0.35f; hp += (lp - hp) * 0.012f; // each repeat a little darker, and thinner
			const float s = lp - hp, m = mix.next ();
			buf[w] = tidy (std::tanh (in[i] + s * fb.next ()));
			w = (w + 1) % N;
			L[i] += s * m; R[i] += s * m;
		}
	}
	void clear () { std::fill (buf.begin (), buf.end (), 0.0f); lp = hp = 0; }

private:
	double sr = 48000;
	std::vector<float> buf;
	int w = 0;
	float lp = 0, hp = 0;
	bool first = true;
	Glide time, fb, mix;
};

// A room: eight echoes feeding each other, mixed so no two are alike.
class Reverb
{
public:
	void prepare (double r)
	{
		sr = r;
		static const int ms10[8] = {297, 371, 411, 437, 533, 599, 677, 731};
		for (int k = 0; k < 8; k++) { line[k].assign ((size_t)(ms10[k] * r / 10000) | 1, 0.0f); pos[k] = 0; lp[k] = 0; }
		pre.assign ((size_t)(r * 0.012) + 1, 0.0f); pp = 0; mix.prepare (r); dc.highpass (120, r); dc.reset (); set (3, 0);
	}
	void set (float size, float m)
	{
		const float t60 = 0.35f * std::pow (12.0f, size / 10); // 0.35 … 4.2 s
		for (int k = 0; k < 8; k++) g[k] = std::pow (10.0f, -3.0f * (float)line[k].size () / (float)(sr * t60));
		damp = 0.55f - size * 0.02f; mix.set (m / 10);
	}
	void process (const float* in, float* L, float* R, int n)
	{
		for (int i = 0; i < n; i++)
		{
			const float x0 = pre[pp]; pre[pp] = dc.tick (in[i]); pp = (pp + 1) % (int)pre.size ();
			float v[8], sum = 0;
			for (int k = 0; k < 8; k++) { lp[k] = tidy (lp[k] + (line[k][pos[k]] - lp[k]) * damp); v[k] = lp[k] * g[k]; sum += v[k]; }
			sum *= 0.25f;
			const float m = mix.next () * 0.9f;
			for (int k = 0; k < 8; k++) { line[k][pos[k]] = v[(k + 3) % 8] - sum + x0 * 0.4f; if (++pos[k] >= (int)line[k].size ()) pos[k] = 0; }
			L[i] += (v[0] - v[2] + v[4] - v[6] + v[1] * 0.5f) * m; R[i] += (v[1] - v[3] + v[5] - v[7] + v[0] * 0.5f) * m;
		}
	}

private:
	double sr = 48000;
	std::vector<float> line[8], pre;
	int pos[8] {}, pp = 0;
	float lp[8] {}, g[8] {}, damp = 0.5f;
	Glide mix;
	Biquad dc;
};
} // namespace noodle
