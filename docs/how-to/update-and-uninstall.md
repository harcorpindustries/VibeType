# Update or uninstall VibeType

Your chords and progress are kept either way.

## Update

```sh
vibetype update
```

This installs the newest release in place and keeps your chords. To only find out
whether there is a newer release, run `vibetype update --check`. VibeType never
checks for updates on its own.

## Uninstall

```sh
vibetype uninstall
```

This stops VibeType, removes it from login and deletes the program files (and, on
Linux, the udev rule). Your chords and practice progress in `~/.config/vibetype`
are kept; delete that folder too if you want to remove them.

## See also

- [Files and services](../reference/files-and-services.md): everything the installer sets up
