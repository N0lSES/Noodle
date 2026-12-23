// What the screens talk to: the engine, the sound device and what's remembered. Messages are JSON, both ways
// (the window passes them on; the tests send them directly).
#pragma once
#include "audio.h"
#include "engine.h"
#include "json.hpp"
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
		void* hwnd = nullptr;
	};
	Host (std::filesystem::path folder, Window w);
	~Host () override;
	void handle (const std::string& message);
	void files (const std::vector<std::filesystem::path>&); // dropped on the window, or picked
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
	void load (const std::string& which, const std::string& path);
	Json describe (const std::filesystem::path&);
	AudioChoice choice () const;

	std::filesystem::path folder, file;
	Window window;
	Engine engine;
	std::unique_ptr<AudioDevice> device;
	std::string trouble;
	std::atomic<bool> changed {false};
	bool dirty = false, listening = false;
	int ticks = 0, wait = 0, opens = 0;
	float heldIn = 0;
};
} // namespace noodle
