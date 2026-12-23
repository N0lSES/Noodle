// The engine, tested without a sound card: every effect at both ends of every knob, tuning, swapping amps while
// it plays, different sample rates and block sizes, and that it keeps up.
#include "engine.h"
#include "wav.h"
#include "queue.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
using namespace noodle;
namespace fs = std::filesystem;

static int failed = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; std::printf ("FAILED %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

// A plucked string (Karplus-Strong), a bit like the real thing.
static std::vector<float> pluck (double hz, double sr, double secs, float level = 0.25f)
{
	std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1, 1);
	const double T = sr / hz - 0.5; const int N = (int)T; const float fr = (float)(T - N);
	std::vector<float> d ((size_t)N + 2), y ((size_t)(sr * secs));
	for (auto& v : d) v = u (rng);
	for (int s = 0; s < 3; s++) for (size_t i = 1; i < d.size (); i++) d[i] = 0.5f * (d[i] + d[i - 1]);
	size_t w = 0; float lp = 0; const size_t L = d.size ();
	for (auto& o : y)
	{
		const float a = d[(w + L - (size_t)N) % L], b = d[(w + L - (size_t)N - 1) % L], v = a * (1 - fr) + b * fr;
		const float f = 0.5f * (v + lp); lp = v; d[w] = f * 0.9985f; w = (w + 1) % L; o = v * level * 1.6f;
	}
	return y;
}
struct Out { std::vector<float> L, R; float peak = 0; int bad = 0; double rms = 0; };
static Out play (Engine& e, const std::vector<float>& in, int block, const std::function<void (size_t)>& at = {})
{
	Out o; o.L.resize (in.size ()); o.R.resize (in.size ());
	for (size_t i = 0; i < in.size (); i += (size_t)block) { if (at) at (i); e.process (&in[i], &o.L[i], &o.R[i], (int)std::min ((size_t)block, in.size () - i)); }
	for (auto* c : {&o.L, &o.R}) for (float v : *c) { if (!std::isfinite (v)) o.bad++; o.peak = std::max (o.peak, std::fabs (v)); o.rms += v * v; }
	o.rms = std::sqrt (o.rms / (2.0 * (double)in.size ()));
	return o;
}

