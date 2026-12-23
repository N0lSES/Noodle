// An amp capture (.nam: Neural Amp Modeler, as on TONE3000), and a cabinet (.wav impulse response).
#pragma once
#include "dsp.h"
#include <filesystem>
#include <memory>
#include <string>

namespace nam { class DSP; }

namespace noodle
{
// Changes the rate of a sound as it streams past.
class StreamResampler
{
public:
	void prepare (double from, double to);
	void push (const float* x, int n);                    // n samples in
	int pull (float* y, int most);                        // as many as are ready → how many
	int ready () const;
	static constexpr int H = 16;                          // samples looked at each side

private:
	double step = 1, at = 0, cut = 1;
	std::vector<float> hist, table;
	int have = 0;
};

class Capture
{
public:
	// Throws with a message to show. Slow (reads the file, warms the model up): never on the audio thread.
	static std::unique_ptr<Capture> load (const std::filesystem::path& file, double sampleRate, int maxBlock);
	~Capture ();
	void process (float* x, int n);                       // in place, n ≤ maxBlock
	int latency () const { return late; }
	float makeup () const { return gain; }                // so captures are about as loud as each other
	std::string title;                                    // from the file's own notes, when it has any

private:
	Capture ();
	std::unique_ptr<nam::DSP> model;
	bool direct = true;
	StreamResampler in, out;
	std::vector<double> a, b;
	std::vector<float> f, fifo;
	int fill = 0, late = 0;
	float gain = 1;
	void run (const float* x, float* y, int n);
};

class Cabinet
{
public:
	static std::unique_ptr<Cabinet> load (const std::filesystem::path& file, double sampleRate, int maxBlock);
	static std::unique_ptr<Cabinet> from (std::vector<float> ir, int maxBlock);
	void process (float* x, int n);
	size_t length () const { return h.size (); }

private:
	std::vector<float> h, past; // h: the response, back to front
	int max = 0;
};
} // namespace noodle
