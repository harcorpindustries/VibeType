# Accessibility conformance report

This report covers the VibeType window (`vibetype-ui`), checked against
[WCAG 2.2](standards.md) level A and AA as [WCAG2ICT](https://www.w3.org/TR/wcag2ict-22/) applies them to non-web software,
and against ETSI EN 301 549 clause 11 (software), which uses the same criteria.
The `vibetype` service and command line are text tools that the terminal shows; the terminal's own accessibility covers them.

Edition: VibeType 0.20.0 (unreleased). Checked on 2026-12-14.

## How it is checked

- **`test_a11y`** (every system, every CI run). On every page it checks:
  - each control has a role, a name and a target of at least 24 × 24 px, and no control is dropped;
  - Tab and Shift+Tab reach every control in reading order and come round;
  - Enter and Space press, and the arrow keys, Home and End move a slider;
  - a screen reader's requests (press, focus, set a value) work;
  - an open panel hides the page behind it;
  - on Practice and the speed test, Shift+Tab leaves typing and Esc goes back;
  - the tree handed to the system's accessibility service is built from these controls (AccessKit's own description of it).
- **`tools/gen_tokens.py`** (CI job `tokens`) checks the contrast of every colour pair the window uses.
- **`test_ui_anim`** checks that the system's reduced-motion setting stops animation.
- **By hand, before each release**: VoiceOver (macOS), Narrator (Windows) and Orca (Linux) on each page. This has not been done yet for 0.20.0. Until it is, the screen-reader rows below rest on the automated checks only.

## How the window reaches screen readers