int main (int argc, char** argv)
{
	const fs::path models = argc > 1 ? argv[1] : ""; const fs::path tmp = fs::temp_directory_path () / "noodle_test"; fs::create_directories (tmp);
	const auto riff = pluck (110, 48000, 1.0);

	// Every knob at both ends, every amp: no bad samples, never past full scale.
	for (int voice = 0; voice < BuiltInAmp::kVoices; voice++)
		for (int id = 0; id < kParams; id++)
			for (float v : {0.0f, id == delay_time ? 2000.0f : id == input_gain ? 24.0f : 10.0f})
			{
				Engine e; for (int q : {drive_on, delay_on, reverb_on}) e.set (q, 1);
				e.set (amp_voice, (float)voice); e.set (id, v);
				if (id == amp_voice) continue;
				const auto o = play (e, riff, 64);
				CHECK (!o.bad && o.peak < 1.0f, "param %d = %g voice %d: %d bad, peak %g", id, v, voice, o.bad, o.peak);
			}
	// The amps are about as loud as each other, and make a sound.
	for (int voice = 0; voice < BuiltInAmp::kVoices; voice++) { Engine e; e.set (amp_voice, (float)voice); e.set (volume, 10); const auto o = play (e, riff, 64); std::printf ("amp %d  %.1f dB, peak %.2f\n", voice, 20 * std::log10 (o.rms), o.peak); CHECK (o.rms > 0.02 && o.rms < 0.4, "voice %d level %g", voice, o.rms); }
	// Nothing in: nothing out (the gate, and no hum of its own). A wild input doesn't get through or stick.
	{ Engine e; const auto o = play (e, std::vector<float> (48000), 128); CHECK (o.peak < 1e-4f, "%g", o.peak); }
	{ Engine e; auto x = riff; x[500] = NAN; x[501] = INFINITY; x[502] = -1e30f; const auto o = play (e, x, 128); CHECK (!o.bad && o.rms > 0.01, "%d %g", o.bad, o.rms); }
	// The same sound whatever size the driver's blocks are. (knobs glide by the sample)
	{ Engine a, b; const auto p = play (a, riff, 32), q = play (b, riff, 480); CHECK (std::fabs (p.rms - q.rms) < 0.01 * p.rms, "%g %g", p.rms, q.rms); }
	// Mute is silent; everything off is the guitar itself.
	{ Engine e; e.set (mute, 1); CHECK (play (e, riff, 64).peak < 1e-5f, "mute"); }
	{
		Engine e; for (int q : {gate_on, drive_on, amp_on, cab_on, delay_on, reverb_on}) e.set (q, 0); e.set (volume, 10); const auto o = play (e, riff, 64);
		double d = 0; for (size_t i = 24000; i < 40000; i++) d = std::max (d, (double)std::fabs (o.L[i] - riff[i])); CHECK (d < 1e-3, "dry differs by %g", d);
	}

	// Tuning: every open string of every instrument, to a cent or two; quiet: no note.
	for (double sr : {44100.0, 48000.0, 96000.0})
		for (double hz : {30.87, 41.20, 46.25, 55.0, 61.74, 73.42, 82.41, 98.0, 110.0, 130.81, 146.83, 196.0, 246.94, 261.63, 329.63, 392.0, 440.0, 659.26})
		{
			std::vector<float> s ((size_t)(sr * 0.5)); // a string: its overtones louder than its own note, as on a bass
			for (size_t i = 0; i < s.size (); i++) { const double t = (double)i / sr; double v = 0; for (int h = 1; h < 12 && hz * h < 5000; h++) v += std::sin (2 * 3.14159265358979 * hz * h * t + h) * (h == 2 ? 1.0 : 0.6 / h); s[i] = (float)(v * 0.1); }
			auto t = std::make_unique<Tuner> (); t->prepare (sr); t->feed (s.data (), (int)s.size ()); const auto got = t->read ();
			const double cents = got.hz > 0 ? 1200 * std::log2 (got.hz / hz) : 9999; CHECK (std::fabs (cents) < 2.5, "%g Hz at %g: %g cents", hz, sr, cents);
		}
	{ auto t = std::make_unique<Tuner> (); t->prepare (48000); std::vector<float> q (24000); t->feed (q.data (), 24000); CHECK (t->read ().hz == 0, "silence"); }

	// Resampling captures: in step, and the right length late.
	for (double sr : {44100.0, 88200.0, 96000.0})
	{
		StreamResampler a, b; a.prepare (sr, 48000); b.prepare (48000, sr); std::vector<float> x ((size_t)sr), y, m (4096), o (8192);
		for (size_t i = 0; i < x.size (); i++) x[i] = 0.5f * (float)std::sin (2 * 3.14159265358979 * 997 * (double)i / sr);
		for (size_t i = 0; i + 256 <= x.size (); i += 256) { a.push (&x[i], 256); const int k = a.pull (m.data (), 4096); b.push (m.data (), k); const int j = b.pull (o.data (), 8192); y.insert (y.end (), o.begin (), o.begin () + j); }
		double e = 0; for (size_t i = 5000; i < y.size () - 5000; i++) e = std::max (e, (double)std::fabs (y[i]) ); CHECK (std::fabs (e - 0.5) < 0.01, "level %g at %g", e, sr);
		const long shy = (long)x.size () - (long)y.size (); CHECK (std::labs (shy) < 600, "short by %ld", shy);
	}

	// Between an input and an output that each keep their own time (and rate), arriving unevenly: once it has
	// settled, no gaps, no clicks, and no more delay than it needs.
	for (double inRate : {44100.0, 48000.0})
		for (double drift : {-0.0003, 0.0, 0.0003})
			for (double uneven : {0.0, 0.4, 0.9})
			{
				const int in = (int)(inRate / 100), out = 480; const double outRate = 48000;
				Queue q; q.prepare (inRate, outRate, 48);
				std::mt19937 rng (5); std::uniform_real_distribution<double> u (0, uneven);
				std::vector<float> a ((size_t)in), b (a), l ((size_t)out), r (l); double phase = 0, tIn = 0, tOut = 0.004, nextIn = 0, nextOut = tOut; float was = 0; int late = 0, clicks = 0; double most = 0;
				const double w = 2 * 3.14159265358979 * 220 / inRate; const float step = 0.5f * (float)w * 1.05f;
				while (tOut < 120)
				{
					if (nextIn <= nextOut) { for (auto& v : a) { v = 0.5f * (float)std::sin (phase); phase += w; } b = a; q.push (a.data (), b.data (), in, nextIn); tIn += 0.01 * (1 + drift); nextIn = tIn + 0.01 * u (rng); }
					else
					{
						const bool full = q.pull (l.data (), r.data (), out, nextOut);
						if (tOut > 20) { if (!full) late++; for (float v : l) { if (std::fabs (v - was) > step) clicks++; was = v; } most = std::max (most, q.waiting ()); } else was = l.back ();
						tOut += 0.01; nextOut = tOut + 0.01 * u (rng);
					}
				}
				CHECK (late == 0 && clicks == 0, "%g in, drift %g, uneven %g: %d gaps, %d clicks", inRate, drift, uneven, late, clicks); CHECK (most < in * 3.2, "waiting %g", most); if (inRate == 48000) std::printf ("drift %+.4f uneven %.1f: %.1f ms kept\n", drift, uneven, q.kept () / 48);
			}

	// A cabinet file: 24-bit stereo-ish, another rate, and one that isn't a cabinet.
	{
		std::vector<float> ir (2000); for (size_t i = 0; i < ir.size (); i++) ir[i] = (float)std::exp (-(double)i / 150) * (float)std::sin ((double)i * 0.3);
		writeWav (tmp / "cab.wav", 44100, {ir, ir}); Engine e; e.loadCab (tmp / "cab.wav"); const auto o = play (e, riff, 64); CHECK (!o.bad && o.rms > 0.01 && o.peak < 1, "cab rms %g", o.rms);
		std::ofstream (tmp / "no.wav") << "hello"; bool threw = false; try { e.loadCab (tmp / "no.wav"); } catch (const std::exception&) { threw = true; } CHECK (threw, "a bad file is refused"); CHECK (play (e, riff, 64).rms > 0.01, "and what was there still plays");
	}

	// Captures: every example, at the usual rates; swapped while playing without a click; and quick enough.
	if (!models.empty ())
	{
		std::vector<fs::path> ok;
		for (auto& f : fs::directory_iterator (models))
		{
			if (f.path ().extension () != ".nam") continue;
			for (double sr : {48000.0, 44100.0, 96000.0})
			{
				Engine e; e.prepare (sr); const auto x = pluck (110, sr, 1);
				try { e.loadAmp (f.path ()); } catch (const std::exception& err) { std::printf ("%s: %s\n", f.path ().filename ().string ().c_str (), err.what ()); break; }
				const auto t0 = std::chrono::steady_clock::now (); const auto o = play (e, x, 64); const double took = std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count ();
				std::printf ("%-34s %6.0f Hz  %5.1f dB  %4.1f%% of one core\n", f.path ().filename ().string ().c_str (), sr, 20 * std::log10 (o.rms + 1e-9), took * 100);
				CHECK (!o.bad && o.peak < 1, "%s", f.path ().string ().c_str ());
				if (sr == 48000.0 && o.rms > 0.001) ok.push_back (f.path ());
			}
		}
		CHECK (!ok.empty (), "no example captures");
		Engine e; e.set (gate_on, 0); const auto x = pluck (110, 48000, 4); size_t n = 0;
		const auto o = play (e, x, 64, [&] (size_t i) { if (i % 9600 == 0) { n++; e.loadAmp (n % 3 == 0 ? fs::path () : ok[n % ok.size ()]); e.set (drive_on, 1); e.loadDrive (n % 2 ? ok[(n + 1) % ok.size ()] : fs::path ()); } });
		float jump = 0; for (size_t i = 1; i < o.L.size (); i++) jump = std::max (jump, std::fabs (o.L[i] - o.L[i - 1])); CHECK (!o.bad && jump < 0.5f, "swapping: biggest step %g", jump);
	}
	fs::remove_all (tmp);
	std::printf ("%d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
