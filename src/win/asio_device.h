// (for the tests: a stand-in driver, and the sample conversions)
#pragma once
#include "audio.h"
struct IASIO;
namespace noodle
{
std::unique_ptr<AudioDevice> openAsioWith (IASIO* driver, const AudioChoice&, AudioClient&, void* hwnd, Again);
void asioRead (const void* from, float* to, int n, long type);
void asioWrite (const float* from, void* to, int n, long type);
}
