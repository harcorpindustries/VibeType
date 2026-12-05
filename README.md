# VibeType

*A [Harcorp Industries](https://github.com/harcorpindustries) project.*

A fast, cross-platform **keyboard chording engine** for Linux, Windows and macOS.

Press several keys at once to type whole words, expand code snippets, launch apps,
control media or fire shortcuts. VibeType runs quietly in the background, starts when
you log in, and comes with a practice mode and a speed test to help you learn chording.

> **Status:** v0.1 in development. Works on all three platforms; expect rough edges.

## Install

**Linux and macOS**

```sh
curl -fsSL https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.sh | sh
```

**Windows** (PowerShell)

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

**New here? Read the [user guide](docs/guide.md)** — with screenshots of every page.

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

Built-in packs give you a head start. Each chord was chosen so that VibeType's
typing-risk check rates it safe to leave on while typing normally.

```sh
vibetype packs                      # list them
vibetype packs enable english-core  # 100 common words
vibetype packs enable python        # also: javascript, c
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

Requires CMake 3.20+ and a C11 compiler. The UI downloads wgpu-native, GLFW, stb_truetype
and the Noto fonts at configure time (pinned by SHA-256); on Linux it also needs the X11
and Wayland development packages (see `.github/scripts/linux-deps.sh`).
Configure with `-DVT_BUILD_UI=OFF` to build only the engine, service and CLI.

## License

MIT — see [LICENSE](LICENSE). Third-party components: [third_party/THIRD_PARTY_NOTICES.md](third_party/THIRD_PARTY_NOTICES.md).

---

VibeType is built and maintained by **Harcorp Industries**.
