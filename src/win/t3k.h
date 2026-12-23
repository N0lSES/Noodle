// TONE3000 (https://www.tone3000.com/api): signing in, the person's own lists, and getting a tone they picked.
//
// Noodle keeps to what TONE3000 gives independent apps: their own catalog page for finding tones, the lists
// that belong to the person (and the short trending and latest ones), and one download at a time, when it's
// asked for. Everything is asked on one thread of its own; what comes back is handed out by drain().
#pragma once
#include "json.hpp"
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace noodle
{
struct Reply { int status = 0; std::string body, location; }; // status 0: TONE3000 couldn't be reached
struct Ask { std::string method = "GET", url, bearer, form; };
using Http = std::function<Reply (const Ask&)>;
Reply winHttp (const Ask&);

class Tone3000
{
public:
	using Json = nlohmann::json;
	using Done = std::function<void (Json)>; // {"ok": true, "body": …} or {"ok": false, "status": …, "error": "to show"}
	Tone3000 (std::string publishableKey, std::filesystem::path folder, Http = winHttp);
	~Tone3000 ();
	bool available () const { return !key.empty (); }
	bool connected ();
	void drain ();                                     // the window's thread, now and then: answers are given here
	void signOut ();

	// The page to show; and what to do with the address it ends on (one starting with kBack).
	static constexpr const char* kBack = "http://127.0.0.1/callback";
	std::string browse (const std::string& format, const std::string& gears = "");
	void back (const std::string& address, Done);      // body: {"tone": id or null}

	void me (Done);
	void list (const std::string& which, int page, const std::string& query, const std::string& gear, Done);
	void tone (int64_t id, Done);                      // body: {"tone": …, "models": […]}
	void favorite (int64_t id, bool on, Done);
	void download (const std::string& url, const std::filesystem::path& to, Done);

private:
	struct Tokens { std::string access, refresh; int64_t until = 0; };
	void work (std::function<Json ()>, Done);
	Reply asked (const std::string& method, std::string url);
	bool refresh ();
	bool take (const Reply&);
	void keep (const Tokens&);
	Json get (const std::string& path);
	static Json bad (const Reply&);

	const std::string key; const std::filesystem::path file; const Http http;
	std::string verifier, state;
	std::mutex lock; Tokens tokens; int session = 0;   // (tokens, session: under the lock)
	std::condition_variable more; std::deque<std::function<void ()>> jobs; std::vector<std::function<void ()>> answers; bool stop = false;
	std::thread thread;
};
std::string encodeUrl (const std::string&);
} // namespace noodle
