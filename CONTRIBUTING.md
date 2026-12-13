# Contributing to VibeType

Thank you for helping. This page explains how a change moves from an idea to a release, and which checks it must pass on the way.
Every standard named here is listed, with its edition, in the [standards registry](docs/standards.md).

## Quick start

1. Fork the repository and create a branch from `main`.
2. Make your change. Add or update the tests and the documentation that go with it.
3. Build and test (see [Building](#building)).
4. Open a pull request. Its title must follow [Conventional Commits](#pull-request-titles).
5. Fill in the checklist in the pull request template.
6. CI must pass on Linux, macOS and Windows. A maintainer then reviews and merges.

## Building

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVT_WERROR=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

You need CMake 3.20 or later and a C11 compiler. CI builds with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror` (GCC and Clang) and `/W4 /WX` (MSVC), so fix every warning.
On Linux, the window also needs the packages in `.github/scripts/linux-deps.sh`.
Configure with `-DVT_BUILD_UI=OFF` to build only the engine, the service and the command line.

## Pull request titles

The pull request title becomes the commit title on `main`, so it follows Conventional Commits 1.0.0:

```text
<type>(<optional scope>): <summary in the imperative, lower case, no full stop>
```

| Type | Use it for |
|---|---|
| `feat` | A new feature that users can see |
| `fix` | A bug fix |
| `docs` | Documentation only |
| `style` | Visual design of the window, with no change in behaviour |
| `refactor` | A code change that neither fixes a bug nor adds a feature |
| `perf` | A speed or size improvement |
| `test` | Tests only |
| `build` | The build system, dependencies or packaging |
| `ci` | The CI workflows |
| `chore` | Anything else that does not change the product |
| `revert` | Reverting an earlier commit |

Add `!` after the type, or a `BREAKING CHANGE:` footer, when the change breaks the chord file format, the command line or the control protocol. Examples: `feat(practice): explain misses that come too slow`, `fix(linux): keep the socket private when XDG_RUNTIME_DIR is unset`.

CI checks the title. Commits on `main` from before 2026-12-13 use an older style and are left as they are.

## How our process maps to ISO/IEC/IEEE 12207

ISO/IEC/IEEE 12207:2017 describes the processes of a software life cycle. This table shows where each technical process happens in VibeType, and which record it leaves.

| 12207 process | What we do | Record it leaves |
|---|---|---|
| Business or mission analysis (6.4.1) | Decide what problem a feature solves and for whom | An issue, or the personas and key tasks in [DESIGN.md](DESIGN.md#who-vibetype-is-for) |
| Stakeholder needs and requirements definition (6.4.2) | Turn the need into user-facing requirements | New entries in [docs/requirements.md](docs/requirements.md) |
| System and software requirements definition (6.4.3) | Write each requirement as a numbered "shall" statement, with how it will be verified | `docs/requirements.md`, checked by `tools/check_trace.py` |
| Architecture definition (6.4.4) | Decide which part of the system changes and how the parts talk | [docs/architecture.md](docs/architecture.md), updated in the same pull request |
| Design definition (6.4.5) | Design the module or screen | Header comments, plus [DESIGN.md](DESIGN.md) for UI work |
| System analysis (6.4.6) | Check timing, memory and risk where it matters (input latency, typing risk) | Benchmarks in `bench/`, and the analysis in the pull request |
| Implementation (6.4.7) | Write the code on a branch | Commits on the branch |
| Integration (6.4.8) | Merge `main` into the branch, then build everything together | A green CI run on the pull request |
| Verification (6.4.9) | Unit, integration and end-to-end tests, review, static analysis | CTest results, review approval, CI logs ([docs/vv-plan.md](docs/vv-plan.md)) |
| Transition (6.4.10) | Tag a release; the release workflow builds, signs and publishes it | The GitHub release, `CHANGELOG.md`, `release-notes/` |
| Validation (6.4.11) | Check the feature does what users need, using screenshots, the demo and the usability goals | Screenshots in the pull request; the usability goals in DESIGN.md |
| Operation (6.4.12) | VibeType runs at login and restarts itself if it stops | `vibetype doctor`, the service log |
| Maintenance (6.4.13) | Bug reports, security fixes and updates | Issues, [SECURITY.md](SECURITY.md), patch releases |
| Disposal (6.4.14) | `vibetype uninstall` removes VibeType and keeps the user's chords | The uninstall test in CI |

Among the management processes, configuration management (6.3.5) is Git with a protected `main` branch and squash merges. Quality assurance (6.3.8) is the pull request checklist and CI. Merges to `main` and releases need a maintainer's approval.

## Quality checklist (ISO/IEC 25010:2023)

The pull request template asks you to consider each quality characteristic of ISO/IEC 25010:2023 that your change touches:

- **Functional suitability**: it does what the requirement says, completely and correctly.
- **Performance efficiency**: no added input latency (the target is under 1 ms at the 99th percentile), and no needless memory or CPU use.
- **Compatibility**: it works on Linux (X11, Wayland and the console), macOS and Windows, and it lives alongside other input tools.
- **Interaction capability**: the user can learn it, operate it, and recover from errors. The window meets the accessibility rules in DESIGN.md.
- **Reliability**: it handles bad input, missing files and lost permissions without crashing. A typing tool must never lose keystrokes.
- **Security**: untrusted input is validated, nothing runs without the user's consent, and the control channel stays private.
- **Maintainability**: the code is small, tested, and it explains its reasoning in comments.
- **Flexibility**: it adapts to keyboard layouts, systems and settings without code changes.
- **Safety**: it never sends keys the user did not ask for.

## Tests

Read [docs/test-plan.md](docs/test-plan.md) before adding tests. In short:

- Every requirement in `docs/requirements.md` names at least one test that verifies it, and CI fails if one does not.
- New code comes with unit tests in `tests/`, registered with CTest.
- Input injection is tested end to end on Linux and Windows in CI. macOS runners cannot grant Accessibility permission, so macOS input is covered by unit tests and by the traced end-to-end run.
- Window changes come with screenshots. CI renders them offscreen (`tools/ui_docs_shots.c`), compresses them without loss (`tools/png_compact.py`) and uploads them as the `guide-screenshots` artifact, ready to copy into `docs/images/`.

## Documentation

ISO/IEC/IEEE 26514:2022 asks for information designed for each audience. VibeType has three:

| Audience | What they need | Where it lives |
|---|---|---|
| People who use VibeType | Installing, learning chords, day-to-day use, fixing problems | `README.md`, the [user guide](docs/guide.md), `release-notes/`, the window and `vibetype help` |
| People who package or administer it | Install locations, services, permissions, uninstalling | [Files and services](docs/reference/files-and-services.md), [Update or uninstall](docs/how-to/update-and-uninstall.md), [Troubleshoot](docs/how-to/troubleshoot.md), `install/` |
| Developers | How it is built, the architecture, standards, tests | `CONTRIBUTING.md`, `DESIGN.md`, `docs/architecture.md`, `docs/requirements.md`, `docs/test-plan.md`, `docs/vv-plan.md`, `docs/standards.md` |

As ISO/IEC/IEEE 26511:2018 requires, each document has an owner and a review point. The maintainers own every document. A pull request that changes behaviour must update the documents that describe that behaviour, and the reviewer checks this with the documentation items in the pull request template (ISO/IEC/IEEE 26513:2017). Before each minor release, every user document is read through against the release.

The user guide follows [Diátaxis](https://diataxis.fr/). Put each new page in the one
part it belongs to, and link it from [docs/guide.md](docs/guide.md):

| Part | Folder | A page there |
|---|---|---|
| Tutorial | `docs/tutorials/` | Teaches a beginner by doing, one path, every step works |
| How-to guide | `docs/how-to/` | Gets one task done, for someone who knows what they want |
| Reference | `docs/reference/` | Describes the window, the chord file or the commands, completely and plainly |
| Explanation | `docs/explanation/` | Says why VibeType works as it does |

Three checks run on every pull request (the `docs` job):

- **markdownlint** checks Markdown structure (`.markdownlint-cli2.yaml`);
- **Vale** checks the house style below (`.vale.ini`, `.vale/styles/VibeType/`);
- **lychee** checks that every link and heading anchor inside the repository exists. Links
  to other sites are checked once a week, so an outage elsewhere never blocks a pull request.

Write in plain English (ISO 24495-1:2023):

- Put the action or fact first.
- Use short sentences and exact numbers.
- Use one term for one thing.
- Leave out jargon.
- Write a space between a number and its unit (`140 ms`).
- Write dates as `YYYY-MM-DD`.

## Security

Never report a vulnerability in a public issue. [SECURITY.md](SECURITY.md) explains how to report one privately.

## Code of conduct

Be kind, be specific, and assume good intent. Maintainers may remove comments or contributions that are abusive.

## Licence

By contributing, you agree that your contribution is licensed under the [MIT License](LICENSE).
