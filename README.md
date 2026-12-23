# Noodle

Plug a guitar or bass in and play: a tuner, amps, cabinets and effects, with as little delay as your sound card allows. By Nabbit.

![Noodle's rig screen](assets/Noodle.png)

**This is the first piece.** Playing along to songs with tabs, takes and finding tabs come next.

## Start

1. Get it in Nabbit (**Toolbox → Apps**), or from the [newest release](https://github.com/N0lSES/Noodle/releases/latest) and open `Noodle.exe`: there's nothing to install. (Windows may warn about a program it hasn't seen: **More info → Run anyway**.)
2. In **Sound**, choose your interface. Its **ASIO** driver has the shortest delay; **Windows audio** works with anything. Pick the input your guitar is plugged into.
3. Play. **T** opens the tuner, **M** mutes.

## Rig

The chain is Gate → Drive → Amp → Cab → Delay → Reverb. Click one for its knobs, double-click to switch it on or off. Double-click a knob to put it back.

- Pick your instrument and playing style for a rig to start from, and **Save** your own.
- **TONE3000** is built in: see below.
- **Open a .nam or .wav file**, or drop it on the window: amps and pedals captured with Neural Amp Modeler, and cabinet impulse responses.
- Everything works without files, too, with Noodle's own simple amps.

## TONE3000

<img src="assets/tone3000.svg" width="260" alt="TONE3000">

Powered by [TONE3000](https://www.tone3000.com/), a free library of amps, pedals and cabinets captured by musicians all over the world. Open **Tones** and sign in (or make an account): what's trending in amps, pedals and cabs is there, with your favorites and downloads, and **Everything** is TONE3000's whole catalog, right in the same screen. Pick a tone on the left, try its captures on the right while you play, and put back what you had if you liked it better. Click Drive, Amp or Cab in the chain to see tones for that spot.

You sign in on TONE3000's own page. Noodle keeps only the pass they give it, locked to your Windows account, and forgets it when you sign out. Each tone belongs to whoever made it, under the license shown with it.

Noodle is an independent program: TONE3000 doesn't make or endorse it.

## Tuner

6, 7, 8 and 12-string guitar, baritone, acoustic, 4, 5 and 6-string bass, and ukulele, with common tunings. It finds the string by itself; click one to hold it to that string.

## Needs

Windows 10 or 11, 64-bit, and a processor from about 2013 or later. Settings are in `%APPDATA%\Nabbit\Noodle`.

## Building

Visual Studio 2022 and CMake: `cmake -B build -A x64`, `cmake --build build --config Release`, `ctest --test-dir build -C Release`.

`src/engine` is the sound (nothing of Windows in it), `src/win` the sound devices and the window, `ui` the screens.

## License

GPL-3.0. What it's built with is in [NOTICES.md](NOTICES.md). ASIO is a trademark and software of Steinberg Media Technologies GmbH.
