# ASP LA-AA

![ASP LA-AA plugin window](plugins/devices/la-aa/manual/images/plugin.png)

**[Download](https://cloudsp.gumroad.com/l/la-aa)** · VST3 and CLAP · Windows, macOS, Linux

A tube optical leveling amplifier, as a free audio plugin (VST3 and CLAP).

- **ASP** stands for **Analog Simulation Project**: a series of plugins by ClouDSP that model
  classic analog studio equipment from the circuit up, part by part.
- **LA-AA** is our model of a classic 1960s tube optical leveling amplifier. Inside, the audio
  lights a small lamp, and a light-sensitive cell next to it turns the level down: it reacts fast
  but lets go slowly, which gives the smooth, musical compression the design is known for on
  vocals, bass and whole mixes.
- The name is our own. The plugin is an independent model and is not made or endorsed by any
  hardware maker.

## What it does

- Two-knob operation: PEAK REDUCTION sets how much it compresses, GAIN sets the output level.
- A COMPRESS / LIMIT switch: a gentler curve or a firmer one.
- A release that follows the music: quick at first, then slow, with no attack or release knobs.
- Side-chain High, which makes the compression react more to high frequencies.
- A VU meter that shows gain reduction or output level.
- Input and output trims, dry/wet mix, A/B compare and factory presets.
- Optional oversampling (1x, 2x or 4x), with separate settings for playback and rendering.

## How it was made

- **Published sources first.** We built the hardware spec from what we could find: official
  material from the original makers, plus articles, measurements, recordings and write-ups shared
  by audio engineers and enthusiasts.
- **Then our main software reference.** We fitted the model against UADx LA-2A 1.0.13, so expect
  those two to lie close.
- **Then side by side.** We measured it next to UADx LA-2A 1.0.13, Relic RF-2A 0.5.5 and
  Analog Obsession LALA 3.1.0.
- We do not claim how close it is to any particular unit. Old units also differ from each other.

## How it measures

We measured ASP LA-AA in our own lab at 48 kHz with steady test tones and single loud notes.

**1. How hard does COMPRESS squeeze loud sounds?**

![Output level against input level in COMPRESS mode](plugins/devices/la-aa/manual/images/1-compress-curves.png)

**2. How hard does LIMIT hold back loud sounds?**

![Output level against input level in LIMIT mode](plugins/devices/la-aa/manual/images/2-limit-curves.png)

**3. How fast does the compression let go after a loud note stops?**

![Gain reduction after a loud note stops](plugins/devices/la-aa/manual/images/3-release-over-time.png)

**4. How much distortion does it add as the input gets louder?**

![Distortion against input level](plugins/devices/la-aa/manual/images/4-distortion.png)

**5. Which overtones does it add to a bass note?**

![Added harmonics on a 100 Hz note](plugins/devices/la-aa/manual/images/5-harmonics.png)

How to read these honestly:

- The other plugins in the graphs are UADx LA-2A 1.0.13, Relic RF-2A 0.5.5 and Analog Obsession LALA 3.1.0. The graphs show plugins only, so they show how the plugins differ, not which one is closest to any real unit.
- UADx LA-2A, Relic RF-2A and Analog Obsession LALA are trademarks of their respective owners. They are named only to say what was measured; their owners have not endorsed or reviewed this plugin.
- The ratio of an optical compressor is not fixed: it changes with level and with the recent history of the signal. The curves are a guide only.

Each graph is explained in the [user manual](plugins/devices/la-aa/manual/manual.md#10-how-it-measures).

Version: 1.1.0. User manual: [manual.md](plugins/devices/la-aa/manual/manual.md).

## Formats and platforms

| | Windows 10/11 (x64) | macOS 12+ | Linux (x64) |
|---|---|---|---|
| VST3 | yes | yes | yes |
| CLAP | yes | yes | yes |

## Download

Download the plugin from [Gumroad](https://cloudsp.gumroad.com/l/la-aa). It is free: enter 0,
or pay what you like.

The [Releases](https://github.com/cloudsp-audio/asp-la-aa/releases) page has the list of
changes and the PDF manual for each version.

### macOS: first start

The Mac builds are signed, but not yet with a paid Apple developer certificate, so macOS marks a
downloaded copy as "from an unidentified developer". After copying the plugin into your plugin
folder, clear that mark once in Terminal:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ASP LA-AA.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/CLAP/"ASP LA-AA.clap"
```

A plugin you build yourself on your own Mac does not need this.

<details>
<summary><b>Build from source</b> (for developers)</summary>

You need:

- CMake 3.25 or newer and Git.
- A C++20 compiler: Visual Studio 2022 or newer (Windows), Xcode 14 or newer (macOS), GCC 11+ or
  Clang 14+ (Linux).
- Python 3 (optional, for `scripts/build.py`).

JUCE is downloaded automatically (version 9.0.5). If you already have JUCE, set the `JUCE_DIR`
environment variable to its folder to skip the download.

The shared code lives in a second repository,
[asp-framework](https://github.com/cloudsp-audio/asp-framework), included here as a git submodule
in `framework/`. Clone with `--recursive` so it comes along. If you cloned without it, run
`git submodule update --init --recursive`.

### Windows

Open "Developer PowerShell for VS" (or any terminal where `cmake` and `git` work), then:

```
git clone --recursive https://github.com/cloudsp-audio/asp-la-aa.git
cd asp-la-aa
cmake -B build
cmake --build build --config Release --parallel 4
```

### macOS

```
git clone --recursive https://github.com/cloudsp-audio/asp-la-aa.git
cd asp-la-aa
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
```

### Linux

Install the packages JUCE needs first (Ubuntu/Debian):

```
sudo apt-get update
sudo apt-get install -y build-essential cmake git libasound2-dev libjack-jackd2-dev \
  libcurl4-openssl-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev \
  libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev \
  libglu1-mesa-dev mesa-common-dev
```

Then:

```
git clone --recursive https://github.com/cloudsp-audio/asp-la-aa.git
cd asp-la-aa
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
```

### Where the plugins end up

```
build/plugins/devices/la-aa/la_aa_plugin_artefacts/Release/VST3/ASP LA-AA.vst3
build/plugins/devices/la-aa/la_aa_plugin_artefacts/Release/CLAP/ASP LA-AA.clap
```

Copy them into your plugin folder:

| | VST3 | CLAP |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Common Files\CLAP` |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` |
| Linux | `~/.vst3` | `~/.clap` |

### Options

| Option | Default | Meaning |
|---|---|---|
| `ASP_BUILD_TESTS` | `OFF` | Also build the device tests (downloads Catch2). Run them with `ctest --test-dir build -C Release`. |
| `JUCE_DIR` | empty | Path to a JUCE checkout. Empty means "download JUCE 9.0.5". |

Or use the script, which runs the same commands: `python scripts/build.py` (add `--tests` for the
tests).

</details>

## Contributing

Issues and pull requests are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) first.
`main` holds the released versions; `develop` holds the next one.

## Licence

GNU Affero General Public License version 3 (AGPL-3.0), see [LICENSE](LICENSE). Third-party code
and its licences are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Independence and trademarks

ASP LA-AA is an independent work by ClouDSP. We studied publicly available information about how
the original hardware works, measured the output of existing software, and wrote our own model.

- It is not made, licensed, sponsored or endorsed by the maker of the original hardware or by any
  other company, and ClouDSP has no connection to them.
- It contains no code, artwork or other material from any hardware or plugin maker. The code, the
  graphics and the name are our own.
- It does not claim to be the original hardware or an official version of it.

VST is a registered trademark of Steinberg Media Technologies GmbH.
