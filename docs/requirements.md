# Requirements

These are VibeType's requirements, written as ISO/IEC/IEEE 29148:2018 describes. Each one is singular, verifiable and traceable.
Every requirement has an ID that never changes or gets reused, a "shall" statement, a verification method, and the tests or CI jobs that verify it.

`tools/check_trace.py` runs in CI. It fails when:

- a requirement has no verification;
- a named test does not exist in CTest;
- a named CI job does not exist;
- an ID appears twice.

**Verification methods** (29148, clause 6.5): **T** test, **A** analysis, **I** inspection, **D** demonstration.

## The "Verified by" column

- `test_name`: a CTest test.
- `ci:job`: a job in one of the workflows in `.github/workflows/`.
- `doc:path`: a document that is inspected.
- `gap:step N`: verification that is missing today and is scheduled in that delivery step. The checker lists these, so a gap is visible, never hidden.

## Input and chord engine

| ID | Requirement | Method | Verified by |
|---|---|---|---|
| VT-REQ-ENG-001 | When all keys of a chord go down within the chord window (`window_ms`) and stay down together for at least `min_overlap_ms`, VibeType shall suppress those keys and produce the chord's output. | T | test_engine, test_simd, ci:build |
| VT-REQ-ENG-002 | When keys pressed together do not form a chord, VibeType shall replay them unchanged and in their original order. | T | test_engine, test_linux_e2e, test_win32_e2e |
| VT-REQ-ENG-003 | VibeType shall hold back a key only while it could still be part of a chord. | T | test_engine |
| VT-REQ-ENG-004 | VibeType shall support sequences: keys tapped one after another that produce an output. | T | test_engine, test_dict |
| VT-REQ-ENG-005 | VibeType shall identify keys by physical position, so chords work with any keyboard layout. | T | test_keys, test_xkb, test_win32_e2e |
| VT-REQ-ENG-006 | When Backspace is pressed straight after a chord and `undo` is on, VibeType shall remove the whole chord output. | T | test_engine |
| VT-REQ-ENG-007 | While Shift is held during a chord and `auto_capitalize` is on, VibeType shall capitalise the output. | T | test_engine, test_expand |
| VT-REQ-ENG-008 | The chord lookup shall use AVX2, SSE4.1 or NEON when the CPU supports them, and give the same result as the scalar code. | T | test_simd |
| VT-REQ-ENG-009 | VibeType shall add no more than 1 ms of latency at the 99th percentile to a key that is not part of a chord. | A | bench_engine, ci:build |

## Output and actions

| ID | Requirement | Method | Verified by |
|---|---|---|---|
| VT-REQ-ACT-001 | A chord's text output shall support the placeholders `${date}`, `${time}`, `${clipboard}`, `${selection}`, `${env:NAME}` and `${counter}`, and the cursor stops `$1` to `$9` and `$0`. | T | test_expand |
| VT-REQ-ACT-002 | A chord shall be able to launch an app, open a file or URL, run a shell command, send a media key, or press a key combination. | T | test_actions, test_dict |
| VT-REQ-ACT-003 | A chord with an `app` setting shall fire only while that app is in front. | T | test_engine, test_linux_focus, test_macos_focus |
| VT-REQ-ACT-004 | No chord shall fire while an app listed in `disabled_apps` is in front. | T | test_packs |

## Chord file and configuration

| ID | Requirement | Method | Verified by |
|---|---|---|---|
| VT-REQ-CFG-001 | VibeType shall read its chords from `~/.config/vibetype/chords.toml` (Windows: `%USERPROFILE%\.config\vibetype`). | T | test_config_dir |
| VT-REQ-CFG-002 | When the chord file changes, the service shall reload it. If the new file has an error, the previous chords shall keep working, and `vibetype status` shall report the line of the error. | T | test_service, test_dict, test_toml |
| VT-REQ-CFG-003 | When VibeType saves a chord file that is a symbolic link, it shall keep the link and replace the file the link points to, with its permissions. | T | test_interop |
| VT-REQ-CFG-004 | Built-in chord packs shall only contain chords that the typing-risk check rates safe. | T | test_packs, test_conflict |

## Import and export

| ID | Requirement | Method | Verified by |
|---|---|---|---|
| VT-REQ-IO-001 | VibeType shall import chords from CSV, its own chord file format, and Plover JSON dictionaries, and export them as CSV and as a chord file. | T | test_interop, test_import_ui |
| VT-REQ-IO-002 | An import shall never replace a chord the user already has. | T | test_interop |
| VT-REQ-IO-003 | An import shall leave out chords that launch, open, run commands or press keys until the user accepts them (in the window, or with `--allow-commands`). | T | test_interop, test_import_ui |
| VT-REQ-IO-004 | An import shall read only regular files of up to 16 MB. | T | test_interop, test_import_ui |
| VT-REQ-IO-005 | A CSV export shall prefix cells that begin with `=`, `+`, `-` or `@` with an apostrophe, and an import shall remove it again. | T | test_interop |
| VT-REQ-IO-006 | After a chord is removed or a file imported, the window shall offer Undo for 10 s. | T | test_import_ui |

## Security and privacy

