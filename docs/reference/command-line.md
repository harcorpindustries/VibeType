# Command line

Every command is `vibetype` followed by one of these. `vibetype help` lists them too.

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
