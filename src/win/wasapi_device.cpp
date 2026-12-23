#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <functiondiscoverykeys_devpkey.h>
#include <ksmedia.h>
#include "audio.h"
#include "queue.h"
#include "text.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace noodle
{
namespace
{
// (spelled out: not every toolchain's library has them)
const GUID kFloat {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}}, kPcm {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
const CLSID cEnum {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
const IID iEnum {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}}, iClient {0x1CB9AD4C, 0xDBFA, 0x4c32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}}, iClient2 {0x726778CD, 0xF60A, 0x4eda, {0x82, 0xDE, 0xE4, 0x76, 0x10, 0xCD, 0x78, 0xAA}}, iClient3 {0x7ED4EE07, 0x8E67, 0x4CD4, {0x8C, 0x1A, 0x2B, 0x7A, 0x59, 0x87, 0xAD, 0x42}},
	iRender {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}}, iCapture {0xC8ADBD64, 0xE71E, 0x48a0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};

std::string because (HRESULT hr)
{
	switch ((uint32_t)hr)
	{
		case 0x8889000A: return "another program has it to itself";
		case 0x88890004: return "it was unplugged";
		case 0x80070005: return "Windows doesn't let programs use the microphone: Settings → Privacy → Microphone";
		case 0x88890008: return "it can't do that format";
		case 0x8889000E: return "taking devices over is switched off in its Windows settings";
		default: { char t[32]; std::snprintf (t, sizeof t, "error %08x", (unsigned)hr); return t; }
	}
}
void must (HRESULT hr, const char* what) { if (FAILED (hr)) throw std::runtime_error (std::string (what) + ": " + because (hr) + "."); }

struct Side
{
	Com<IMMDevice> device; Com<IAudioClient> client;
	std::string name;
	HANDLE event = nullptr;
	int channels = 0, bits = 0; bool isFloat = false; double rate = 0;
	UINT32 frames = 0; // in its buffer
	UINT32 period = 0;
	~Side () { if (event) CloseHandle (event); }
	void describe (const WAVEFORMATEX* f)
	{
		channels = f->nChannels; bits = f->wBitsPerSample; rate = f->nSamplesPerSec;
		isFloat = f->wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (f->wFormatTag == WAVE_FORMAT_EXTENSIBLE && IsEqualGUID (((const WAVEFORMATEXTENSIBLE*)f)->SubFormat, kFloat));
	}
	float get (const BYTE* b, size_t at) const
	{
		if (isFloat) return ((const float*)b)[at];
		if (bits == 16) return (float)((const int16_t*)b)[at] / 32768.0f;
		if (bits == 24) { b += at * 3; return (float)((int32_t)((uint32_t)b[0] << 8 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 24) >> 8) / 8388608.0f; }
		return (float)(((const int32_t*)b)[at] / 2147483648.0);
	}
	void put (BYTE* b, size_t at, float v) const
	{
		if (isFloat) { ((float*)b)[at] = v; return; }
		v = std::min (std::max (v, -1.0f), 1.0f);
		if (bits == 16) ((int16_t*)b)[at] = (int16_t)std::lround (v * 32767);
		else if (bits == 24) { const auto n = (uint32_t)std::lround (v * 8388607.0); b += at * 3; b[0] = (BYTE)n; b[1] = (BYTE)(n >> 8); b[2] = (BYTE)(n >> 16); }
		else ((int32_t*)b)[at] = (int32_t)std::llround (v * 2147483647.0);
	}
};

