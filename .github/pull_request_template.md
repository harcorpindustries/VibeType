## What and why

<!-- What does this change do, and which problem does it solve? Link the issue if there is one. -->

## Requirements

<!-- IDs from docs/requirements.md that this change adds, changes or verifies, e.g. VT-REQ-ENG-002. Write "none" if there are none. -->

## Quality checklist (ISO/IEC 25010:2023)

Tick each item that applies, and explain any you leave open.

- [ ] **Functional suitability**: it does what the requirement says, completely and correctly
- [ ] **Performance efficiency**: no added input latency, CPU or memory use
- [ ] **Compatibility**: works on Linux (X11, Wayland, console), macOS and Windows
- [ ] **Interaction capability**: easy to learn and operate; errors explained; accessible
- [ ] **Reliability**: handles bad input, missing files and lost permissions; never loses keystrokes
- [ ] **Security**: untrusted input validated; nothing runs without consent; channel stays private
- [ ] **Maintainability**: small, tested, comments explain why
- [ ] **Flexibility**: works across layouts, systems and settings
- [ ] **Safety**: never sends keys the user did not ask for

## Tests

- [ ] New or changed behaviour has tests, and `docs/requirements.md` names them
- [ ] A bug fix includes a test that fails without the fix

## Window changes (ISO 9241-110:2020)

<!-- Delete this section if the window is unchanged. Attach screenshots from the CI artifact. -->

- [ ] Uses Harc Design tokens only; no switch borders; no rim on glass
- [ ] Suitable for the task · self-descriptive · as expected · learnable · controllable · robust to errors · engaging
- [ ] Usable with the keyboard alone; focus visible; colour is not the only signal

## Documentation (ISO/IEC/IEEE 26513:2017)

- [ ] User documents (`README.md`, the pages under `docs/` linked from `docs/guide.md`) match the new behaviour
- [ ] Developer documents (architecture, requirements, design) are updated if affected
- [ ] `CHANGELOG.md` has an entry under **Unreleased**
- [ ] Plain English: action first, exact numbers, a space between a number and its unit

<!-- markdownlint-disable-file MD041 -->
