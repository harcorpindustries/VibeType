# How chords work

This page explains why VibeType behaves as it does: how it tells a chord from
ordinary typing, why some keys make better chords than others, and why it is always
on. To do something with chords, see the [how-to guides](../guide.md#how-to-guides).

## A chord is about time, not keys

You use the same keys to type and to chord. So VibeType does not ask *which* keys
you pressed, but *when*. Two times decide:

- **Chord window** (`window_ms`, 50 ms unless you change it). All the keys of a chord
  must go down within this time of each other.
- **Minimum hold** (`min_overlap_ms`, 30 ms). All the keys must then be down
  together for at least this long.

When you type a word quickly, you roll over the keys: each key comes up soon after
the next goes down, and the keys are almost never all down at once. A chord is the
opposite: the keys go down together and stay down together. When the pattern is a
roll, VibeType passes the keys through, in their order, as if it were not there.

While it waits to see which it is, VibeType holds back keys that could start a
chord, at most for the chord window. That short wait is the only delay it adds to
normal typing. Keys pressed with Ctrl, Alt or Cmd held down are shortcuts, and pass
straight through.

A chord can have its own `window_ms`, for a chord that is harder to press together.
A **sequence** works differently: its keys are pressed one after another, and it
fires when the last one comes.

## Why some chords fire by accident

Typing fast, you sometimes press the next key before you have let go of the one
before. If a common word has a chord's keys side by side, such as `t`, `h` and `e`
in *the*, a fast roll over that word can look like the chord.

So VibeType checks every chord against a list of common words. This runs on the
graphics card, because it compares every chord with thousands of words at once. The
result is the **typing risk** you see on the Chords page and from `vibetype check`.

This is why the built-in packs add `;` or `,` to most chords. Almost no word has
those next to letters, so a roll can never make the chord. Your own chords can do
the same.

## Keys, not letters

Chords follow the **position** of each key on the keyboard, as on a US keyboard, not
the letter printed on it. A chord stays under the same fingers whatever layout you
use, and a chord file works on any computer.

The **text** a chord types is different. VibeType types it in your own layout, so a
German keyboard gets the right umlauts. On Linux this means VibeType has to know your
layout; see [Troubleshoot](../how-to/troubleshoot.md#linux-a-chord-types-the-wrong-characters).

## The service and the window

VibeType is two programs. The **service** starts when you log in. It reads the
keyboard, finds chords and types their text. It is small and has no window, so
nothing it does can be slowed down by drawing.

The **window** (`vibetype ui`) is where you add chords, practise and see statistics.
It talks to the service, and it can open and close without affecting your chords.
`vibetype status` and the light in the window's top bar show whether the service is
running.

## Always on

There is no pause button, on purpose. A keyboard tool you have to remember to switch
on and off gets in the way more than it helps. VibeType stays out of the way in
other ways instead:

- typing that is not a chord passes through unchanged;
- **Backspace** right after a chord removes all of it;
- chords switch off in the apps you list (games, say);
- chords switch off while you practise in the window, so practice never types into
  other apps.

## How practice chooses what comes next

Practice uses **spaced repetition**. Each chord sits in a box. A correct answer moves
it up a box, a miss sends it back to the start. Chords in low boxes come back
often; chords you know well come back rarely. Once every chord in play is familiar
(two correct in a row), five more come in.

A chord you miss stays on your **To work on** list until you have answered it
cleanly a few times. A drill is just those chords, three times each.

The **finger guide** gives each key of a chord to a finger. In normal typing one
finger covers several keys, but a chord holds its keys at the same time, so the
guide moves a key to a free finger next to it where two keys would need the same
one.
