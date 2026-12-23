#include "engine.h"
#include <chrono>
#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace noodle
{
static const char* const NAMES[] = {
#define X(id, name, def) name,
	NOODLE_PARAMS (X)
#undef X
};
int Engine::find (const std::string& name) { for (int i = 0; i < kParams; i++) if (name == NAMES[i]) return i; return -1; }

Engine::Engine ()
{
	static const float DEF[] = {
#define X(id, name, def) (float)def,
		NOODLE_PARAMS (X)
#undef X
	};
	for (int i = 0; i < kParams; i++) p[i].store (DEF[i]);
	prepare (48000);
}
Engine::~Engine ()
{
	delete amp.live; delete amp.next.load (); delete amp.old.load ();
	delete pedal.live; delete pedal.next.load (); delete pedal.old.load ();
	delete cab.live; delete cab.next.load (); delete cab.old.load ();
}
void Engine::prepare (double sr)
{
	const bool changed = std::fabs (sr - rate) > 0.5;
	rate = sr;
	for (auto* v : {&key, &x, &wet, &tmp}) v->assign (kChunk, 0.0f);
	gate.prepare (sr); drive.prepare (sr); own.prepare (sr); ownCab.prepare (sr); tone.prepare (sr); pedalTone.prepare (sr); pedalIn.prepare (sr); pedalOut.prepare (sr); cuts.prepare (sr); delay.prepare (sr); reverb.prepare (sr); tuner.prepare (sr);
	inGain.prepare (sr); ampOut.prepare (sr); vol.prepare (sr); inGain.jump (1); ampOut.jump (1); vol.jump (0);
	muted = 0;
	if (changed)
	{
		// (stopped: straight in, nothing to fade) a file that's gone by now: Noodle's own instead
		auto again = [] (auto& s, auto&& load) { delete s.live; s.live = nullptr; delete s.next.exchange (nullptr); s.waiting = false; delete s.old.exchange (nullptr); try { s.live = load ().release (); } catch (...) { } };
		again (amp, [&] { return ampFile.empty () ? nullptr : Capture::load (ampFile, sr, kChunk); });
		again (pedal, [&] { return driveFile.empty () ? nullptr : Capture::load (driveFile, sr, kChunk); });
		again (cab, [&] { return cabFile.empty () ? nullptr : Cabinet::load (cabFile, sr, kChunk); });
	}
	if (changed) { lateAmp = amp.live ? amp.live->latency () : 0; latePedal = pedal.live ? pedal.live->latency () : 0; late = lateAmp + latePedal; }
}

template <class T> void Engine::give (Slot<T>& s, std::unique_ptr<T> v)
{
	delete s.next.exchange (v.release ());
	s.waiting.store (true, std::memory_order_release);
	tidyUp ();
}
// A new capture or cabinet: the sound dips for a few milliseconds as it changes, so there's no click.
template <class T> void Engine::take (Slot<T>& s)
{
	if (!s.waiting.load (std::memory_order_acquire)) return;
	if (muted > 0.001f || s.old.load () != nullptr) return; // (not quiet yet, or the last one isn't collected)
	s.waiting.store (false);
	T* n = s.next.exchange (nullptr);
	s.old.store (s.live); s.live = n;
}
void Engine::loadAmp (const std::filesystem::path& file)
{
	std::unique_ptr<Capture> c;
	if (!file.empty ()) c = Capture::load (file, rate, kChunk);
	ampFile = file; lateAmp = c ? c->latency () : 0; late = lateAmp + latePedal;
	give (amp, std::move (c));
}
void Engine::loadDrive (const std::filesystem::path& file)
{
	std::unique_ptr<Capture> c;
	if (!file.empty ()) c = Capture::load (file, rate, kChunk);
	driveFile = file; latePedal = c ? c->latency () : 0; late = lateAmp + latePedal;
	give (pedal, std::move (c));
}
void Engine::loadCab (const std::filesystem::path& file)
{
	std::unique_ptr<Cabinet> c;
	if (!file.empty ()) c = Cabinet::load (file, rate, kChunk);
	cabFile = file;
	give (cab, std::move (c));
}
void Engine::tidyUp () { delete amp.old.exchange (nullptr); delete cab.old.exchange (nullptr); delete pedal.old.exchange (nullptr); }

Meters Engine::meters () { return {mIn.exchange (0), mOut.exchange (0), mGate.load (), mLoad.load (), mClip.exchange (false)}; }

void Engine::process (const float* in, float* L, float* R, int n) noexcept
{
#if defined(__SSE__) || defined(_M_X64)
	_mm_setcsr (_mm_getcsr () | 0x8040); // tiny numbers count as nothing (they're slow)
#endif
	const auto t0 = std::chrono::steady_clock::now ();
	for (int i = 0; i < n; i += kChunk) chunk (in + i, L + i, R + i, std::min (kChunk, n - i));
	const double took = std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count (), had = n / rate;
	mLoad.store (mLoad.load () * 0.95f + (float)(took / had) * 0.05f);
}

void Engine::chunk (const float* in, float* L, float* R, int n)
{
	auto P = [this] (int i) { return p[i].load (std::memory_order_relaxed); };
	// a pedal switched on or off: over ~8 ms
	const float k = std::min (1.0f, (float)n / (float)(rate * 0.008));
	auto turn = [&] (float& v, bool on) { const float was = v; v += ((on ? 1.0f : 0.0f) - v) * k; if (std::fabs (v - (on ? 1.0f : 0.0f)) < 0.002f) v = on ? 1.0f : 0.0f; return was; };
	auto mixed = [&] (float a, float b, auto&& fx) { // x → fx(x), mixed from a to b
		if (a <= 0 && b <= 0) return;
		std::copy (x.begin (), x.begin () + n, tmp.begin ());
		fx (x.data ());
		if (a >= 1 && b >= 1) return;
		for (int i = 0; i < n; i++) { const float m = a + (b - a) * (float)i / (float)n; x[(size_t)i] = tmp[(size_t)i] + (x[(size_t)i] - tmp[(size_t)i]) * m; }
	};

	inGain.set (dbToGain (P (input_gain)));
	float top = 0;
	for (int i = 0; i < n; i++)
	{
		float v = in[i]; if (!(v > -8 && v < 8)) v = 0;
		key[(size_t)i] = x[(size_t)i] = v * inGain.next ();
		top = std::max (top, std::fabs (v));
	}
	if (top > mIn.load ()) mIn.store (top);
	if (top > 0.985f) mClip.store (true);
	tuner.feed (key.data (), n);

	take (amp); take (cab); take (pedal);

	if (P (gate_on) > 0.5f) { gate.set (P (gate_threshold), P (gate_release)); gate.process (key.data (), x.data (), n); mGate.store (gate.gain ()); } else mGate.store (1);

	drive.set (P (drive_drive), P (drive_tone), P (drive_level));
	{ const float a = turn (driveMix, P (drive_on) > 0.5f); mixed (a, driveMix, [&] (float* y) {
		if (!pedal.live) { drive.process (y, n); return; }
		// A captured pedal, at its own level (not evened out: how hard it hits the amp is the point). 5 leaves it as it was.
		pedalIn.set (dbToGain ((P (drive_drive) - 5) * 4)); pedalOut.set (dbToGain ((P (drive_level) - 5) * 3)); pedalTone.set (5, 5, P (drive_tone));
		for (int i = 0; i < n; i++) y[i] *= pedalIn.next ();
		pedal.live->process (y, n); pedalTone.process (y, n);
		for (int i = 0; i < n; i++) y[i] *= pedalOut.next ();
	}); }

	{
		const float a = turn (ampMix, P (amp_on) > 0.5f);
		mixed (a, ampMix, [&] (float* y) {
			const float input = P (amp_input);
			if (amp.live)
			{
				// (5: as it was captured)
				const float g = dbToGain ((input - 5) * 4);
				for (int i = 0; i < n; i++) y[i] *= g;
				amp.live->process (y, n);
				const float m = amp.live->makeup ();
				for (int i = 0; i < n; i++) y[i] *= m;
			}
			else { own.set ((int)(P (amp_voice) + 0.5f), input); own.process (y, n); }
			tone.set (P (amp_bass), P (amp_middle), P (amp_treble)); tone.process (y, n);
			ampOut.set (dbToGain ((P (amp_output) - 5) * 3));
			for (int i = 0; i < n; i++) y[i] *= ampOut.next ();
		});
	}
	cuts.set (P (cab_low), P (cab_high));
	{
		const float a = turn (cabMix, P (cab_on) > 0.5f);
		mixed (a, cabMix, [&] (float* y) { if (cab.live) cab.live->process (y, n); else ownCab.process (y, n); cuts.process (y, n); });
	}
	std::copy (x.begin (), x.begin () + n, L); std::copy (x.begin (), x.begin () + n, R);

	// Delay and reverb ring out when they're switched off; the reverb hears the repeats too.
	turn (delayMix, P (delay_on) > 0.5f); turn (verbMix, P (reverb_on) > 0.5f);
	delay.set (P (delay_time), P (delay_repeats), P (delay_mix));
	for (int i = 0; i < n; i++) wet[(size_t)i] = x[(size_t)i] * delayMix;
	delay.process (wet.data (), L, R, n);
	reverb.set (P (reverb_size), P (reverb_mix));
	for (int i = 0; i < n; i++) wet[(size_t)i] = (L[i] + R[i]) * 0.5f * verbMix;
	reverb.process (wet.data (), L, R, n);

	const float level = P (volume) <= 0 ? 0 : dbToGain ((P (volume) - 10) * 4);
	auto next = [] (auto& s) { return s.waiting.load () && !s.old.load (); };
	const bool quiet = P (mute) > 0.5f || next (amp) || next (cab) || next (pedal);
	vol.set (level);
	const float to = quiet ? 0.0f : 1.0f, step = 1.0f / (float)(rate * (quiet ? 0.004 : 0.012));
	top = 0;
	for (int i = 0; i < n; i++)
	{
		muted += std::min (step, std::max (-step, to - muted));
		const float g = vol.next () * muted;
		for (float* c : {L + i, R + i})
		{
			// Never past full scale: rounded off from −1 dB up.
			float v = *c * g; if (!(v > -1e6f && v < 1e6f)) v = 0;
			const float s = std::fabs (v);
			if (s > 0.89f) v = std::copysign (0.89f + 0.105f * std::tanh ((s - 0.89f) / 0.105f), v);
			*c = v; top = std::max (top, std::fabs (v));
		}
	}
	if (top > mOut.load ()) mOut.store (top);
}
} // namespace noodle
