#include <windows.h>
#include <bcrypt.h>
#include <dpapi.h>
#include <winhttp.h>
#include "t3k.h"
#include "text.h"
#include <chrono>
#include <fstream>

namespace noodle
{
#define NOODLE_WIDE2(x) L##x
#define NOODLE_WIDE(x) NOODLE_WIDE2 (x)
static const std::string SITE = "https://www.tone3000.com";
static int64_t now () { return std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now ().time_since_epoch ()).count (); }

std::string encodeUrl (const std::string& s)
{
	static const char* const hex = "0123456789ABCDEF"; std::string r;
	for (unsigned char c : s) if (std::isalnum (c) || c == '-' || c == '_' || c == '.' || c == '~') r += (char)c; else { r += '%'; r += hex[c >> 4]; r += hex[c & 15]; }
	return r;
}
static std::string decodeUrl (const std::string& s)
{
	std::string r;
	for (size_t i = 0; i < s.size (); i++)
	{
		if (s[i] == '%' && i + 2 < s.size () && std::isxdigit ((unsigned char)s[i + 1]) && std::isxdigit ((unsigned char)s[i + 2])) { r += (char)std::stoi (s.substr (i + 1, 2), nullptr, 16); i += 2; }
		else r += s[i] == '+' ? ' ' : s[i];
	}
	return r;
}
static std::string base64url (const uint8_t* b, size_t n)
{
	static const char* const abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"; std::string r; uint32_t v = 0; int bits = 0;
	for (size_t i = 0; i < n; i++) { v = v << 8 | b[i]; bits += 8; while (bits >= 6) { bits -= 6; r += abc[v >> bits & 63]; } }
	if (bits) r += abc[v << (6 - bits) & 63];
	return r;
}
static std::string randomText (size_t n)
{
	std::vector<uint8_t> b (n);
	if (BCryptGenRandom (nullptr, b.data (), (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) throw std::runtime_error ("Windows gave no random numbers.");
	return base64url (b.data (), n);
}
static std::string challengeOf (const std::string& verifier)
{
	BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr; uint8_t out[32] {};
	const bool ok = BCryptOpenAlgorithmProvider (&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 && BCryptCreateHash (a, &h, nullptr, 0, nullptr, 0, 0) == 0
		&& BCryptHashData (h, (PUCHAR)verifier.data (), (ULONG)verifier.size (), 0) == 0 && BCryptFinishHash (h, out, 32, 0) == 0;
	if (h) BCryptDestroyHash (h);
	if (a) BCryptCloseAlgorithmProvider (a, 0);
	if (!ok) throw std::runtime_error ("Windows couldn't prepare the sign-in.");
	return base64url (out, 32);
}
static bool ours (const std::string& url) { return url.rfind (SITE + "/", 0) == 0; }

Reply winHttp (const Ask& q)
{
	struct Handle { HINTERNET h; ~Handle () { if (h) WinHttpCloseHandle (h); } };
	Reply r; const std::wstring url = wide (q.url);
	URL_COMPONENTS c {}; c.dwStructSize = sizeof c; wchar_t host[256]; c.lpszHostName = host; c.dwHostNameLength = 256; c.dwUrlPathLength = (DWORD)-1; c.dwExtraInfoLength = (DWORD)-1;
	if (!WinHttpCrackUrl (url.c_str (), 0, 0, &c) || c.nScheme != INTERNET_SCHEME_HTTPS) return r;
	std::wstring path (c.lpszUrlPath, c.dwUrlPathLength); path.append (c.lpszExtraInfo, c.dwExtraInfoLength); if (path.empty ()) path = L"/";
	static const Handle session {WinHttpOpen (L"Noodle/" NOODLE_WIDE (NOODLE_VERSION), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
	WinHttpSetTimeouts (session.h, 10000, 10000, 20000, 60000);
	const Handle to {WinHttpConnect (session.h, host, c.nPort, 0)}; if (!to.h) return r;
	const Handle ask {WinHttpOpenRequest (to.h, wide (q.method).c_str (), path.c_str (), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)}; if (!ask.h) return r;
	// Where it sends us on to is looked at first: the sign-in mustn't go along to another site.
	DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, all = WINHTTP_DECOMPRESSION_FLAG_ALL; WinHttpSetOption (ask.h, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never); WinHttpSetOption (ask.h, WINHTTP_OPTION_DECOMPRESSION, &all, sizeof all);
	std::wstring head = L"Accept: application/json, */*\r\n";
	if (!q.bearer.empty ()) head += L"Authorization: Bearer " + wide (q.bearer) + L"\r\n";
	if (!q.form.empty ()) head += L"Content-Type: application/x-www-form-urlencoded\r\n";
	if (!WinHttpSendRequest (ask.h, head.c_str (), (DWORD)-1, q.form.empty () ? nullptr : (void*)q.form.data (), (DWORD)q.form.size (), (DWORD)q.form.size (), 0) || !WinHttpReceiveResponse (ask.h, nullptr)) return r;
	DWORD status = 0, size = sizeof status; WinHttpQueryHeaders (ask.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr);
	wchar_t loc[4096]; size = sizeof loc; if (WinHttpQueryHeaders (ask.h, WINHTTP_QUERY_LOCATION, nullptr, loc, &size, nullptr)) r.location = utf8 (loc);
	for (;;)
	{
		DWORD n = 0; if (!WinHttpQueryDataAvailable (ask.h, &n)) return {}; if (!n) break;
		const size_t at = r.body.size (); if (at + n > (64u << 20)) return {};
		r.body.resize (at + n); DWORD got = 0; if (!WinHttpReadData (ask.h, r.body.data () + at, n, &got)) return {}; r.body.resize (at + got);
	}
	r.status = (int)status;
	return r;
}

// ---- keeping the sign-in: locked with this Windows account's own key ----
Tone3000::Tone3000 (std::string k, std::filesystem::path folder, Http h) : key (std::move (k)), file (folder / L"tone3000.bin"), http (std::move (h))
{
	std::ifstream in (file, std::ios::binary); std::string b ((std::istreambuf_iterator<char> (in)), {});
	DATA_BLOB from {(DWORD)b.size (), (BYTE*)b.data ()}, to {};
	if (!b.empty () && CryptUnprotectData (&from, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &to))
	{
		try { const auto j = Json::parse (std::string ((char*)to.pbData, to.cbData)); tokens = {j.at ("access"), j.at ("refresh"), j.at ("until")}; } catch (...) { }
		SecureZeroMemory (to.pbData, to.cbData); LocalFree (to.pbData);
	}
	thread = std::thread ([this] {
		for (;;)
		{
			std::function<void ()> job;
			{ std::unique_lock l (lock); more.wait (l, [this] { return stop || !jobs.empty (); }); if (stop) return; job = std::move (jobs.front ()); jobs.pop_front (); }
			job ();
		}
	});
}
Tone3000::~Tone3000 () { { std::lock_guard l (lock); stop = true; } more.notify_all (); thread.join (); }
bool Tone3000::connected () { std::lock_guard l (lock); return !tokens.refresh.empty (); }
void Tone3000::keep (const Tokens& t) // (with the lock held)
{
	tokens = t;
	std::error_code ec; if (t.refresh.empty ()) { std::filesystem::remove (file, ec); return; }
	std::string s = Json {{"access", t.access}, {"refresh", t.refresh}, {"until", t.until}}.dump ();
	DATA_BLOB from {(DWORD)s.size (), (BYTE*)s.data ()}, to {};
	if (!CryptProtectData (&from, L"Noodle", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &to)) return;
	std::ofstream (file, std::ios::binary).write ((char*)to.pbData, to.cbData); LocalFree (to.pbData);
}
void Tone3000::signOut () { std::lock_guard l (lock); session++; keep ({}); }

void Tone3000::drain ()
{
	std::vector<std::function<void ()>> ready;
	{ std::lock_guard l (lock); ready.swap (answers); }
	for (auto& a : ready) a ();
}
void Tone3000::work (std::function<Json ()> job, Done done)
{
	{
		std::lock_guard l (lock);
		jobs.push_back ([this, job = std::move (job), done = std::move (done)] {
			Json j; try { j = job (); } catch (const std::exception&) { j = {{"ok", false}, {"status", 0}, {"error", "TONE3000 sent something Noodle doesn't understand."}}; }
			std::lock_guard k (lock); answers.push_back ([done, j = std::move (j)] { done (j); });
		});
	}
	more.notify_one ();
}

// ---- asking ----
Tone3000::Json Tone3000::bad (const Reply& r)
{
	const char* why = r.status == 0 ? "TONE3000 can't be reached. Are you online?" : r.status == 401 ? "Sign in to TONE3000 again." : r.status == 403 ? "This tone is private." : r.status == 404 ? "This tone isn't on TONE3000 any more."
		: r.status == 429 ? "TONE3000 is asking for a little pause. Try again in a minute." : "TONE3000 has a problem right now. Try again in a while.";
	return {{"ok", false}, {"status", r.status}, {"error", why}};
}
bool Tone3000::take (const Reply& r) // new tokens, from an answer
{
	if (r.status < 200 || r.status > 299) return false;
	const auto j = Json::parse (r.body, nullptr, false);
	if (!j.is_object () || !j.contains ("access_token") || !j["access_token"].is_string ()) return false;
	std::lock_guard l (lock);
	keep ({j["access_token"], j.contains ("refresh_token") && j["refresh_token"].is_string () ? j["refresh_token"].get<std::string> () : tokens.refresh, now () + (j.contains ("expires_in") && j["expires_in"].is_number () ? j["expires_in"].get<int64_t> () : 3600)});
	return true;
}
bool Tone3000::refresh ()
{
	std::string with; int was; { std::lock_guard l (lock); with = tokens.refresh; was = session; }
	if (with.empty ()) return false;
	const auto r = http ({"POST", SITE + "/api/v1/oauth/token", "", "grant_type=refresh_token&refresh_token=" + encodeUrl (with) + "&client_id=" + encodeUrl (key)});
	{ std::lock_guard l (lock); if (was != session) return false; } // (signed out meanwhile)
	if (take (r)) return true;
	if (r.status == 400 || r.status == 401) { std::lock_guard l (lock); keep ({}); } // that sign-in has ended
	return false;
}
Reply Tone3000::asked (const std::string& method, std::string url)
{
	Tokens t; { std::lock_guard l (lock); t = tokens; }
	if (t.refresh.empty ()) return {401, "", ""};
	if (now () > t.until - 60) { refresh (); std::lock_guard l (lock); t = tokens; if (t.refresh.empty ()) return {401, "", ""}; }
	Reply r; bool again = false;
	for (int hop = 0; hop < 5; hop++)
	{
		r = http ({method, url, ours (url) ? t.access : "", ""});
		if (r.status == 401 && !again && ours (url)) { again = true; if (!refresh ()) return r; std::lock_guard l (lock); t = tokens; continue; }
		if (r.status < 301 || r.status > 308 || r.location.empty ()) return r;
		url = r.location.front () == '/' ? SITE + r.location : r.location;
		if (url.rfind ("https://", 0) != 0) return {0, "", ""};
	}
	return {0, "", ""};
}
Tone3000::Json Tone3000::get (const std::string& path)
{
	const auto r = asked ("GET", SITE + path);
	if (r.status < 200 || r.status > 299) return bad (r);
	return {{"ok", true}, {"body", Json::parse (r.body)}};
}

// ---- signing in, and picking from the catalog ----
static bool isGear (const std::string& g) { return g == "amp" || g == "amp-cab" || g == "pedal" || g == "cab"; }
std::string Tone3000::browse (const std::string& format, const std::string& gears)
{
	verifier = randomText (32); state = randomText (16);
	std::string u = SITE + "/api/v1/oauth/authorize?response_type=code&code_challenge_method=S256&client_id=" + encodeUrl (key) + "&redirect_uri=" + encodeUrl (kBack) + "&code_challenge=" + challengeOf (verifier) + "&state=" + state
		+ "&architecture=2&menubar=true&preview=true";
	u += "&prompt=select_tone";
	if (isGear (gears)) u += "&gears=" + gears;
	if (!format.empty ()) u += "&format=" + encodeUrl (format);
	return u;
}
void Tone3000::back (const std::string& address, Done done)
{
	std::map<std::string, std::string> q; std::string s = address.substr (std::min (address.size (), address.find ('?') + 1)); s = s.substr (0, s.find ('#'));
	for (size_t a = 0; a < s.size ();) { const size_t e = std::min (s.find ('&', a), s.size ()); const auto part = s.substr (a, e - a); const size_t eq = part.find ('='); if (eq != std::string::npos) q[decodeUrl (part.substr (0, eq))] = decodeUrl (part.substr (eq + 1)); a = e + 1; }
	const bool mine = !state.empty () && q["state"] == state; const std::string with = verifier;
	verifier.clear (); state.clear (); // (good for one answer)
	Json tone = nullptr; if (!q["tone_id"].empty () && q["tone_id"].size () < 16 && q["tone_id"].find_first_not_of ("0123456789") == std::string::npos) tone = std::stoll (q["tone_id"]);
	const std::string code = q["code"], error = q["error"]; const bool gave = q["canceled"] == "true";
	if (!mine && !gave) { done ({{"ok", false}, {"status", 0}, {"error", "That sign-in didn't come from Noodle, so it wasn't used. Try again."}}); return; }
	if (!mine || code.empty ()) { if (error.empty () || error == "access_denied") done ({{"ok", true}, {"body", {{"tone", nullptr}}}}); else done ({{"ok", false}, {"status", 0}, {"error", "TONE3000 couldn't sign you in. Try again."}}); return; }
	work ([this, code, with, tone]() -> Json {
		const auto r = http ({"POST", SITE + "/api/v1/oauth/token", "", "grant_type=authorization_code&code=" + encodeUrl (code) + "&code_verifier=" + with + "&redirect_uri=" + encodeUrl (kBack) + "&client_id=" + encodeUrl (key)});
		if (!take (r)) return {{"ok", false}, {"status", r.status}, {"error", r.status ? "TONE3000 couldn't sign you in. Try again." : "TONE3000 can't be reached. Are you online?"}};
		return {{"ok", true}, {"body", {{"tone", tone}}}};
	}, std::move (done));
}

void Tone3000::me (Done d) { work ([this] { return get ("/api/v1/user"); }, std::move (d)); }
void Tone3000::list (const std::string& which, int page, const std::string& query, const std::string& gear, Done d)
{
	const bool feed = which == "trending" || which == "latest";
	if (!feed && which != "favorited" && which != "downloaded" && which != "created") return;
	std::string path = "/api/v1/tones/" + which;
	if (!feed) path += "?page_size=24&page=" + std::to_string (std::max (1, page)) + (query.empty () ? "" : "&query=" + encodeUrl (query));
	if (isGear (gear) && which != "latest") path += std::string (feed ? "?" : "&") + "gear=" + gear;
	work ([this, path] { return get (path); }, std::move (d));
}
void Tone3000::tone (int64_t id, Done d)
{
	work ([this, id = std::to_string (id)]() -> Json {
		auto t = get ("/api/v1/tones/" + id); if (!t["ok"]) return t;
		// The newer kind of capture (A2) is lighter on the PC; the older kind when that's all there is.
		auto m = get ("/api/v1/models?page_size=300&tone_id=" + id + "&architecture=2"); if (!m["ok"]) return m;
		if (m["body"].value ("data", Json::array ()).empty ()) { m = get ("/api/v1/models?page_size=300&tone_id=" + id); if (!m["ok"]) return m; }
		return {{"ok", true}, {"body", {{"tone", t["body"]}, {"models", m["body"].value ("data", Json::array ())}}}};
	}, std::move (d));
}
void Tone3000::favorite (int64_t id, bool on, Done d)
{
	work ([this, on, id = std::to_string (id)]() -> Json { const auto r = asked (on ? "PUT" : "DELETE", SITE + "/api/v1/tones/" + id + "/favorite"); return r.status >= 200 && r.status < 300 ? Json {{"ok", true}, {"body", {{"on", on}}}} : bad (r); }, std::move (d));
}
void Tone3000::download (const std::string& url, const std::filesystem::path& to, Done d)
{
	work ([this, url, to]() -> Json {
		std::error_code ec; if (std::filesystem::file_size (to, ec) > 0 && !ec) return {{"ok", true}, {"body", nullptr}};
		if (!ours (url)) return bad ({404, "", ""});
		const auto r = asked ("GET", url); if (r.status < 200 || r.status > 299 || r.body.empty ()) return bad (r.status == 200 ? Reply {} : r);
		std::filesystem::create_directories (to.parent_path (), ec);
		auto part = to; part += L".part";
		{ std::ofstream o (part, std::ios::binary); o.write (r.body.data (), (std::streamsize)r.body.size ()); if (!o.flush ()) return {{"ok", false}, {"status", 0}, {"error", "The tone couldn't be saved. Is the disk full?"}}; }
		std::filesystem::rename (part, to, ec);
		return ec ? Json {{"ok", false}, {"status", 0}, {"error", "The tone couldn't be saved."}} : Json {{"ok", true}, {"body", nullptr}};
	}, std::move (d));
}
} // namespace noodle
