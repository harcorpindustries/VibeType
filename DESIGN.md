# Design

This document holds the user-experience design of VibeType: who it is for, what they need to do, how well that must work, and the visual system the window uses.
It follows ISO 9241-210:2019 (human-centred design), ISO 9241-11:2018 (usability) and ISO 9241-110:2020 (interaction principles). See the [standards registry](docs/standards.md) for editions.

## Who VibeType is for

These personas and tasks are the reference for every design decision (ISO 9241-210:2019, clause 6.2: understanding the context of use).

| Persona | Context | What they want |
|---|---|---|
| **Developer** | Writes code all day in an editor and a terminal, on any of the three systems | Snippets and commands on a few keys, chords for each app, nothing that fires while typing code |
| **Writer or support agent** | Types the same phrases and replies many times a day | Whole phrases on chords, quick to learn, measurable time saved |
| **Learner** | New to chording, curious, easily put off by a steep start | Guided practice, clear feedback on mistakes, visible progress |
| **Keyboard-only or motor-impaired user** | Uses the keyboard, a screen reader, or slower and less precise key presses | Every control reachable without a mouse, adjustable timing, a screen reader that names every control |
| **Administrator** | Installs VibeType for others, or on a locked-down machine | A one-line install, clear permission prompts, a clean uninstall, `vibetype doctor` |

### Key tasks

| ID | Task |
|---|---|
| T1 | Install VibeType and grant it access to the keyboard |
| T2 | Type a first chord that works |
| T3 | Add a chord of your own |
| T4 | Learn a set of chords in Practice until they come easily |
| T5 | See how much time chording saves (the speed test and Stats) |
| T6 | Fix a chord that fires by accident while typing |
| T7 | Share chords with someone else (export and import) |
| T8 | Do all of the above using only the keyboard, or a screen reader |

## Usability goals (ISO 9241-11:2018)

ISO 9241-11:2018 defines usability as effectiveness, efficiency and satisfaction in a given context of use. These goals are measured on a fresh install of the latest release.

| Goal | Task | Target |
|---|---|---|
| U1 Effectiveness | T1 + T2 | 9 out of 10 new users have a working chord without reading the guide |
| U2 Efficiency | T1 + T2 | The median time from the end of the install to the first chord that works is under 3 minutes |
| U3 Efficiency | T3 | Adding a chord in the window takes under 30 seconds |
| U4 Effectiveness | T6 | Every chord shows its typing risk before it is saved |
| U5 Satisfaction | T4 | After a 10-minute practice session, the user can name what they got wrong and why (every miss is explained) |
| U6 Accessibility | T8 | Every task can be done with the keyboard alone, and with VoiceOver, Narrator and Orca |

## Interaction principles (ISO 9241-110:2020)

Every pull request that changes the window answers these seven questions in its description.

1. **Suitability for the user's tasks.** Does the screen show what the task needs, and nothing that gets in its way?
2. **Self-descriptiveness.** Can the user tell where they are, what they can do, and what just happened, without the guide?
3. **Conformity with user expectations.** Does it behave like the rest of VibeType and like the operating system (shortcuts, menus, dialogs, Escape closes, Enter confirms)?
4. **Learnability.** Does it teach itself: hints, examples, sensible defaults?
5. **Controllability.** Can the user stop, undo or go back? Is the user, not a timer, in control of the pace?
6. **Use error robustness.** Does it prevent errors (typing risk, import review), explain them in plain words, and make recovery easy (Undo)?
7. **User engagement.** Is it calm, quick and pleasant to use?

## Harc Design

The window uses **Harc Design**, the Harcorp Industries design system: <https://harc-design.vercel.app/>.
Harc Design is dark, monochrome and deliberately flat. Its shape language is tight and precise, and its surfaces are a clear glass material it calls the lens.
Its tokens are the only source of colour, type (size, weight and letter spacing), corner radius, control size and timing in the window; page layouts use its spacing steps. They are kept in [design/tokens.json](design/tokens.json), in the W3C Design Tokens Format (2025.10). `tools/gen_tokens.py` checks them (format, aliases, and the WCAG contrast of every colour pair the window uses) and generates `src/ui/harc_tokens.h`. CI fails if the header is out of date, or if the window's code gains a colour typed in as numbers (`tools/check_ui_literals.py`; there are none left, and none may be added).

### VibeType's rules on top of Harc Design

These rules were set for VibeType by Harcorp Industries. Where they differ from the Harc Design site, these win.

