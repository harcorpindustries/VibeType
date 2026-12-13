# Getting started

In about 15 minutes you will install VibeType, type your first word with a
chord, pass your first practice lesson and make a chord of your own.

A **chord** is several keys pressed at the same time. Instead of typing
`t`, `h`, `e`, you press `t`, `h` and `;` together, and VibeType types **the**.

You need a computer running Linux, macOS or Windows, and a terminal.

## 1. Install VibeType

On **Linux** or **macOS**, run this in a terminal:

```sh
curl -fsSL https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.sh | sh
```

On **Windows**, run this in PowerShell:

```powershell
irm https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.ps1 | iex
```

Open a **new** terminal and run:

```sh
vibetype status
```

It says VibeType is running. It may also say `state waiting`: VibeType cannot see
the keyboard yet. The next step fixes that.

## 2. Let VibeType see the keyboard

- **Linux:** log out and back in once. The installer added you to the `input` group,
  and that only applies to a new login.
- **macOS:** open **System Settings → Privacy & Security** and switch `vibetype` on
  under both **Accessibility** and **Input Monitoring**.
- **Windows:** nothing to do.

Run `vibetype status` again. The `state waiting` line is gone.

## 3. Open the window and check

Run:

```sh
vibetype ui
```

The window opens on **Home**. Click the light at the right of the top bar to open
**Check setup**, type a few letters in its box, and watch each row get a tick.

![Check setup](../images/setup.png)

If a row stays red, it says why. [Set up keyboard access](../how-to/set-up-keyboard-access.md)
has the details. Close the panel with **Esc**.

## 4. Switch on your first chords

A new install has no chords. On Home, in **Get started**, press **Switch on**. This
switches on the `english-core` pack: 100 of the most common English words, each with
its own chord.

![Home](../images/home.png)

## 5. Type your first chord

Open a text editor, any app where you can type. Put your fingers on `t`, `h` and `;`,
press all three down together, hold them for a moment, and let go.

VibeType types **the**. (To get a space after each word too, switch on **Add a
space after words** in Settings.)

Now type a sentence the usual way. Nothing changes: when you roll over keys while
typing, VibeType sees that they were not held together and leaves them alone.

Made a mistake? **Backspace** straight after a chord removes the whole word.

## 6. Pass your first lesson

Go back to VibeType and open **Practice** (**Cmd+3** on macOS, **Ctrl+3** elsewhere).
The page shows a word, its keys, and where they are on the keyboard. The colours show
which finger presses each key.

![Practice](../images/practice.png)

1. At the top, switch from **Review** to **Lesson**.
2. Press each chord the page asks for. When you miss, it says why: keys too far
   apart, a wrong key, or too slow.
3. After 15 chords you get up to three stars. Two stars pass the lesson and open the
   next one.

![Lesson results](../images/lesson-results.png)

While the window is on Practice, your chords do not type into other apps, so you can
practise without worrying.

## 7. Make a chord of your own

Open **Chords** (**Cmd/Ctrl+2**). In the form at the top:

1. Press the round **record** button left of the keys field.
2. Press `c`, `l` and `;` together, and let go. The keys fill in.
3. In **output**, type `Can I call you back later?`
4. Press **Add**.

![Adding a chord](../images/add-chord.png)

Press `c+l+;` in your text editor: the sentence appears.

## What next

- [Practice](../reference/practice.md) a lesson a day. Review brings back the chords
  you miss more often.
- Take a [speed test](../reference/speed-test.md) to see how much faster you type.
- Switch on the code packs in [Settings](../reference/settings.md#chord-packs), or
  [add a chord](../how-to/add-a-chord.md) that opens an app or a link.
- Read [how chords work](../explanation/how-chords-work.md) to choose keys that never
  fire by accident.
