# Architecture

This repository holds one plugin. Everything the ASP plugins share comes from
[asp-framework](https://github.com/cloudsp-audio/asp-framework), a git submodule in `framework/`.

```
core/devices/la-aa/              the sound model (plain C++20, no JUCE)
plugins/devices/la-aa/           the plugin a DAW loads
  PluginProcessor.*                wrapper: parameters, state, oversampling, A/B, presets
  ParameterLayout.*                parameter list
  parameters/                      factory preset order
  presets/                         factory presets (embedded in the plugin)
  ui/                              front panel and VU meter
  artwork/                         front panel graphics (SVG)
  manual/                          user manual
tests/                           device tests (optional, ASP_BUILD_TESTS=ON)
framework/                       asp-framework (submodule)
```

## The sound model

`core/devices/la-aa/` follows the signal path of the circuit:

1. `InputAttenuator` - the input transformer and the attenuator network the cell controls,
   solved as a small circuit each sample.
2. `SideChainDrive` - the side-chain from the PEAK REDUCTION control to the light panel,
   including the Side-chain High filter.
3. `OptoCell` - the light panel and the light-sensitive cell: fast attack and a release that
   depends on the recent history of the signal.
4. `OutputAmplifier` (with `AmplifierCurve`) - the tube line amplifier after the GAIN control,
   which sets the output level and adds gentle saturation.

`LevelingAmp` joins the stages, links the two channels of a stereo track and implements the
framework's `DeviceProcessor` interface. `LevelingAmpParameters.h` lists the parameters.

## The plugin

`PluginProcessor` turns the model into a JUCE plugin. The framework adds trims, dry/wet mix,
oversampling (1x, 2x, 4x), A/B compare, presets and the top bar. Parameter IDs and the plugin
identity (codes, bundle and CLAP IDs) never change between versions, so saved sessions keep
working.

## Build

The top-level `CMakeLists.txt` points `ANALOG_FRAMEWORK_DIR` at `framework/`, gets JUCE and
clap-juce-extensions through `framework/cmake/AspDependencies.cmake`, adds the framework's core
library plus this repository's model sources, and then adds `plugins/devices/la-aa/`.
