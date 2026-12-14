# Threat model

This document lists what could attack VibeType, what VibeType does about each threat, and how that is verified. Threats are grouped by STRIDE (spoofing, tampering, repudiation, information disclosure, denial of service, elevation of privilege) at each trust boundary in the [architecture](architecture.md#4-context-view). The second part checks VibeType against every entry of the [2025 CWE Top 25](https://cwe.mitre.org/top25/archive/2025/2025_cwe_top25.html) (MITRE, December 2025).

It supports the security requirements VT-REQ-SEC-001 to SEC-005 in [requirements.md](requirements.md), and the NIST SSDF practices PW.1 (design to meet security requirements) and RV.1 (find vulnerabilities).

## What is worth protecting

| Asset | Why it matters |
|---|---|
| Keystrokes | They contain passwords, messages and everything else the user types |
| The user's account | Chords can launch programs and run commands as the user |
| The chord file | It decides what runs when a chord fires |
| The installed programs | A replaced binary sees every key |

## Who might attack

| Attacker | Can do | Cannot do |
|---|---|---|
| **A1. Another account on the same computer** | Run programs, connect to sockets and pipes it has access to | Read the user's files or memory |
| **A2. Someone who shares a chord file** (pack, CSV, Plover dictionary) | Put anything in the file | Make the user accept it |
| **A3. A network attacker** | See or change unencrypted traffic | Break TLS |
| **A4. Someone who controls a download** (a compromised mirror or release) | Serve a different archive | Change the published checksum and the build provenance together, as long as GitHub itself is not compromised |
| **A5. A program running as the user** | Anything the user can do | Out of scope: it already has everything VibeType could give it |

## Threats and mitigations

| ID | Boundary | STRIDE | Threat | Mitigation | Verified by |
|---|---|---|---|---|---|
| T-01 | Control channel | S, E | A1 connects to the service and reloads, flushes or quits it, or reads status | The socket is created with umask 077 in a folder only the user can open; the server checks the peer's user ID (`SO_PEERCRED`, `getpeereid`); on Windows the pipe's security descriptor allows only the owner | `test_ipc_peer`, `test_service` (VT-REQ-SEC-001) |
| T-02 | Control channel | S | A1 starts a fake service first so the client talks to it | The client checks the server's user ID too and refuses another user's server | `test_ipc_peer` |
| T-03 | Control channel | D | A1 or a bug sends a huge or endless request | Requests are one line, at most 256 KiB, with a time-out | `test_service` |
| T-04 | Chord file import | E, T | A2's file runs a program or a command when a chord fires | Chords that launch, open, run a command or press keys are held back until the user agrees, or `--allow-commands` is given | `test_import_ui`, `test_interop` (VT-REQ-SEC-002) |
| T-05 | Chord file import | D | A2's file is huge or deeply nested | Imports over 16 MB are refused, as are folders and devices; at most 2000 chords per import; the TOML reader has no inline tables or nested arrays, so input cannot nest deeply | `test_interop`, `test_toml`, `test_import_ui` |
| T-06 | Chord file import | T | A2's CSV opens in a spreadsheet and runs a formula | Exported cells starting with `=`, `+`, `-`, `@`, tab or return get a leading apostrophe | `test_interop` |
| T-07 | Configuration | T | A save is interrupted and leaves a broken chord file, or replaces a symbolic link with a plain file | Saves write a temporary file and rename it into place, so the file is either old or new; a link keeps pointing at its file, which keeps its permissions | `test_save` |
| T-08 | Download | T, S | A3 or A4 serves a changed archive to the installer or to `vibetype update` | HTTPS only (`--proto =https`, TLS 1.2+); the SHA-256 must exist and match, or nothing is installed; from v0.20.0, every release file also has signed SLSA build provenance | `tests/install/test_checksum.*` in `install-test` (VT-REQ-SEC-003) |
| T-09 | Download | T | The release tag from GitHub contains shell characters and runs in the update command | The tag must be exactly `v` and three dot-separated numbers before it is used; the install folder may not contain a quote | `test_update` |
| T-10 | Keystrokes | I | Typed text leaks to disk or the network | The service never opens a network connection; statistics hold only counts of chords and keys, and of words from the built-in list | Code review; `test_stats` (VT-REQ-SEC-004) |
| T-11 | Keystrokes | I | VibeType acts on keys typed into a password field | While macOS Secure Keyboard Entry is on, the system hides keys from VibeType, and `vibetype doctor` and Check setup say so; a chord fires only when all its keys are held together, which normal typing does not do | `test_engine`, `test_setup` |
| T-12 | Installed files | E | A1 replaces a VibeType program | Installed in the user's own folders (`~/.local`, `%LOCALAPPDATA%`), which other accounts cannot write | `install-test` |
| T-13 | Linux input access | E | The `input` group lets the user's other programs read all keyboards | Documented as the cost of evdev access; the installer asks before adding it | `doc:README.md` |
| T-14 | Build | T | A dependency or a CI action is replaced upstream | Third-party sources are pinned by version and SHA-256; CI actions are pinned to full commit hashes; Dependabot proposes updates as reviewed pull requests | `ci:build`, Scorecard |
| T-15 | Anything | R | A user cannot tell what VibeType did | The service log records start-up, reloads, errors (including a failed action and the chord-file command it ran) and the apps where chords turn off; it never records keys or typed text | Code review of every `vt_log` call |
| T-16 | Fonts | T, E | A crafted font file where the desktop's font setting points | Only the system's chosen monospace font and the built-in Inter and Noto fonts are opened, read-only; they are parsed by FreeType and HarfBuzz, both fuzzed continuously by OSS-Fuzz and pinned to their current releases; on Linux the font setting is read from files and gsettings output, never passed to a shell | `test_fonts`, `doc:src/ui/sysfont.c` |

## The 2025 CWE Top 25

The weaknesses in the first column are from MITRE's 2025 list. "Not applicable" means VibeType has no code of that kind.

| Rank | CWE | Applies? | How VibeType prevents it |
|---|---|---|---|
| 1 | CWE-79 Cross-site scripting | Not applicable | No web pages |
| 2 | CWE-89 SQL injection | Not applicable | No database |
| 3 | CWE-352 Cross-site request forgery | Not applicable | No web server |
| 4 | CWE-862 Missing authorization | Yes | Every control-channel connection is checked for the same user (T-01) |
| 5 | CWE-787 Out-of-bounds write | Yes | Size-checked string functions; `-Werror`; AddressSanitizer on every change; CERT C checks (STR31-C, ARR30-C) by clang-tidy |
| 6 | CWE-22 Path traversal | Yes | Chord files name only programs and URLs, never paths VibeType writes to; saves go only to the configuration folder (T-07) |
| 7 | CWE-416 Use after free | Yes | AddressSanitizer on every change; clang-tidy and the Clang static analyzer |
| 8 | CWE-125 Out-of-bounds read | Yes | As CWE-787; the TOML, CSV and Plover parsers are tested with broken input and fuzzed (`fuzz/`, ClusterFuzzLite) |
| 9 | CWE-78 OS command injection | Yes | Shell commands run only from the user's own chords (T-04); the update builds its command only from a checked tag (T-09) |
| 10 | CWE-94 Code injection | Yes | No scripting language is embedded; imported chords cannot run anything without consent (T-04) |
| 11 | CWE-120 Classic buffer overflow | Yes | As CWE-787 |
| 12 | CWE-434 Unrestricted upload of a dangerous file type | Partly | A file dropped on the window is read as data only, and folders, devices and files over 16 MB are refused (T-05) |
| 13 | CWE-476 NULL pointer dereference | Yes | The Clang static analyzer; every allocation is checked |
| 14 | CWE-121 Stack-based buffer overflow | Yes | As CWE-787; stack protector on by default in release compilers |
| 15 | CWE-502 Deserialization of untrusted data | Yes | Imports are parsed into plain data with limits, never into code or object graphs (T-04, T-05) |
| 16 | CWE-122 Heap-based buffer overflow | Yes | As CWE-787 |
| 17 | CWE-863 Incorrect authorization | Yes | As CWE-862 |
| 18 | CWE-20 Improper input validation | Yes | Every value read from a chord file is range-checked (for example `window_ms` from 0 to 60000) |
| 19 | CWE-284 Improper access control | Yes | Owner-only socket, pipe, configuration and install folders (T-01, T-12) |
| 20 | CWE-200 Exposure of sensitive information | Yes | No network; counts only (T-10) |
| 21 | CWE-306 Missing authentication for a critical function | Yes | Peer user check on every control connection (T-01) |
| 22 | CWE-918 Server-side request forgery | Not applicable | No server |
| 23 | CWE-77 Command injection | Yes | As CWE-78 |
| 24 | CWE-639 Authorization bypass through a user-controlled key | Not applicable | No per-object authorization |
| 25 | CWE-770 Allocation without limits | Yes | Limits on request size, import size and chord count (T-03, T-05) |

## Review

Maintainers review this model when a trust boundary changes (a new kind of input, a new network use, a new privilege), at each minor release, and when MITRE publishes a new Top 25.
