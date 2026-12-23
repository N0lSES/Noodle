// What the screens talk to: the engine, the sound device and what's remembered. Messages are JSON, both ways
// (the window passes them on; the tests send them directly).
#pragma once
#include "audio.h"
#include "engine.h"
#include "json.hpp"
#include "t3k.h"
#include <filesystem>

namespace noodle
{
class Host : AudioClient
{
public:
	using Json = nlohmann::json;
	struct Window // what only the window can do
	{
		std::function<void (const std::string&)> send = [] (const std::string&) {};
		std::function<std::vector<std::filesystem::path> ()> pickFiles = [] { return std::vector<std::filesystem::path> {}; };
		std::function<void (const std::string&)> openLink = [] (const std::string&) {};
		std::function<void (const std::string& url)> browse = [] (const std::string&) {};  // TONE3000's own pages, laid over the screen
		std::function<void (int x, int y, int w, int h)> place = [] (int, int, int, int) {};
		std::function<void ()> closeBrowse = [] {};
		std::function<void ()> forget = [] {};                                             // sign out there, too
		Http http = winHttp;
		void* hwnd = nullptr;
	};
	Host (std::filesystem::path folder, Window w);
	~Host () override;
	void handle (const std::string& message);
	void files (const std::vector<std::filesystem::path>&); // dropped on the window, or picked
	void browsed (const std::string& address);              // TONE3000's pages came to their end
	void tick ();                                           // about 20 times a second
	void save ();
	Json kept;                                              // settings.json

private:
	void rate (double sr) override { engine.prepare (sr); }
	void process (const float* in, float* L, float* R, int n) override { engine.process (in, L, R, n); }
	void state ();
	void say (const std::string& text, bool bad = false);
	void send (const Json&);
	void open ();
	void load (const std::string& which, const std::string& path, const Json& tone = nullptr);
	void put (const std::string& which, const std::string& path);
	bool fetch (const std::string& which, const std::string& path);
	void tone3000 (const Json&);
	void get (const Json& tone, const std::string& which, const std::filesystem::path& to, int n);
	Tone3000::Done answer (int n);
	const Json* listed (const std::string& path) const;
	Json describe (const std::filesystem::path&);
	AudioChoice choice () const;

	std::filesystem::path folder, file;
	Window window;
	Engine engine;
	std::unique_ptr<Tone3000> t3k;
	std::unique_ptr<AudioDevice> device;
	std::string trouble;
	std::atomic<bool> changed {false};
	bool dirty = false, listening = false;
	int ticks = 0, wait = 0, opens = 0;
	float heldIn = 0;
};
} // namespace noodle
