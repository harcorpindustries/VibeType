# Import and export chords

Move chords between computers, share them, or bring them in from a spreadsheet or a
Plover dictionary.

## Export

**Export** (top right of the Chords page, or **Cmd/Ctrl+Shift+E**) saves your own
chords as a CSV file. Your system's Save dialog asks where, suggesting
`vibetype-chords.csv`. To save them as a chord file (`.toml`) instead, use
**Cmd/Ctrl+E** (on macOS, **File > Export Chord File**). Pack chords are left out.
If your system has no Save dialog (some minimal Linux desktops without a desktop
portal), the file goes in your **Downloads** folder, and an earlier one is never
overwritten: the next is named `vibetype-chords-2.csv`, then `vibetype-chords-3.csv`.

## Import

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

![Chords that run things wait for your yes](../images/import-commands.png)

![The Import panel, used where the system has no Open dialog](../images/import.png)

## File formats

| File | What it holds |
|------|---------------|
| CSV (`.csv`, or tab-separated `.tsv`) | One chord per row: `keys,output`, then optionally `action` and `app`. A first row naming the columns (`keys`, `output`, `action`, `app`, `kind`, `window_ms`) lets them come in any order. Keys with spaces and no `+` are a sequence. Spreadsheets save this format. An export puts an apostrophe in front of text a spreadsheet would treat as a formula (starting with `=`, `+`, `-` or `@`), and an import takes it off again. |
| Chord file (`.toml`) | One you exported, or someone else's: chords, sequences, actions and per-chord timing. Their settings are not imported, and neither are chords that control VibeType itself. |
| Plover dictionary (`.json`) | Steno entries that are one stroke and plain text. They go on the keys Plover's keyboard mode uses (`S-` on A, `T-` on W, `K-` on S, ...). Entries with Plover formatting such as `{^ing}`, several strokes or the number bar are skipped. Steno chords use many keys that are next to each other, so check their typing risk. |

At most 2000 chords come in with one import, from a file of at most 16 MB. From the
command line you can set the limit with `--limit N`, or remove it with `--limit 0`.

## See also

- [Command line](../reference/command-line.md): `vibetype import` and `vibetype export`
- [Privacy and security](../explanation/privacy.md)
