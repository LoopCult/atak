# Atak

A free four-band transient shaper plugin by [Loop Cult](https://loopcult.com). Make the attack of each frequency range harder or softer, without touching its tail.

* **Four bands** - low, low-mid, mid, high. The crossovers sit at 130, 1300 and 6000 Hz by default; drag the yellow tags up or down, or double-click to type a frequency. Slope 24, 12 or 6 dB/oct.
* **Per band** - Transient (-24 to +24 dB), Makeup, Auto (keeps the band's loudness after shaping), Mute, Solo, Bypass, and a picture of the last two seconds (red: what came in, band colour: what goes out).
* **Master** - a Master Transient that adds to every band, in and out meters, Dry / Wet, Output, Clip (a hard clipper at the very end, 2x oversampled, off by default), Delta (listen to the difference), Bypass and Init (everything back to default).
* **Phase aligned** - with every Transient at zero the bands add up flat, and Dry / Wet does not comb.
* **Latency** - 3 samples (0.06 ms), reported to the host, only because of the clipper.

Formats: VST3, Audio Unit (macOS), Standalone. macOS 11+ (Apple Silicon and Intel), Windows 10/11 (x64).

## Download

Installers (macOS `.pkg`, Windows `.exe`) are on the
[Releases](https://github.com/LoopCult/atak/releases) page.

* macOS: signed and notarized by Apple.
* Windows: not code-signed. SmartScreen may show "Windows protected your PC";
  choose **More info -> Run anyway**.

## Build from source

Requires CMake 3.22+ and a C++17 compiler (Xcode on macOS, Visual Studio on Windows).
JUCE 8.0.4 is downloaded automatically.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Offline test:

```bash
cmake --build build --target AtakTest --config Release
./build/AtakTest_artefacts/Release/AtakTest
```

## License

AGPL-3.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). The feature set is inspired by multiband transient shapers in general; no code from any other plugin is used. The Loop Cult name and logo are not part of the license.
