# Changelog

All notable changes to this project are listed here. Versions follow
[Semantic Versioning](https://semver.org/).

## [1.1.0] - 2026-12-21

- Sound refitted to measurements of another software model of the same kind of unit: new optical
  cell, firmer LIMIT mode, side-chain and knee, faster attack, kick and loud treble; the bass
  response is unchanged.
- The gain-reduction needle follows the position and speed of the reference model, with an end stop
  at +3 VU.
- Linear-phase oversampling is the default.
- Factory presets rebuilt: 39 presets in 8 folders, plus Default. PEAK REDUCTION is now set by the
  knob in every preset.
- New faceplate with the Analog Simulation Project signature.
- First load is faster (61 to 21 ms) and the plugin uses less CPU.
- Fixed: the gain-reduction needle could stick after an oversampling change.
- New PDF manual with graphs of compression, gain reduction over time, distortion and harmonics.
- Factory presets are updated on the first start after the update. Presets you edited are never touched.
- The type-in box keeps the value when you press Enter without changing the text.
- The oversampling menu shows each plugin's real latency, and the same number goes to the host.
- VST3 and CLAP only. No standalone app is shipped.

## [1.0.0] - 2026-12-15

First public version.

- Tube optical leveling amplifier model: PEAK REDUCTION and GAIN knobs, COMPRESS / LIMIT switch,
  a two-stage release that follows the music, and Side-chain High.
- VU meter that shows gain reduction or output level.
- Input and output trims with Link, dry/wet mix, A/B compare, factory presets.
- Oversampling 1x, 2x or 4x, zero-latency or linear-phase, with separate settings for playback
  and rendering.
- VST3 and CLAP on Windows, macOS and Linux.
