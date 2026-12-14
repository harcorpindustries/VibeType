# Settings

Open **Settings** with **Cmd/Ctrl+,** or its tab. Each setting is also a line in
the [chord file](chord-file.md).

![Settings page](../images/settings.png)

- **Service**: whether VibeType is running, which input method it uses, and how
  many chords it has typed. **Reload** the chord file, or
  **Open chord file** in your editor.
- **Chord window**: how close together all the keys of a chord must go down.
  Raise it if chords sometimes come out as separate letters.
- **Minimum hold**: how long the keys must be held together. Raise it if chords
  fire by accident while you type quickly; lower it if you have to hold chords too
  long.
- **Add a space after words**: types a space after single-line text chords.
- **Shift capitalises**: hold Shift while chording to get "The" instead of "the".
- **Backspace undoes a chord**: Backspace right after a chord removes all of it.
- **Pop-up when a chord fires**: shows the keys and what they typed for a moment
  in the bottom-right corner of the screen (on Linux, as a short desktop
  notification). Handy while you learn; off by default. In the chord file:
  `popup = true`.
- **Window transparency** (the **Window** section): how much of what is behind
  the window shows through, blurred, from 0 % (solid) to 100 %; 25 % by default.
  A bright window behind VibeType then glows softly through its glass; on macOS 26
  and later the desktop is seen through the system's own Liquid Glass. It changes
  as you drag the slider. Works on macOS, on Windows 11 when the graphics driver
  allows it, and on KDE Plasma (X11); elsewhere, or when the system's **Reduce
  transparency** setting is on, the window stays solid. In the chord file:
  `transparency = 40` (`see_through = false` keeps it solid).
- **Keyboard layout** (Linux only): the layout used to type chord text. Leave it
  empty to follow your desktop; set it (`de`, `fr`, `us(intl)`, …) if `vibetype
  status` shows the wrong one.
- **Turn chords off in these apps**: list apps (comma-separated process names, such
  as `steam, minecraft`) where chords should switch off while the app is in front.
  Useful for games, where keys are held together all the time. In the chord file:
  `disabled_apps = ["steam", "minecraft"]`.
- **Sound**: mechanical keyboard sounds for every key you press, in every app.
  They are made on the fly (no recordings), so no two presses sound quite the
  same, and long keys (space, enter, shift) sound deeper. Off by default.
  - **Key sounds** switches them on or off; so does **Key sounds** in the tray
    or menu-bar menu, and `vibetype sound on|off`.
  - **Volume**: 0 to 100 %.
  - **Clicky / Tactile / Linear / Thocky** (a row of glass: the selection
    flows towards the one you point at): the kind of switch: blue (a
    sharp click), brown (a soft bump), red (smooth) or deep and muffled.
  - **Sound when a key comes up**: the softer upstroke too.
  - **Test** plays a short burst of typing.

  Text that chords type makes no sound, and holding a key down does not repeat
  it. In the chord file: `sound = true`, `sound_volume = 50`,
  `sound_profile = "tactile"`, `sound_release = true`. On Linux the service plays
  through PulseAudio or PipeWire (or ALSA); if no sound output is available,
  Settings and `vibetype status` say so.

## Chord packs

Switch the built-in packs on or off on the Settings page:

| Pack | Contents |
|------|----------|
| `english-core` | 100 common English words |
| `python` | `print()`, `def`, `class`, `import`, `for … in`, `self.`, … |
| `javascript` | `console.log()`, `function`, `const`, `=>`, `await`, … |
| `c` | `#include <>`, `main`, `printf`, `struct`, `sizeof`, … |

The code packs use `,` as their extra key, so they never clash with the English pack.
