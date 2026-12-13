# Test plan

This is the master test plan for VibeType, laid out as ISO/IEC/IEEE 29119-3:2021 describes. The test design techniques come from ISO/IEC/IEEE 29119-4:2021, and the concepts from ISO/IEC/IEEE 29119-1:2022.
It is the testing part of the [V&V plan](vv-plan.md). Requirements and their tests are listed in [requirements.md](requirements.md).

## 1. Context

| Item | Value |
|---|---|
| Test items | `vt_core` (chord engine, chord file, SIMD lookup, expansion, typing risk, speed test, stats, import and export); `vt_platform` (Linux, Windows and macOS input backends); `vt_service` (service, control channel, command line, configuration, update); `vt_ui_core` and `vibetype-ui` (the window); the installers |
| Out of scope | Third-party code (wgpu-native, GLFW, FreeType, HarfBuzz, miniaudio), except through VibeType's own use of it |
| Test basis | [requirements.md](requirements.md), [architecture.md](architecture.md), [DESIGN.md](../DESIGN.md) |
| Risks that drive testing | Lost or reordered keystrokes; chords firing while typing; a chord file from someone else running commands; the control channel opened by another user; an install that leaves the system half set up; a window that is unusable without a mouse |

## 2. Test levels

| Level | What | Where | Tools |
|---|---|---|---|
| Unit | Each module of `vt_core` and the service, alone | `tests/test_*.c`, about 35 programs registered with CTest | The project's own assertion macros (`tests/vt_test.h`) |
| Component integration | The service with its control channel, configuration and update code; the window's app logic, drawn offscreen | `test_service`, `test_config_*`, `test_import_ui`, `test_setup`, `test_ui_render`, `test_ui_anim` | Offscreen wgpu with Mesa's software Vulkan driver on Linux |
| System, end to end | Real keys go through the operating system, VibeType and back out | `tests/integration/test_linux_e2e.c` (uinput), `test_win32_e2e.c` (SendInput), `test_macos_e2e.c` | CI runners. macOS runners cannot grant Accessibility, so the macOS run is traced and retried, and macOS input is otherwise covered at unit level |
| Installation | Install, start at login, survive being killed, update, uninstall | The `install-test` job on all three systems | The real installers, run against the build |
| Packaging | The Homebrew formula and the Arch package install and run | The `package-homebrew` and `package-aur` jobs | brew, makepkg |
| Memory and undefined behaviour | All unit and integration tests under AddressSanitizer and UndefinedBehaviorSanitizer | The `sanitizers` job | Clang |
| Fuzzing | The parsers for input from other people: chord files, CSV and Plover imports, chord keys, sequences, macros and Plover strokes | `fuzz/`; the `fuzz` workflow (5 minutes per change to them, an hour daily) | libFuzzer with AddressSanitizer and UBSan, through ClusterFuzzLite |
| Performance | Chord lookup speed in each SIMD path | `bench/bench_scan.c`, run in CI | None |
| Accessibility | Contrast, keyboard operation, focus order, target size, colour use, names and roles | `test_a11y`, `tools/gen_tokens.py` (contrast), `test_ui_anim` (reduced motion) | The tree AccessKit is given, inspected with its own description; VoiceOver, Narrator and Orca by hand before each release |

## 3. Test design techniques (ISO/IEC/IEEE 29119-4:2021)

| Technique | Used for |
|---|---|
| State transition testing (5.2.8) | The chord engine: each state (idle, collecting, held, fired, replaying) and each event (key down, key up, timeout), driven by recorded key-timing traces |
| Boundary value analysis (5.2.3) | `window_ms` and `min_overlap_ms` at and around their limits; the 16 MB import limit; `window_ms` 0 to 60000 in CSV |
| Equivalence partitioning (5.2.1) | File formats on import; action types; keyboard layouts |
| Decision table testing (5.2.6) | Import gating: whether a chord runs things × whether `--allow-commands` is given × whether the keys already exist |
| Random testing (5.2.10) | The SIMD paths against the scalar reference on random key sets (`test_simd`) |
| Error guessing (5.4.1) | Broken TOML, broken Plover escapes, symbolic links, folders and devices dropped on the window, apostrophes in paths |
| Metamorphic testing (5.2.11) | Export followed by import gives back the same chords |
| Statement coverage (5.3.1) | Measured for `vt_core` and `vt_service` in the `coverage` CI job |

## 4. Environments

Every pull request and every push to `main` runs on the same GitHub-hosted runners (see `.github/workflows/ci.yml`):

| Job | Systems | Compiler |
|---|---|---|
| build (`linux-gcc`, `linux-clang`) | Ubuntu (latest) | GCC, Clang |
| build (`macos-arm64`, `macos-x86_64`) | macOS 15 (Apple silicon and Intel) | Apple Clang |
| build (`windows-msvc`) | Windows Server (latest) | MSVC |
| sanitizers | Ubuntu (latest) | Clang, Debug, ASan and UBSan |
| install-test | Ubuntu, macOS, Windows | Release build |

All warnings are errors (`-Werror`, `/WX`). Builds and tests never depend on a developer's machine.

## 5. Entry and exit criteria

**Entry, for a pull request:** it builds, its title follows Conventional Commits, and its checklist is filled in.

**Exit, for a merge:**

- every CI job passes;
- `tools/check_trace.py` passes;
- every new or changed requirement has a test;
- window changes come with screenshots that a reviewer has looked at.

**Exit, for a release:**

- all of the above on the release commit;
- the release workflow's own builds pass on five systems;
- no open defects of severity "critical" or "major" (see below).

## 6. Test data

- Key-timing traces are written inside each test as arrays of (key, down or up, time), so tests are exact and repeatable.
- Chord files are created by each test in a temporary folder and removed afterwards.
- The window tests use the demo chord file in `tools/ui_docs_shots.c`.

## 7. Coverage

The `coverage` CI job measures line, function and branch coverage of `vt_core` and `vt_service` with LLVM's source-based coverage, and publishes the report as a CI artifact. CI fails if less than 85% of `vt_core`'s lines are tested (91.7% when this rule started). The service is reported but not gated, because much of it only runs against a real desktop session. Coverage must not drop in a pull request without a reason in its description.

## 8. Defects and regressions

- Every bug fix comes with a test that fails before the fix and passes after it.
- Severity: **critical** loses or changes keystrokes, runs something without consent, or exposes the control channel. **Major** breaks a feature. **Minor** is a wrong text or appearance. **Trivial** is cosmetic.
- Tests that sometimes fail because of the runner are retried at most once, and the retry is logged (as in the macOS end-to-end run). A test that fails because of VibeType is never retried away.

## 9. Responsibilities

The author of a change writes its tests. The reviewer checks that the tests cover the requirement, the boundaries and the error cases. Maintainers own this plan and review it at each minor release.
