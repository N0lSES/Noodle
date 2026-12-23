// Sound devices, tested with a stand-in ASIO driver; and, with "wasapi", the real Windows audio of this PC.
#include <windows.h>
#include <objbase.h>
#include "asio_device.h"
#include "iasiodrv.h"
#include "host.h"
#include "wav.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
using namespace noodle;
static int failed = 0;
#define CHECK(c) do { if (!(c)) { failed++; std::printf ("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

struct Fake : IASIO
{
	long refs = 1, type, frames = 0, pref = 128; ASIOCallbacks* cb = nullptr; std::vector<std::vector<uint8_t>> mem; std::vector<ASIOBufferInfo> bufs; std::thread t; std::atomic<bool> go {false}; double sr = 48000; static inline int alive = 0, disposed = 0; std::vector<float> heard; bool refuse = false;
	explicit Fake (long ty) : type (ty) { alive++; }
	virtual ~Fake () { alive--; }
	HRESULT STDMETHODCALLTYPE QueryInterface (REFIID, void**) override { return E_NOINTERFACE; }
	ULONG STDMETHODCALLTYPE AddRef () override { return (ULONG)++refs; }
	ULONG STDMETHODCALLTYPE Release () override { const long r = --refs; if (!r) delete this; return (ULONG)r; }
	ASIOBool init (void*) override { return refuse ? ASIOFalse : ASIOTrue; }
	void getDriverName (char* n) override { std::strcpy (n, "Stand-in"); }
	long getDriverVersion () override { return 1; }
	void getErrorMessage (char* s) override { std::strcpy (s, "not plugged in"); }
	ASIOError start () override { go = true; t = std::thread ([this] { loop (); }); return ASE_OK; }
	ASIOError stop () override { go = false; if (t.joinable ()) t.join (); return ASE_OK; }
	ASIOError getChannels (long* i, long* o) override { *i = 2; *o = 4; return ASE_OK; }
	ASIOError getLatencies (long* i, long* o) override { *i = frames + 16; *o = frames + 32; return ASE_OK; }
	ASIOError getBufferSize (long* a, long* b, long* p, long* g) override { *a = 32; *b = 1024; *p = pref; *g = -1; return ASE_OK; }
	ASIOError canSampleRate (ASIOSampleRate) override { return ASE_OK; }
	ASIOError getSampleRate (ASIOSampleRate* r) override { *r = sr; return ASE_OK; }
	ASIOError setSampleRate (ASIOSampleRate r) override { sr = r; return ASE_OK; }
	ASIOError getClockSources (ASIOClockSource*, long*) override { return ASE_NotPresent; }
	ASIOError setClockSource (long) override { return ASE_NotPresent; }
	ASIOError getSamplePosition (ASIOSamples*, ASIOTimeStamp*) override { return ASE_NotPresent; }
	ASIOError getChannelInfo (ASIOChannelInfo* c) override { c->type = type; std::snprintf (c->name, 32, "%s %ld", c->isInput ? "In" : "Out", c->channel + 1); return ASE_OK; }
	ASIOError createBuffers (ASIOBufferInfo* b, long n, long f, ASIOCallbacks* c) override { cb = c; frames = f; mem.assign ((size_t)n * 2, std::vector<uint8_t> ((size_t)f * 8)); for (long i = 0; i < n; i++) for (int k = 0; k < 2; k++) b[i].buffers[k] = mem[(size_t)(i * 2 + k)].data (); bufs.assign (b, b + n); return ASE_OK; }
	ASIOError disposeBuffers () override { disposed++; return ASE_OK; }
	ASIOError controlPanel () override { return ASE_OK; }
	ASIOError future (long, void*) override { return ASE_InvalidParameter; }
	ASIOError outputReady () override { return ASE_OK; }
	void loop ()
	{
		std::vector<float> x ((size_t)frames), y ((size_t)frames); double p = 0;
		for (int n = 0; go && n < 400; n++) { for (auto& v : x) v = 0.5f * (float)std::sin (p += 0.0576); asioWrite (x.data (), bufs[0].buffers[n & 1], (int)frames, type); cb->bufferSwitch (n & 1, ASIOTrue); asioRead (bufs[1].buffers[n & 1], y.data (), (int)frames, type); heard.insert (heard.end (), y.begin (), y.end ()); std::this_thread::sleep_for (std::chrono::microseconds (200)); }
	}
};
struct Wire : AudioClient { double sr = 0; std::atomic<int> n {0}; float peak = 0; void rate (double r) override { sr = r; } void process (const float* in, float* L, float* R, int k) override { for (int i = 0; i < k; i++) { L[i] = in[i]; R[i] = -in[i]; peak = std::max (peak, std::fabs (in[i])); } n += k; } };

