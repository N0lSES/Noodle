#include <windows.h>
#include <objbase.h>
#include "audio.h"
#include "text.h"
#include "iasiodrv.h"
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include "asio_device.h"

namespace noodle
{
std::vector<Named> asioDrivers ()
{
	std::vector<Named> all;
	HKEY root;
	if (RegOpenKeyExW (HKEY_LOCAL_MACHINE, L"SOFTWARE\\ASIO", 0, KEY_READ, &root) != ERROR_SUCCESS) return all;
	wchar_t name[256];
	for (DWORD i = 0; RegEnumKeyW (root, i, name, 256) == ERROR_SUCCESS; i++)
	{
		wchar_t id[64]; DWORD size = sizeof id;
		if (RegGetValueW (root, name, L"CLSID", RRF_RT_REG_SZ, nullptr, id, &size) == ERROR_SUCCESS) all.push_back ({utf8 (id), utf8 (name)});
	}
	RegCloseKey (root);
	return all;
}

namespace
{
// Sample layouts, little-endian. (Big-endian ones were for old Macs.)
int bytesOf (ASIOSampleType t)
{
	switch (t)
	{
		case ASIOSTInt16LSB: return 2;
		case ASIOSTInt24LSB: return 3;
		case ASIOSTFloat32LSB: case ASIOSTInt32LSB: case ASIOSTInt32LSB16: case ASIOSTInt32LSB18: case ASIOSTInt32LSB20: case ASIOSTInt32LSB24: return 4;
		case ASIOSTFloat64LSB: return 8;
		default: return 0;
	}
}
double fullScale (ASIOSampleType t)
{
	switch (t)
	{
		case ASIOSTInt32LSB16: return 32768.0;
		case ASIOSTInt32LSB18: return 131072.0;
		case ASIOSTInt32LSB20: return 524288.0;
		case ASIOSTInt32LSB24: return 8388608.0;
		default: return 2147483648.0;
	}
}
} // namespace
void asioRead (const void* from, float* to, int n, long type)
{
	const auto* b = (const uint8_t*)from;
	switch (type)
	{
		case ASIOSTInt16LSB: for (int i = 0; i < n; i++) to[i] = (float)((const int16_t*)from)[i] / 32768.0f; break;
		case ASIOSTInt24LSB: for (int i = 0; i < n; i++, b += 3) to[i] = (float)((int32_t)((uint32_t)b[0] << 8 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 24) >> 8) / 8388608.0f; break;
		case ASIOSTFloat32LSB: std::memcpy (to, from, (size_t)n * 4); break;
		case ASIOSTFloat64LSB: for (int i = 0; i < n; i++) to[i] = (float)((const double*)from)[i]; break;
		default: { const double k = 1 / fullScale (type); for (int i = 0; i < n; i++) to[i] = (float)(((const int32_t*)from)[i] * k); }
	}
}
void asioWrite (const float* from, void* to, int n, long type)
{
	auto whole = [] (float v, double full) { return (int64_t)std::llround (std::min (std::max ((double)v, -1.0), 1.0) * (full - 1)); };
	auto* b = (uint8_t*)to;
	switch (type)
	{
		case ASIOSTInt16LSB: for (int i = 0; i < n; i++) ((int16_t*)to)[i] = (int16_t)whole (from[i], 32768); break;
		case ASIOSTInt24LSB: for (int i = 0; i < n; i++, b += 3) { const auto v = (uint32_t)whole (from[i], 8388608); b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); } break;
		case ASIOSTFloat32LSB: std::memcpy (to, from, (size_t)n * 4); break;
		case ASIOSTFloat64LSB: for (int i = 0; i < n; i++) ((double*)to)[i] = from[i]; break;
		default: for (int i = 0; i < n; i++) ((int32_t*)to)[i] = (int32_t)whole (from[i], fullScale (type));
	}
}

