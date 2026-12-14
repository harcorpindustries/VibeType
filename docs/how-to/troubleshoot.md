# Troubleshoot

Start with `vibetype status` and `vibetype doctor`: they say what is wrong in most
cases. Then find your problem below.

## `vibetype status` says "not running"

Run `vibetype start`. If it does not start,
`vibetype doctor` shows what is missing.

## The window does not open

Chords keep working without the window: it is a separate program.

- **Windows, VibeType 0.20.0 or 0.20.1:** these versions needed a file from
  Microsoft's Visual C++ runtime that not every PC has (`VCRUNTIME140_1.dll`),
  so the window could not start. Run `vibetype update`.
- **Windows, VibeType 0.20.2:** the window closed as soon as it opened. Run
  `vibetype update`.
- **macOS, VibeType 0.20.0:** the window opened hidden behind other apps. Quit
  the hidden copies with `pkill -x vibetype-ui`, then run `vibetype update`.

## macOS: Chords work in the VibeType window but not in other apps

Run
`vibetype status`. If it says `state waiting`, macOS no longer lets VibeType read the
keyboard. Since 0.4.2 every release is signed with the same certificate, so macOS keeps
the permission across updates; you may need to re-add VibeType once, when you first
update to 0.4.2 from an older version (or if you installed a build from elsewhere):

1. System Settings → Privacy & Security → **Accessibility**: select `vibetype` and
   remove it with the **–** button.
2. Click **+**, press **⌘⇧G**, enter `~/.local/bin/vibetype` and click **Open**.
3. Do the same under **Input Monitoring**.

VibeType notices within a few seconds. The window's top bar also shows **Needs
access** with a **Fix it** button whenever chords only work inside the window. The button
opens **Check setup**, which shows which permission is missing.

## macOS: No chords fire anywhere, and key sounds only play for shortcuts such as ⌘C

Typing is not reaching VibeType, for one of two reasons. `vibetype status`
shows a `warning` line with which one, `vibetype doctor` explains it, and the status
light turns amber. **Check setup** shows the same, and its typing test fails.

- **Input Monitoring is off for the VibeType service.** The service started at login
  needs the permission itself. A terminal that has it does not count, so
  `vibetype doctor` checks the service and not your terminal. Remove and re-add
  `vibetype` under **Input Monitoring** as in the steps above. VibeType restarts
  itself as soon as access is granted.
- **Another app has Secure Keyboard Entry on.** While any app has it on, macOS
  hides all typing from keyboard tools (shortcuts still get through). The warning
  names the app. In Terminal and iTerm2 it is in the app menu (**Secure Keyboard
  Entry**). Password managers and password fields turn it on while they have focus.

## `state waiting`

VibeType has no access to the keyboard yet. See
[Set up keyboard access](set-up-keyboard-access.md). On Linux, remember to log out
and back in after installing.

## Chords come out as separate letters

Press the keys closer together, or raise
**Chord window** in Settings.

## Chords fire while I type normally

Raise **Minimum hold** in Settings, and check
the **TYPING RISK** column (or `vibetype check`): change the keys of chords rated
medium or high, for example by adding `;`.

## Linux: A chord types the wrong characters

On Linux, VibeType types text by
pressing the keys that give each character on *your* keyboard layout, which it reads
from your desktop (GNOME, KDE, or the system keyboard setting). `vibetype status` and
`vibetype doctor` show the layout it found. If it is wrong (for example with a
desktop it cannot read), set it under **Keyboard layout** in Settings (`de`, `fr`,
`fr(bepo)`, `us(intl)`, …) or in your chord file:

```toml
[settings]
keyboard_layout = "de"
```

Accented letters that your layout makes with a dead key (é on a German keyboard)
are typed with the dead key. Characters your layout has no key for at all (emoji,
for example) are left out on Linux; Windows and macOS type any character.

## VibeType stopped working after I practised

The window switches chords off
while you practise and back on when you leave the page. If the window is closed abruptly,
chords switch back on by themselves within a few seconds.

## A snippet is indented twice

Your editor indents new lines automatically. Leave
the indentation out of the snippet and let the editor add it.

## Chords fire in a game

Add the game to *Turn chords off in these apps* in
Settings. (The built-in packs avoid chords made only of typical game keys such as
W, A, S, D.)

## Another keyboard tool is running

Tools such as Karabiner-Elements, AutoHotkey,
kanata or keyd also intercept keys and can interfere. `vibetype doctor` warns about
them.

## The service log

Linux: `journalctl --user -u vibetype`; macOS:
`~/Library/Logs/vibetype.log`; Windows: `%LOCALAPPDATA%\VibeType\vibetype.log`.
