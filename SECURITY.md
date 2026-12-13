# Security policy

VibeType reads every key you press, so its security matters. This page explains how to report a problem, what we do with a report, and how VibeType is built to be safe.

## Reporting a vulnerability

**Please do not open a public issue.** Report it privately through GitHub:

1. Go to the repository's **Security** tab.
2. Choose **Report a vulnerability**.
3. Describe the problem, the version (`vibetype --version`), your system, and the steps to reproduce it.

We reply within 3 working days. We aim to release a fix for a critical or high-severity problem within 30 days, and we keep you informed while we do. We credit reporters in the release notes, unless you ask us not to.

## Supported versions

Only the latest release gets security fixes. `vibetype update` installs it.

| Version | Supported |
|---|---|
| Latest 0.x release | Yes |
| Older releases | No. Please update |

## What counts as a vulnerability

These are examples, not a complete list:

- Another account on the same computer can read, control or impersonate VibeType.
- A chord file, CSV or Plover dictionary from someone else can run a program or a command without the user's consent.
- VibeType sends keys, or runs actions, that the user did not ask for.
- Keystrokes or typed text leave the computer, or are written to disk (other than the counts described below).
- An installer or `vibetype update` installs something that is not the published release.

## How VibeType is built to be safe

- **Nothing leaves your computer.** The service never contacts the network. Only `vibetype update` and the installers download, and only from GitHub releases.
- **Statistics store counts, never text.** They are off by default. When they are on, VibeType counts chords, keys and how often you type words from its built-in list of common words (for chord suggestions). Nothing else you type is kept.
- **A private control channel.** The socket or pipe only accepts your own user, and both ends check the user of the other.
- **Imports cannot run things.** Chords that launch, open, run commands or press keys wait for your yes.
- **Checked downloads.** Installs and updates stop if the SHA-256 checksum is missing or does not match.
- **Verifiable releases.** From v0.20.0, every release file has signed build provenance (`gh attestation verify <file> --repo harcorpindustries/VibeType`) and the release lists every third-party component in a CycloneDX SBOM.
- **A checked build.** All warnings are errors. CI runs SEI CERT C static analysis, AddressSanitizer and UndefinedBehaviorSanitizer on every change, and every GitHub Action is pinned to a commit.

The [threat model](docs/threat-model.md) lists the threats VibeType defends against and checks it against the 2025 CWE Top 25.

Our secure development practices follow NIST SP 800-218 (SSDF) version 1.1. The [standards registry](docs/standards.md) lists the rest, and what is still planned.
