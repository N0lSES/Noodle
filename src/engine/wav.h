// WAV files: read (16 / 24 / 32-bit and float, any channels → the first), resampled when needed; written (float).
#pragma once
#include "dsp.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace noodle
{
struct Wav { double rate = 0; std::vector<float> data; };

inline Wav readWav (const std::filesystem::path& file, size_t maxBytes = 64u << 20)
{
	std::ifstream f (file, std::ios::binary);
	if (!f) throw std::runtime_error ("The file can't be opened.");
	f.seekg (0, std::ios::end);
	const auto size = (size_t)std::max<std::streamoff> (0, f.tellg ());
	if (size > maxBytes) throw std::runtime_error ("That file is too big for a cabinet.");
	std::vector<uint8_t> b (size);
	f.seekg (0); f.read ((char*)b.data (), (std::streamsize)size);
	auto u16 = [&] (size_t p) { return (uint32_t)b[p] | (uint32_t)b[p + 1] << 8; };
	auto u32 = [&] (size_t p) { return u16 (p) | u16 (p + 2) << 16; };
	if (size < 44 || std::memcmp (&b[0], "RIFF", 4) || std::memcmp (&b[8], "WAVE", 4)) throw std::runtime_error ("That isn't a WAV file.");
	uint32_t kind = 0, ch = 0, rate = 0, bits = 0;
	Wav w;
	for (size_t p = 12; p + 8 <= size;)
	{
		const size_t len = u32 (p + 4), at = p + 8;
		if (!std::memcmp (&b[p], "fmt ", 4) && len >= 16 && at + 16 <= size)
		{
			kind = u16 (at); ch = u16 (at + 2); rate = u32 (at + 4); bits = u16 (at + 14);
			if (kind == 0xFFFE && len >= 26 && at + 26 <= size) kind = u16 (at + 24);
		}
		else if (!std::memcmp (&b[p], "data", 4))
		{
			if (!ch || !rate || !((kind == 1 && (bits == 16 || bits == 24 || bits == 32)) || (kind == 3 && bits == 32))) throw std::runtime_error ("That kind of WAV isn't supported (16, 24 or 32-bit).");
			const size_t frame = ch * bits / 8, n = std::min (len, size - at) / frame;
			w.rate = rate; w.data.resize (n);
			for (size_t i = 0; i < n; i++)
			{
				const size_t q = at + i * frame;
				float v = 0;
				if (kind == 3) std::memcpy (&v, &b[q], 4);
				else if (bits == 16) v = (float)(int16_t)u16 (q) / 32768.0f;
				else if (bits == 24) v = (float)((int32_t)(((uint32_t)b[q] << 8) | ((uint32_t)b[q + 1] << 16) | ((uint32_t)b[q + 2] << 24)) >> 8) / 8388608.0f;
				else v = (float)(int32_t)u32 (q) / 2147483648.0f;
				w.data[i] = std::isfinite (v) ? v : 0;
			}
			break;
		}
		p = at + len + (len & 1);
	}
	if (w.data.empty ()) throw std::runtime_error ("There's no sound in that file.");
	return w;
}
inline void writeWav (const std::filesystem::path& file, double rate, const std::vector<std::vector<float>>& ch)
{
	std::ofstream f (file, std::ios::binary);
	const uint32_t n = (uint32_t)ch[0].size (), c = (uint32_t)ch.size (), bytes = n * c * 4;
	auto p32 = [&] (uint32_t v) { f.write ((const char*)&v, 4); };
	auto p16 = [&] (uint16_t v) { f.write ((const char*)&v, 2); };
	f.write ("RIFF", 4); p32 (36 + bytes); f.write ("WAVEfmt ", 8); p32 (16); p16 (3); p16 ((uint16_t)c); p32 ((uint32_t)rate); p32 ((uint32_t)rate * c * 4); p16 ((uint16_t)(c * 4)); p16 (32); f.write ("data", 4); p32 (bytes);
	for (uint32_t i = 0; i < n; i++) for (auto& x : ch) f.write ((const char*)&x[i], 4);
}
// A whole sound at another rate (for cabinets, when loading).
inline std::vector<float> resample (const std::vector<float>& x, double from, double to)
{
	if (std::fabs (from - to) < 0.5) return x;
	const double k = from / to, cut = std::min (1.0, to / from) * 0.95; const int H = 32;
	std::vector<float> y ((size_t)((double)x.size () / k) + 1);
	for (size_t i = 0; i < y.size (); i++)
	{
		const double at = (double)i * k; const long c = (long)at; const double half = H / cut; double s = 0;
		for (long j = (long)(at - half); j <= c + (long)half + 1; j++)
		{
			if (j < 0 || j >= (long)x.size ()) continue;
			const double d = at - (double)j, a = 3.14159265358979 * d * cut;
			if (std::fabs (d) >= half) continue;
			s += x[(size_t)j] * (std::fabs (d) < 1e-9 ? cut : std::sin (a) / (3.14159265358979 * d)) * (0.5 + 0.5 * std::cos (3.14159265358979 * d / half));
		}
		y[i] = (float)s;
	}
	return y;
}
} // namespace noodle
