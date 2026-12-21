# Changelog

All notable changes to this project are listed here. Versions follow
[Semantic Versioning](https://semver.org/).

## [1.1.0] - 2026-12-21

**Sound**
- The model is still built from the original hardware: its circuit and published measurements of
  real units. In 1.1.0 we added UADx LA-2A 1.0.13 as a main reference beside that hardware data and
  refitted the sound to it at the same knob positions.
- New optical cell. Gain movement inside one 60 Hz bass cycle at PEAK REDUCTION 50 fell from
  4.35 dB to 0.97 dB (reference: 0.86 dB). Measured right after the cell was replaced.
- Compression follows the reference more closely: a -12 dBFS tone at PEAK REDUCTION 75 now loses
  19.4 dB (1.0.0: 15.9 dB, reference: 19.4 dB). Measured after the first refit.
- The same GAIN number is now louder. A quiet 1 kHz tone at GAIN 30 comes out +5.5 dB (1.0.0: +1.5
  dB, reference: +5.5 dB). Your own saved settings keep their numbers, so they now play louder.
- LIMIT mode is firmer and levels off like the reference: the largest error over -46 to +12 dBFS
  input is 0.7 dB.
- Side-chain and knee refitted.
- Faster attack: time to 63 % at PEAK REDUCTION 50 went from 2.9 ms to 1.7 ms (reference: 1.3 ms).
  Measured after the first refit.
- Kick-drum peaks and loud treble moved closer to the reference.
- Linear-phase oversampling is now the default (was zero latency). The default adds 85 samples of
  latency (1.8 ms at 48 kHz; 1.0.0 had 4) and the host is told, so it compensates. Zero latency is
  still in the oversampling menu. Settings you saved as default are kept.
- Known: heavy LIMIT at 60 Hz still compresses deeper than the reference (35.3 to 38.6 dB against
  27.8 dB), the end of the release at PEAK REDUCTION 50 is shorter (860 ms to 10 %, reference
  1052 ms), and quiet 12 kHz is reduced 0.7 to 0.9 dB more.

**Interface**
- New faceplate with the Analog Simulation Project signature.
- The gain-reduction and output needle now follow the position and the speed of the reference's
  meter. The right-hand stop was drawn too far; it now stops at +3 VU, where the printed red arc
  ends.
- The oversampling menu shows the plugin's own exact latency to one decimal (a dash until the host
  has prepared the plugin). It matches the number sent to the host.

**Presets**
- Factory presets rebuilt: 39 presets in 8 folders, plus Default (1.0.0: 35). No duplicates. PEAK REDUCTION is now set by its knob in every preset
  instead of a fixed 70 with the In trim.
- Factory presets are updated on the first start after the update. Presets you edited are never
  touched. A factory preset you deleted comes back once.

**Performance**
- First load is faster: 61 ms to 21 ms (amplifier curve is now stored ready-made; the plugin file is
  0.28 MB larger).
- Silence costs 67 % less with the window closed. Music uses 14 % less CPU with one instance and
  13 % less with five in our core benchmark; our host test shows 6 %, which is inside its noise.
  Output is bit-identical to the build before.

**Fixes**
- The gain-reduction needle could stay stuck after an oversampling change.
- The type-in box keeps the value when you press Enter without changing the text.

**Manual**
- New PDF manual with graphs of COMPRESS curves, LIMIT curves, release over time, distortion and
  added harmonics, with a plain explanation under each, a short section on how the original kind of
  unit is used, and a table of the extra features.
- The graphs also show UADx LA-2A 1.0.13, Relic RF-2A 0.5.5 and Analog Obsession LALA 3.1.0 at the
  same settings.
  UADx LA-2A, Relic RF-2A and Analog Obsession LALA are trademarks of their respective owners.
  They are named only to say what was measured; their owners have not endorsed or reviewed this
  plugin.

VST3 and CLAP only. No standalone app is shipped.

## [1.0.0] - 2026-12-15

First public version.

- Tube optical leveling amplifier model: PEAK REDUCTION and GAIN knobs, COMPRESS / LIMIT switch,
  a two-stage release that follows the music, and Side-chain High.
- VU meter that shows gain reduction or output level.
- Input and output trims with Link, dry/wet mix, A/B compare, factory presets.
- Oversampling 1x, 2x or 4x, zero-latency or linear-phase, with separate settings for playback
  and rendering.
- VST3 and CLAP on Windows, macOS and Linux.
