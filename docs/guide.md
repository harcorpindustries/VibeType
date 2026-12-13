# VibeType user guide

*VibeType is a Harcorp Industries project.*

VibeType lets you press several keys **at the same time** to type a whole word, a
snippet of code, or to run an action such as opening an app. This guide takes you
from installation to typing your first chords, then covers everything you can
customise.

- [1. Install](#1-install)
- [2. Give VibeType access to the keyboard](#2-give-vibetype-access-to-the-keyboard)
- [3. Your first chords](#3-your-first-chords)
- [4. Practice](#4-practice)
- [5. Speed test](#5-speed-test)
- [6. Statistics](#6-statistics)
- [7. Adding your own chords](#7-adding-your-own-chords)
- [8. Settings](#8-settings)
- [9. The chord file](#9-the-chord-file)
- [10. Command line](#10-command-line)
- [11. Troubleshooting](#11-troubleshooting)
- [12. Uninstall](#12-uninstall)

---

## 1. Install

**Linux and macOS** — run in a terminal:

```sh
curl -fsSL https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.sh | sh
```

**Windows** — run in PowerShell:

```powershell
irm https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.ps1 | iex
```

The installer:

- puts the `vibetype` command in your user folder (`~/.local/bin` on Linux and
  macOS, `%LOCALAPPDATA%\Programs\VibeType` on Windows) and adds it to your `PATH`;
- starts VibeType in the background and registers it to start whenever you log in
  (a systemd user service on Linux, a LaunchAgent on macOS, a logon task on Windows);
- restarts it automatically if it ever crashes.

**Updating:** run `vibetype update`. It installs the newest release in place and keeps
your chords; `vibetype update --check` only tells you whether there is one.
VibeType never checks for updates on its own.

Open a **new** terminal afterwards and check that it runs:

```sh
vibetype status
```

## 2. Give VibeType access to the keyboard

VibeType has to see every key you press, so each system asks for permission once.

| System | What to do |
|--------|------------|
| **Linux** | The installer adds a small udev rule and adds you to the `input` group (it asks before using `sudo`). **Log out and back in once** so the group change applies. Being in that group lets *any* program you run read your keyboards and type as a virtual keyboard, not only VibeType. That is how Linux input tools work. Only run programs you trust, and remove yourself from the group (`sudo gpasswd -d $USER input`) if you stop using VibeType. |
| **macOS** | Open **System Settings → Privacy & Security** and enable `vibetype` under both **Accessibility** and **Input Monitoring**. |
| **Windows** | Nothing to do. Note that VibeType cannot type into apps that run as administrator unless it runs as administrator too. |

Until access is granted, VibeType keeps running and waits: `vibetype status`
shows `state waiting` and the reason. It starts working by itself as soon as
access is granted.

### Check setup

To see that everything works, open **Check setup**. You can open it by clicking the
status light at the right of the top bar, from **Check setup** on Home or in Settings, or
by searching the command palette (⌘K / Ctrl+K). It has one row for each thing chords
need, and each row has a tick:

| Row | What it checks |
|-----|----------------|
| VibeType is running | The service is running in the background |
| Keyboard access | The service's own permissions (on macOS, Accessibility and Input Monitoring for the service, not for the window or your terminal) |
| No app is hiding typing | No app has Secure Keyboard Entry on (macOS) |
| Typing reaches VibeType | Type a few letters in the box; the service must see them too |
| A chord fires | Press the chord it shows; the service must type it |

A row that fails says why and, where possible, has a button that opens the right
settings page. Once both live tests pass, the first step on Home is ticked.

![Check setup](images/setup.png)

`vibetype doctor` checks the same things from the command line. It asks the service
for its own permissions and only checks your terminal when the service is not running:

```text
$ vibetype doctor
VibeType 0.19.1, input backend linux-evdev, simd avx2

[  ok  ] chord file /home/you/.config/vibetype/chords.toml (101 entries)
[  ok  ] service is running and reading the keyboard

Checked by the service:
[  ok  ] /dev/uinput is writable
[  ok  ] keyboards under /dev/input are readable
[  ok  ] user is in the 'input' group
```

## 3. Your first chords

Open the VibeType window:

```sh
vibetype ui
```

(You can also use the VibeType icon in the notification area, menu bar or system
tray: **Open VibeType**. On Linux the icon shows on KDE, XFCE, Cinnamon, MATE,
LXQt and most panels; GNOME needs the *AppIndicator and KStatusNotifierItem
Support* extension, which Ubuntu includes.)

The bar along the top has a tab for each page: **Home**, **Chords**, **Practice**,
**Speed test**, **Stats** and **Settings**. The page you are on is underlined, and is
also named in the window's title bar. At the right of the bar, the light and the word
beside it show whether VibeType is running.

**Home** is where the window opens. Until everything is set up it shows a short
**Get started** checklist (keyboard access, some chords, a first practice), each step
with a button that does it. Then it shows:
- your next lesson and its stars, with **Continue lesson N**;
- your chords today and your streak (days in a row with chords);
- your last and best speed test, with **Take a test**;
- your most used chords.

![Home](images/home.png)

**Search anything** with **Cmd+K** (macOS) or **Ctrl+K**, or the magnifier at the right
of the top bar:
- type part of a page, an action (new speed test, record a chord, key sounds on or
  off, reload or open the chord file) or a chord's text or keys;
- **Up** and **Down** choose, **Enter** runs, **Esc** closes;
- picking a chord shows it in the Chords list.

![Search](images/palette.png)

A fresh install has no chords yet. Press **Switch on** in the checklist on Home (or go
to **Practice** and press **Start with English basics**). This switches on the built-in `english-core`
pack: 100 of the most common English words, each with its own chord.

![Practice page on a fresh install](images/practice-start.png)

**How a chord works:** press all of its keys down together (within about 50 ms of
each other), hold them for a moment, and let go. For example, `t+h+;` types
**the**. Typing normally is not affected: when you roll quickly over keys while
typing a word, VibeType sees that the keys were not held together and passes them
through unchanged, in order.

Two things to know from the start:

- **Backspace right after a chord** removes the whole word it typed.
- **VibeType is always on.** There is nothing to switch on or off. If chords get
  in the way in one app (a game, for example), add that app to *Turn chords off in
  these apps* in [Settings](#8-settings) and they switch off only there.

## 4. Practice

The **Practice** page teaches you chords a few at a time.

![Practice page](images/practice.png)

- The word to type is shown large, with its keys below it and highlighted on the
  keyboard. Keys you are currently holding are shown in light blue.
- **Finger guide.** Each key of the chord is coloured by the finger that presses
  it, with the finger's name on the key: pink for the pinky, amber for the ring
  finger, green for the middle finger, blue for the index finger and teal for
  the thumb. Every other key has a thin strip in the colour of its usual finger.
  In normal typing one finger covers several keys (E, D and C are all the middle
  finger), but a chord holds its keys at the same time, so the guide gives keys
  that would share a finger to a free neighbour on the same hand. If a chord
  still needs one finger for two keys, the page says so. Turn the guide off with
  the **Fingers** switch at the top of the page (`finger_guide = false` in the
  chord file).
- Your chords are grouped into **lessons of five**, in the order of your chord
  file. A chord you have never tried is marked **New chord**.
- The switch at the top of the page picks how you practise:
  - **Review** mixes every chord you have reached. Chords you get wrong come back
    sooner (spaced repetition); chords you know well come back less often. Once
    every chord in play is familiar (two correct in a row), the next five come in.
  - **Lesson** practises one lesson: each of its five chords three times, shuffled
    (15 prompts). Use the arrows beside the lesson's name to go back or forward a
    lesson.
- At the end of a lesson you get up to three stars:
  - one for finishing;
  - two for 90% right or better, which **passes** the lesson and opens the next one;
  - three for 90% right and under 800 ms per chord on average.

  The results also show your accuracy, average time and slowest chord, and under
  **To work on** up to three chords you missed or were slow on, with what went
  wrong: keys pressed apart, wrong keys, or slow. Press **Tab** to repeat the
  lesson, **D** to **drill** the chords to work on, **Enter** for the next lesson,
  or **Esc** to go back to review. Only your best result is kept, so repeating
  never costs you anything.

  ![Lesson results](images/lesson-results.png)
- A **drill** is a short round of just the chords you missed: each three times,
  shuffled. It does not change your lesson stars. In review, **Drill mistakes**
  (at the top of the page, or in search) drills the chords you have missed most
  lately. A chord counts as missed until you have answered it cleanly a few times,
  and this is saved with the rest of your progress.
- **All lessons** shows every lesson with its words, your stars and your best
  result. Passed lessons have a tick, and the next one to do is underlined. Click
  any lesson to start it, including ones you have not reached yet: going ahead
  adds its chords to review too.

  ![All lessons](images/practice-lessons.png)
- The progress bar shows how far through the lesson (or through all your chords,
  in review) you are. Your progress is saved, so you can stop at any time.
- Search (**Cmd+K** / **Ctrl+K**) also has **Next lesson**, **Repeat lesson**,
  **Review all**, and **Practice lesson N** (type its number or one of its words).
- **When you miss, the page says why**, and marks the keys on the keyboard for a
  moment:
  - **Another chord fired:** *That chord types "they": you added Y, missed ;*. Keys
    you should not have pressed get a red ring; keys you left out, a pulsing white one.
  - **Keys pressed apart:** *Too far apart: H came 140 ms after T (needs under
    50 ms)*. The late key gets a pulsing white ring. The limit is your `window_ms` (or the
    chord's own). If the keys were close enough but let go too soon, it says to hold
    them together a moment longer.
  - **Right, but slow:** a chord that takes more than twice your average (and
    over 0.9 s) shows its time in amber, and counts as one to work on.

  ![A miss explained](images/practice-miss.png)

Your chords are switched off while the window has focus on this page, so practising
never types into other apps. They come back as soon as you leave the page.

## 5. Speed test

The **Speed test** page measures your typing speed, with chords counted in.

![Speed test](images/speed-test.png)

**Choosing a test** (the bar at the top):

| Mode | What you type |
|------|---------------|
| **time** 15 / 30 / 60 / 120 | as many words as you can before the time runs out |
| **words** 10 / 25 / 50 / 100 | that many words |
| **quote** short / medium / long | a passage from a classic book or speech |
| **zen** | anything you like; **Shift+Enter** finishes |
| **custom** | your own text: type or paste it, then press Enter |
| **chords** 10 / 25 / 50 | only words you have chords for, to practise chording at speed |

For **time** and **words** you can add **punctuation** (capitals, commas, full stops)
and **numbers**, and pick the words: **english 200** (the most common), **english**
(about 550) or **code**. You can also choose the cursor (**line**, **block** or
**underline**) and whether **live wpm** shows while you type. VibeType remembers your
choices.

**While you type:** letters turn white when right and red when wrong. Letters typed
past the end of a word stay in dark red, and a word you leave with mistakes is
underlined in red. A faint line marks words you have a chord for, and words you
chorded are underlined in green. A chord types its word and the space after it; if
you press space anyway, it is ignored. **Backspace** goes back into a word only if it
was wrong. **Ctrl+Backspace** (Option+Backspace on a Mac) deletes the whole word.
Once you start, the top bar and controls slide away so only the words remain. Move the
mouse to bring them back.

**Keys:**
- **Tab** starts a new test at any time.
- **Esc** repeats the same text.
- **Enter** starts the next test once you have finished.

![Speed test result](images/speed-results.png)

**The result** shows:
- your words per minute and accuracy;
- a chart of your speed second by second:
  - your WPM in white and raw WPM (every key, right or wrong) in grey;
  - red dots for the seconds with mistakes;
  - point at it to see each second;
- raw WPM and **consistency** (how even your pace was);
- the characters you typed right, wrong, extra and missed;
- the time and the kind of test;
- how many words you typed with chords.

**Practise mistakes** (or **Ctrl+Shift+P**) starts a test made of the words you got
wrong.

## 6. Statistics

The **Stats** page shows how much chording helps you. Statistics are **off until you
turn them on** (button on the page, or `stats = true` in the chord file).

![Stats page](images/stats.png)

- **Keystrokes saved** — today and in total: for every chord, the characters it typed
  minus the keys you pressed.
- **Chords per day** — the last two weeks.
- **Most used** — your top chords.
- **Key heatmap** — which keys you press most (brighter = more often).
- **Speed tests** — every finished speed test; white dots are tests where you used
  chords.
- **Suggested chords** — common words you type often that have no chord yet, with
  keys for each, how often you typed it and how many key presses a chord would have
  saved. The keys come from the word's own letters, never clash with a chord you
  have, and are the ones least likely to fire by accident while you type. **Add**
  puts them in the Add a chord form on the Chords page, where you can change them
  before saving. A word needs five uses before it is suggested. When one would
  save a lot, **Home** shows it too, with **Chord it**.

Only counts are stored — how often each key and each chord was pressed, daily
totals, and how often you typed each word **from VibeType's built-in list of common
words** (about 600, such as *people* or *function*). The word being typed is
followed in a small buffer that is cleared at every space or punctuation mark; a
word that is not on the list is dropped without a trace, and nothing typed in the
VibeType window counts. VibeType never records what you type or in which order. The numbers live in
`~/.config/vibetype/stats.tsv` and `speed.tsv`; **Delete statistics** removes them,
**Turn off** stops counting.

## 7. Adding your own chords

Open the **Chords** page. It lists every chord: yours, and those from any packs you
have switched on (marked **pack**).

![Chords page](images/chords.png)

The **TYPING RISK** column tells you how likely a chord is to fire by accident
while you type normally. VibeType checks every chord against a list of common
words on your graphics card: if a word contains the chord's keys next to each
other (like `t+h+e` in "the"), fast typing could trigger it.

| Risk | Meaning |
|------|---------|
| none | No common word types these keys together. Safe. |
| low / medium | Some words do; you may occasionally trigger it while typing. |
| high | A very common word does (the example is shown). Pick other keys. |

A good trick is to add `;` or `,` to a chord: those rarely appear next to letters
in normal words.

To add a chord, fill in the form at the top and press **Add**. The easiest way to enter
the keys is to **record** them:
1. Press the round button left of the keys field.
2. Press your chord the way you will use it; the keys fill in, and a small keyboard
   lights them up.
3. Let go: the chord is recorded.

For a sequence, press the keys one after another and then **Enter**. **Esc** cancels. As
soon as there are keys in the field, the form shows their **typing risk**, so you can try
other keys before you add the chord.

![Adding a chord](images/add-chord.png)

| Field | What to enter |
|-------|---------------|
| keys | The keys joined by `+`, for example `c+l+;`. Turn on **sequence** to enter keys pressed one after another instead, separated by spaces (`; g c`). |
| output | The text to type — or, for other actions, the app, URL or command. |
| action button | Click to cycle: **text**, **launch** (open an app), **open** (URL, file or folder), **shell** (run a command), **media** (`playpause`, `next`, `prev`, `volumeup`, `volumedown`, `mute`), **keys** (a shortcut such as `ctrl+shift+t`). |
| any app | Leave empty for everywhere, or enter an app name (e.g. `code`, `firefox`) to make the chord work only in that app. |

Remove one of your chords with **×**. Pack chords cannot be removed one by one;
switch the pack off in Settings instead, or add your own chord with the same keys
(yours always wins).

Removed one by mistake? A bar at the bottom of the window says what changed. Press
**Undo** (or **⌘Z** on macOS, **Ctrl+Z** elsewhere) within ten seconds to put it back.
The same bar appears after an import.

![Undo after removing a chord](images/undo.png)

### Import and export

**Export** (top right of the Chords page, or **Cmd/Ctrl+Shift+E**) saves your own
chords as a CSV file. Your system's Save dialog asks where, suggesting
`vibetype-chords.csv`. To save them as a chord file (`.toml`) instead, use
**Cmd/Ctrl+E** (on macOS, **File > Export Chord File**). Pack chords are left out.
If your system has no Save dialog (some minimal Linux desktops without a desktop
portal), the file goes in your **Downloads** folder, and an earlier one is never
overwritten: the next is named `vibetype-chords-2.csv`, and so on.

**Import** (**Cmd/Ctrl+O**) adds chords from a file to yours. Pick the file in your
system's Open dialog, or just **drop the file on the VibeType window**, on any page.
Without an Open dialog, VibeType asks you to type or paste the file's path. Where you already use the same
keys, your chord stays and theirs is skipped. Undo takes the whole import back out.

**Chords that run things wait for your yes.** A chord that starts a program, opens a
link or file, runs a command or presses shortcuts could do anything on your computer.
So those are never imported straight away, wherever the file came from. VibeType
shows you what each one runs, and adds them only when you click **Import them too**.
Do that only if you trust where the file came from. From the command line, they come
in only with `--allow-commands`.

![Chords that run things wait for your yes](images/import-commands.png)

![Importing chords](images/import.png)

| File | What it holds |
|------|---------------|
| CSV (`.csv`, or tab-separated `.tsv`) | One chord per row: `keys,output`, then optionally `action` and `app`. A first row naming the columns (`keys`, `output`, `action`, `app`, `kind`, `window_ms`) lets them come in any order. Keys with spaces and no `+` are a sequence. Spreadsheets save this format. An export puts an apostrophe in front of text a spreadsheet would treat as a formula (starting with `=`, `+`, `-` or `@`), and an import takes it off again. |
| Chord file (`.toml`) | One you exported, or someone else's: chords, sequences, actions and per-chord timing. Their settings are not imported, and neither are chords that control VibeType itself. |
| Plover dictionary (`.json`) | Steno entries that are one stroke and plain text. They go on the keys Plover's keyboard mode uses (`S-` on A, `T-` on W, `K-` on S, ...). Entries with Plover formatting such as `{^ing}`, several strokes or the number bar are skipped. Steno chords use many keys that are next to each other, so check their typing risk. |

At most 2000 chords come in with one import, from a file of at most 16 MB. From the
command line you can set the limit with `--limit N`, or remove it with `--limit 0`.

## 8. Settings

![Settings page](images/settings.png)

- **Service** — whether VibeType is running, which input method it uses, and how
  many chords it has typed. **Reload** the chord file, or
  **Open chord file** in your editor.
- **Chord window** — how close together all the keys of a chord must go down.
  Raise it if chords sometimes come out as separate letters.
- **Minimum hold** — how long the keys must be held together. Raise it if chords
  fire by accident while you type quickly; lower it if you have to hold chords too
  long.
- **Add a space after words** — types a space after single-line text chords.
- **Shift capitalises** — hold Shift while chording to get "The" instead of "the".
- **Backspace undoes a chord** — Backspace right after a chord removes all of it.
- **Pop-up when a chord fires** — shows the keys and what they typed for a moment
  in the bottom-right corner of the screen (on Linux, as a short desktop
  notification). Handy while you learn; off by default. In the chord file:
  `popup = true`.
- **Window transparency** (the **Window** card) — how much of what is behind
  the window shows through, blurred, from 0 % (solid) to 100 %; 25 % by default.
  A bright window behind VibeType then glows softly through its glass; on macOS 26
  and later the desktop is seen through the system's own Liquid Glass. It changes
  as you drag the slider. Works on macOS, on Windows 11 when the graphics driver
  allows it, and on KDE Plasma (X11); elsewhere, or when the system's **Reduce
  transparency** setting is on, the window stays solid. In the chord file:
  `transparency = 40` (`see_through = false` keeps it solid).
- **Keyboard layout** (Linux only) — the layout used to type chord text. Leave it
  empty to follow your desktop; set it (`de`, `fr`, `us(intl)`, …) if `vibetype
  status` shows the wrong one.
- **Turn chords off in these apps** — list apps (comma-separated process names, such
  as `steam, minecraft`) where chords should switch off while the app is in front.
  Useful for games, where keys are held together all the time. In the chord file:
  `disabled_apps = ["steam", "minecraft"]`.
- **Sound** — mechanical keyboard sounds for every key you press, in every app.
  They are made on the fly (no recordings), so no two presses sound quite the
  same, and long keys (space, enter, shift) sound deeper. Off by default.
  - **Key sounds** switches them on or off; so does **Key sounds** in the tray
    or menu-bar menu, and `vibetype sound on|off`.
  - **Volume** — 0 to 100 %.
  - **Clicky / Tactile / Linear / Thocky** (a row of glass: the selection
    flows towards the one you point at) — the kind of switch: blue (a
    sharp click), brown (a soft bump), red (smooth) or deep and muffled.
  - **Sound when a key comes up** — the softer upstroke too.
  - **Test** plays a short burst of typing.

  Text that chords type makes no sound, and holding a key down does not repeat
  it. In the chord file: `sound = true`, `sound_volume = 50`,
  `sound_profile = "tactile"`, `sound_release = true`. On Linux the service plays
  through PulseAudio or PipeWire (or ALSA); if no sound output is available,
  Settings and `vibetype status` say so.
- **Chord packs** — switch the built-in packs on or off:

| Pack | Contents |
|------|----------|
| `english-core` | 100 common English words |
| `python` | `print()`, `def`, `class`, `import`, `for … in`, `self.`, … |
| `javascript` | `console.log()`, `function`, `const`, `=>`, `await`, … |
| `c` | `#include <>`, `main`, `printf`, `struct`, `sizeof`, … |

The code packs use `,` as their extra key, so they never clash with the English pack.

### Keyboard and screen readers

Everything in the window works from the keyboard. **Tab** and **Shift+Tab** move
between controls, and a ring shows where you are. **Enter** or **Space** presses
a button or flips a switch; **Left**, **Right**, **Home** and **End** move a
slider. **Esc** closes a panel.

On Practice and the speed test your typing goes to the test, so **Tab** keeps
its meaning there. Press **Shift+Tab** to reach the controls, and **Esc** to go
back to typing.

### Menus and shortcuts

On **macOS** the commands are in the menu bar: **VibeType** (About, Settings),
**File** (Import, Export), **Edit**, **View** (the pages), **Window** and **Help**.
On **Windows** and **Linux** they are in the menu at the right of the top bar
(**F10** opens it).

| Shortcut (Cmd on macOS, Ctrl elsewhere) | Does |
|---|---|
| Cmd/Ctrl+1 to 6 | Home, Chords, Practice, Speed test, Stats, Settings |
| Cmd/Ctrl+, | Settings |
| Cmd/Ctrl+K | Search pages, actions and chords |
| Cmd/Ctrl+O | Import chords |
| Cmd/Ctrl+E, Cmd/Ctrl+Shift+E | Export your chord file, or as CSV |
| Cmd/Ctrl+Z | Undo a delete or an import |
| Cmd/Ctrl+A, X, C, V | Select all, cut, copy, paste in a text field |
| F1 (Cmd+? on macOS) | Help: this guide |
| Ctrl+? (Help > Keyboard Shortcuts on macOS) | All the shortcuts |
| Ctrl+Q, Ctrl+W (Linux); Cmd+Q, Cmd+W (macOS) | Close the window |

Text fields take the whole text for select all, cut and copy, and a paste
becomes one line.

VoiceOver (macOS), Narrator and other Windows screen readers, and Orca (Linux)
can read every control and press it. (Linux on 64-bit ARM is the exception for
now.) The details are in the
[accessibility report](accessibility.md).

## 9. The chord file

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

**Text you can insert in an output:** `$0` (cursor position), `${date}`, `${time}`,
`${datetime}`, `${clipboard}`, `${selection}`, `${env:NAME}`, `${counter}` (how many
times this chord has fired). Write `$$` for a literal `$`.

**Key names:** `a`–`z`, `0`–`9`, `space`, `enter`, `tab`, `backspace`, `esc`, and
`; ' , . / [ ] - = \` (or `semicolon`, `quote`, `comma`, …), `lshift`, `rshift`,
`lctrl`, `rctrl`, `lalt`, `ralt`, `lmeta`, `rmeta`, `f1`–`f24`, arrows (`left`,
`right`, `up`, `down`), `home`, `end`, `pageup`, `pagedown`, `insert`, `delete`.

Chords follow the **physical** key positions of a US keyboard, so they keep working
whatever keyboard layout you use.

**Per-app chords** match the focused app's process name. They work on Windows,
macOS, Linux on X11, and on Wayland with Hyprland or sway; on other Wayland desktops
they only see apps running through XWayland (`vibetype doctor` tells you which).

## 10. Command line

| Command | What it does |
|---------|--------------|
| `vibetype ui` | Open the window |
| `vibetype status` | Is VibeType running, or waiting for access? |
| `vibetype add "KEYS" "OUTPUT" [--app NAME] [--action KIND] [--sequence]` | Add a chord |
| `vibetype list` | All chords and how often each was used since the service started |
| `vibetype check` | Typing risk of every chord |
| `vibetype packs` / `packs enable NAME` / `packs disable NAME` | Built-in chord packs |
| `vibetype import FILE [--format csv\|toml\|plover] [--limit N] [--dry-run] [--allow-commands]` | Add chords from a CSV, a chord file or a Plover dictionary. It keeps a copy of your chord file first, as `chords.toml.before-import`. `--dry-run` only tells you what it would add. Chords that run programs or commands are listed and left out unless you add `--allow-commands`. |
| `vibetype export FILE [--format csv\|toml]` | Save your chords. The format comes from the file name; `-` prints them. |
| `vibetype reload` | Reload the chord file now |
| `vibetype sound on` / `off` / `test` | Key sounds on or off, or play a sample |
| `vibetype doctor` | Check permissions and known conflicts |
| `vibetype config-path` | Where the chord file is |
| `vibetype start` | Start VibeType again (after `quit`) |
| `vibetype quit` | Stop VibeType until you run `vibetype start` or log in again |
| `vibetype update` | Install the newest release (`--check`: only tell me) |
| `vibetype uninstall` | Remove VibeType |

## 11. Troubleshooting

**`vibetype status` says "not running".** Run `vibetype start`. If it does not start,
`vibetype doctor` shows what is missing.

**macOS: chords work in the VibeType window but not in other apps.** Run
`vibetype status`. If it says `state waiting`, macOS no longer lets VibeType read the
keyboard. Since 0.4.2 every release is signed with the same certificate, so macOS keeps
the permission across updates; you may need to re-add VibeType once, when you first
update to 0.4.2 from an older version (or if you installed a build from elsewhere):

1. System Settings → Privacy & Security → **Accessibility**: select `vibetype` and
   remove it with the **–** button.
2. Click **+**, press **⌘⇧G**, enter `~/.local/bin/vibetype` and click **Open**.
3. Do the same under **Input Monitoring**.

VibeType notices within a few seconds. The window's top bar also shows **Needs
access** with a **Fix it** button whenever chords only work inside the window. The button
opens **Check setup**, which shows which permission is missing.

**macOS: no chords fire anywhere, and key sounds only play for shortcuts such as
⌘C.** Typing is not reaching VibeType, for one of two reasons. `vibetype status`
shows a `warning` line with which one, `vibetype doctor` explains it, and the status
light turns amber. **Check setup** shows the same, and its typing test fails.

- **Input Monitoring is off for the VibeType service.** The service started at login
  needs the permission itself. A terminal that has it does not count, so
  `vibetype doctor` checks the service and not your terminal. Remove and re-add
  `vibetype` under **Input Monitoring** as in the steps above. VibeType restarts
  itself as soon as access is granted.
- **Another app has Secure Keyboard Entry on.** While any app has it on, macOS
  hides all typing from keyboard tools (shortcuts still get through). The warning
  names the app. In Terminal and iTerm2 it is in the app menu (**Secure Keyboard
  Entry**). Password managers and password fields turn it on while they have focus.

**`state waiting`.** VibeType has no access to the keyboard yet — see
[section 2](#2-give-vibetype-access-to-the-keyboard). On Linux, remember to log out
and back in after installing.

**Chords come out as separate letters.** Press the keys closer together, or raise
**Chord window** in Settings.

**Chords fire while I type normally.** Raise **Minimum hold** in Settings, and check
the **TYPING RISK** column (or `vibetype check`): change the keys of chords rated
medium or high, for example by adding `;`.

**Linux: a chord types the wrong characters.** On Linux, VibeType types text by
pressing the keys that give each character on *your* keyboard layout, which it reads
from your desktop (GNOME, KDE, or the system keyboard setting). `vibetype status` and
`vibetype doctor` show the layout it found. If it is wrong — for example with a
desktop it cannot read — set it under **Keyboard layout** in Settings (`de`, `fr`,
`fr(bepo)`, `us(intl)`, …) or in your chord file:

```toml
[settings]
keyboard_layout = "de"
```

Accented letters that your layout makes with a dead key (é on a German keyboard)
are typed with the dead key. Characters your layout has no key for at all (emoji,
for example) are left out on Linux; Windows and macOS type any character.

**VibeType stopped working after I practised.** The window switches chords off
while you practise and back on when you leave the page. If the window is closed abruptly,
chords switch back on by themselves within a few seconds.

**A snippet is indented twice.** Your editor indents new lines automatically. Leave
the indentation out of the snippet and let the editor add it.

**Chords fire in a game.** Add the game to *Turn chords off in these apps* in
Settings. (The built-in packs avoid chords made only of typical game keys such as
W, A, S, D.)

**Another keyboard tool is running.** Tools such as Karabiner-Elements, AutoHotkey,
kanata or keyd also intercept keys and can interfere. `vibetype doctor` warns about
them.

**The service log.** Linux: `journalctl --user -u vibetype`; macOS:
`~/Library/Logs/vibetype.log`; Windows: `%LOCALAPPDATA%\VibeType\vibetype.log`.

## 12. Uninstall

```sh
vibetype uninstall
```

This stops VibeType, removes it from login and deletes the program files (and, on
Linux, the udev rule). Your chords and practice progress in `~/.config/vibetype`
are kept; delete that folder too if you want to remove them.

---

*VibeType — built by Harcorp Industries.*
