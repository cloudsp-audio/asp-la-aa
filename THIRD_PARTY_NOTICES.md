# Third-party notices

This plugin uses the following code and assets by other people. Each keeps its own licence.

## Through the asp-framework submodule (`framework/`)

| Name | Licence |
|---|---|
| HIIR 1.50 by Laurent de Soras (halfband filters) | WTFPL version 2 |
| Manrope font (Regular, Bold, ExtraBold), The Manrope Project Authors | SIL Open Font License 1.1 |

Their licence files are in `framework/third_party/`. See `framework/THIRD_PARTY_NOTICES.md`.

## Downloaded when you build

Fetched by CMake at pinned versions (see `framework/cmake/AspDependencies.cmake`). None is
changed.

| Name | Version | Licence |
|---|---|---|
| [JUCE](https://github.com/juce-framework/JUCE) | 9.0.5 | AGPLv3 or the commercial JUCE licence; this project uses it under the AGPLv3 |
| VST3 SDK by Steinberg (inside JUCE) | as shipped with JUCE 9.0.5 | MIT |
| [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | commit `3837f4a` | MIT |
| [CLAP](https://github.com/free-audio/clap) and [clap-helpers](https://github.com/free-audio/clap-helpers) (inside clap-juce-extensions) | as pinned by clap-juce-extensions | MIT |
| [Catch2](https://github.com/catchorg/Catch2) (tests only) | v3.8.1 | Boost Software License 1.0 |

The full licence texts of JUCE, the VST3 SDK, CLAP, clap-juce-extensions, Manrope and HIIR are
embedded in the plugin and shown under **Licences & Credits** in its about box.

VST is a registered trademark of Steinberg Media Technologies GmbH.
