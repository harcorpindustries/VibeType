<div align="center">

# VibeType

**Press a few keys at once. Get a whole word, a snippet, an app or a shortcut.**

A fast keyboard chording engine for Linux, Windows and macOS, with a practice mode
and a speed test to help you learn it.

[![CI](https://github.com/harcorpindustries/VibeType/actions/workflows/ci.yml/badge.svg)](https://github.com/harcorpindustries/VibeType/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/harcorpindustries/VibeType)](https://github.com/harcorpindustries/VibeType/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![Platforms](https://img.shields.io/badge/platforms-Linux%20%7C%20Windows%20%7C%20macOS-555)

<img src="docs/images/demo.gif" alt="VibeType: adding a chord, practising chords and taking a speed test" width="860">

[Watch the demo video](docs/images/demo.mp4) (MP4, 1920 × 1260)

<sub>powered by Harcorp Industries</sub>

</div>

## What it does

Hold <kbd>T</kbd>+<kbd>H</kbd>+<kbd>E</kbd> together and VibeType types **the**. Ordinary
typing keeps working: a chord only fires when its keys go down together, and quick
roll-overs from normal typing pass straight through.

- **Words and phrases**: common English words ready to go in a built-in pack.
- **Code snippets**: whole functions, with `$1` / `$0` cursor stops, dates, the clipboard
  or the selected text, and per-app chords (only in VS Code, say).
- **Actions**: launch apps, open URLs and folders, run shell commands, control media,
  or press shortcuts like <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>T</kbd>.
- **Sequences**: tap keys one after another (<kbd>;</kbd> <kbd>g</kbd> <kbd>c</kbd>) instead of together.
- **Practice**: lessons with stars, spaced review, mistakes explained (wrong key, too far
  apart, too slow) and drills for the chords that trip you up.
- **Speed test**: words, time or your own text, with or without chords.
- **Statistics**: chords a day, keystrokes saved, a key heatmap, and suggestions for
  words worth a chord, all kept on your computer.
- **Always on**: starts at login, restarts itself if it stops, works on X11, Wayland,
  the Linux console, Windows and macOS, with any keyboard layout.
- **Plain-text chord file**: edit `chords.toml` and it reloads instantly; import CSV or
  Plover dictionaries and export to share.

| | |
|:-:|:-:|
| ![Your chords](docs/images/chords.png) | ![Practice](docs/images/practice.png) |
| **Your chords**: add, edit, test and check how risky each one is | **Practice**: the keyboard shows what to press |
| ![Speed test](docs/images/speed-results.png) | ![Statistics](docs/images/stats.png) |
| **Speed test**: words per minute, accuracy and chords used | **Statistics**: what you chord most and what to chord next |

## Install

### Linux and macOS

```sh
curl -fsSL https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.sh | sh
```

### Windows (PowerShell)

```powershell
irm https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.ps1 | iex
```

The installer puts `vibetype` in your user folder, registers it to start at login
(systemd user service, LaunchAgent or a logon task) and restarts it if it ever stops.

- **Linux** needs access to keyboards: the installer adds a udev rule and adds you to
  the `input` group (it asks before using `sudo`). Log out and back in once afterwards.
- **macOS** asks for **Accessibility** and **Input Monitoring** permission for `vibetype`.
  VibeType waits until you grant them and then starts by itself.

Check everything with `vibetype doctor`. Remove it with `vibetype uninstall`
(your chords in `~/.config/vibetype` are kept).

**New here? Start with [Getting started](docs/tutorials/getting-started.md)**: your
first chord in about 15 minutes. The [user guide](docs/guide.md) has everything
else: how-to guides, reference and explanation, with screenshots.

## Use

```sh
vibetype ui          # open the window: chords, practice, speed test, settings
vibetype status      # is it running?
vibetype add "t+h+e" "the"
vibetype list
vibetype update       # install the newest release
vibetype config-path # where your chord file lives
```

VibeType is always on: there is nothing to pause. To keep chords out of one app
(a game, for example), list it under *Turn chords off in these apps* in Settings.

### Chord packs

Built-in packs give you a head start: `english-core` (100 common words), `python`,
`javascript` and `c`. Each chord was chosen so that VibeType's
typing-risk check rates it safe to leave on while typing normally.

```sh
vibetype packs                      # list them
vibetype packs enable english-core
vibetype packs enable python
vibetype check                      # how likely each of your chords fires by accident
```

Your own chords always take precedence over a pack's chord with the same keys.

### Import and export

```sh
vibetype export my-chords.csv        # or .toml; your chords, not the packs'
vibetype import team-chords.csv      # CSV, a chord file, or a Plover .json dictionary
vibetype import main.json --dry-run  # see what would be added first
vibetype import shared.toml --allow-commands  # also chords that run programs or commands
```

Imported chords never replace yours. Chords that start programs, open things,
run commands or press shortcuts come in only once you say yes. In the window, drop a file on it to import,
and **Undo** (⌘Z / Ctrl+Z) takes back an import or a removed chord.

## Chord file

Chords live in `~/.config/vibetype/chords.toml` on every system (Windows:
`%USERPROFILE%\.config\vibetype`). Save it and VibeType reloads it
immediately; if the file has a mistake, the previous chords keep working and
`vibetype status` tells you the line.

```toml
[settings]
window_ms = 50          # all chord keys must go down within this time
min_overlap_ms = 30     # ...and be held together at least this long
auto_space = false      # add a space after single-line text
auto_capitalize = true  # hold Shift while chording to capitalise
undo = true             # Backspace right after a chord removes it

[[chord]]               # a word
keys = "t+h+e"
output = "the"

[[chord]]               # a snippet, only in VS Code; $0 is where the cursor ends up
keys = "f+n+;"
app = "code"
output = '''
function $1() {
  $0
}'''

[[chord]]
keys = "d+t+;"
output = "${date}"      # also ${time}, ${clipboard}, ${selection}, ${env:NAME}, ${counter}

[[chord]]
keys = "b+r+;"
action = "launch"       # launch | open | shell | media | keys | control
target = "firefox"

[[chord]]
keys = "m+,"
action = "media"
target = "playpause"    # next, prev, volumeup, volumedown, mute, ...

[[chord]]
keys = "r+t+;"
action = "keys"
target = "ctrl+shift+t" # key combos; several separated by spaces; wait:50 pauses

[[sequence]]            # tap keys one after another instead
keys = "; g c"
action = "shell"
command = "git commit"
```

## How it works

| Piece | What it does |
|-------|--------------|
| `vibetype daemon` | Background service: captures keys, detects chords, performs actions |
| `vibetype` | Command-line control over a private local socket / named pipe |
| `vibetype-ui` | The window (wgpu-native): chord editor, practice, speed test, settings |
| `vt_core` | Portable engine: chord state machine, config parser, SIMD lookup |

- **Input:** evdev + uinput on Linux (X11, Wayland and the console), a low-level
  keyboard hook + `SendInput` on Windows, `CGEventTap` on macOS. Chords follow
  physical key positions, so they work with any keyboard layout.
- **Timing:** keys are held back only while they could still be part of a chord;
  quick roll-overs from normal typing are replayed unchanged and in order.
- **Speed:** the per-keystroke chord lookup uses AVX2 / SSE4.1 / NEON with runtime
  CPU detection.

## Building

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Requires CMake 3.20+ and a C11 compiler. The UI downloads wgpu-native, GLFW, FreeType,
HarfBuzz and the Inter and Noto fonts at configure time (pinned by SHA-256), and needs a C++11
compiler for HarfBuzz; on Linux it also needs the X11
and Wayland development packages (see `.github/scripts/linux-deps.sh`).
Configure with `-DVT_BUILD_UI=OFF` to build only the engine, service and CLI.

## Privacy

VibeType has no telemetry: nothing you type leaves your computer. Statistics are off until you turn them on, and
then only counts are kept (chords a day, keys pressed, words you might chord), never
what you typed. The window and `vibetype` talk to the background service over a socket
or pipe only your account can open.

## Contributing and standards

VibeType is built to published standards for software engineering, accessibility, design and documentation. The [standards registry](docs/standards.md) lists each one with its edition and its status.

- [Contributing](CONTRIBUTING.md): how a change gets from an idea to a release
- [Design](DESIGN.md): who VibeType is for, and the Harc Design system it uses
- [Architecture](docs/architecture.md), [requirements](docs/requirements.md), [test plan](docs/test-plan.md) and [V&V plan](docs/vv-plan.md)
- [Security policy](SECURITY.md): how to report a vulnerability privately
- [Changelog](CHANGELOG.md)

## License

MIT: see [LICENSE](LICENSE). Third-party components: [third_party/THIRD_PARTY_NOTICES.md](third_party/THIRD_PARTY_NOTICES.md).

---

<div align="center">VibeType is built and maintained by <strong>Harcorp Industries</strong>.</div>

<!-- markdownlint-disable-file MD041 -->