1. **Switches have no border.** Harc Design draws a 2 px inner edge on the switch track. VibeType's switch track is a flat fill with no edge at all.
2. **Rim glass, with no border around it.** Every lens has Harc Design's rim: a soft inner edge light (`material.rim.edge`, an inset 2 px blur), lit from the top left so the edges facing the light shine (up to six times the rim colour) and the far edges catch a little of it, and, on lenses on the page, the background bending round the edge (Harc's `rg-lens` displacement, 34 px over the outer 9% of each side). Floating lenses (menus, sheets, alerts, toasts) blur without bending, as in Harc Design. Nothing draws a border round the glass.
3. **Desktop size.** Harc Design's sizes are made for touch. VibeType draws every element at a zoom that follows the window: 0.8 for the default window (13.6 px body text, 35 px controls), from 0.75 for small windows up to 0.9 for large ones (`vt_ui_zoom`). Targets stay above WCAG 2.2's 24 px minimum.
4. **Pages are not in cards.** Home, Chords, Practice, Stats and Settings sit on the page: each section under its heading, with space between sections and text lined up with the page's edge. Cards remain only for the speed test's results, and glass is kept for buttons, fields, menus, dialogs and toasts.

### Tokens

Values are from Harc Design as published on 2026-12-13.

| Group | Tokens |
|---|---|
| Colour, surfaces | Canvas `#0b0b0d`. Container `#15151a`. Raised container `#1c1c1f` |
| Colour, text | Label `#ffffff`. Secondary label: white at 68%. Tertiary label: white at 48% |
| Colour, action | Tint (primary) `#ffffff`, with black text on it. One filled button per screen |
| Colour, status | Red `#ff453a` (destructive fill `#d70015`). Green `#30d158`. Orange `#ff9f0a`. Blue `#0a84ff`. Used for status only, never as decoration |
| Lens (glass) | Fill: white at 10% (14% strong, 20% pressed). Tint: black at 60%. Blur: 2 px (6 px fallback). Shadow `0 14px 34px -10px` black at 70%, plus `0 2px 6px` black at 30%. Overlays: black at 60% tint, 12 px blur. Full page: black at 82% tint, 28 px blur |
| Type | Inter 4.1, built in, on every system (one variable font: the weight and optical size are set for each style). Monospace text uses the system's monospace font. Noto Sans fills in characters Inter lacks. Sizes and line heights: large title 34/41, title 1 28/34, title 2 22/28, title 3 20/25, headline 17/22 semibold, body 17/22, callout 16/21, subhead 15/20, footnote 13/18, caption 12/16 (all in px). Letter spacing −0.022 em |
| Spacing | A 4 pt grid: 4, 8, 12, 16, 20, 24, 32, 40 px. 16 px between containers; 32 to 64 px between sections |
| Targets | 44 px; 52 px large; 34 px small, with at least 44 px of effective area around it; at least 8 px between targets |
| Radius | 2, 4, 6, 8, 10, 12 px, never rounder. Buttons 8, 10 or 12 px (small, regular, large). Containers 12 px. Fully round only for switches and sliders. A nested corner uses the parent's radius minus the inset |
| Motion | Spring easing `cubic-bezier(0.32, 0.72, 0, 1)`, 280 ms. When the system asks for reduced motion, changes are instant and nothing loops |
| Focus | A 3 px ring of the tint at 70%, 2 px outside the control, shown for keyboard focus only |
| Icons | Material Symbols Rounded (Apache License 2.0). Outline when inactive, filled when active, 24 px. Weight 400, grade 0, optical size 24. `tools/make_icons.py` cuts the pinned font down to the icons the window uses (`design/icons/`, `src/ui/icons.h`); CI checks the result matches |

### Structure rules

- **Two surface levels.** The canvas and one container. A container never holds another container. Overlays (menus, alerts, sheets, toasts) float above and follow the same rule inside.
- **Space, not lines.** Spacing separates things. There are no borders or divider lines.
- **One primary action.** At most one filled button per screen.
- **Hierarchy from type.** Size, weight and the three text levels, never boxes.
- **Colour is never the only signal.** Every colour-coded state also has text, an icon or a shape.

### Components

