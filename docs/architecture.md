# Architecture description

This document describes the architecture of VibeType as ISO/IEC/IEEE 42010:2022 asks. It names the stakeholders and their concerns, chooses viewpoints that address those concerns, and gives one view for each.
The [standards registry](standards.md) lists the edition of every standard named here.

## 1. System of interest

VibeType is a keyboard chording engine for Linux, Windows and macOS. It watches the keyboard. When several keys go down together, it replaces them with text or an action. It also ships a window for editing chords, practising them and measuring typing speed.

## 2. Stakeholders and concerns

| Stakeholder | Concerns |
|---|---|
| People who type with VibeType | C1 typing is never slowed or lost. C2 chords never fire by accident. C3 nothing runs without consent. C4 privacy of what they type. C5 it is easy to learn. C6 it is accessible |
| Administrators and packagers | C7 a simple install, update and uninstall. C8 the least privilege needed. C9 it works on each supported system and keyboard layout |
| Developers | C10 the parts can be changed independently. C11 every part can be tested in CI without a person at a keyboard. C12 portable C with no undefined behaviour |
| Harcorp Industries | C13 the product follows Harc Design and the standards in the registry. C14 the supply chain can be trusted |

## 3. Viewpoints

| Viewpoint | Concerns addressed | Models used |
|---|---|---|
| Context | C3, C4, C7, C8 | Context diagram, trust boundaries |
| Process (run time) | C1, C2, C3, C4, C8 | Process diagram, the control protocol, the key path |
| Module | C10, C11, C12 | Module and dependency diagram |
| Deployment | C7, C9, C14 | Install layout per system, the release pipeline |
| Quality | C1, C2, C5, C6, C13 | Latency budget, typing-risk check, accessibility path |

## 4. Context view

```mermaid
flowchart LR
  user([Person typing]) -- key presses --> os[Operating system input]
  os -- every key event --> vt[VibeType service]
  vt -- passed-through keys, chord output --> os
  os --> apps[Focused application]
  vt -- launch / open / shell / media --> sys[Other programs and the system]
  vt <-- reads, watches --> cfg[(~/.config/vibetype)]
  cli[vibetype command] <-- control channel --> vt
  ui[VibeType window] <-- control channel --> vt
  ui <-- edits --> cfg
  gh[(GitHub releases)] -- only on 'vibetype update' --> cli
```

### Trust boundaries

- **Keyboard input** is the most sensitive data the system touches. It never leaves the computer. Statistics are off by default. When they are on, only counts are stored: chords, keys, and words from the built-in list of common words. No other text typed is kept.
- **The control channel** (a Unix domain socket, or a named pipe on Windows) only accepts the same user. The socket's folder is private (0700). Both ends check the other's user ID (`SO_PEERCRED`, `getpeereid`), or the token SID of the other process on Windows, whose pipe also has an owner-only access list.
- **Chord files from someone else** (import) are untrusted. Chords that would run something are held back until the user says yes.
- **The network** is used only when the user runs `vibetype update` or an installer. Every download is checked against its published SHA-256 checksum, and the update stops if the checksum is missing.

## 5. Process view

VibeType runs as up to three processes, all as the logged-in user:

| Process | Binary | Life | Job |
|---|---|---|---|
| Service | `vibetype daemon` (`vibetype-service` on Windows) | Starts at login (a systemd user unit, a LaunchAgent, or a logon task). Restarted if it stops | Reads and suppresses keys, detects chords, sends output, runs actions, follows the focused app, reloads the chord file, answers the control channel, and draws the tray icon and the pop-up |
| Command line | `vibetype` | One command at a time | Sends one request line to the service and prints the answer. Edits the chord file directly for `add`, `import` and `export` |
| Window | `vibetype-ui` | Opened on demand | The chord editor, practice, speed test, statistics and settings. Talks to the service over the control channel. While practising, it asks the service to turn chords off for a few seconds at a time (`pause-for N`), and the hold ends by itself |

**Control protocol.** One request line in, one text response out (`src/daemon/ipc.h`), at most 256 KiB. Commands include `ping`, `status`, `checks`, `reload`, `list`, `flush`, `stats-reset`, `sound …`, `pause-for N`, `resume-lease` and `quit`. VibeType is always on: `pause`, `resume` and `toggle` answer with an error that explains how to turn chords off for one app instead.

**Key path** (concern C1):

```mermaid
sequenceDiagram
  participant K as Keyboard
  participant P as Platform backend
  participant E as Chord engine
  participant O as Output
  K->>P: key down (physical position)
  P->>E: event (HID usage, time)
  alt the key could start or continue a chord
    E-->>P: hold it back (until the chord window ends)
  else it cannot be part of a chord
    E->>O: pass it through unchanged
  end
  K->>P: more keys / releases
  alt chord recognised
    E->>O: swallow the keys, then send the text or run the action
  else rolled over during normal typing
    E->>O: replay the held keys in their original order
  end
```

