# VibeType

A fast, cross-platform keyboard chording engine for **Linux**, **Windows** and **macOS**.

Press several keys at once to type whole words, expand code snippets, launch apps or
control media. VibeType runs quietly in the background, starts with your system, and
ships with a practice mode to help you learn chording.

> **Status:** early development — not ready for daily use yet.

## Highlights (planned for v0.1)

- Simultaneous, release-triggered and sequential (leader) chords with rollover rejection
- SIMD-optimized detection path (SSE4.2 / AVX2 / NEON, scalar fallback)
- Text expansion with placeholders, app launching, media keys, shell commands, key macros
- Per-application chord profiles and layers
- Practice mode: chord trainer and WPM speed tests
- GPU-accelerated UI built on wgpu-native
- One-command install, autostart on login, clean uninstall

## Architecture

| Component    | Role                                                             |
|--------------|------------------------------------------------------------------|
| `vibetyped`  | Headless daemon: captures input, detects chords, injects output  |
| `vibetype`   | CLI + GPU UI (settings, trainer, stats), talks to daemon via IPC |
| `vt_core`    | Portable engine library (state machine, dictionary, SIMD)        |

Platform backends: evdev/uinput (Linux), low-level hooks + `SendInput` (Windows),
`CGEventTap` (macOS).

## Building

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Requires CMake ≥ 3.20 and a C11 compiler (GCC, Clang or MSVC).

## License

MIT — see [LICENSE](LICENSE).
