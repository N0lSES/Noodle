// Between an input and an output that each keep their own time. What's been made waits in a short queue, read
// a hair faster or slower so it never runs dry and never grows; two different sample rates are the same thing.
//
// It watches the least that was ever waiting, half a second at a time, and steers that to a small margin: a PC
// whose sound arrives unevenly gets a longer queue by itself, one that's steady keeps a short one.
//
// Sound comes in blocks, and as two clocks slide past each other a block that always came just before it was
// needed starts coming just after. So a block that has only just arrived counts for nothing yet, one that's
// due any moment counts whole: that measure has no jump in it.
#pragma once
#include <algorithm>
#include <vector>

namespace noodle
{
class Queue
{
public:
	void prepare (double inRate, double outRate, double first)
	{
		base = inRate / outRate; rate = inRate; window = outRate / 2; want = first; margin = first;
		L.assign (1 << 15, 0); R = L; at = 1; have = 1; bend = lean = 0; seen = 0; least = 1e9; average = first; filling = true;
	}
	double waiting () const { return (double)have - at; }
	double kept () const { return average; } // usually left over after a read: delay
	void push (const float* l, const float* r, int n, double when) // seconds, any clock
	{
		block = n; came = when;
		if (have + n + 8 > (int)L.size ()) { have = 1; at = 1; filling = true; }
		std::copy (l, l + n, L.begin () + have); std::copy (r, r + n, R.begin () + have); have += n;
	}
	bool pull (float* l, float* r, int n, double when) // false: it ran dry
	{
		const double need = n * base, left = waiting () - need, sure = left - block * (1 - std::min (1.0, std::max (0.0, (when - came) * rate / std::max (1, block))));
		if (filling && (left < 2 || sure < want)) { std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f); return true; }
		filling = false;
		average += (left - average) * 0.02; least = std::min (least, sure); seen += n;
		if (sure > want * 4 + need * 2 + rate * 0.02) { at += sure - want; average = want; least = 1e9; seen = 0; } // (far behind, after a hiccup: catch up at once)
		if (seen >= window)
		{
			// `lean` learns how far apart the two clocks are; `bend` puts right what's off now, over a second or two.
			const double off = std::min (std::max (least - margin, -rate * 0.01), rate * 0.01) / rate;
			lean = std::min (std::max (lean + off * 0.08, -0.003), 0.003); bend = std::min (std::max (lean + off * 0.5, -0.005), 0.005);
			seen = 0; least = 1e9;
		}
		const double step = base * (1 + bend);
		bool full = true;
		for (int i = 0; i < n; i++)
		{
			const int k = (int)at;
			if (k + 2 >= have) { full = false; l[i] = r[i] = 0; continue; }
			const float t = (float)(at - k);
			l[i] = curve (&L[(size_t)k - 1], t); r[i] = curve (&R[(size_t)k - 1], t);
			at += step;
		}
		const int drop = (int)at - 1;
		if (drop > 0) { std::copy (L.begin () + drop, L.begin () + have, L.begin ()); std::copy (R.begin () + drop, R.begin () + have, R.begin ()); have -= drop; at -= drop; }
		if (!full) { margin = std::min (margin * 1.4 + 16, rate * 0.03); want = margin; filling = true; least = 1e9; seen = 0; }
		return full;
	}

private:
	static float curve (const float* p, float t) { const float c = (p[2] - p[0]) * 0.5f, v = p[1] - p[2], w = c + v, a = w + v + (p[3] - p[1]) * 0.5f, b = w + a; return ((a * t - b) * t + c) * t + p[1]; }
	std::vector<float> L, R;
	double base = 1, rate = 48000, window = 24000, want = 64, margin = 32, at = 1, bend = 0, lean = 0, seen = 0, least = 1e9, average = 0, came = 0;
	int have = 1, block = 0; bool filling = true;
};
} // namespace noodle
