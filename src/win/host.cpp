#include <windows.h>
#include "host.h"
#include "text.h"
#include "t3k_key.h"
#include <algorithm>
#include <fstream>

namespace noodle
{
namespace fs = std::filesystem;
static fs::path pathOf (const std::string& s) { return fs::path (wide (s)); }
static std::string textOf (const fs::path& p) { return utf8 (p.wstring ()); }
static std::string ending (const fs::path& p) { auto e = textOf (p.extension ()); for (auto& c : e) c = (char)std::tolower ((unsigned char)c); return e; }

Host::Host (fs::path f, Window w) : folder (std::move (f)), file (folder / L"settings.json"), window (std::move (w))
{
	std::error_code ec; fs::create_directories (folder, ec);
	for (auto& from : {file, folder / L"settings.last.json"})
	{
		try { std::ifstream in (from, std::ios::binary); if (in) kept = Json::parse (in); } catch (...) { }
		if (kept.is_object ()) break;
	}
	if (!kept.is_object ()) kept = Json::object ();
	const std::string own = kept.contains ("t3kKey") && kept["t3kKey"].is_string () ? kept["t3kKey"].get<std::string> () : "";
	t3k = std::make_unique<Tone3000> (own.empty () ? NOODLE_T3K_KEY : own, folder, window.http);
	for (auto* k : {"params", "audio", "ui"}) if (!kept[k].is_object ()) kept[k] = Json::object ();
	for (auto* k : {"amp", "cab", "drive"}) if (!kept[k].is_string ()) kept[k] = "";
	if (!kept["files"].is_array ()) kept["files"] = Json::array ();
	for (auto& [k, v] : kept["params"].items ()) if (v.is_number () && k != "mute") engine.set (Engine::find (k), v.get<float> ());
	for (auto* k : {"amp", "cab", "drive"})
	{
		const std::string p = kept[k];
		try { if (!p.empty ()) put (k, p); }
		catch (const std::exception& e) { trouble = textOf (pathOf (p).filename ()) + ": " + e.what (); kept[k] = ""; }
	}
}
static fs::path tonesIn (const fs::path& folder) { return folder / L"tones"; }
void Host::put (const std::string& which, const std::string& path)
{
	const auto p = pathOf (path);
	if (which == "amp") engine.loadAmp (p); else if (which == "drive") engine.loadDrive (p); else engine.loadCab (p);
}
const Host::Json* Host::listed (const std::string& path) const
{
	for (auto& f : kept["files"]) if (f.value ("path", "") == path) return &f;
	return nullptr;
}
Host::~Host () { t3k.reset (); device.reset (); if (dirty) save (); }

void Host::save ()
{
	dirty = false;
	// Written beside it first, so a power cut leaves the old one whole.
	const fs::path next = folder / L"settings.next.json";
	{ std::ofstream out (next, std::ios::binary); out << kept.dump (1, '\t', false, Json::error_handler_t::replace); if (!out.flush ()) return; }
	std::error_code ec; fs::copy_file (file, folder / L"settings.last.json", fs::copy_options::overwrite_existing, ec);
	MoveFileExW (next.c_str (), file.c_str (), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
void Host::send (const Json& j) { window.send (j.dump (-1, ' ', false, Json::error_handler_t::replace)); }
void Host::say (const std::string& text, bool bad) { send ({{"t", "say"}, {"text", text}, {"bad", bad}}); }

AudioChoice Host::choice () const
{
	AudioChoice c; const auto& a = kept["audio"];
	auto text = [&] (const char* k) { return a.contains (k) && a[k].is_string () ? a[k].get<std::string> () : std::string (); };
	auto num = [&] (const char* k) { return a.contains (k) && a[k].is_number () ? a[k].get<double> () : 0.0; };
	c.kind = text ("kind"); c.driver = text ("driver"); c.in = text ("in"); c.out = text ("out");
	c.inChannel = (int)num ("inChannel"); c.outChannel = (int)num ("outChannel"); c.buffer = (int)num ("buffer"); c.rate = num ("rate");
	return c;
}
void Host::open ()
{
	device.reset (); // (first: many interfaces can only be open once)
	changed = false; trouble.clear (); wait = 0; opens++;
	const auto c = choice ();
	if (c.kind.empty ()) return;
	try { device = openAudio (c, *this, window.hwnd, [this] { changed = true; }); }
	catch (const std::exception& e) { trouble = e.what (); }
}

Host::Json Host::describe (const fs::path& p)
{
	Json j {{"path", textOf (p)}, {"name", textOf (p.stem ())}, {"kind", ending (p) == ".wav" ? "cab" : "amp"}, {"what", ""}, {"cabIn", false}};
	std::error_code ec; j["gone"] = !fs::exists (p, ec);
	if (j["kind"] == "amp" && !j["gone"])
	{
		try
		{
			std::ifstream in (p, std::ios::binary); const auto m = Json::parse (in).value ("metadata", Json::object ());
			auto text = [&] (const char* k) { return m.contains (k) && m[k].is_string () ? m[k].get<std::string> () : std::string (); };
			if (!text ("name").empty ()) j["name"] = text ("name");
			const auto make = text ("gear_make"), model = text ("gear_model"), gear = text ("gear_type");
			j["what"] = make + (make.empty () || model.empty () ? "" : " ") + model; j["cabIn"] = gear.find ("cab") != std::string::npos; j["pedal"] = gear == "pedal"; j["by"] = text ("modeled_by");
		}
		catch (...) { }
	}
	return j;
}
void Host::load (const std::string& which, const std::string& path, const Json& tone)
{
	const auto p = pathOf (path);
	try { put (which, path); }
	catch (const std::exception& e) { say ((tone.is_object () ? tone.value ("title", "") : textOf (p.filename ())) + ": " + e.what (), true); state (); return; }
	kept[which] = path; dirty = true;
	if (!path.empty ())
	{
		auto& list = kept["files"];
		auto it = std::find_if (list.begin (), list.end (), [&] (const Json& j) { return j.value ("path", "") == path; });
		auto d = describe (p); d["kind"] = which;
		// (a tone from TONE3000 keeps its own name, maker and licence)
		if (tone.is_object ()) d["t3k"] = tone; else if (it != list.end () && it->contains ("t3k")) d["t3k"] = (*it)["t3k"];
		if (d.contains ("t3k")) { d["name"] = d["t3k"].value ("title", d.value ("name", "")); d["cabIn"] = d["t3k"].value ("gear", "") == "amp-cab"; d["by"] = d["t3k"].value ("creator", ""); }
		if (it == list.end ()) list.push_back (d); else *it = d;
		// A capture that has its cabinet in it goes without another; a bare amp needs one. A pedal just picked is meant to be heard.
		auto turn = [&] (int id, const char* name, float on) { engine.set (id, on); kept["params"][name] = on; };
		if (which == "amp") { turn (amp_on, "amp.on", 1); turn (cab_on, "cab.on", d["cabIn"] ? 0.0f : 1.0f); if (d["cabIn"]) say ("This capture has its cabinet in it, so the cab is off."); }
		else if (which == "drive") { turn (drive_on, "drive.on", 1); for (auto [id, name] : {std::pair {drive_drive, "drive.drive"}, {drive_tone, "drive.tone"}, {drive_level, "drive.level"}}) turn (id, name, 5); }
		else turn (cab_on, "cab.on", 1);
	}
	state ();
}
// A tone from TONE3000 whose file is gone (or a rig from another PC): got again.
bool Host::fetch (const std::string& which, const std::string& path)
{
	std::error_code ec; if (path.empty () || fs::exists (pathOf (path), ec)) return false;
	const Json* f = listed (path); if (!f || !f->contains ("t3k") || !t3k->connected ()) return false;
	get ((*f)["t3k"], which, pathOf (path), 0);
	return true;
}
void Host::get (const Json& tone, const std::string& which, const fs::path& to, int n)
{
	t3k->download (tone.at ("model").at ("url").get<std::string> (), to, [this, tone, which, to, n] (Json r) {
		if (r["ok"]) load (which, textOf (to), tone); else if (!n) say (tone.value ("title", "The tone") + ": " + r.value ("error", ""), true);
		if (n) answer (n) (r);
	});
}
Tone3000::Done Host::answer (int n)
{
	return [this, n] (Json r) { r["t"] = "t3k"; r["n"] = n; r["connected"] = t3k->connected (); send (r); };
}
void Host::browsed (const std::string& address)
{
	window.closeBrowse ();
	t3k->back (address, answer (-1));
}
void Host::tone3000 (const Json& m)
{
	const std::string what = m.value ("do", ""); const int n = m.value ("n", 0);
	if (!t3k->available ()) return;
	if (what == "browse") window.browse (t3k->browse (m.value ("format", ""), m.value ("gear", "")));
	else if (what == "place") window.place (m.value ("x", 0), m.value ("y", 0), m.value ("w", 0), m.value ("h", 0));
	else if (what == "close") window.closeBrowse ();
	else if (what == "me") t3k->me (answer (n));
	else if (what == "list") t3k->list (m.value ("which", ""), m.value ("page", 1), m.value ("query", ""), m.value ("gear", ""), answer (n));
	else if (what == "tone") t3k->tone (m.at ("id").get<int64_t> (), answer (n));
	else if (what == "favorite") t3k->favorite (m.at ("id").get<int64_t> (), m.value ("on", true), answer (n));
	else if (what == "out") { t3k->signOut (); window.forget (); answer (n) ({{"ok", true}, {"body", nullptr}}); }
	else if (what == "use")
	{
		const Json& tone = m.at ("tone"); const auto id = tone.at ("id").get<int64_t> (), model = tone.at ("model").at ("id").get<int64_t> ();
		const std::string url = tone.at ("model").at ("url").get<std::string> (), bare = url.substr (0, url.find ('?')), end = bare.size () > 4 ? bare.substr (bare.size () - 4) : "", gear = tone.value ("gear", "");
		const bool cab = end == ".wav" || tone.value ("format", "") == "ir";
		get (tone, cab ? "cab" : gear == "pedal" || gear == "outboard" ? "drive" : "amp", tonesIn (folder) / (std::to_wstring (id) + L"-" + std::to_wstring (model) + (cab ? L".wav" : L".nam")), n);
	}
}
void Host::files (const std::vector<fs::path>& all)
{
	int other = 0;
	for (auto& p : all)
	{
		const auto e = ending (p);
		if (e == ".nam") load (describe (p).value ("pedal", false) ? "drive" : "amp", textOf (p)); else if (e == ".wav") load ("cab", textOf (p)); else other++;
	}
	if (other) say ("Noodle opens amp captures (.nam) and cabinets (.wav).", true);
}

void Host::state ()
{
	Json params = Json::object ();
	for (auto& [k, v] : kept["params"].items ()) params[k] = v;
#define X(id, name, def) params[name] = engine.get (id);
	NOODLE_PARAMS (X)
#undef X
	Json a {{"choice", kept["audio"]}, {"trouble", trouble}, {"open", (bool)device}};
	Json asio = Json::array (), ins = Json::array (), outs = Json::array ();
	for (auto& d : asioDrivers ()) asio.push_back (d.name);
	for (auto& d : windowsDevices (true)) ins.push_back ({{"id", d.id}, {"name", d.name}});
	for (auto& d : windowsDevices (false)) outs.push_back ({{"id", d.id}, {"name", d.name}});
	a["asio"] = asio; a["ins"] = ins; a["outs"] = outs;
	if (device) { const auto i = device->info (); a["info"] = {{"name", i.name}, {"rate", i.rate}, {"buffer", i.buffer}, {"delay", i.delayMs + 1000.0 * engine.latency () / engine.sampleRate ()}, {"ins", i.ins}, {"outs", i.outs}, {"buffers", i.buffers}, {"panel", i.panel}}; }
	for (auto& f : kept["files"]) { std::error_code ec; f["gone"] = !fs::exists (pathOf (f.value ("path", "")), ec); }
	send ({{"t", "state"}, {"params", params}, {"amp", kept["amp"]}, {"cab", kept["cab"]}, {"drive", kept["drive"]}, {"t3k", {{"available", t3k->available ()}, {"connected", t3k->connected ()}}}, {"files", kept["files"]}, {"ui", kept["ui"]}, {"audio", a}, {"version", NOODLE_VERSION}});
}

void Host::handle (const std::string& message)
{
	try
	{
		const auto m = Json::parse (message); const std::string t = m.value ("t", "");
		if (t == "param")
		{
			const std::string k = m.value ("id", ""); const int id = Engine::find (k); if (id < 0) return;
			const float v = std::min (std::max (m.value ("v", 0.0f), id == input_gain ? -24.0f : 0.0f), id == delay_time ? 2000.0f : id == input_gain ? 24.0f : 10.0f);
			engine.set (id, v); if (id != mute) { kept["params"][k] = v; dirty = true; }
		}
		else if (t == "ready") { if (!opens) open (); state (); }
		else if (t == "rig") // a whole rig: knobs, amp, cab
		{
			const Json knobs = m.value ("params", Json::object ()); // (named: the loop needs it to stay)
			for (auto& [k, v] : knobs.items ()) if (v.is_number () && k != "mute" && k != "input" && k != "volume") { const int id = Engine::find (k); if (id >= 0) { engine.set (id, v.get<float> ()); kept["params"][k] = v; } }
			for (std::string which : {"amp", "cab", "drive"})
			{
				const std::string p = m.value (which, ""); if (p == kept[which].get<std::string> ()) continue;
				if (fetch (which, p)) { put (which, ""); kept[which] = ""; continue; } // (back in a moment)
				try { put (which, p); kept[which] = p; }
				catch (const std::exception& e) { say (textOf (pathOf (p).filename ()) + ": " + e.what (), true); put (which, ""); kept[which] = ""; }
			}
			dirty = true; state ();
		}
		else if (t == "load") { const std::string w = m.value ("which", ""), p = m.value ("path", ""); if ((w == "amp" || w == "cab" || w == "drive") && !fetch (w, p)) load (w, p); }
		else if (t == "t3k") tone3000 (m);
		else if (t == "pick") files (window.pickFiles ());
		else if (t == "unlist")
		{
			const std::string p = m.value ("path", ""); auto& l = kept["files"];
			l.erase (std::remove_if (l.begin (), l.end (), [&] (const Json& j) { return j.value ("path", "") == p; }), l.end ());
			for (auto* w : {"amp", "cab", "drive"}) if (kept[w] == p) { put (w, ""); kept[w] = ""; }
			dirty = true; state ();
		}
		else if (t == "audio") { kept["audio"] = m.value ("choice", Json::object ()); dirty = true; open (); state (); }
		else if (t == "reopen") { open (); state (); }
		else if (t == "look") state ();
		else if (t == "panel") { if (device) device->panel (); }
		else if (t == "tuner") listening = m.value ("on", false);
		else if (t == "keep") { kept["ui"] = m.value ("ui", Json::object ()); dirty = true; }
		else if (t == "link") { if (m.value ("to", "") == "tone3000") window.openLink ("https://www.tone3000.com/"); else if (const std::string u = m.value ("url", ""); u.rfind ("https://www.tone3000.com/", 0) == 0) window.openLink (u); }
	}
	catch (const std::exception& e) { say (std::string ("Something went wrong: ") + e.what (), true); }
}

void Host::tick ()
{
	ticks++;
	engine.tidyUp (); t3k->drain ();
	if (changed.exchange (false)) wait = 6; // (its settings window may send several at once)
	if (wait > 0 && --wait == 0)
	{
		// The size picked in the interface's own window wins over the one remembered here.
		if (kept["audio"].value ("kind", "") == "asio") { kept["audio"]["buffer"] = 0; dirty = true; }
		open (); state ();
	}
	// Windows audio that isn't there (unplugged): looked for again now and then. (Not ASIO: its drivers may put up a window each time.)
	if (!device && !trouble.empty () && ticks % 60 == 0 && opens && (kept["audio"].value ("kind", "") == "shared" || kept["audio"].value ("kind", "") == "exclusive")) { open (); if (device) state (); }
	if (dirty && ticks % 40 == 0) save ();

	const auto m = engine.meters ();
	Json j {{"t", "now"}, {"in", m.in}, {"out", m.out}, {"gate", m.gate}, {"load", m.load}, {"clip", m.clipped}, {"drops", device ? device->dropouts () : 0}};
	if (device && ticks % 20 == 0) j["delay"] = device->info ().delayMs + 1000.0 * engine.latency () / engine.sampleRate ();
	if (listening) { const auto p = engine.tuner.read (); j["hz"] = p.hz; j["sure"] = p.sure; }
	send (j);
}
} // namespace noodle
