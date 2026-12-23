// Sound in and out of the computer: ASIO (an interface's own driver, the shortest delay) or Windows audio
// (WASAPI), shared with other programs or not.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace noodle
{
struct AudioClient // whoever makes the sound (the engine)
{
	virtual ~AudioClient () = default;
	virtual void rate (double sampleRate) = 0;                                 // before it starts
	virtual void process (const float* in, float* L, float* R, int n) = 0;     // on the audio thread
};
struct AudioChoice
{
	std::string kind = "";      // "asio", "shared", "exclusive"; "" = nothing chosen yet
	std::string driver;         // ASIO: the driver's name
	std::string in, out;        // Windows: device ids ("" = the default one)
	int inChannel = 0, outChannel = 0; // which input; the first of the two outputs
	int buffer = 0;             // samples; 0 = what the device likes
	double rate = 0;            // 0 = what it's set to
	bool operator== (const AudioChoice&) const = default;
};
struct AudioInfo
{
	std::string name;
	double rate = 0;
	int buffer = 0;
	double delayMs = 0;         // in to out, as the driver tells it
	std::vector<std::string> ins, outs; // channels
	std::vector<int> buffers;   // sizes it can do (ASIO)
	bool panel = false;         // has its own settings window
};
struct AudioDevice
{
	virtual ~AudioDevice () = default;
	virtual AudioInfo info () const = 0;
	virtual void panel () {}
	virtual int dropouts () const { return 0; }
};
struct Named { std::string id, name; };

// Each throws std::runtime_error with a message to show. `again` is called (any thread) when the device has
// changed or gone and has to be opened again.
using Again = std::function<void ()>;
std::vector<Named> asioDrivers ();
std::vector<Named> windowsDevices (bool inputs);
std::unique_ptr<AudioDevice> openAsio (const AudioChoice&, AudioClient&, void* hwnd, Again);
std::unique_ptr<AudioDevice> openWindows (const AudioChoice&, AudioClient&, Again);
inline std::unique_ptr<AudioDevice> openAudio (const AudioChoice& c, AudioClient& a, void* hwnd, Again again)
{
	return c.kind == "asio" ? openAsio (c, a, hwnd, std::move (again)) : openWindows (c, a, std::move (again));
}
} // namespace noodle
