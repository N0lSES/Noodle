// Noodle's sound: guitar in → gate → drive (a pedal's capture, or Noodle's own) → amp (a capture, or one of Noodle's own) → tone → cabinet →
// delay → reverb → out in stereo. One Engine; the audio driver calls process() on its own thread, everything
// else is called from the window's.
#pragma once
#include "capture.h"
#include "tuner.h"
#include <atomic>
#include <mutex>

namespace noodle
{
// Every knob and switch. Knobs are 0 … 10.
#define NOODLE_PARAMS(X) \
	X (gate_on, "gate.on", 1) X (gate_threshold, "gate.threshold", 3) X (gate_release, "gate.release", 4) \
	X (drive_on, "drive.on", 0) X (drive_drive, "drive.drive", 3) X (drive_tone, "drive.tone", 6) X (drive_level, "drive.level", 5) \
	X (amp_on, "amp.on", 1) X (amp_voice, "amp.voice", 1) X (amp_input, "amp.input", 5) X (amp_bass, "amp.bass", 5) X (amp_middle, "amp.middle", 5) X (amp_treble, "amp.treble", 5) X (amp_output, "amp.output", 5) \
	X (cab_on, "cab.on", 1) X (cab_low, "cab.low", 2) X (cab_high, "cab.high", 8) \
	X (delay_on, "delay.on", 0) X (delay_time, "delay.time", 400) X (delay_repeats, "delay.repeats", 3) X (delay_mix, "delay.mix", 3) \
	X (reverb_on, "reverb.on", 1) X (reverb_size, "reverb.size", 3) X (reverb_mix, "reverb.mix", 2) \
	X (input_gain, "input", 0) X (volume, "volume", 7) X (mute, "mute", 0)

enum Param {
#define X(id, name, def) id,
	NOODLE_PARAMS (X)
#undef X
	kParams
};

struct Meters { float in, out, gate, load; bool clipped; };

class Engine
{
public:
	static constexpr int kChunk = 256; // worked in pieces of at most this
	Engine ();
	~Engine ();
	// Before playing, with the driver stopped. Reloads the capture and cabinet when the rate changed.
	void prepare (double sampleRate);
	double sampleRate () const { return rate; }
	void process (const float* in, float* L, float* R, int n) noexcept;

	static int find (const std::string& name);
	void set (int id, float v) { if (id >= 0 && id < kParams && std::isfinite (v)) p[id].store (v, std::memory_order_relaxed); }
	float get (int id) const { return p[id].load (std::memory_order_relaxed); }
	// An empty path: Noodle's own. Throws with a message to show; what was playing carries on then.
	void loadAmp (const std::filesystem::path& file);
	void loadCab (const std::filesystem::path& file);
	void loadDrive (const std::filesystem::path& file);
	void tidyUp ();                     // now and then: what's no longer used is let go
	int latency () const { return late.load (); } // samples the effects themselves add
	Meters meters ();                   // since last asked
	Tuner tuner;

private:
	template <class T> struct Slot { // handed to the audio thread, and the old one handed back
		T* live = nullptr; std::atomic<T*> next {nullptr}, old {nullptr}; std::atomic<bool> waiting {false};
	};
	template <class T> void give (Slot<T>& s, std::unique_ptr<T> v);
	template <class T> void take (Slot<T>& s);
	void chunk (const float* in, float* L, float* R, int n);
	std::atomic<float> p[kParams];
	double rate = 48000;
	std::filesystem::path ampFile, cabFile, driveFile;
	Slot<Capture> amp, pedal; Slot<Cabinet> cab;
	Gate gate; Drive drive; BuiltInAmp own; BuiltInCab ownCab; Tone tone, pedalTone; Cuts cuts; Delay delay; Reverb reverb;
	Glide inGain, ampOut, pedalIn, pedalOut, vol, blend;
	float driveMix = 0, ampMix = 1, cabMix = 1, delayMix = 0, verbMix = 1, muted = 1;
	std::vector<float> key, x, wet, tmp;
	std::atomic<float> mIn {0}, mOut {0}, mGate {0}, mLoad {0}; std::atomic<bool> mClip {false}; std::atomic<int> late {0}; int lateAmp = 0, latePedal = 0;
};
} // namespace noodle
