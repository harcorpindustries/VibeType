# Add a chord

A chord can type a word or a snippet, or run an action: open an app, a link or a
file, run a command, press a shortcut or control media playback.

Open the **Chords** page (**Cmd/Ctrl+2**). To add a chord, fill in the form at the top and press **Add**. The easiest way to enter
the keys is to **record** them:

1. Press the round button left of the keys field.
2. Press your chord the way you will use it; the keys fill in, and a small keyboard
   lights them up.
3. Let go: the chord is recorded.

For a sequence, press the keys one after another and then **Enter**. **Esc** cancels. As
soon as there are keys in the field, the form shows their **typing risk**, so you can try
other keys before you add the chord.

![Adding a chord](../images/add-chord.png)

| Field | What to enter |
|-------|---------------|
| keys | The keys joined by `+`, for example `c+l+;`. Turn on **sequence** to enter keys pressed one after another instead, separated by spaces (`; g c`). |
| output | The text to type. For other actions: the app, URL or command. |
| action button | Click to cycle: **text**, **launch** (open an app), **open** (URL, file or folder), **shell** (run a command), **media** (`playpause`, `next`, `prev`, `volumeup`, `volumedown`, `mute`), **keys** (a shortcut such as `ctrl+shift+t`). |
| any app | Leave empty for everywhere, or enter an app name (for example `code` or `firefox`) to make the chord work only in that app. |

Remove one of your chords with **×**. Pack chords cannot be removed one by one;
switch the pack off in Settings instead, or add your own chord with the same keys
(yours always wins).

Removed one by mistake? A bar at the bottom of the window says what changed. Press
**Undo** (or **⌘Z** on macOS, **Ctrl+Z** elsewhere) within 10 seconds to put it back.
The same bar appears after an import.

![Undo after removing a chord](../images/undo.png)

## Pick keys that do not fire by accident

The **TYPING RISK** column of the Chords page tells you how likely a chord is to fire by accident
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

Why this happens is in [How chords work](../explanation/how-chords-work.md).

## See also

- [The chord file](../reference/chord-file.md), to write chords by hand
- [Import and export chords](import-and-export.md)