namespace
{
class Asio;
std::atomic<Asio*> playing {nullptr}; // (ASIO's callbacks don't say whose they are; one is open at a time)

class Asio : public AudioDevice
{
public:
	Asio (IASIO* driver, const AudioChoice& c, AudioClient& who, void* hwnd, Again a) : d (driver), client (who), again (std::move (a))
	{
		try { open (c, hwnd); }
		catch (...) { close (); throw; }
	}
	~Asio () override { close (); }
	AudioInfo info () const override { return i; }
	void panel () override { d->controlPanel (); }

private:
	IASIO* d;
	AudioClient& client;
	Again again;
	AudioInfo i;
	ASIOCallbacks calls {};
	std::vector<ASIOBufferInfo> buf;
	std::vector<long> kinds;
	std::vector<float> in, L, R;
	long nIn = 0, nOut = 0, frames = 0;
	bool made = false, running = false, ready = false;

	std::runtime_error trouble (const char* what)
	{
		char why[256] = "";
		d->getErrorMessage (why); why[255] = 0;
		std::string s = std::string (what);
		if (why[0]) s += std::string (" (") + why + ")";
		return std::runtime_error (s);
	}
	void open (const AudioChoice& c, void* hwnd)
	{
		if (!d->init (hwnd)) throw trouble ("The interface's driver wouldn't start. Is it plugged in, and not in use by another program?");
		char name[128] = ""; d->getDriverName (name); name[127] = 0; i.name = name;
		if (d->getChannels (&nIn, &nOut) != ASE_OK || nIn < 1 || nOut < 1) throw trouble ("That driver has no inputs or no outputs.");
		if (c.rate > 0 && d->canSampleRate (c.rate) == ASE_OK) d->setSampleRate (c.rate);
		ASIOSampleRate sr = 0;
		if (d->getSampleRate (&sr) != ASE_OK || sr < 8000) { if (d->setSampleRate (48000) != ASE_OK || d->getSampleRate (&sr) != ASE_OK || sr < 8000) throw trouble ("The interface has no working sample rate."); }
		i.rate = sr;
		long lo = 0, hi = 0, like = 0, step = 0;
		if (d->getBufferSize (&lo, &hi, &like, &step) != ASE_OK) throw trouble ("The driver wouldn't say its buffer size.");
		if (step < 0) { for (long b = std::max (lo, 1L); b <= hi; b *= 2) i.buffers.push_back ((int)b); }
		else if (step > 0) { for (long b = lo; b <= hi && i.buffers.size () < 512; b += step) if (b == lo || b == hi || b == like || (b & (b - 1)) == 0 || b % 64 == 0) i.buffers.push_back ((int)b); }
		else i.buffers.push_back ((int)like);
		if (std::find (i.buffers.begin (), i.buffers.end (), (int)like) == i.buffers.end ()) i.buffers.push_back ((int)like);
		std::sort (i.buffers.begin (), i.buffers.end ());
		frames = c.buffer > 0 && std::find (i.buffers.begin (), i.buffers.end (), c.buffer) != i.buffers.end () ? c.buffer : like;
		auto label = [&] (long ch, bool input) { ASIOChannelInfo ci {}; ci.channel = ch; ci.isInput = input ? ASIOTrue : ASIOFalse; d->getChannelInfo (&ci); ci.name[31] = 0; return std::pair<std::string, long> (ci.name, ci.type); };
		for (long k = 0; k < nIn; k++) i.ins.push_back (label (k, true).first);
		for (long k = 0; k < nOut; k++) i.outs.push_back (label (k, false).first);

		// The guitar's input, and two outputs (one, when that's all there is).
		const long from = std::min<long> (std::max (c.inChannel, 0), nIn - 1), to = std::min<long> (std::max (c.outChannel, 0), nOut - 1);
		buf.push_back ({ASIOTrue, from, {nullptr, nullptr}}); kinds.push_back (label (from, true).second);
		for (long k = to; k < std::min (to + 2, nOut); k++) { buf.push_back ({ASIOFalse, k, {nullptr, nullptr}}); kinds.push_back (label (k, false).second); }
		for (long t : kinds) if (!bytesOf (t)) throw std::runtime_error ("That interface uses a sample format Noodle doesn't know yet.");
		in.assign ((size_t)frames, 0); L = R = in;

		calls.bufferSwitch = [] (long k, ASIOBool) { if (auto* a = playing.load ()) a->turn (k); };
		calls.bufferSwitchTimeInfo = [] (ASIOTime*, long k, ASIOBool) -> ASIOTime* { if (auto* a = playing.load ()) a->turn (k); return nullptr; };
		calls.sampleRateDidChange = [] (ASIOSampleRate r) { if (auto* a = playing.load (); a && r > 0 && std::fabs (r - a->i.rate) > 1) a->again (); };
		calls.asioMessage = [] (long what, long value, void*, double*) -> long {
			switch (what)
			{
				case kAsioSelectorSupported: return value == kAsioEngineVersion || value == kAsioResetRequest || value == kAsioBufferSizeChange || value == kAsioResyncRequest || value == kAsioLatenciesChanged || value == kAsioSupportsTimeInfo ? 1 : 0;
				case kAsioEngineVersion: return 2;
				case kAsioResetRequest: case kAsioBufferSizeChange: if (auto* a = playing.load ()) a->again (); return 1;
				case kAsioResyncRequest: case kAsioLatenciesChanged: return 1;
				default: return 0;
			}
		};
		client.rate (sr);
		playing = this; // (some drivers call back already while the buffers are made)
		if (d->createBuffers (buf.data (), (long)buf.size (), frames, &calls) != ASE_OK) throw trouble ("The interface couldn't set up its buffers.");
		made = true;
		for (size_t k = 0; k < buf.size (); k++) for (auto* p : buf[k].buffers) if (p) std::memset (p, 0, (size_t)(frames * bytesOf (kinds[k])));
		ready = d->outputReady () == ASE_OK;
		long a = 0, b = 0;
		if (d->getLatencies (&a, &b) != ASE_OK) a = b = frames;
		i.delayMs = 1000.0 * (double)(a + b) / sr; i.buffer = (int)frames; i.panel = true;
		if (d->start () != ASE_OK) throw trouble ("The interface wouldn't start.");
		running = true;
	}
	void turn (long k)
	{
		if (!made && !buf[0].buffers[k]) return;
		asioRead (buf[0].buffers[k], in.data (), (int)frames, kinds[0]);
		client.process (in.data (), L.data (), R.data (), (int)frames);
		if (buf.size () > 2) { asioWrite (L.data (), buf[1].buffers[k], (int)frames, kinds[1]); asioWrite (R.data (), buf[2].buffers[k], (int)frames, kinds[2]); }
		else { for (long q = 0; q < frames; q++) L[(size_t)q] = (L[(size_t)q] + R[(size_t)q]) * 0.5f; asioWrite (L.data (), buf[1].buffers[k], (int)frames, kinds[1]); }
		if (ready) d->outputReady ();
	}
	void close ()
	{
		if (!d) return;
		if (running) d->stop ();
		if (playing.load () == this) playing = nullptr;
		if (made) d->disposeBuffers ();
		d->Release (); d = nullptr;
	}
};
} // namespace

std::unique_ptr<AudioDevice> openAsioWith (IASIO* driver, const AudioChoice& c, AudioClient& a, void* hwnd, Again again) { return std::make_unique<Asio> (driver, c, a, hwnd, std::move (again)); }
std::unique_ptr<AudioDevice> openAsio (const AudioChoice& c, AudioClient& a, void* hwnd, Again again)
{
	for (auto& d : asioDrivers ())
	{
		if (d.name != c.driver) continue;
		CLSID id; IASIO* driver = nullptr;
		if (FAILED (CLSIDFromString (wide (d.id).c_str (), &id))) break;
		// (an ASIO driver goes by its own id for its interface, too)
		if (FAILED (CoCreateInstance (id, nullptr, CLSCTX_INPROC_SERVER, id, (void**)&driver)) || !driver) throw std::runtime_error (c.driver + " couldn't be loaded. Reinstalling its driver usually fixes that.");
		return openAsioWith (driver, c, a, hwnd, std::move (again));
	}
	throw std::runtime_error (c.driver + " isn't installed on this PC.");
}
} // namespace noodle
