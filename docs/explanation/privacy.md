# Privacy and security

VibeType sees every key you press, passwords included. This page explains what it
does with them, what it keeps, and how it guards the things that could be misused.
The full analysis, threat by threat, is in the [threat model](../threat-model.md).

## What VibeType keeps

**Nothing about what you type, unless you turn statistics on.** The service looks at
each key only long enough to tell whether it starts a chord, then lets it go.

With [statistics](../reference/statistics.md) on, only **counts** are stored: how often
each key and each chord was pressed, daily totals, and how often you typed each word
from VibeType's built-in list of about 600 common words (such as *people* or
*function*). The word being typed is followed in a small buffer that is cleared at
every space or punctuation mark. A word that is not on the list is dropped without a
trace, and nothing typed in the VibeType window counts. VibeType never records what
you type or in which order.

The numbers live in `~/.config/vibetype/stats.tsv` and `speed.tsv`. **Delete
statistics** on the Stats page removes them, and **Turn off** stops counting.

## What leaves your computer

Nothing, unless you ask. VibeType makes a network connection only when you run
`vibetype update`, to fetch a release from GitHub over HTTPS. It never checks for
updates on its own. **Help**, **Website** and **Third-party notices** open pages in
your browser when you choose them.

## Chords that run things

A chord can start a program, open a link, run a command or press shortcuts. That
makes a chord file as powerful as a script. So:

- an [import](../how-to/import-and-export.md) never adds such chords straight away. It
  shows what each one runs, and adds them only when you say yes (`--allow-commands`
  on the command line);
- importing someone else's chord file never brings in its settings, or chords that
  control VibeType itself;
- the chord file is saved so that a link planted in its place cannot redirect the
  write to another file.

## Talking to the service

The window and the `vibetype` command talk to the service through a socket (a named
pipe on Windows) that only your account can open. The service also checks who is
connecting, so another account on the same computer cannot control it.

## Installing

The installers check each download against the checksum published with the release,
and stop if it does not match. Every release also carries build provenance, so you
can check that it was built from this repository.