| Component | Harc Design specification (with VibeType's rules) |
|---|---|
| Button | Five styles: filled (white, black text), tinted, lens, plain and flat. Sizes 34, 44 and 52 px. Pressing scales it to 96% |
| Switch | 51 × 31 px track, fully round. Off: white at 14%. On: the tint. 21 px thumb with a soft shadow, widening to 26 px while pressed. **No border** |
| Segmented control | A lens with a 3 px inset. The selected segment slides, with Harc's rim; its corners follow the outer radius minus the inset |
| Sliders | The big slider is the whole bar as a control, with its icon. The compact slider has a 6 px track with Harc's rim, and a 28 px thumb |
| Text field | 44 px tall, with Harc's rim. On focus: the strong lens fill and the sharper rim (`material.rim.edge-active`), no ring |
| Tabs | Text tabs. Selected: label colour with a 3 px tint underline that springs in. Others: the tertiary label colour |
| List row | At least 52 px tall: icon, a label that grows, then a trailing item. Rows sit flat inside one container |
| Menu, alert, sheet, toast | A single lens container over the page. Focus moves in, stays in, and returns to where it was on close. Escape closes it. A destructive alert focuses the safe action first |
| Progress meter | 44 px tall, segments 2 px apart, always with a legend in text |

### Decisions for VibeType

These were decided on 2026-12-13.

| Decision | Choice | Reason |
|---|---|---|
| Navigation | Text tabs in a top bar (Home, Chords, Practice, Speed test, Stats, Settings), replacing the icon sidebar | This is Harc Design's navigation pattern, and words say more than icons |
| Finger colours on the practice keyboard | A categorical colour set, proposed to Harc Design, based on the Okabe–Ito palette (Okabe and Ito, 2008), which stays distinct for common colour blindness. Each key also names its finger in text | The four status colours are too few for five fingers, and red already means a mistake |
| See-through window | The transparency setting stays, built on the full-page lens. The colourful gradient behind the window is removed | The canvas is flat in Harc Design, and the transparency is still useful |
| Text size | Harc Design's 17 px body text. The default window grows from 1180 × 780 px to 1280 × 840 px | Larger text is easier to read, and the layout keeps its proportions |

## Accessibility

The window must meet WCAG 2.2 level AA, applied to software as WCAG2ICT describes, and EN 301 549 clause 11. Guidance comes from ISO 9241-171:2008.

- **Screen readers.** VibeType draws its own controls on the GPU, so the operating system cannot see them by itself. Every control is described to the system through AccessKit: UI Automation on Windows, NSAccessibility on macOS and AT-SPI on Linux. Each control has a name, a role, a value and a state.
- **Keyboard.** Every action can be reached with Tab, the arrow keys, Enter, Space and Escape. The focus order follows the reading order. Focus is always visible. On Practice and the speed test the keyboard types; Shift+Tab reaches the controls and Escape goes back, so it is never trapped.

The full result, criterion by criterion, is in [docs/accessibility.md](docs/accessibility.md).

- **Contrast.** Text is at least 4.5:1 against its background (3:1 for large text), and controls and focus rings are at least 3:1. This holds on the canvas and on the lens.
- **Targets.** At least 24 × 24 px (WCAG 2.5.8). Harc Design uses 44 px.
- **Motion.** Follows the system's reduced-motion setting. Nothing flashes more than three times a second.
- **Colour.** Never the only way to show something.
- **Timing.** Chord timing is adjustable in Settings. Practice never hurries the user.

## Delivery

The move to Harc Design and the standards in the registry is delivered in nine steps, each one a pull request that passes CI on all three systems.

1. Standards groundwork: this document, the registry, CONTRIBUTING, architecture, requirements, test and V&V plans, SECURITY, CHANGELOG, the pull request checklist, and the title and traceability checks.
2. Security and supply chain: pinned actions, Scorecard, signed build records, the component list (SBOM), C safety checks with recorded exceptions, coverage.
3. Design tokens: Harc Design tokens in the W3C format, a generated C header, and a CI check against typed-in values.
4. Renderer and text, in two parts:
   - 4a: the lens, the flat canvas, Harc's lens shadow and focus ring, spring motion, and the system's reduced-motion setting on all three systems.
   - 4b: the system's interface fonts, shaped by HarfBuzz and drawn by FreeType, with the built-in Noto fonts as the fallback. (Since 0.20.1 the text font is Inter, built in.)
5. Components: every control above, and the Material Symbols icons.
6. Screens: every page rebuilt on the components, with the text rewritten to Harc Design's writing rules.
7. Accessibility: AccessKit and the accessibility test suite.
8. Platform conventions: native menus, shortcuts and file dialogs.
9. Documentation: the Diátaxis structure, the prose and link checks, new screenshots, a new README animation and a new demo video.

## References

- INTERNATIONAL ORGANIZATION FOR STANDARDIZATION. ISO 9241-210:2019, *Ergonomics of human-system interaction, Part 210: Human-centred design for interactive systems*. Geneva: ISO, 2019.
- INTERNATIONAL ORGANIZATION FOR STANDARDIZATION. ISO 9241-11:2018, *Ergonomics of human-system interaction, Part 11: Usability: Definitions and concepts*. Geneva: ISO, 2018.
- INTERNATIONAL ORGANIZATION FOR STANDARDIZATION. ISO 9241-110:2020, *Ergonomics of human-system interaction, Part 110: Interaction principles*. Geneva: ISO, 2020.
- OKABE, Masataka and ITO, Kei. *Color Universal Design (CUD): How to make figures and presentations that are friendly to colorblind people*. 2008. Available from: <https://jfly.uni-koeln.de/color/>
