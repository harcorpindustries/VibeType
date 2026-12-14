# Third-party components

VibeType uses the following components. They are downloaded at build time
(pinned by version and SHA-256) and linked into the `vibetype-ui` executable
(miniaudio: into the `vibetype` service).

| Component | Version | License | Notice |
|-----------|---------|---------|--------|
| [wgpu-native](https://github.com/gfx-rs/wgpu-native) | v29.0.1.1 | MIT / Apache-2.0 | [licenses/wgpu-native-LICENSE-MIT.txt](licenses/wgpu-native-LICENSE-MIT.txt) |
| [GLFW](https://www.glfw.org/) | 3.4 | zlib | [licenses/GLFW-LICENSE.md](licenses/GLFW-LICENSE.md) |
| [FreeType](https://freetype.org/) | 2.15.0 | FreeType License (FTL), chosen from FTL or GPLv2 | [licenses/FreeType-FTL.txt](licenses/FreeType-FTL.txt) |
| [HarfBuzz](https://harfbuzz.github.io/) | 15.2.0 | MIT ("Old MIT") | [licenses/HarfBuzz-COPYING.txt](licenses/HarfBuzz-COPYING.txt) |
| [miniaudio](https://miniaud.io/) (sound output, in the `vibetype` service) | 0.11.26 | Public domain / MIT-0 | in the header itself |
| [Inter](https://rsms.me/inter/) (the text font, variable) | 4.1 | SIL Open Font License 1.1 | [licenses/Inter-OFL.txt](licenses/Inter-OFL.txt) |
| [Noto Sans (Regular, SemiBold), Noto Sans Mono](https://notofonts.github.io/) | 2.x | SIL Open Font License 1.1 | [licenses/NotoSans-OFL.txt](licenses/NotoSans-OFL.txt) |
| [AccessKit](https://accesskit.dev/) C bindings (screen readers; not in Linux arm64 builds, which it has no library for) | 0.24.0 | MIT, chosen from MIT or Apache-2.0; parts derived from Chromium under BSD-3-Clause | [licenses/AccessKit-LICENSE-MIT.txt](licenses/AccessKit-LICENSE-MIT.txt), [licenses/AccessKit-LICENSE.chromium.txt](licenses/AccessKit-LICENSE.chromium.txt) |
| [Material Symbols Rounded](https://github.com/google/material-design-icons) (icons, the style Harc Design uses) | commit `10ecc14` | Apache License 2.0 | [licenses/MaterialSymbols-LICENSE.txt](licenses/MaterialSymbols-LICENSE.txt) |

Portions of this software are copyright © 2026 The FreeType Project
(https://freetype.org). All rights reserved.

Material Symbols Rounded is copyright 2026 Google LLC. VibeType ships a
modified copy (`design/icons/MaterialSymbolsRounded-VibeType.ttf`, built
by `tools/make_icons.py`): cut down to the 24 icons the window uses and
fixed at weight 400, grade 0 and optical size 24, keeping the fill axis.
