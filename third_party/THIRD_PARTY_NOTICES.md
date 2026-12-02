# Third-party components

VibeType uses the following components. They are downloaded at build time
(pinned by version and SHA-256) and linked into the `vibetype-ui` executable
(miniaudio: into the `vibetype` service).

| Component | Version | License | Notice |
|-----------|---------|---------|--------|
| [wgpu-native](https://github.com/gfx-rs/wgpu-native) | v29.0.1.1 | MIT / Apache-2.0 | [licenses/wgpu-native-LICENSE-MIT.txt](licenses/wgpu-native-LICENSE-MIT.txt) |
| [GLFW](https://www.glfw.org/) | 3.4 | zlib | [licenses/GLFW-LICENSE.md](licenses/GLFW-LICENSE.md) |
| [stb_truetype](https://github.com/nothings/stb) | 1.28 | Public domain / MIT | in the header itself |
| [miniaudio](https://miniaud.io/) (sound output, in the `vibetype` service) | 0.11.26 | Public domain / MIT-0 | in the header itself |
| [Noto Sans (Regular, SemiBold), Noto Sans Mono](https://notofonts.github.io/) | 2.x | SIL Open Font License 1.1 | [licenses/NotoSans-OFL.txt](licenses/NotoSans-OFL.txt) |
