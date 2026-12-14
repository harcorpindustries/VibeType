# Set up keyboard access and check it

VibeType has to see every key you press, so each system asks for permission once.
This page shows what to do on each system, then how to check that chords work.

| System | What to do |
|--------|------------|
| **Linux** | The installer adds a small udev rule and adds you to the `input` group (it asks before using `sudo`). **Log out and back in once** so the group change applies. Being in that group lets *any* program you run read your keyboards and type as a virtual keyboard, not only VibeType. That is how Linux input tools work. Only run programs you trust, and remove yourself from the group (`sudo gpasswd -d $USER input`) if you stop using VibeType. |
| **macOS** | Open **System Settings → Privacy & Security** and enable `vibetype` under both **Accessibility** and **Input Monitoring**. |
| **Windows** | Nothing to do. Note that VibeType cannot type into apps that run as administrator unless it runs as administrator too. |

Until access is granted, VibeType keeps running and waits: `vibetype status`
shows `state waiting` and the reason. It starts working by itself as soon as
access is granted.

## Check setup

To see that everything works, open **Check setup**. You can open it by clicking the
status light at the right of the top bar, from **Check setup** on Home or in Settings, or
by searching the command palette (⌘K / Ctrl+K). It has one row for each thing chords
need, and each row has a tick:

| Row | What it checks |
|-----|----------------|
| VibeType is running | The service is running in the background |
| Keyboard access | The service's own permissions (on macOS, Accessibility and Input Monitoring for the service, not for the window or your terminal) |
| No app is hiding typing | No app has Secure Keyboard Entry on (macOS) |
| Typing reaches VibeType | Type a few letters in the box; the service must see them too |
| A chord fires | Press the chord it shows; the service must type it |

A row that fails says why and, where possible, has a button that opens the right
settings page. Once both live tests pass, the first step on Home is ticked.

![Check setup](../images/setup.png)

`vibetype doctor` checks the same things from the command line. It asks the service
for its own permissions and only checks your terminal when the service is not running:

```text
$ vibetype doctor
VibeType 0.20.2, input backend linux-evdev, simd avx2

[  ok  ] chord file /home/you/.config/vibetype/chords.toml (101 entries)
[  ok  ] service is running and reading the keyboard

Checked by the service:
[  ok  ] /dev/uinput is writable
[  ok  ] keyboards under /dev/input are readable
[  ok  ] user is in the 'input' group
```

## See also

- [Troubleshooting](troubleshoot.md), when a check fails
- [Getting started](../tutorials/getting-started.md)
