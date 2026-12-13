# Files and services

What the installer sets up, and where VibeType keeps things. For people who package
or look after VibeType on other people's computers.

## What the installer does

The installer:

- puts the `vibetype` command in your user folder (`~/.local/bin` on Linux and
  macOS, `%LOCALAPPDATA%\Programs\VibeType` on Windows) and adds it to your `PATH`;
- starts VibeType in the background and registers it to start whenever you log in
  (a systemd user service on Linux, a LaunchAgent on macOS, a logon task on Windows);
- restarts it automatically if it ever crashes.

The installers check every download against the release's checksums and stop if one
does not match (`VIBETYPE_SKIP_VERIFY=1` skips the check, for mirrors you trust).

## Your chords and progress

```text
~/.config/vibetype/chords.toml        (Windows: %USERPROFILE%\.config\vibetype\chords.toml)
```

There is nothing to configure: VibeType creates it on first start. If you set
`XDG_CONFIG_HOME`, it uses `$XDG_CONFIG_HOME/vibetype` instead, and the
`VIBETYPE_CONFIG_DIR` environment variable overrides the folder completely.
`vibetype config-path` always prints the file in use. Your practice progress is
kept next to it (`practice.tsv`), so backing up or syncing that one folder keeps
everything.

Save the file and VibeType reloads it immediately. If you make a mistake, the
previous chords keep working and `vibetype status` shows the line with the problem.

| File | Holds |
|------|-------|
| `chords.toml` | Your chords and settings |
| `practice.tsv` | Practice progress: lessons, stars, chords to work on |
| `stats.tsv`, `speed.tsv` | Statistics, only when you turn them on |

## Logs

Linux: `journalctl --user -u vibetype`; macOS:
`~/Library/Logs/vibetype.log`; Windows: `%LOCALAPPDATA%\VibeType\vibetype.log`.

## Removing everything

`vibetype uninstall` stops the service, removes it from login and deletes the program
files (and, on Linux, the udev rule). It keeps `~/.config/vibetype`; delete that
folder too to remove your chords and progress.
