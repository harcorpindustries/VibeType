# The chord file

## Where it is

Everything you do in the window is stored in one text file you can also edit by
hand. It lives in the same place on every system:

```text
~/.config/vibetype/chords.toml        (Windows: %USERPROFILE%\.config\vibetype\chords.toml)
```

There is nothing to configure: VibeType creates it on first start. If you set
`XDG_CONFIG_HOME`, it uses `$XDG_CONFIG_HOME/vibetype` instead, and the
`VIBETYPE_CONFIG_DIR` environment variable overrides the folder completely.
`vibetype config-path` always prints the file in use. Your practice progress is
kept next to it (`practice.tsv`), so backing up or syncing that one folder keeps
everything.

## Editing it

Save the file and VibeType reloads it immediately. If you make a mistake, the
previous chords keep working and `vibetype status` shows the line with the problem.

```toml
[settings]
window_ms = 50
min_overlap_ms = 30
auto_space = true
auto_capitalize = true
undo = true
packs = ["english-core", "python"]

# A word
[[chord]]
keys = "m+y+;"
output = "My name is Alex, nice to meet you!"

# A snippet that only works in VS Code; $0 is where the cursor ends up
[[chord]]
keys = "f+n+;"
app = "code"
output = '''
function $1() {
  $0
}'''

# Today's date
[[chord]]
keys = "d+t+;"
output = "${date}"

# Open an app, a website, run a command
[[chord]]
keys = "b+r+;"
action = "launch"
target = "firefox"

[[chord]]
keys = "g+h+;"
action = "open"
target = "https://github.com"

# Media keys and shortcuts
[[chord]]
keys = "m+,"
action = "media"
target = "playpause"

[[chord]]
keys = "r+t+;"
action = "keys"
target = "ctrl+shift+t"

# A sequence: tap ; then g then c
[[sequence]]
keys = "; g c"
action = "shell"
command = "git commit"
```

## Text you can insert

**In an output:** `$0` (cursor position), `${date}`, `${time}`,
`${datetime}`, `${clipboard}`, `${selection}`, `${env:NAME}`, `${counter}` (how many
times this chord has fired). Write `$$` for a literal `$`.

## Key names

**Keys:** `a`–`z`, `0`–`9`, `space`, `enter`, `tab`, `backspace`, `esc`, and
`; ' , . / [ ] - = \` (or `semicolon`, `quote`, `comma`, …), `lshift`, `rshift`,
`lctrl`, `rctrl`, `lalt`, `ralt`, `lmeta`, `rmeta`, `f1`–`f24`, arrows (`left`,
`right`, `up`, `down`), `home`, `end`, `pageup`, `pagedown`, `insert`, `delete`.

Chords follow the **physical** key positions of a US keyboard, so they keep working
whatever keyboard layout you use.

## Per-app chords

**Per-app chords** match the focused app's process name. They work on Windows,
macOS, Linux on X11, and on Wayland with Hyprland or sway; on other Wayland desktops
they only see apps running through XWayland (`vibetype doctor` tells you which).
