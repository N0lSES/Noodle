#include "capture.h"
#include "wav.h"
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include <Eigen/Dense>

namespace noodle
{
// ---- StreamResampler ----
static constexpr int PH = 256;
void StreamResampler::prepare (double from, double to)
{
	step = from / to; cut = std::min (1.0, to / from) * 0.94;
	table.assign ((size_t)(PH + 1) * 2 * H, 0.0f);
	for (int p = 0; p <= PH; p++)
	{
		double sum = 0;
		for (int k = 0; k < 2 * H; k++)
		{
			const double d = (double)(k - H + 1) - (double)p / PH, w = std::fabs (d) >= H ? 0 : 0.5 + 0.5 * std::cos (3.14159265358979 * d / H), v = (std::fabs (d) < 1e-9 ? cut : std::sin (3.14159265358979 * d * cut) / (3.14159265358979 * d)) * w;
			table[(size_t)(p * 2 * H + k)] = (float)v; sum += v;
		}
		for (int k = 0; k < 2 * H; k++) table[(size_t)(p * 2 * H + k)] = (float)(table[(size_t)(p * 2 * H + k)] / sum);
	}
	hist.assign (1 << 16, 0.0f); have = 2 * H; at = H - 1;
}
void StreamResampler::push (const float* x, int n)
{
	if (have + n > (int)hist.size ()) return; // (never: pulled as it's pushed)
	std::copy (x, x + n, hist.begin () + have); have += n;
}
int StreamResampler::ready () const { const double room = (double)(have - H) - at; return room <= 0 ? 0 : (int)std::ceil (room / step); }
int StreamResampler::pull (float* y, int most)
{
	int n = 0;
	for (; n < most; n++)
	{
		const int i = (int)at;
		if (i + H >= have) break;
		const float p = (float)(at - i) * PH; const int q = std::min ((int)p, PH - 1); // (just under 1 can round up to it)
		const float t = p - (float)q;
		const float *A = &table[(size_t)(q * 2 * H)], *B = A + 2 * H, *s = &hist[(size_t)(i - H + 1)];
		float v = 0;
		for (int k = 0; k < 2 * H; k++) v += s[k] * (A[k] + (B[k] - A[k]) * t);
		y[n] = v; at += step;
	}
	const int drop = (int)at - (H - 1);
	if (drop > 0) { std::copy (hist.begin () + drop, hist.begin () + have, hist.begin ()); have -= drop; at -= drop; }
	return n;
}

// ---- Capture ----
Capture::Capture () = default;
Capture::~Capture () = default;
std::unique_ptr<Capture> Capture::load (const std::filesystem::path& file, double sr, int maxBlock)
{
	std::unique_ptr<Capture> c (new Capture);
	try { c->model = nam::get_dsp (file); }
	catch (const std::exception& e) { throw std::runtime_error (std::string ("That capture can't be read: ") + e.what ()); }
	if (!c->model) throw std::runtime_error ("That capture can't be read.");
	if (c->model->NumInputChannels () != 1 || c->model->NumOutputChannels () != 1) throw std::runtime_error ("That capture isn't for one guitar (it has several channels).");
	const double want = c->model->GetExpectedSampleRate () > 0 ? c->model->GetExpectedSampleRate () : 48000.0;
	c->direct = std::fabs (want - sr) < 1;
	const int block = c->direct ? maxBlock : (int)std::ceil (maxBlock * want / sr) + 8;
	c->model->ResetAndPrewarm (want, block);
	c->a.assign ((size_t)block, 0); c->b.assign ((size_t)block, 0); c->f.assign ((size_t)std::max (block, maxBlock) + 64, 0.0f);
	if (!c->direct)
	{
		c->in.prepare (sr, want); c->out.prepare (want, sr);
		c->fill = 6; c->fifo.assign ((size_t)maxBlock * 4 + 256, 0.0f); // (a few samples ahead, so it never runs short)
		c->late = (int)std::ceil (StreamResampler::H + StreamResampler::H * sr / want) + c->fill;
	}
	if (c->model->HasLoudness ()) c->gain = dbToGain (std::min (18.0f, std::max (-24.0f, (float)(-18.0 - c->model->GetLoudness ()))));
	return c;
}
void Capture::run (const float* x, float* y, int n)
{
	for (int i = 0; i < n; i++) a[(size_t)i] = x[i];
	double *pa = a.data (), *pb = b.data ();
	model->process (&pa, &pb, n);
	for (int i = 0; i < n; i++) y[i] = std::isfinite (b[(size_t)i]) ? (float)b[(size_t)i] : 0.0f;
}
void Capture::process (float* x, int n)
{
	if (direct) { run (x, x, n); return; }
	in.push (x, n);
	const int m = in.pull (f.data (), (int)a.size ());
	if (m > 0) { run (f.data (), f.data (), m); out.push (f.data (), m); }
	fill += out.pull (fifo.data () + fill, (int)fifo.size () - fill);
	const int k = std::min (n, fill);
	std::copy (fifo.begin (), fifo.begin () + k, x);
	std::fill (x + k, x + n, 0.0f);
	std::copy (fifo.begin () + k, fifo.begin () + fill, fifo.begin ()); fill -= k;
}

// ---- Cabinet ----
std::unique_ptr<Cabinet> Cabinet::load (const std::filesystem::path& file, double sr, int maxBlock)
{
	Wav w = readWav (file);
	if (w.data.size () > (size_t)(w.rate * 3)) throw std::runtime_error ("That's too long for a cabinet (they're under 3 seconds): it may be a recording, or a reverb.");
	return from (resample (w.data, w.rate, sr), maxBlock);
}
std::unique_ptr<Cabinet> Cabinet::from (std::vector<float> ir, int maxBlock)
{
	// 8192 samples (170 ms) hold all of a close-miked cabinet; the end is faded, not cut
	constexpr size_t MOST = 8192, FADE = 512;
	if (ir.size () > MOST) { ir.resize (MOST); for (size_t i = 0; i < FADE; i++) ir[MOST - 1 - i] *= (float)i / FADE; }
	// Loudness: as loud as it came in, for a sound with a guitar's balance.
	double e = 0; Biquad lo, hi; lo.highpass (100, 48000); hi.lowpass (4000, 48000);
	for (float v : ir) { const double y = hi.tick (lo.tick (v)); e += y * y; }
	const float g = e > 1e-12 ? (float)(0.42 / std::sqrt (e)) : 1.0f;
	auto c = std::make_unique<Cabinet> ();
	c->max = maxBlock; c->h.resize ((ir.size () + 7) & ~(size_t)7, 0.0f);
	const size_t n = c->h.size ();
	for (size_t i = 0; i < ir.size (); i++) c->h[n - 1 - i] = ir[i] * g;
	c->past.assign (n - 1 + (size_t)maxBlock, 0.0f);
	return c;
}
void Cabinet::process (float* x, int n)
{
	const size_t N = h.size ();
	std::copy (x, x + n, past.begin () + (long)(N - 1));
	Eigen::Map<const Eigen::VectorXf> H (h.data (), (long)N);
	for (int i = 0; i < n; i++) x[i] = H.dot (Eigen::Map<const Eigen::VectorXf> (past.data () + i, (long)N));
	std::copy (past.begin () + n, past.begin () + n + (long)(N - 1), past.begin ());
}
} // namespace noodle
