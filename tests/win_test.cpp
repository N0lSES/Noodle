// Sound devices, tested with a stand-in ASIO driver; and, with "wasapi", the real Windows audio of this PC.
#include <windows.h>
#include <objbase.h>
#include "asio_device.h"
#include "iasiodrv.h"
#include "host.h"
#include "wav.h"
#include "text.h"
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
		CHECK (w.sr == 48000 && w.n >= 256 && std::fabs (w.peak - 0.5f) < 0.01f); float top = 0; for (float v : f->heard) top = std::max (top, std::fabs (v)); CHECK (std::fabs (top - 0.5f) < 0.01f); f->Release ();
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

	// TONE3000, with a stand-in for its site.
	{
		namespace fs = std::filesystem; using J = Host::Json;
		const fs::path dir = fs::temp_directory_path () / L"noodle t3k"; fs::remove_all (dir); fs::create_directories (dir);
		std::ofstream (dir / L"settings.json") << R"({"t3kKey":"t3k_pub_test"})";
		std::mutex mu; std::vector<Ask> asks; int tokens = 0; bool ended = false, slow = false; std::string good = "access1";
		const J sine = {{"version", "0.5.4"}, {"architecture", "Linear"}, {"config", {{"receptive_field", 2}, {"bias", false}, {"in_channels", 1}, {"out_channels", 1}}}, {"weights", {0.5, 0.25}}, {"sample_rate", 48000}};
		std::vector<float> ir (600); for (size_t i = 0; i < ir.size (); i++) ir[i] = (float)std::exp (-(double)i / 60); writeWav (dir / L"ir.wav", 48000, {ir}); std::string wav; { std::ifstream in (dir / L"ir.wav", std::ios::binary); wav.assign (std::istreambuf_iterator<char> (in), {}); }
		std::string page; Host::Window w; std::vector<J> got; w.send = [&] (const std::string& s) { got.push_back (J::parse (s)); }; w.browse = [&] (const std::string& u) { page = u; };
		w.http = [&] (const Ask& a) -> Reply {
			std::lock_guard l (mu); asks.push_back (a); const auto has = [&] (const char* x) { return a.url.find (x) != std::string::npos; };
			if (slow) return {429, "{}", ""};
			if (has ("/oauth/token")) { if (ended) return {400, R"({"error":"invalid_grant"})", ""}; good = "access" + std::to_string (++tokens); return {200, J {{"access_token", good}, {"refresh_token", "r" + std::to_string (tokens)}, {"expires_in", 3600}}.dump (), ""}; }
			if (a.url.rfind ("https://elsewhere.example/", 0) == 0) return {200, has (".wav") ? wav : sine.dump (), ""};
			if (a.bearer != good) return {401, "{}", ""};
			if (has ("/download/")) return {302, "", std::string ("https://elsewhere.example/file") + (has (".wav") ? ".wav" : ".nam")};
			if (has ("/api/v1/models")) return {200, J {{"data", has ("architecture=2") ? J::array () : J::array ({{{"id", 7}, {"name", "Old"}}})}}.dump (), ""};
			if (has ("/api/v1/tones/42")) return {200, R"({"id":42,"title":"T"})", ""};
			if (has ("/favorited")) return {200, R"({"data":[{"id":42}],"page":1,"total_pages":1})", ""};
			return {404, "", ""};
		};
		auto tell = [] (Host& h, J j) { j["t"] = "t3k"; h.handle (j.dump ()); };
		auto wait = [&] (Host& h, int n) { for (int k = 0; k < 200; k++) { h.tick (); for (auto i = got.rbegin (); i != got.rend (); ++i) if ((*i)["t"] == "t3k" && (*i)["n"] == n) { const J r = *i; got.clear (); return r; } Sleep (5); } return J ({{"ok", "never"}}); };
		auto state = [&] (Host& h) { got.clear (); h.handle (R"({"t":"look"})"); return got.back (); };
		auto param = [&] (const char* k) { const std::string key = std::string (k) + "="; const auto at = page.find (key); return at == std::string::npos ? std::string () : page.substr (at + key.size (), page.find ('&', at) - at - key.size ()); };
		const auto tone = [] (const char* gear, const char* file, int model) { return J {{"id", 42}, {"title", "Plexi"}, {"gear", gear}, {"format", "nam"}, {"creator", "someone"}, {"license", "t3k"}, {"model", {{"id", model}, {"name", "Bright"}, {"url", std::string ("https://www.tone3000.com/api/v1/models/1/download/") + file}}}}; };
		{
			Host h (dir, w); h.handle (R"({"t":"ready"})"); CHECK (state (h)["t3k"]["available"] == true && state (h)["t3k"]["connected"] == false);
			tell (h, {{"do", "list"}, {"which", "favorited"}, {"n", 1}}); CHECK (wait (h, 1)["status"] == 401); CHECK (asks.empty ()); // (nothing's asked without a sign-in)
			tell (h, {{"do", "browse"}, {"format", "nam"}, {"gear", "amp-cab"}}); CHECK (param ("client_id") == "t3k_pub_test" && param ("prompt") == "select_tone" && param ("code_challenge").size () == 43 && param ("redirect_uri") == "http%3A%2F%2F127.0.0.1%2Fcallback" && param ("format") == "nam" && param ("gears") == "amp-cab");
			h.browsed (std::string (Tone3000::kBack) + "?code=c&state=wrong&tone_id=42"); CHECK (wait (h, -1)["ok"] == false); CHECK (asks.empty ()); // someone else's
			tell (h, {{"do", "browse"}}); const std::string st = param ("state"); h.browsed (std::string (Tone3000::kBack) + "?canceled=true"); { const auto r = wait (h, -1); CHECK (r["ok"] == true && r["body"]["tone"].is_null ()); }
			h.browsed (std::string (Tone3000::kBack) + "?code=c&tone_id=42&state=" + st); CHECK (wait (h, -1)["ok"] == false); // an old answer isn't taken twice
			tell (h, {{"do", "browse"}}); h.browsed (std::string (Tone3000::kBack) + "?code=c%2Bd&tone_id=42&state=" + param ("state")); { const auto r = wait (h, -1); CHECK (r["ok"] == true && r["body"]["tone"] == 42 && r["connected"] == true); } CHECK (asks.back ().form.find ("code=c%2Bd&code_verifier=") != std::string::npos);
			tell (h, {{"do", "list"}, {"which", "favorited"}, {"gear", "pedal"}, {"query", "a b"}, {"n", 2}}); CHECK (wait (h, 2)["body"]["data"].size () == 1); CHECK (asks.back ().url.find ("&query=a%20b&gear=pedal") != std::string::npos);
			tell (h, {{"do", "tone"}, {"id", 42}, {"n", 3}}); { const auto r = wait (h, 3); CHECK (r["body"]["tone"]["title"] == "T" && r["body"]["models"].size () == 1); } // (the older kind, as there's no newer)
			{ std::lock_guard l (mu); good = "moved on"; } tell (h, {{"do", "list"}, {"which", "favorited"}, {"n", 4}}); CHECK (wait (h, 4)["ok"] == true); // an expired sign-in renews itself
			{ std::lock_guard l (mu); asks.clear (); } tell (h, {{"do", "use"}, {"n", 5}, {"tone", tone ("amp-cab", "a.nam", 1)}}); CHECK (wait (h, 5)["ok"] == true);
			for (auto& a : asks) CHECK (a.url.rfind ("https://www.tone3000.com/", 0) == 0 || a.bearer.empty ()); // the sign-in stays with TONE3000
			auto s = state (h); CHECK (s["amp"] != "" && s["params"]["cab.on"] == 0 && s["files"][0]["name"] == "Plexi" && s["files"][0]["by"] == "someone");
			tell (h, {{"do", "use"}, {"n", 6}, {"tone", tone ("pedal", "b.nam", 2)}}); CHECK (wait (h, 6)["ok"] == true); s = state (h); CHECK (s["drive"] != "" && s["params"]["drive.on"] == 1 && s["params"]["drive.drive"] == 5);
			tell (h, {{"do", "use"}, {"n", 7}, {"tone", tone ("cab", "c.wav", 3)}}); CHECK (wait (h, 7)["ok"] == true); s = state (h); CHECK (s["cab"] != "" && s["params"]["cab.on"] == 1 && s["files"].size () == 3);
			{ auto bad = tone ("amp", "x", 9); bad["model"]["url"] = "https://evil.example/x.nam"; tell (h, {{"do", "use"}, {"n", 8}, {"tone", bad}}); CHECK (wait (h, 8)["ok"] == false); }
			// a rig whose file is gone: it's got again
			const std::string amp = s["amp"]; CHECK (fs::remove (wide (amp))); h.handle (J {{"t", "load"}, {"which", "amp"}, {"path", ""}}.dump ()); h.handle (J {{"t", "rig"}, {"params", J::object ()}, {"amp", amp}, {"cab", ""}, {"drive", ""}}.dump ());
			for (int k = 0; k < 200 && !fs::exists (wide (amp)); k++) Sleep (5); for (int k = 0; k < 10; k++) { h.tick (); Sleep (5); } CHECK (state (h)["amp"] == amp);
			{ std::lock_guard l (mu); slow = true; } tell (h, {{"do", "list"}, {"which", "favorited"}, {"n", 9}}); CHECK (wait (h, 9)["status"] == 429); slow = false;
		}
		std::string kept; { std::ifstream in (dir / L"tone3000.bin", std::ios::binary); kept.assign (std::istreambuf_iterator<char> (in), {}); } CHECK (!kept.empty ()); if (argc > 1 && !std::strcmp (argv[1], "net")) CHECK (kept.find ("access") == std::string::npos); // locked, not readable
		{ // opened again: still signed in. Ended on their side: signed out, and says so.
			Host h (dir, w); CHECK (state (h)["t3k"]["connected"] == true); { std::lock_guard l (mu); good = "x"; ended = true; } tell (h, {{"do", "list"}, {"which", "favorited"}, {"n", 1}}); { const auto r = wait (h, 1); CHECK (r["status"] == 401 && r["connected"] == false); } CHECK (!fs::exists (dir / L"tone3000.bin"));
			ended = false; tell (h, {{"do", "browse"}}); h.browsed (std::string (Tone3000::kBack) + "?code=c&state=" + param ("state")); CHECK (wait (h, -1)["connected"] == true); tell (h, {{"do", "out"}, {"n", 2}}); CHECK (wait (h, 2)["connected"] == false); CHECK (!fs::exists (dir / L"tone3000.bin"));
		}
		std::error_code ec; fs::remove_all (dir, ec);
	}

	if (argc > 1 && !std::strcmp (argv[1], "net")) // the real thing, against GitHub
	{
		const auto a = winHttp ({"GET", "https://github.com/N0lSES/Nabbit", "", ""}), b = winHttp ({"GET", "https://github.com/N0lSES/Nabbit/releases/latest", "", ""}), c = winHttp ({"POST", "https://github.com/login/oauth/access_token", "", "client_id=x&code=y"}), d = winHttp ({"GET", "https://api.github.com/user", "wrong", ""}), e = winHttp ({"GET", "https://nothing.invalid/", "", ""}), f = winHttp ({"GET", "http://github.com/", "", ""});
		std::printf ("net: %d (%zu bytes), %d -> %s, %d, %d, %d, %d\n", a.status, a.body.size (), b.status, b.location.c_str (), c.status, d.status, e.status, f.status);
		CHECK (a.status == 200 && a.body.find ("<html") != std::string::npos); CHECK (b.status == 302 && b.location.find ("/releases/tag/") != std::string::npos); CHECK (c.status >= 200 && c.status < 500); CHECK (d.status == 401); CHECK (e.status == 0); CHECK (f.status == 0);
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