int main (int argc, char** argv)
{
	CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);
	for (long type : {(long)ASIOSTInt16LSB, (long)ASIOSTInt24LSB, (long)ASIOSTInt32LSB, (long)ASIOSTFloat32LSB, (long)ASIOSTFloat64LSB, (long)ASIOSTInt32LSB24})
	{
		std::vector<float> x {0, 0.5f, -0.5f, 0.999f, -1, 2, -3}, y (7); uint8_t b[64]; asioWrite (x.data (), b, 7, type); asioRead (b, y.data (), 7, type);
		for (int i = 0; i < 5; i++) CHECK (std::fabs (x[(size_t)i] - y[(size_t)i]) < 1e-4f);
		auto* f = new Fake (type); f->AddRef (); std::atomic<int> resets {0}; Wire w; AudioChoice c; c.kind = "asio"; c.inChannel = 1; c.outChannel = 2; c.buffer = 64;
		{
			auto d = openAsioWith (f, c, w, nullptr, [&] { resets++; });
			const auto i = d->info (); CHECK (i.buffer == 64 && i.ins.size () == 2 && i.outs.size () == 4 && i.buffers.size () == 6 && i.name == "Stand-in"); CHECK (std::fabs (i.delayMs - 1000.0 * (64 + 16 + 64 + 32) / 48000) < 0.01);
			CHECK (f->bufs[0].channelNum == 1 && f->bufs[1].channelNum == 2 && f->bufs[2].channelNum == 3);
			Sleep (150); f->cb->asioMessage (kAsioResetRequest, 0, nullptr, nullptr); CHECK (resets == 1); CHECK (f->cb->asioMessage (kAsioEngineVersion, 0, nullptr, nullptr) == 2);
		}
		CHECK (w.sr == 48000 && w.n > 1000 && std::fabs (w.peak - 0.5f) < 0.01f); float top = 0; for (float v : f->heard) top = std::max (top, std::fabs (v)); CHECK (std::fabs (top - 0.5f) < 0.01f); f->Release ();
	}
	{ auto* f = new Fake (ASIOSTInt32LSB); f->refuse = true; Wire w; bool threw = false; try { openAsioWith (f, {}, w, nullptr, [] {}); } catch (const std::exception& e) { threw = std::strstr (e.what (), "not plugged in") != nullptr; } CHECK (threw); }
	{ auto* f = new Fake (ASIOSTInt32MSB); Wire w; bool threw = false; try { openAsioWith (f, {}, w, nullptr, [] {}); } catch (const std::exception&) { threw = true; } CHECK (threw); }
	CHECK (Fake::alive == 0);
	std::printf ("ASIO drivers here: %zu; inputs: %zu; outputs: %zu\n", asioDrivers ().size (), windowsDevices (true).size (), windowsDevices (false).size ());

	// The part the screens talk to.
	{
		namespace fs = std::filesystem; using J = Host::Json;
		const fs::path dir = fs::temp_directory_path () / L"noodle tést"; fs::remove_all (dir);
		std::vector<J> got; Host::Window w; w.send = [&] (const std::string& s) { got.push_back (J::parse (s)); };
		auto last = [&] (const char* t) { for (auto i = got.rbegin (); i != got.rend (); ++i) if ((*i)["t"] == t) return *i; return J (); };
		const auto tell = [] (Host& h, J j) { h.handle (j.dump ()); };
		{
			Host h (dir, w); tell (h, {{"t", "ready"}}); CHECK (last ("state")["params"]["amp.bass"] == 5); CHECK (last ("state")["audio"]["trouble"] == ""); CHECK (!last ("state")["audio"]["open"]);
			tell (h, {{"t", "param"}, {"id", "amp.bass"}, {"v", 7.5}}); tell (h, {{"t", "param"}, {"id", "volume"}, {"v", 9999}}); tell (h, {{"t", "param"}, {"id", "nope"}, {"v", 1}}); tell (h, {{"t", "param"}, {"id", "mute"}, {"v", 1}});
			h.handle ("not json"); CHECK (last ("say")["bad"] == true); h.handle ("[]"); h.handle ("{\"t\":5}");
			std::ofstream (dir / L"böx.wav", std::ios::binary) << "junk"; std::ofstream (dir / L"x.txt") << "x";
			h.files ({dir / L"böx.wav", dir / L"x.txt"}); CHECK (last ("state")["cab"] == "");
			std::vector<float> ir (800); for (size_t i = 0; i < ir.size (); i++) ir[i] = (float)std::exp (-(double)i / 90); writeWav (dir / L"böx.wav", 48000, {ir}); h.files ({dir / L"böx.wav"});
			CHECK (last ("state")["files"].size () == 1); CHECK (last ("state")["files"][0]["name"] == "b\xc3\xb6x"); CHECK (last ("state")["files"][0]["kind"] == "cab"); CHECK (last ("state")["cab"] != "");
			tell (h, {{"t", "keep"}, {"ui", {{"inst", "b4"}}}}); tell (h, {{"t", "audio"}, {"choice", {{"kind", "asio"}, {"driver", "Missing"}}}}); CHECK (last ("state")["audio"]["trouble"].get<std::string> ().find ("Missing") == 0);
			tell (h, {{"t", "tuner"}, {"on", true}}); h.tick (); CHECK (last ("now").contains ("hz"));
		}
		{ // opened again: as it was; and with its files gone or damaged, still opens
			Host h (dir, w); tell (h, {{"t", "ready"}}); const auto s = last ("state"); CHECK (s["params"]["amp.bass"] == 7.5); CHECK (s["params"]["volume"] == 10); CHECK (s["params"]["mute"] == 0); CHECK (s["ui"]["inst"] == "b4"); CHECK (s["cab"] != "");
			tell (h, {{"t", "rig"}, {"params", {{"amp.voice", 3}, {"volume", 1}}}, {"amp", ""}, {"cab", "C:\\nowhere.wav"}}); CHECK (last ("state")["cab"] == ""); CHECK (last ("state")["params"]["amp.voice"] == 3); CHECK (last ("state")["params"]["volume"] == 10); CHECK (last ("say")["bad"] == true);
			h.save ();
		}
		std::ofstream (dir / L"settings.json") << "{broken"; { Host h (dir, w); tell (h, {{"t", "ready"}}); CHECK (last ("state")["ui"]["inst"] == "b4"); }
		fs::remove_all (dir);
	}

	if (argc > 1 && !std::strcmp (argv[1], "wasapi"))
		for (const char* kind : {"shared", "exclusive"})
		{
			Wire w; AudioChoice c; c.kind = kind;
			try { std::atomic<int> resets {0}; auto d = openWindows (c, w, [&] { resets++; }); const auto i = d->info (); Sleep (3000); std::printf ("%s: %s  %.0f Hz, %d samples, %.1f ms, heard %d samples, peak %.3f, dropouts %d, resets %d\n", kind, i.name.c_str (), i.rate, i.buffer, i.delayMs, w.n.load (), w.peak, d->dropouts (), resets.load ()); CHECK (w.n > i.rate); }
			catch (const std::exception& e) { std::printf ("%s: %s\n", kind, e.what ()); if (!std::strcmp (kind, "shared")) failed++; }
		}
	std::printf ("%s\n", failed ? "FAILED" : "devices ok");
	return failed ? 1 : 0;
}
