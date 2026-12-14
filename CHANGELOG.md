# Changelog

All notable changes to VibeType are recorded here.

The format follows [Keep a Changelog 1.1.0](https://keepachangelog.com/en/1.1.0/). Versions follow
[Semantic Versioning 2.0.0](https://semver.org/spec/v2.0.0.html), and dates are in ISO 8601 form (YYYY-MM-DD).
Each release also has fuller notes in [`release-notes/`](release-notes/).

## [Unreleased]

## [0.21.0] - 2026-12-14

### Changed

- The window is sized for a desktop. Every element is drawn at a zoom that follows the window's size: the default window shows 13.6 px text and 35 px controls in place of Harc Design's touch sizes (17 px and 44 px), smaller windows draw a little smaller and large ones a little larger. The window can now be made smaller (735 × 480).
- Rim glass is back: every lens, dialog and menu has a soft inner edge light, lit from the top left, and lenses on the page bend the background round their edges. Text fields sharpen their rim while you type, as in Harc Design. Switches still have no border.
- Home, Chords, Practice, Stats and Settings no longer put each section in a card: sections sit on the page under their headings, lined up with the page's edge.

## [0.20.3] - 2026-12-14

### Fixed

- On Windows the window stays open. In 0.20.2 it closed at once: the screen-reader support was attached after the window was shown, which Windows' accessibility layer does not allow. CI now starts the window on Windows and checks that it keeps running.

## [0.20.2] - 2026-12-14

### Fixed

- On Windows the window starts again on PCs without the Visual C++ 2019 or later runtime. In 0.20.0 and 0.20.1 it needed `VCRUNTIME140_1.dll`, which only that runtime installs, so it could not start. CI now checks that every Windows program needs only Windows' own DLLs and the older `VCRUNTIME140.dll`, which most PCs already have.

## [0.20.1] - 2026-12-14

### Changed

- Text is set in Inter on every system, built into VibeType, in place of the system's interface font. Inter is one variable font, so every Harc weight is exact, and its optical size follows the text size. Monospace text keeps the system's monospace font.

### Fixed

- On macOS the window opens in front again, with its Dock icon and menu bar. In 0.20.0 it opened hidden behind other apps, and opening it again started another hidden copy.

## [0.20.0] - 2026-12-14

### Added

- A new user guide in four parts: a **Getting started** tutorial, how-to guides, reference pages and explanation (how chords work, privacy and security). `docs/guide.md` is its index, and lists where each section of the old guide went.
- Every screenshot retaken for the new design, a new README animation, and a demo video (`docs/images/demo.mp4`).
- The token check also simulates protanopia, deuteranopia and tritanopia (Machado et al., 2009): the finger colours must stay apart and the key heatmap must get steadily lighter.
- CI checks the documents on every pull request: markdownlint, Vale (house style: units, dates, British spelling, the product name) and lychee (every link and heading anchor inside the repository). Links to other sites are checked weekly.
- A standards registry (`docs/standards.md`) listing every standard VibeType follows, with its edition and status.
- `CONTRIBUTING.md`, `DESIGN.md`, `SECURITY.md` and this changelog.
- An architecture description, a requirements list, a test plan and a V&V plan in `docs/`.
- A pull request checklist, plus CI checks for pull request titles and for requirement traceability.
- Every release file now comes with signed build provenance (SLSA Build Level 2); check one with `gh attestation verify <file> --repo harcorpindustries/VibeType`.
- Each release includes a software bill of materials, `vibetype-<version>.cdx.json` (CycloneDX 1.6).
- A threat model that checks VibeType against all of the 2025 CWE Top 25 (`docs/threat-model.md`).
- CI runs SEI CERT C static analysis, measures test coverage (at least 85% of the engine's lines), runs OpenSSF Scorecard, and keeps GitHub Actions pinned and up to date.
- The chord-file, CSV and Plover parsers and the key syntax are fuzzed with libFuzzer (ClusterFuzzLite, `fuzz/`): 5 minutes on every change to them, an hour every day.
- New tests: the control channel refuses other users, the installers refuse unchecked downloads, saving keeps a symbolic link, and the engine adds under 1 ms per key.
- Screen readers can use the window: every control has a name, role, value and state, given to UI Automation (Windows), NSAccessibility (macOS) and AT-SPI (Linux) through AccessKit. Not on Linux arm64, which AccessKit has no library for.
- The whole window works from the keyboard: Tab and Shift+Tab move between controls with a visible ring, Enter and Space press, the arrow keys and Home and End move sliders. On Practice and the speed test, Shift+Tab reaches the controls and Esc goes back to typing.
- Menus and shortcuts where each system keeps them: a full macOS menu bar (VibeType, File, Edit, View, Window, Help), and a menu at the right of the top bar on Windows and Linux (F10). Cmd/Ctrl+1 to 6 open the pages, Cmd/Ctrl+, Settings, Cmd/Ctrl+O imports, Cmd/Ctrl+E and Cmd/Ctrl+Shift+E export, F1 opens help, and Keyboard shortcuts lists them all. About VibeType shows the version.
- Import and Export use your system's own Open and Save dialogs (the desktop portal on Linux), so you choose where an export goes.
- Text fields: select all, cut, copy and paste.
- An accessibility conformance report against WCAG 2.2 AA and EN 301 549 (`docs/accessibility.md`), checked by the new `test_a11y`.

### Changed

- The window uses Harc Design's colours: a near-black page, two surface levels, white as the one accent, and Harc's status colours. Controls use Harc's corner radii (10 px, cards 12 px).
- Finger colours come from the Okabe–Ito palette, which stays distinct with colour-vision deficiencies; keys in a finger colour have black labels (at least 6:1).
- Glass is Harc Design's lens: the blurred background under a 60% dark tint and a light fill, with Harc's two-layer shadow. The bent edges, the edge highlight and the rim are gone.
- The page is one flat colour. A see-through window shows the blurred desktop under Harc's page tint.
- Every animation follows Harc's spring curve and lasts 280 ms (120 ms for presses).
- Text fields show Harc's focus ring: 3 px, 2 px outside the field.
- The window follows the system's reduced-motion setting on Linux too (GNOME and KDE), and checks it again whenever it comes to the front.
- Text uses the system's own interface font: San Francisco and SF Mono on macOS, Segoe UI Variable and Cascadia Mono on Windows, and the desktop's chosen fonts on Linux. HarfBuzz shapes the text (kerning, ligatures, accents, every script) and FreeType draws it. The built-in Noto fonts fill in any missing characters, and are used when the system's fonts cannot be found.
- Glyphs are drawn as they are needed, so text in any language shows up instead of question marks.
- Controls follow Harc Design: the white filled button (one per screen) and lens buttons, both shrinking to 96% when pressed; the 51 × 31 px switch with no border; the 6 px slider with a 28 px thumb; the segmented control's sliding thumb; text fields with a lens fill instead of an outline.
- Icons are Harc Design's Material Symbols Rounded: outlined, and filled for the page you are on.
- Borders, divider lines and the cyan-to-violet gradient are gone; progress, streaks and bests use the white tint.
- Pages are text tabs in a top bar, as in Harc Design, in place of the icon sidebar. The chosen page is underlined, and the underline springs to the page you pick. Search, the status light (with a word, not only a colour) and **Fix it** sit at the right of the bar.
- Text follows Harc Design's type scale: 17 px body text, 13 px footnotes, 20 and 28 px titles, semibold button labels, and Harc's letter spacing.
- The window opens at 1280 × 840 px.
- Panels, the palette and the Undo bar are Harc overlays: one lens, with the overlay tint and shadow.
- Every colour in the window now comes from the design tokens, and CI rejects any colour typed in as numbers.
- Design tokens live in `design/tokens.json` (W3C Design Tokens Format 2025.10); CI checks their contrast and keeps colours in the window's code coming from them.
- Numbers in the window have a space before their unit, as SI writes them: `96 %`, `30 s`.

### Fixed

- The chord pop-up could write past its buffer if an action name were very long.
- A damaged practice progress file could make the window read before the start of its chord list.
- Practice and statistics files are read with checked number parsing, so a damaged line is skipped instead of read as 0.
- Statistics saves now report a failed write instead of keeping a partial file.
- `vibetype start` and `vibetype uninstall` refuse an install folder whose name contains a quote, as `vibetype update` already did.

## [0.19.1] - 2026-12-05

### Fixed

- Dropping a very large file, a folder or a device on the window no longer freezes it. Imports read regular files of up to 16 MB.
- A chord file that is a link (into a dotfiles folder, say) stays a link when VibeType saves it, and keeps its permissions.
- CSV exports open safely in spreadsheets: text starting with `=`, `+`, `-` or `@` gets an apostrophe in front, so it isn't treated as a formula, and an import takes it off again.
- CSV exports keep each chord's own chord window (`window_ms`).
- A Plover dictionary with a broken character escape no longer produces invalid text.
- **Open VibeType** in the tray works when the install folder's name contains an apostrophe.
- The Linux guide now explains what being in the `input` group allows.

### Security

- **Imported chords can no longer run anything without your yes.** A chord file or CSV from someone else could contain chords that start programs, open links, run commands or press shortcuts. Those now stay out of an import, even a file dropped on the window. VibeType shows what each one would run, and adds them only when you click **Import them too**. From the command line, add `--allow-commands`.
- **VibeType talks only to itself.** The background service, the window and the `vibetype` command now check that the other end is running as you. On a shared computer, another account can no longer pose as VibeType. On Windows, only your account can open the connection, and VibeType never lends its identity to the other end. On Linux, when the session has no runtime folder, the connection is made in a private folder (`~/.cache/vibetype`) instead of `/tmp`.
- **The installers check every download.** If the published SHA-256 checksum cannot be fetched, the installer (and `vibetype update`) now stops instead of installing unchecked. `VIBETYPE_SKIP_VERIFY=1` overrides this if you really need to.

## [0.19.0] - 2026-12-04

### Added

- **Import chords** from a CSV file, a VibeType chord file (`.toml`) or a Plover dictionary (`.json`):
  - In the window, use **Import** on the Chords page, or **drop the file on the window** from any page.
  - From the command line: `vibetype import FILE`. Add `--dry-run` to see what would be added first, and `--limit N` to cap how many come in.
  - Your own chords always stay. Chords whose keys you already use are skipped, and you are told how many were skipped and why.
  - Plover entries that are one stroke and plain text go on the keys Plover's keyboard mode uses.
- **Export your chords** as CSV or as a chord file:
  - The **Export** button saves a CSV to your Downloads folder, and never overwrites an earlier export.
  - Search (Cmd/Ctrl+K) has both formats.
  - From the command line: `vibetype export FILE`, or `vibetype export -` to print them.
  - Chords from packs are left out.
- **Undo.** After you remove a chord or import a file, a bar at the bottom of the window offers **Undo** for ten seconds (also **⌘Z** / **Ctrl+Z**). If the chord file has changed since, Undo does nothing, so your newer change is never lost. `vibetype import` keeps a copy of your chord file as `chords.toml.before-import`.

## [0.18.0] - 2026-12-04

### Added

- **Practice says why a chord missed**, and marks the keys on the keyboard for a moment:
  - **Another chord fired:** which keys you added and which you left out (red and white rings).
  - **Keys pressed apart:** which key came late, by how much, and the limit, for example *Too far apart: H came 140 ms after T (needs under 50 ms)*.
  - **Right, but slow:** a chord that took more than twice your average shows its time in amber.
- **To work on.** Lesson results list up to three chords you missed or were slow on, with what went wrong.
- **Drills.** **Drill these** (or **D**) on the results practises just those chords, three times each. In review, **Drill mistakes** (also in search) drills the chords you have missed most lately. Drills never change your lesson stars, and what you miss is kept with your progress.
- **Suggested chords** on the Stats page: common words you type often that have no chord yet, with keys picked from the word's own letters that clash with none of your chords and are the least likely to fire by accident. **Add** fills in the Add a chord form so you can adjust it before saving. Home shows the best one, with **Chord it**.

## [0.17.0] - 2026-12-03

### Added

- **Check setup.** A panel with one row for each thing chords need, each with a live tick:
  - **VibeType is running**, with a button to start it.
  - **Keyboard access**, checked by the service itself, so it shows the service's permissions and not the window's or your terminal's. On macOS, the button opens the Accessibility or Input Monitoring settings, whichever is missing.
  - **No app is hiding typing**: names the app that has Secure Keyboard Entry on (macOS).
  - **Typing reaches VibeType**: type a few letters in the box, and the service must see them too. This catches the case where VibeType runs but typing never reaches it.
  - **A chord fires**: press the chord it shows, and the service must type it. Open it by clicking the status light under the sidebar icons, from **Check setup** on Home or in Settings, from search (Cmd+K / Ctrl+K), or with **Fix it** when chords only work in the window.
- **Home** ticks its first step once both live tests have passed, or once a chord has fired outside the window.
- **`vibetype doctor`** asks the running service for its own checks and only checks your terminal when the service is not running.
- `vibetype status` shows `keys`, the number of key presses the service has seen. It counts presses only and never records which keys.

### Changed

- The macOS end-to-end test traces every decision and retries a case up to three times. A busy test machine sometimes delivered keys too late to count as a chord, which failed builds now and then; a real fault still fails every try.

### Fixed

- **macOS: a rare crash when the service stopped.** Stopping it from another thread (quitting, restarting, updating) could, at an unlucky moment, touch the input thread's run loop just after it had gone away.

## [0.16.0] - 2026-12-03

### Added

- **Lessons you can pick.** Practice now has two modes, switched at the top of the page:
  - **Review** works as before: every chord you have reached, weakest first.
  - **Lesson** practises one lesson of five chords: each chord three times, shuffled (15 prompts). Arrows beside the lesson's name step back or forward a lesson.
- **Stars and results.** At the end of a lesson you get one to three stars:
  - one for finishing;
  - two for 90% right, which passes the lesson and opens the next;
  - three for 90% right and under 800 ms per chord on average. The results show your accuracy, average time and slowest chord, with a **New best** badge when you improve. **Tab** repeats the lesson, **Enter** goes to the next one, **Esc** goes back to review.
- **All lessons.** A panel with every lesson: its words, your stars and best result, a tick for passed lessons, and the next one marked. Any lesson can be started, including ones you have not reached yet; going ahead adds its chords to review.
- **Home** shows the next lesson with its stars and a **Continue lesson N** button.
- **Search (Cmd+K / Ctrl+K)** gains **Next lesson**, **Repeat lesson**, **Review all**, and **Practice lesson N** by number or by one of its words.

### Fixed

- **macOS: chords that never fire, with key sounds only for shortcuts.** VibeType now notices when typing does not reach it, even though it is running:
  - **Input Monitoring off for the service.** The background service needs this permission itself, and VibeType now asks for it at login. `vibetype doctor` used to say all OK when the terminal had the permission and the service did not; it now reports the service's own access. Once access is granted, the service restarts itself.
  - **Secure Keyboard Entry on in another app** (Terminal, iTerm2, password managers). macOS hides typing while it is on. VibeType names the app that has it on. Either way, `vibetype status` shows a `warning` line, the doctor explains how to fix it, the status light and tray turn amber, and **Fix it** on Home opens the right settings pane.

## [0.15.0] - 2026-12-03

### Added

- **Home.** The window now opens on a home page laid out as tiles:
  - your next lesson, with a progress bar and **Practise now**;
  - chords today and your streak (days in a row with chords), with the last two weeks as dots;
  - your last and best speed test, with a trend line and **Take a test**;
  - your most used chords. Until VibeType is set up, a **Get started** checklist comes first: keyboard access, some chords, a first practice. Each step has a button that does it.
- **Record chords instead of typing them.** In **Add a chord**, press the round button and then press your chord:
  - the keys fill in, and a small keyboard lights them up;
  - sequences record in order and finish with Enter; Esc cancels;
  - the form shows the chord's **typing risk** as soon as there are keys in it, so you can try other keys before adding.
- **Search anything: Cmd+K / Ctrl+K**, or the magnifier in the sidebar:
  - jump to a page;
  - run an action: new speed test, record a chord, key sounds on or off, reload or open the chord file;
  - find a chord by its text or keys, which then lights up in the Chords list.
- **A colour for achievements.** A cyan-to-violet gradient now marks progress and wins:
  - lesson progress;
  - streaks;
  - your WPM;
  - a **new best** badge when you beat your fastest speed test. White stays the colour of everything you can click.
- **Chords you can see land.** In Practice, a correct chord makes its keys flash and send out a ring in their finger colours. In the speed test, a word typed by a chord glows where it lands.

## [0.14.1] - 2026-12-03

### Changed

- **Square sidebar tiles.** The page tiles are now exactly 40 × 40 and centred in the sidebar, with the logo, the status light and the selection glass lined up on the same centre.
- **Even icons.** All five icons are drawn inside the same 16 × 16 box with the same line weight. The Chords and Settings icons are no longer wider than the rest, and the Speed test bolt is a little bolder.
- **Lined up everywhere else:**
  - **Stats:** the two-column rows (chords per day and most used; key heatmap and speed tests) now split on the same line as the tiles above them, and the heatmap is centred in its card.
  - **Practice:** the New chord badge sits level with the Fingers switch and Skip button, and the card uses one inset all round.
  - **Chords:** the pack labels and remove buttons share one column centre.
  - **Headings:** the status badge and descriptions beside card headings start right after the heading, not at a fixed distance.
  - **Insets:** every card uses the same 20 px padding.

## [0.14.0] - 2026-12-03

### Changed

- **An icon sidebar.** The sidebar is always a slim column of icons; the page you are on is a square of glass with its icon lit, without the bar beside it. Point at one to see the page's name, point at the logo to see who makes VibeType, and point at the light at the bottom to see the status. The pages get the room the sidebar used to take. The Collapse button is gone.
- **Rounder corners:**
  - panels and cards: 12 px;
  - buttons, fields, switches and keys: 8 px.

## [0.13.0] - 2026-12-03

### Added

- **Glass switches.** The track is a strip of glass that fills with white when on. The knob is a floating drop of glass: it bends the track beneath it, slides across, and stretches a little while you press it.
- **Glass keys in Practice.** The keys to press float above the keyboard as raised glass keycaps, tinted in their finger's colour, with a soft shadow.
- **Icons and a collapsible sidebar.** Every page has an icon. **Collapse** folds the sidebar down to icons, and pointing at one shows its name. VibeType remembers your choice.

### Changed

- **No page headers.** Each page's name is in the window's title bar ("VibeType — Speed test"), so pages start right at the top. The details the headers held moved to where they belong:
  - the chord count and file path are on the **Add a chord** card;
  - the practice hint is at the bottom of the practice card;
  - the privacy note is under the statistics.
- **A softer background.** Dark grey (zinc-900) instead of near-black. Glass panels are a shade lighter to match.
- **Slightly rounded corners** on every control (4 px) and panel (8 px). Nothing is pill-shaped.

## [0.12.0] - 2026-12-03

### Changed

- **A real switch, modelled step by step.** Each press is built from what actually happens inside a keyboard:
  - the stem sliding down its housing;
  - the click (blue switches), a crisp tick, or the tactile bump (brown);
  - the stem bottoming out, which rings the keycap, plate and case with short, damped resonances, plus the noisy clack of plastic on plastic;
  - a desk thump. The release is the stem hitting the top of its housing: brighter and lighter. Blue switches click on the way up too.
- **Every key has its own voice.** A key always sounds a little different from its neighbours, as on a real board, and still varies from press to press. Space, Enter, Shift and Backspace get a lower case sound and a stabiliser rattle.
- **Stereo and room.** Left-hand keys sound slightly to the left and right-hand keys to the right. Faint early reflections place the keyboard on a desk in front of you.
- **Switch types:**
  - **Clicky** is a blue switch on a steel plate.
  - **Tactile** is a brown switch with PBT keycaps.
  - **Linear** is a red switch with ABS keycaps.
  - **Thocky** is lubed linears with thick PBT keycaps in a foam-filled, gasket-mounted board.
- **A calmer background.** The drifting lights behind the glass are gone. The window is near-black, with one faint, still light from the top left (where the glass highlights come from), so panels and their shadows still read. The **Moving background** setting is gone with them; hover effects and page changes follow the system's **Reduce motion** setting.

## [0.11.0] - 2026-12-03

### Added

- **Kinds of test:**
  - **time** (15, 30, 60 or 120 seconds);
  - **words** (10, 25, 50 or 100);
  - **quote** (short, medium or long passages from classic books and speeches);
  - **zen** (type anything; Shift+Enter finishes);
  - **custom** (your own text);
  - **chords**: only words you have chords for, to practise chording at speed.
- **Options:**
  - punctuation and numbers;
  - word lists: english 200, english or code;
  - cursor style: line, block or underline;
  - live WPM on or off. VibeType remembers your choices.
- **Typing view.** Three lines of large text that scroll as you go, with a cursor that glides from letter to letter:
  - letters turn white when right and red when wrong;
  - extra letters stay in dark red;
  - words left with mistakes are underlined;
  - words you have a chord for are marked, and chorded words are underlined in green.
- **Focus mode.** Once you start, the sidebar and controls slide away. Moving the mouse brings them back.
- **The result:**
  - WPM and accuracy;
  - a chart of WPM and raw WPM over the test, with your mistakes marked; point at it for each second;
  - raw WPM and consistency;
  - correct, wrong, extra and missed characters;
  - time, test type and chorded words.
- **Keys:**
  - **Tab** starts a new test;
  - **Esc** repeats the same text;
  - **Enter** starts the next test;
  - **Ctrl+Backspace** deletes a word;
  - **Ctrl+Shift+P** practises the words you got wrong.

## [0.10.0] - 2026-12-03

### Added

- **The system's Liquid Glass behind the window (macOS 26 and later).** With transparency on, what is behind VibeType is bent and lit by Apple's own glass, not only blurred. Older macOS versions, Windows and Linux keep the system blur.
- **Liquid glass that flows.** Glass pieces close to each other now melt into one, and their edges, bending, reflections and highlights all follow the joined shape.
  - **Sidebar:** the tab selector flows into a drop that swells at its destination before the two become one.
  - **Switch-type picker (Settings › Sound):** now a single strip of glass. Its selection glides between choices and reaches out to the one under the pointer, flowing into it.
- **Depth.** Panels, the sidebar, page headers, buttons and the tab selector cast soft shadows, so glass looks lifted off the page. A button's shadow tightens as you press it.

## [0.9.0] - 2026-12-03

### Added

- **Key sounds.** Every physical key press makes the sound of a mechanical switch, in every app:
  - a click as the switch actuates;
  - the keycap bottoming out;
  - the case ringing;
  - a softer sound as the key comes back up. Nothing is recorded. Each sound is computed from a few numbers, with a little variation on every press so fast typing never sounds robotic. Space, Enter, Shift and Backspace sound deeper, with a light stabiliser rattle. Many keys at once are mixed with a limiter, so chords never distort.
- **Four switch types:**
  - **Clicky** (blue, a sharp click);
  - **Tactile** (brown);
  - **Linear** (red);
  - **Thocky** (deep and muffled).
- **Settings › Sound:**
  - switch sounds on or off;
  - set the volume;
  - choose the switch type;
  - turn the release sound on or off;
  - **Test** plays a short sample.
- **Tray and menu bar:** a **Key sounds** item with a tick switches sounds on and off from anywhere.
- **Command line:** `vibetype sound on`, `vibetype sound off` and `vibetype sound test`; `vibetype status` shows the sound setting.

## [0.8.0] - 2026-12-03

### Added

- **Window transparency.** A slider in Settings › Window sets how much of what is behind the window shows through, blurred, from 0 % (solid) to 100 %. A bright window behind VibeType now lights the glass softly. It changes as you drag and is saved when you let go (`transparency = 25` in the chord file by default). The chord list gets a little darker as transparency rises, so text stays easy to read.
- **Hover and press effects.** Buttons, tabs, text fields, switches, sliders and chord rows ease in and out when you point at or press them:
  - white buttons get a soft halo and press in;
  - glass buttons clear and brighten;
  - text fields show a focus ring;
  - switches slide;
  - slider handles grow;
  - a chord row lights up and brings its delete button forward, which turns red under the pointer.
- **Pointer shapes.** A hand over what can be clicked, a text cursor over text fields.
- **Page changes** fade in with a small rise.
- **Practice keyboard.** Keys you press light up and fade out.

### Changed

- The see-through on/off switch is replaced by the transparency slider. An existing `see_through = false` keeps the window solid.
- With the system's **Reduce motion** setting (macOS, Windows), or **Moving background** off, every state still changes, only at once. **Reduce transparency** keeps the window solid.
- The macOS window uses a lighter blur that stays active while another app is in front.

## [0.7.1] - 2026-12-03

### Changed

- **No pointer glow.** Glass is now lit only by a soft, fixed light from the top left; moving the mouse no longer brightens the panels.

## [0.7.0] - 2026-12-02

### Changed

- **It bends what is beneath it.** Floating glass (the page headers, the chord list's column header, buttons and the tab selection) sits above the page: rows and cards that scroll under it are refracted at its edges, the way toolbars behave on Apple's platforms.
- **Real optics.** Each pane is a slab of glass with a rounded edge: light is refracted through it (slightly more for blue than red, so edges fringe like real glass), reflects more at grazing angles, and catches a highlight from your pointer and a soft light from the top left. The tint deepens over bright content so text stays readable.
- **Motion.** The selected tab is a drop of glass that slides between tabs on a spring and stretches as it moves; buttons press in when clicked; the lights behind the glass drift slowly (turn off with **Moving background** in Settings; they stand still while the window is in the background).
- **See-through window.** On macOS, on Windows 11 where the graphics driver allows it, and on KDE Plasma (X11), the window shows your desktop, blurred, behind the glass. Turn off with **See-through window** in Settings.
- Colours from Tailwind CSS: zinc greys with white as the one accent; emerald, red and amber for status only.
- Tailwind's type scale, with semibold headings.
- Sharp corners throughout, and spacing on a 4-pixel grid.
- Settings are laid out in a tidy three-column grid.

## [0.6.0] - 2026-12-02

### Changed

- **Liquid glass.** The sidebar, cards and buttons are panes of glass over a softly lit background: blurred, bent at their rounded edges like a lens, with a light rim. It is drawn by VibeType itself on the GPU, so it looks the same on macOS, Windows and Linux.
- **Black and white.** Near-black surfaces with white as the one accent, in line with Harcorp Industries. Colour is kept for meaning only: status, typing risk and the finger guide (the thumb is now teal).
- **Responsive layout.** On bigger windows the sidebar and margins grow, the Practice and Stats keyboards and the charts get larger, and Practice centres itself. Very wide windows keep lines at a readable width. Settings and Stats scroll when they are taller than the window.
- **Window size.** The window opens at 1180×780 and can't be made smaller than 980×640, the size every page is laid out for.
- Rounded outlines on text fields, clearer focus and hover states, and a new logo mark.

## [0.5.0] - 2026-12-02

### Added

- **Finger guide in Practice.** Each key of the chord is coloured by the finger that presses it, with the finger's name on the key, and every other key carries a thin strip in its usual finger's colour (pinky pink, ring amber, middle green, index blue, thumb violet; a legend sits under the keyboard). A chord holds its keys at the same time, so keys that would share a finger in normal typing (E, D and C are all the middle finger) are given to a free neighbouring finger of the same hand. If a chord still needs one finger for two keys, the page says so. Turn it off with the **Fingers** switch on the Practice page (`finger_guide = false` in the chord file).

### Fixed

- **macOS: chords stayed off in other apps after granting access.** 0.4.2 restarted itself when you granted keyboard access, but in a way macOS does not fully reconnect: the service could not see which app was in front and chords did not fire outside the VibeType window (`vibetype status` showed `app -` and `fired 0`). It now hands over to a completely new process, the same as a manual restart.

## [0.4.2] - 2026-12-02

### Fixed

- **macOS: updates no longer take away keyboard access.** macOS remembers Accessibility and Input Monitoring permission per program signature. Until now every release had a different one, so after each update you had to remove VibeType from System Settings and add it again. From 0.4.2 on, every release is signed with VibeType's own certificate, and macOS keeps the permission from one update to the next.
- **macOS: granting access now finishes the job by itself.** If VibeType started before it had access, it began reading the keyboard once you allowed it but never learned which app was in front, so chords only worked inside the VibeType window until you restarted it. It now restarts itself the moment access is granted.

## [0.4.1] - 2026-12-01

### Added

- **`vibetype start`** starts VibeType again after `vibetype quit` (until now that took a log-out). `vibetype status` and `vibetype quit` mention it.

### Fixed

- **Chords stayed off after practising.** The window holds chords off while you practise. On some Macs it never noticed when you switched to another app, so chords stayed off everywhere (`vibetype status` showed `chords-off practice`). Now:
  - the window checks on every frame whether it is really in front;
  - the service only accepts the hold while the VibeType window is actually the app in front, and drops it the moment you switch away.
- **macOS: the app in front was not detected.** `vibetype status` showed `app -`, so *Turn chords off in these apps* and per-app chords did not work on macOS. VibeType now asks macOS directly which app is in front.
- **Losing keyboard access no longer goes unnoticed.** macOS can withdraw VibeType's keyboard access after an update, while the old entry still looks switched on. When that happens:
  - the window's sidebar shows a warning on every page, with a **Fix it** button;
  - `vibetype doctor` lists the exact steps;
  - the installer checks right after updating and tells you if macOS needs access again.

## [0.4.0] - 2026-11-30

### Added

- **`vibetype update`** installs the newest release in place and keeps your chords. `vibetype update --check` only tells you whether a new release exists. VibeType still never contacts the network on its own: checking happens only when you run the command.
- **Tray icon on Linux.** Open or quit VibeType from the system tray, just like on Windows and macOS. The icon shows the state: purple when running, grey while chords are off in the app in front, amber while waiting for keyboard access. It works with KDE, XFCE, Cinnamon, MATE, LXQt and most panels. GNOME needs the *AppIndicator and KStatusNotifierItem Support* extension, which Ubuntu includes.
- **Homebrew and Arch Linux packages.** The Homebrew formula (`vibetype.rb`) and the Arch `PKGBUILD` for this release are attached below. Both are tested on every change.

### Changed

- **Always on: pausing is gone.** VibeType no longer has pause, resume or toggle anywhere: not in the tray, Settings, the command line or as a chord. If chords get in the way in one app (a game, for example), add it under *Turn chords off in these apps* in Settings, and chords switch off only while that app is in front. The old `z+q` pause chord in existing chord files is ignored, so those keys type normally again.

## [0.3.0] - 2026-11-30

### Added

- **Linux: typing on your keyboard layout.** Chord text used to be typed as on a US keyboard, so on AZERTY, QWERTZ and other layouts some characters came out wrong. VibeType now reads your layout and presses the right keys, with Shift and AltGr. Accented letters are typed with your layout's accent keys (é on a German keyboard, for example).
  - **Where the layout comes from:** your desktop (GNOME, KDE) or the system keyboard setting.
  - **Switching layouts:** VibeType follows the change.
  - **Checking it:** `vibetype status` and `vibetype doctor` show the layout in use.
  - **If it's wrong:** set it under **Keyboard layout** in Settings, or in the chord file (`keyboard_layout = "de"` under `[settings]`). Windows and macOS already typed every character exactly and are unchanged.
- **Pop-up when a chord fires.** It shows the keys and what they did (for example `t+h+e → the`) for a moment in the bottom-right corner. On Linux it is a short desktop notification. It never takes focus and never slows down typing. Turn it on in Settings, or with `popup = true`; it is off by default.

### Changed

- On Linux, characters your layout has no key for at all (emoji, for example) are still left out; Windows and macOS type any character.
- Layout support on Linux uses `libxkbcommon`, which desktop Linux systems already have. Without it, typing works as before.

## [0.2.2] - 2026-11-30

### Added

- **Turn chords off in chosen apps.** Add apps in Settings → "Turn chords off in these apps", or in your chord file (`disabled_apps = ["steam", "minecraft"]`). Chords switch off while one of them is in front and come back when you switch away.
- `vibetype status` shows why chords are paused (`you`, `practice` or `app`).

### Fixed

- **No more words typed while gaming.** A few English chords used only game keys (like `w+d` or `s+d`), so moving diagonally could type a word. The English pack no longer has any chord made only of WASD, QERF, ZXCV, 1–5, space, shift, ctrl or tab.
- **Chords always come back after practising.** If the VibeType window crashed or was force-quit on the Practice page, chords could stay paused. The practice pause now ends by itself within 5 seconds of the window going away, and it never undoes a pause you set yourself.
- **Speed test: no double-space mistakes.** A chord already types its own space, so pressing space out of habit right after a chord is now ignored instead of counted as an error.
- **`vibetype doctor` tells the truth.** It now asks the running service what it sees — running, paused (and why), or waiting for permission (and why) — instead of only checking your terminal. On macOS the terminal's own permissions are shown separately.
- **Windows uninstall** retries if a file is briefly locked.
- `vibetype list` now says its counts are since the service started.

## [0.2.1] - 2026-11-30

### Fixed

- **Speed test no longer gets stuck.** Keys that are not part of any chord — space above all — were not added to the typed text, so spaces never appeared and the test could not move on. Every key you press now shows up.
- **Practice times are accurate.** The time shown after a correct chord now runs from the word appearing on the Practice page to the moment the last key of the chord goes down. Before, it could include time spent on other pages and how long you held the keys.
- **The installer installs the window on Linux and macOS**, so `vibetype ui` works right after installing (this fix already applied to new installs of 0.2.0).

## [0.2.0] - 2026-11-30

### Added

- **Chord packs** — switch on 100 common English words (`english-core`) or snippets for Python, JavaScript and C. Every pack chord was chosen so it does not fire during normal typing. `vibetype packs`, or the toggles in Settings.
- **Guided practice** — the Practice page introduces chords five at a time and unlocks the next five once you know them. New users get a *Start with English basics* button.
- **Typing-risk check** — VibeType rates how likely each chord is to fire by accident while you type, computed on your graphics card (WGSL compute shader). See the *Typing risk* column or run `vibetype check`.
- **Stats page** (opt-in) — keystrokes saved, chords per day, speed-test history and a key heatmap. Only counts are stored, never what you type.
- **Per-app chords on Wayland** — Hyprland and sway/i3 now report the focused app.
- **User guide** — [docs/guide.md](https://github.com/harcorpindustries/VibeType/blob/main/docs/guide.md), with screenshots of every page.
- **Darker look** for the window.

### Changed

- Your chords now live in **`~/.config/vibetype`** on every system (Windows: `%USERPROFILE%\.config\vibetype`). On macOS and Windows, chords and practice progress from 0.1.0 are copied over automatically on first start.
- The tray / menu-bar icon and the window show *Powered by Harcorp Industries*.

## [0.1.0] - 2026-11-30

### Added

- First release: the chord engine, the service, the command line, the installers and the window.

[Unreleased]: https://github.com/harcorpindustries/VibeType/compare/v0.21.0...HEAD
[0.21.0]: https://github.com/harcorpindustries/VibeType/compare/v0.20.3...v0.21.0
[0.20.3]: https://github.com/harcorpindustries/VibeType/compare/v0.20.2...v0.20.3
[0.20.2]: https://github.com/harcorpindustries/VibeType/compare/v0.20.1...v0.20.2
[0.20.1]: https://github.com/harcorpindustries/VibeType/compare/v0.20.0...v0.20.1
[0.20.0]: https://github.com/harcorpindustries/VibeType/compare/v0.19.1...v0.20.0
[0.19.1]: https://github.com/harcorpindustries/VibeType/compare/v0.19.0...v0.19.1
[0.19.0]: https://github.com/harcorpindustries/VibeType/compare/v0.18.0...v0.19.0
[0.18.0]: https://github.com/harcorpindustries/VibeType/compare/v0.17.0...v0.18.0
[0.17.0]: https://github.com/harcorpindustries/VibeType/compare/v0.16.0...v0.17.0
[0.16.0]: https://github.com/harcorpindustries/VibeType/compare/v0.15.0...v0.16.0
[0.15.0]: https://github.com/harcorpindustries/VibeType/compare/v0.14.1...v0.15.0
[0.14.1]: https://github.com/harcorpindustries/VibeType/compare/v0.14.0...v0.14.1
[0.14.0]: https://github.com/harcorpindustries/VibeType/compare/v0.13.0...v0.14.0
[0.13.0]: https://github.com/harcorpindustries/VibeType/compare/v0.12.0...v0.13.0
[0.12.0]: https://github.com/harcorpindustries/VibeType/compare/v0.11.0...v0.12.0
[0.11.0]: https://github.com/harcorpindustries/VibeType/compare/v0.10.0...v0.11.0
[0.10.0]: https://github.com/harcorpindustries/VibeType/compare/v0.9.0...v0.10.0
[0.9.0]: https://github.com/harcorpindustries/VibeType/compare/v0.8.0...v0.9.0
[0.8.0]: https://github.com/harcorpindustries/VibeType/compare/v0.7.1...v0.8.0
[0.7.1]: https://github.com/harcorpindustries/VibeType/compare/v0.7.0...v0.7.1
[0.7.0]: https://github.com/harcorpindustries/VibeType/compare/v0.6.0...v0.7.0
[0.6.0]: https://github.com/harcorpindustries/VibeType/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/harcorpindustries/VibeType/compare/v0.4.2...v0.5.0
[0.4.2]: https://github.com/harcorpindustries/VibeType/compare/v0.4.1...v0.4.2
[0.4.1]: https://github.com/harcorpindustries/VibeType/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/harcorpindustries/VibeType/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/harcorpindustries/VibeType/compare/v0.2.2...v0.3.0
[0.2.2]: https://github.com/harcorpindustries/VibeType/compare/v0.2.1...v0.2.2
[0.2.1]: https://github.com/harcorpindustries/VibeType/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/harcorpindustries/VibeType/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/harcorpindustries/VibeType/releases/tag/v0.1.0