VibeType draws its controls on the GPU, so the system cannot see them by itself.
Every frame, each control adds a node: its role, name, value, state and bounds (`src/ui/ui.c`).
`src/ui/a11y.c` hands these to [AccessKit](https://accesskit.dev/) 0.24.0, which serves them as
UI Automation on Windows, NSAccessibility on macOS and AT-SPI on Linux, and passes the screen reader's requests back.
AccessKit has no library for Linux on 64-bit ARM, so that build has no screen-reader support; keyboard access is the same there.

| Control | Role | Value or state |
|---|---|---|
| Page tabs | Tab | Selected |
| Buttons, icon buttons, the status light | Button | |
| Switches | Switch | On or off |
| Sliders | Slider | Number, minimum, maximum, step |
| Segmented controls, speed-test options | Radio button | Selected |
| Text fields | Text input | The text |
| Lessons, command-palette results | List item | Selected |
| Text | Label | |

## Keyboard

- **Tab** and **Shift+Tab** move between controls; the ring shows where focus is.
- **Enter** or **Space** presses a button or flips a switch.
- **Left** and **Right** move a slider or a segmented control. **Home** and **End** take a slider to its ends.
- **Esc** closes a panel, or leaves the controls.
- Every command also has a menu item and most have a shortcut: the macOS menu bar, or the top bar's menu on Windows and Linux (**F10**, then **Up**, **Down** and **Enter**). See the guide's [Menus and shortcuts](reference/keyboard-and-shortcuts.md#menus-and-shortcuts).
- On **Practice** and the **speed test**, the keyboard types into the test, and Tab keeps its meaning there (a new test, repeat).
  **Shift+Tab** moves to the controls and **Esc** goes back to typing, so the keyboard is never trapped.

## Results

"Supports" means the criterion is met. "Partially supports" names what is missing.
"Not applicable" gives the reason.

| Criterion | Level | Result | Notes |
|---|---|---|---|
| 1.1.1 Non-text content | A | Supports | Icon-only buttons have names ("Search", "Delete chord", "Record keys"). Charts and the keyboard picture have text next to them with the same facts. |
| 1.2.1–1.2.5 Time-based media | A, AA | Not applicable | The window has no audio or video content. Key sounds are feedback, not content. |
| 1.3.1 Info and relationships | A | Supports | Roles, headings (the page's title-size text) and selected or on states are exposed. |
| 1.3.2 Meaningful sequence | A | Supports | Screen readers get the controls and text in drawing order, which is reading order. |
| 1.3.3 Sensory characteristics | A | Supports | Instructions name controls by their label, not by shape or place. |
| 1.3.4 Orientation | AA | Not applicable | A desktop window; it follows its own size. |
| 1.3.5 Identify input purpose | AA | Not applicable | No field asks for information about the user. |
| 1.4.1 Use of colour | A | Supports | Finger colours have labels; mistakes are named in words (wrong, apart, slow); the status light has a word. |
| 1.4.2 Audio control | A | Supports | Key sounds have an off switch and a volume slider. |
| 1.4.3 Contrast (minimum) | AA | Supports | 4.5:1 for text, checked by `tools/gen_tokens.py`. |
| 1.4.4 Resize text | AA | Partially supports | Text follows the system's display scale. The window has no text-size setting of its own. |
| 1.4.5 Images of text | AA | Supports | All text is drawn as text. |
| 1.4.10 Reflow | AA | Supports | Every page is laid out for the window's minimum size; taller pages scroll in one direction. |
| 1.4.11 Non-text contrast | AA | Supports | Controls, the focus ring and switch tracks are at least 3:1, checked by `tools/gen_tokens.py`. |
| 1.4.12 Text spacing | AA | Not applicable | WCAG2ICT: applies only where the software lets users change text spacing. |
| 1.4.13 Content on hover or focus | AA | Supports | Tooltips do not cover the control and go away with the pointer. |
| 2.1.1 Keyboard | A | Supports | Every control, checked by `test_a11y`. Drawing a chord on the picture of the keyboard also has a keyboard way: record the keys. |
| 2.1.2 No keyboard trap | A | Supports | Shift+Tab and Esc on Practice and the speed test; Esc closes every panel. |
| 2.1.4 Character key shortcuts | A | Supports | Single-key shortcuts work only on Practice and the speed test, while their typing area has the keyboard. |
| 2.2.1 Timing adjustable | A | Supports | Chord timing is set in Settings. Timed speed tests are chosen by the user, who can pick untimed modes. |
| 2.2.2 Pause, stop, hide | A | Supports | Nothing moves for more than 5 seconds by itself; reduced motion stops animation. |
| 2.3.1 Three flashes | A | Supports | Nothing flashes. |
| 2.4.1 Bypass blocks | A | Not applicable | WCAG2ICT: applies to sets of software programs; the top bar is one Tab stop per page. |
| 2.4.2 Page titled | A | Supports | The window's title names the page (`VibeType — Chords`). |
| 2.4.3 Focus order | A | Supports | Reading order, checked by `test_a11y`. An open panel takes the focus order to itself. |
| 2.4.4 Link purpose | A | Supports | Buttons say what they do. |
| 2.4.5 Multiple ways | AA | Not applicable | WCAG2ICT: applies to sets of software programs. The command palette is a second way anyway. |
| 2.4.6 Headings and labels | AA | Supports | |
| 2.4.7 Focus visible | AA | Supports | Harc Design's focus ring on every control reached by the keyboard. |
| 2.4.11 Focus not obscured | AA | Supports | The page scrolls the focused control into view; panels hide the page behind them from the focus order. |
| 2.5.1 Pointer gestures | A | Supports | No multi-point or path gestures. |
| 2.5.2 Pointer cancellation | A | Supports | Controls act on release, inside the control. |
| 2.5.3 Label in name | A | Supports | A control's name starts with its visible label. |
| 2.5.4 Motion actuation | A | Not applicable | Nothing reacts to device motion. |
| 2.5.7 Dragging movements | AA | Supports | Sliders also take the arrow keys and a click on the track. |
| 2.5.8 Target size (minimum) | AA | Supports | At least 24 × 24 px, checked by `test_a11y`. Harc Design's controls are 44 px, drawn at a desktop zoom of 0.75 to 0.9 (33 to 40 px); the smallest, 34 px, stays at least 25 px. |
| 3.1.1 Language of page | A | Partially supports | The window is in English; the language is not yet exposed to screen readers. |
| 3.1.2 Language of parts | AA | Not applicable | No parts are in another language. |
| 3.2.1 On focus | A | Supports | Focus never changes the page or a setting. |
| 3.2.2 On input | A | Supports | Settings change when they are set, which is the switch's and slider's expected behaviour; nothing else changes. |
| 3.2.3 Consistent navigation | AA | Not applicable | WCAG2ICT: applies to sets of software programs. The top bar is the same on every page. |
| 3.2.4 Consistent identification | AA | Not applicable | As 3.2.3. Controls with the same job have the same name. |
| 3.2.6 Consistent help | A | Not applicable | As 3.2.3. |
| 3.3.1 Error identification | A | Supports | Chord errors (taken keys, typing risk, unreadable import) are described in words. |
| 3.3.2 Labels or instructions | A | Supports | |
| 3.3.3 Error suggestion | AA | Supports | Each error says how to fix it. |
| 3.3.4 Error prevention | AA | Supports | Imports are reviewed before they apply; deleting and importing can be undone. |
| 3.3.7 Redundant entry | A | Supports | Nothing asks twice. |
| 3.3.8 Accessible authentication | AA | Not applicable | Nothing signs in. |
| 4.1.2 Name, role, value | A | Supports | Through AccessKit, checked by `test_a11y`. Not on Linux arm64 (see above). |
| 4.1.3 Status messages | AA | Partially supports | The status light and results are in the tree, but changes are not yet announced by themselves. |

## EN 301 549 clause 11 beyond WCAG

| Clause | Result | Notes |
|---|---|---|
| 11.5.2 Accessibility services | Supports | UI Automation, NSAccessibility and AT-SPI through AccessKit. |
| 11.7 User preferences | Supports | Reduced motion and the system's display scale are followed. The window has one theme (dark). |
| 11.8 Authoring tools | Not applicable | VibeType does not make web or document content. |
| 11.6 Documented accessibility usage | Supports | This page and the guide. |

## Known gaps

- Manual testing with VoiceOver, Narrator and Orca (before the 0.20.0 release).
- Changes to the status light and test results are not announced by themselves (4.1.3).
- The window's language is not exposed (3.1.1).
- No screen-reader support on Linux arm64 until AccessKit ships a library for it.