The engine holds keys only while they could still be part of a chord: the chord window (`window_ms`, 50 ms by default) plus the minimum overlap (`min_overlap_ms`). Quick roll-overs are replayed unchanged.

## 6. Module view

```mermaid
flowchart TB
  subgraph core[vt_core: portable, no OS calls]
    engine[engine.c: chord state machine]
    dict[dict.c, toml.c: chord file]
    simd[simd/: AVX2, SSE4.1, NEON, scalar]
    expand[expand.c, macro.c: text and macros]
    conflict[conflict.c, words_en.c: typing risk]
    typing[typing.c: speed test]
    stats[stats.c, suggest.c]
    interop[interop.c: CSV and Plover]
    keys[keys.c, fingers.c]
  end
  subgraph platform[vt_platform: one backend per system]
    linux[linux/: evdev + uinput, xkb]
    win[win32/: keyboard hook + SendInput]
    mac[macos/: CGEventTap + CGEventPost]
  end
  subgraph service[vt_service]
    daemon[daemon.c]
    ipc[ipc.c]
    cli[cli.c]
    sys[sys.c, config_edit.c, update.c]
    tray[tray_*, osd_*, sound.c]
  end
  subgraph ui[vt_ui_core and vibetype-ui]
    app[app.c: screens]
    widgets[ui.c: controls]
    canvas[canvas.c, gpu.c: wgpu renderer]
    font[font.c: text]
  end
  service --> core
  service --> platform
  ui --> core
  ui --> sys
  simd --> engine
```

**Rules.**

- `vt_core` has no operating-system calls, so every part of it is tested in CI from recorded key-timing traces.
- Platform code sits behind `include/vibetype/platform.h`, one implementation per system.
- The window never reads the keyboard globally. It gets keys only while it has focus.
- Third-party code is fetched at configure time and pinned by SHA-256: wgpu-native, GLFW, FreeType, HarfBuzz, AccessKit, miniaudio, Inter and the Noto fonts. The icon font (Material Symbols Rounded, cut down by `tools/make_icons.py` from a pinned, checksummed copy) is kept in `design/icons/`, and CI checks it still matches its source.

## 7. Deployment view

| System | Installed to | Starts at login | Permissions |
|---|---|---|---|
| Linux | `~/.local/bin`, `~/.local/share/vibetype` | systemd user unit | Membership of the `input` group, or a udev rule, for `/dev/input` and `/dev/uinput` |
| macOS | `~/.local/bin`, `~/.local/share/vibetype` | LaunchAgent (`com.harcorpindustries.vibetype`) | Accessibility and Input Monitoring |
| Windows | `%LOCALAPPDATA%\Programs\VibeType` | A logon task in Task Scheduler | None beyond the user |

The chord file is `~/.config/vibetype/chords.toml` on every system (Windows: `%USERPROFILE%\.config\vibetype`).

**Release pipeline.** Pushing a `v*` tag runs `.github/workflows/release.yml`. It builds on five runners (Linux x86_64 and arm64, macOS arm64 and x86_64, Windows x86_64), signs the macOS build, writes a SHA-256 file for each archive, and publishes them with the Homebrew formula and the AUR files. From v0.20.0 it also publishes signed build provenance (SLSA v1.2, Build Level 2) for every file, and a component list (CycloneDX 1.6).

## 8. Quality view

| Quality | How the architecture meets it |
|---|---|
| Latency (C1) | The key path runs on the CPU, with SIMD key-set lookups chosen at run time. Benchmarked in `bench/`. The target is under 1 ms of added latency at the 99th percentile |
| Accidental chords (C2) | The typing-risk check scores each chord against common English words (`conflict.c`; the window runs it on the GPU, `conflict_gpu.c`). Rollover replay is part of the engine's design |
| Consent (C3) | Imports hold back chords that run things. The service never contacts the network |
| Learnability (C5) | Practice, lessons, explained mistakes and the speed test, all in the window |
| Accessibility (C6) | AccessKit describes every control to the system's screen reader (`src/ui/a11y.c`); see [accessibility.md](accessibility.md) |
| Design system (C13) | From step 3, Harc Design tokens are generated into a C header, and CI rejects any value typed directly into the UI code |

## 9. Decisions

| ID | Decision | Rationale |
|---|---|---|
| AD-1 | Separate service and window processes | A crash in the window, or a graphics driver problem, can never stop typing |
| AD-2 | Chord detection on the CPU with SIMD, not on the GPU | A round trip to the GPU (about 0.5 to 2 ms, with jitter) is too slow for each key press |
| AD-3 | Keys identified by physical position (HID usages) | Chords work with any keyboard layout |
| AD-4 | A plain TOML chord file, reloaded when it changes | It can be edited by hand, kept in version control and shared |
| AD-5 | Always on, with no pause | A tool that is sometimes off is unpredictable. Per-app exceptions cover games and the like |
| AD-6 | Harc Design for the window, with rim glass, no switch border and a desktop zoom | The Harcorp Industries design system, with VibeType's own rules (see [DESIGN.md](../DESIGN.md#harc-design)) |