| ID | Requirement | Method | Verified by |
|---|---|---|---|
| VT-REQ-SEC-001 | The control channel shall accept connections only from processes of the same user. | T | test_service, test_ipc_peer |
| VT-REQ-SEC-002 | The service shall never contact the network. Only `vibetype update` and the installers download, and only from GitHub releases. | I | doc:docs/architecture.md, test_update |
| VT-REQ-SEC-003 | The installers and `vibetype update` shall stop if a download's SHA-256 checksum is missing or does not match, unless `VIBETYPE_SKIP_VERIFY=1` is set. | T | ci:install-test, doc:tests/install/test_checksum.sh, doc:tests/install/test_checksum.ps1 |
| VT-REQ-SEC-004 | Statistics shall be off by default. When they are on, VibeType shall store only counts: of chords, of keys, and of words from its built-in list of common words. It shall never store any other text typed. | T | test_stats, test_dict |
| VT-REQ-SEC-005 | VibeType shall always be on: requests to pause, resume or toggle chords shall be refused with an explanation. | T | test_service |

## Window

| ID | Requirement | Method | Verified by |
|---|---|---|---|
| VT-REQ-UI-001 | The window shall show the typing risk of a chord before it is saved. | T | test_conflict, test_conflict_gpu |
| VT-REQ-UI-002 | Practice shall explain each miss as a wrong key, keys too far apart (with the time in ms), or too slow. | T | test_practice_mistakes |
| VT-REQ-UI-003 | Practice shall offer lessons with stars, review and drills of the chords that were missed. | T | test_lessons, test_practice_mistakes |
| VT-REQ-UI-004 | The speed test shall offer words, time, quote, zen and custom modes, and report words per minute and accuracy. | T | test_typing, test_speed |
| VT-REQ-UI-005 | While the window is practising, chords shall be off, and they shall come back by themselves when practice stops. | T | test_service, test_setup |
| VT-REQ-UI-006 | The window shall take every colour, type style (size, weight, letter spacing), corner radius, control size and motion duration from Harc Design tokens. | T | doc:DESIGN.md, ci:tokens, test_fonts |
| VT-REQ-UI-007 | Switches shall have no border, and glass surfaces shall have Harc Design's rim with no border around it. | I | doc:DESIGN.md, doc:src/ui/gpu.c, doc:src/ui/ui.c |
| VT-REQ-UI-008 | The window shall meet WCAG 2.2 level AA as WCAG2ICT applies it, and EN 301 549 clause 11. | T | test_a11y, ci:tokens, doc:docs/accessibility.md |
| VT-REQ-UI-009 | Every control in the window shall be reachable and usable with the keyboard alone, and the keyboard shall never be trapped. | T | test_a11y, test_ui_render |
| VT-REQ-UI-010 | Every control in the window shall have a name, role, value and state that screen readers can read, through the system's accessibility service. | T | test_a11y |
| VT-REQ-UI-011 | The window shall follow the system's reduced-motion setting. | T | test_ui_anim, doc:src/ui/main.c |
| VT-REQ-UI-012 | The window shall draw text in Inter, built in (Harc Design's `font.family.sans`), and monospace text in the system's monospace font (`ui-monospace`), shaped with OpenType rules, and use the built-in Noto fonts for characters they lack or when the monospace font cannot be found. | T | test_fonts |
| VT-REQ-UI-013 | Icons shall be Harc Design's Material Symbols Rounded (weight 400, grade 0, optical size 24), outlined when inactive and filled when active, built from a pinned and checksummed source. | T | test_fonts, ci:tokens |
| VT-REQ-UI-015 | The window shall offer its commands where each system puts them: the macOS menu bar (app, File, Edit, View, Window and Help menus), and a menu in the top bar on Windows and Linux, with each system's shortcuts (Cmd on macOS, Ctrl elsewhere; Ctrl+Alt is left for AltGr typing). | T | test_commands, doc:src/ui/menu_macos.m |
| VT-REQ-UI-016 | Text fields shall support select all, cut, copy and paste with the system clipboard. | T | test_commands |
| VT-REQ-UI-017 | Import and Export shall use the system's own Open and Save dialogs (the desktop portal on Linux), and fall back to the window's own panel where there is none. | T | test_commands, doc:src/ui/dialog_linux.c |
| VT-REQ-UI-014 | The window shall show its pages as Harc Design text tabs in a top bar, the chosen page's tab in the label colour over a 3 px tint underline, and open at 1280 × 840 px. | T | test_ui_render |

## Installation and operation

| ID | Requirement | Method | Verified by |
|---|---|---|---|
| VT-REQ-OPS-001 | One command shall install VibeType and register it to start at login on Linux, macOS and Windows. | T | ci:install-test |
| VT-REQ-OPS-002 | If the service stops, the system's service manager shall restart it. | D | ci:install-test |
| VT-REQ-OPS-003 | `vibetype uninstall` shall remove VibeType and its startup entry, and keep the user's chords. | T | ci:install-test |
| VT-REQ-OPS-004 | `vibetype doctor` shall report missing permissions and setup problems in plain words. | T | test_setup, test_service |
| VT-REQ-OPS-005 | `vibetype update` shall install the newest release. | T | test_update |
