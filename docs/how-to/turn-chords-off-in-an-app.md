# Turn chords off in one app

VibeType is always on, everywhere. In a game, keys are held together all the time,
so chords can get in the way. You can switch them off in chosen apps only.

1. Open **Settings** (**Cmd/Ctrl+,**).
2. Under **Turn chords off in these apps**, list the apps by their process name,
   separated by commas, for example `steam, minecraft`.

Chords switch off while one of those apps is in front, and come back when you leave
it. In the chord file the same setting is:

```toml
[settings]
disabled_apps = ["steam", "minecraft"]
```

The built-in packs already avoid chords made only of typical game keys such as W,
A, S and D.

To make a chord work **only** in one app instead, give it an app when you add it
(the **any app** field), or `app = "code"` in the chord file.

## See also

- [Settings](../reference/settings.md)
- [The chord file](../reference/chord-file.md)