std::string nameOf (IMMDevice* d)
{
	Com<IPropertyStore> props; PROPVARIANT v; PropVariantInit (&v);
	std::string s = "Sound device";
	if (SUCCEEDED (d->OpenPropertyStore (STGM_READ, props.put ())) && SUCCEEDED (props->GetValue (PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR) s = utf8 (v.pwszVal);
	PropVariantClear (&v);
	return s;
}
Com<IMMDeviceEnumerator> enumerator ()
{
	Com<IMMDeviceEnumerator> e;
	must (CoCreateInstance (cEnum, nullptr, CLSCTX_ALL, iEnum, e.out ()), "Windows audio isn't running");
	return e;
}

void openSide (Side& s, IMMDeviceEnumerator* e, bool input, const std::string& id, bool exclusive, double likeRate)
{
	const char* what = input ? "The input can't be opened" : "The output can't be opened";
	const HRESULT found = id.empty () ? e->GetDefaultAudioEndpoint (input ? eCapture : eRender, eConsole, s.device.put ()) : e->GetDevice (wide (id).c_str (), s.device.put ());
	if (FAILED (found)) throw std::runtime_error (input ? "There's no input to plug a guitar into: that device isn't connected." : "That output isn't connected.");
	s.name = nameOf (s.device.p);
	auto fresh = [&] { must (s.device->Activate (iClient, CLSCTX_ALL, nullptr, s.client.out ()), what); };
	fresh ();
	s.event = CreateEventW (nullptr, FALSE, FALSE, nullptr);

	if (exclusive)
	{
		REFERENCE_TIME usual = 0, least = 0;
		must (s.client->GetDevicePeriod (&usual, &least), what);
		HRESULT last = AUDCLNT_E_UNSUPPORTED_FORMAT;
		for (double rate : {likeRate, 48000.0, 44100.0, 96000.0})
			for (int ch : {2, 1})
				for (int kind = 0; kind < 4; kind++)
				{
					if (rate <= 0) continue;
					WAVEFORMATEXTENSIBLE f {};
					const int bits[] = {32, 32, 24, 16}, valid[] = {32, 24, 24, 16};
					f.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE; f.Format.nChannels = (WORD)ch; f.Format.nSamplesPerSec = (DWORD)rate; f.Format.wBitsPerSample = (WORD)bits[kind];
					f.Format.nBlockAlign = (WORD)(ch * bits[kind] / 8); f.Format.nAvgBytesPerSec = f.Format.nBlockAlign * (DWORD)rate; f.Format.cbSize = 22;
					f.Samples.wValidBitsPerSample = (WORD)valid[kind]; f.dwChannelMask = ch == 2 ? 3 : 4; f.SubFormat = kind == 0 ? kFloat : kPcm;
					if (s.client->IsFormatSupported (AUDCLNT_SHAREMODE_EXCLUSIVE, &f.Format, nullptr) != S_OK) continue;
					REFERENCE_TIME t = std::max<REFERENCE_TIME> (least, 20000); // (2 ms at the least: under that most onboard sound breaks up)
					last = s.client->Initialize (AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, t, t, &f.Format, nullptr);
					if (last == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED)
					{
						UINT32 n = 0; s.client->GetBufferSize (&n);
						t = (REFERENCE_TIME)(10000.0 * 1000 / rate * n + 0.5); fresh ();
						last = s.client->Initialize (AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, t, t, &f.Format, nullptr);
					}
					if (SUCCEEDED (last)) { s.describe (&f.Format); must (s.client->GetBufferSize (&s.frames), what); s.period = s.frames; must (s.client->SetEventHandle (s.event), what); return; }
					fresh ();
				}
		must (last, what);
	}

	// Shared. "Raw" keeps Windows' own microphone clean-up (made for voices, awful on a guitar) out of it.
	Com<IAudioClient2> two;
	if (SUCCEEDED (s.client->QueryInterface (iClient2, two.out ())))
	{
		AudioClientProperties p {}; p.cbSize = sizeof p; p.eCategory = AudioCategory_Media; p.Options = AUDCLNT_STREAMOPTIONS_RAW;
		if (FAILED (two->SetClientProperties (&p))) { p.Options = AUDCLNT_STREAMOPTIONS_NONE; two->SetClientProperties (&p); }
	}
	WAVEFORMATEX* f = nullptr;
	must (s.client->GetMixFormat (&f), what);
	s.describe (f);
	HRESULT hr = E_FAIL;
	Com<IAudioClient3> three;
	if (SUCCEEDED (s.client->QueryInterface (iClient3, three.out ())))
	{
		UINT32 usual = 0, unit = 0, least = 0, most = 0;
		if (SUCCEEDED (three->GetSharedModeEnginePeriod (f, &usual, &unit, &least, &most)) && least > 0)
		{
			hr = three->InitializeSharedAudioStream (AUDCLNT_STREAMFLAGS_EVENTCALLBACK, least, f, nullptr);
			if (SUCCEEDED (hr)) s.period = least; else fresh ();
		}
	}
	if (FAILED (hr))
	{
		hr = s.client->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 0, 0, f, nullptr);
		REFERENCE_TIME usual = 100000; s.client->GetDevicePeriod (&usual, nullptr); s.period = (UINT32)(s.rate * (double)usual / 1e7);
	}
	CoTaskMemFree (f);
	must (hr, what);
	if (!s.isFloat && s.bits != 16 && s.bits != 24 && s.bits != 32) throw std::runtime_error ("That device uses a sample format Noodle doesn't know yet.");
	must (s.client->GetBufferSize (&s.frames), what);
	must (s.client->SetEventHandle (s.event), what);
}

class Wasapi : public AudioDevice
{
public:
	Wasapi (const AudioChoice& c, AudioClient& who, Again a) : client (who), again (std::move (a))
	{
		auto e = enumerator ();
		const bool ex = c.kind == "exclusive";
		openSide (in, e.p, true, c.in, ex, c.rate); openSide (out, e.p, false, c.out, ex, in.rate);
		must (in.client->GetService (iCapture, capture.out ()), "The input can't be opened");
		must (out.client->GetService (iRender, render.out ()), "The output can't be opened");
		inCh = std::min (std::max (c.inChannel, 0), in.channels - 1); outCh = out.channels < 2 ? 0 : std::min (std::max (c.outChannel, 0), out.channels - 2);
		i.name = in.name == out.name ? in.name : in.name + " → " + out.name; i.rate = in.rate; i.buffer = (int)in.period;
		for (int k = 0; k < in.channels; k++) i.ins.push_back (in.channels == 2 ? (k ? "Right" : "Left") : "Input " + std::to_string (k + 1));
		for (int k = 0; k < out.channels; k++) i.outs.push_back ("Output " + std::to_string (k + 1));
		want = 48;
		queue.prepare (in.rate, out.rate, want);
		REFERENCE_TIME a1 = 0, a2 = 0; in.client->GetStreamLatency (&a1); out.client->GetStreamLatency (&a2);
		i.delayMs = 1000.0 * (in.period * 1.5 + want) / in.rate + 1000.0 * 2 * out.period / out.rate + (ex ? 0 : (double)(a1 + a2) / 10000);
		mono.assign (8192, 0); L = R = mono;
		client.rate (in.rate);
		stop = CreateEventW (nullptr, TRUE, FALSE, nullptr);
		// (the output starts with silence in it, so there's something to play while the first notes arrive)
		BYTE* b = nullptr;
		if (SUCCEEDED (render->GetBuffer (std::min (out.frames, out.period * (ex ? 1 : 2)), &b))) render->ReleaseBuffer (std::min (out.frames, out.period * (ex ? 1 : 2)), AUDCLNT_BUFFERFLAGS_SILENT);
		must (in.client->Start (), "The input wouldn't start");
		must (out.client->Start (), "The output wouldn't start");
		thread = std::thread ([this, ex] { run (ex); });
	}
	~Wasapi () override
	{
		SetEvent (stop);
		if (thread.joinable ()) thread.join ();
		if (in.client) in.client->Stop ();
		if (out.client) out.client->Stop ();
		CloseHandle (stop);
	}
	AudioInfo info () const override { auto k = i; k.delayMs += extra.load (); return k; }
	int dropouts () const override { return drops.load (); }

private:
	void run (bool exclusive)
	{
		CoInitializeEx (nullptr, COINIT_MULTITHREADED);
		DWORD task = 0; HANDLE pro = AvSetMmThreadCharacteristicsW (L"Pro Audio", &task);
		if (pro) AvSetMmThreadPriority (pro, AVRT_PRIORITY_CRITICAL);
		HANDLE all[] = {stop, in.event, out.event};
		bool lost = false; int quiet = 0;
		while (!lost)
		{
			const DWORD w = WaitForMultipleObjects (3, all, FALSE, 1000);
			if (w == WAIT_OBJECT_0) break;
			if (w == WAIT_TIMEOUT) { if (++quiet >= 5) { lost = true; break; } continue; }
			quiet = 0;
			if (FAILED (hear ())) lost = true;
			if (w == WAIT_OBJECT_0 + 2 || !exclusive) if (FAILED (play (exclusive, w == WAIT_OBJECT_0 + 2))) lost = true;
		}
		if (pro) AvRevertMmThreadCharacteristics (pro);
		CoUninitialize ();
		if (lost) again ();
	}
	static double clock () { static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency (&f); return 1.0 / (double)f.QuadPart; } (); LARGE_INTEGER t; QueryPerformanceCounter (&t); return (double)t.QuadPart * k; }
	HRESULT hear ()
	{
		for (;;)
		{
			UINT32 n = 0; BYTE* b = nullptr; DWORD flags = 0;
			HRESULT hr = capture->GetBuffer (&b, &n, &flags, nullptr, nullptr);
			if (FAILED (hr)) return hr;
			if (hr != S_OK || n == 0) return S_OK; // (nothing more)
			if ((flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) && heard) drops++;
			heard = true;
			for (UINT32 done = 0; done < n;)
			{
				const UINT32 k = std::min<UINT32> (n - done, (UINT32)mono.size ());
				for (UINT32 q = 0; q < k; q++) mono[q] = flags & AUDCLNT_BUFFERFLAGS_SILENT ? 0.0f : in.get (b, (size_t)(done + q) * (size_t)in.channels + (size_t)inCh);
				client.process (mono.data (), L.data (), R.data (), (int)k);
				queue.push (L.data (), R.data (), (int)k, clock ());
				done += k;
			}
			capture->ReleaseBuffer (n);
		}
	}
	HRESULT play (bool exclusive, bool asked)
	{
		UINT32 room = out.frames;
		if (!exclusive)
		{
			// Only two periods are kept in Windows' queue, however long it is: the rest would be delay.
			UINT32 there = 0; const HRESULT hr = out.client->GetCurrentPadding (&there);
			if (FAILED (hr)) return hr;
			const UINT32 most = std::min (out.frames, out.period * 2);
			room = there < most ? most - there : 0;
			if (!asked) { const UINT32 got = (UINT32)std::max (0.0, queue.waiting () * out.rate / in.rate - 8); if (got < room) return S_OK; }
		}
		if (room == 0) return S_OK;
		room = std::min<UINT32> (room, (UINT32)L.size ());
		BYTE* b = nullptr;
		const HRESULT hr = render->GetBuffer (room, &b);
		if (FAILED (hr)) return hr;
		if (!queue.pull (L.data (), R.data (), (int)room, clock ()) && heard) drops++;
		extra = 1000.0 * (queue.kept () - want - in.period * 0.5) / in.rate;
		const auto ch = (size_t)out.channels;
		std::memset (b, 0, room * ch * (size_t)out.bits / 8);
		for (UINT32 q = 0; q < room; q++)
		{
			if (ch < 2) out.put (b, q, (L[q] + R[q]) * 0.5f);
			else { out.put (b, q * ch + (size_t)outCh, L[q]); out.put (b, q * ch + (size_t)outCh + 1, R[q]); }
		}
		return render->ReleaseBuffer (room, 0);
	}

	AudioClient& client; Again again; AudioInfo i;
	Side in, out;
	Com<IAudioCaptureClient> capture; Com<IAudioRenderClient> render;
	int inCh = 0, outCh = 0; bool heard = false;
	Queue queue; std::vector<float> mono, L, R;
	std::atomic<int> drops {0}; std::atomic<double> extra {0}; double want = 0;
	HANDLE stop = nullptr; std::thread thread;
};
} // namespace

std::vector<Named> windowsDevices (bool inputs)
{
	std::vector<Named> all;
	try
	{
		auto e = enumerator (); Com<IMMDeviceCollection> list; UINT n = 0;
		if (FAILED (e->EnumAudioEndpoints (inputs ? eCapture : eRender, DEVICE_STATE_ACTIVE, list.put ()))) return all;
		list->GetCount (&n);
		for (UINT k = 0; k < n; k++) { Com<IMMDevice> d; LPWSTR id = nullptr; if (SUCCEEDED (list->Item (k, d.put ())) && SUCCEEDED (d->GetId (&id))) { all.push_back ({utf8 (id), nameOf (d.p)}); CoTaskMemFree (id); } }
	}
	catch (const std::exception&) { }
	return all;
}
std::unique_ptr<AudioDevice> openWindows (const AudioChoice& c, AudioClient& a, Again again) { return std::make_unique<Wasapi> (c, a, std::move (again)); }
} // namespace noodle
