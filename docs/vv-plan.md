# Verification and validation plan

This plan follows IEEE 1012-2024, *IEEE Standard for System, Software, and Hardware Verification and Validation*, which replaces IEEE 1012-2016.
*Verification* asks whether VibeType is built right: does each work product meet its requirements? *Validation* asks whether it is the right product: does it meet the needs of the people in [DESIGN.md](../DESIGN.md#who-vibetype-is-for)?

## 1. Integrity levels

IEEE 1012-2024 sets the rigour of V&V by an integrity level from 1 (lowest) to 4 (highest), chosen from the consequence of a failure and how likely it is. VibeType assigns a level to each part.

| Part | Worst credible failure | Consequence | Likelihood without V&V | Integrity level |
|---|---|---|---|---|
| Chord engine and input backends (`vt_core` engine, `vt_platform`) | Keystrokes lost, reordered or sent when not asked for, in any app | Major: data entered wrongly anywhere, possibly unnoticed | Occasional | **3** |
| Control channel and import gating (`ipc.c`, `config_edit.c`, `interop.c`) | Another local user controls VibeType; a shared chord file runs a command | Major: the security of the user's account | Occasional | **3** |
| Installers and update (`install/`, `update.c`) | A tampered or broken build is installed | Major: the security of the user's account | Remote | **3** |
| Service and command line (other parts of `vt_service`) | Status wrong, reload missed | Moderate | Occasional | **2** |
| Window (`vt_ui_core`, `vibetype-ui`) | Wrong display; a control is unusable | Moderate; for keyboard-only and screen-reader users, the window is unusable | Occasional | **2** |
| Practice, speed test, statistics | Wrong score or count | Minor | Occasional | **1** |

The window counts as level 2 because of accessibility: for some users a control they cannot reach is a full failure.

## 2. Independence

VibeType is maintained by a small team, so there is no separate V&V organisation. Independence comes from three sources:

- **Technical independence:** automated checks the author cannot skip. These are CI on three systems, sanitizers, static analysis, the traceability check and the term guard.
- **Managerial independence:** a change merges into `main` only after a maintainer who did not write it approves it.
- **Release independence:** a release needs the maintainers' explicit approval of the exact commit.

## 3. V&V tasks by life-cycle activity

The minimum tasks for each integrity level. Each task names its output.

| Activity | Task | Level 1 | Level 2 | Level 3 | Output |
|---|---|---|---|---|---|
| Concept | Check that the need fits a persona and a task | ✓ | ✓ | ✓ | DESIGN.md, the issue |
| Requirements | Check that each requirement is singular, verifiable and traced | ✓ | ✓ | ✓ | requirements.md, `check_trace.py` |
| Requirements | Analyse hazards and threats | | ✓ | ✓ | [threat-model.md](threat-model.md) |
| Design | Check the design against the architecture and its decisions | | ✓ | ✓ | architecture.md, review |
| Design | Review the interface (control protocol, chord file format) for compatibility | | | ✓ | Review notes in the pull request |
| Implementation | Compile with all warnings as errors | ✓ | ✓ | ✓ | CI build |
| Implementation | Static analysis: CERT C, MISRA C:2025 guide, CWE Top 25 | | ✓ | ✓ | The `static-analysis` CI job, [deviations.md](deviations.md) |
| Implementation | Code review by someone other than the author | ✓ | ✓ | ✓ | Pull request approval |
| Test | Unit and integration tests for each requirement | ✓ | ✓ | ✓ | CTest |
| Test | Boundary, error and state-transition tests (see the test plan) | | ✓ | ✓ | CTest |
| Test | Memory and undefined-behaviour checks | | ✓ | ✓ | The sanitizers job |
| Test | End-to-end tests through the real operating system | | | ✓ | The end-to-end tests |
| Test | Coverage measurement and review | | | ✓ | The `coverage` CI job |
| Installation | Install, run, update and uninstall on each system | | ✓ | ✓ | The install-test job |
| Installation | Verify release signatures, checksums and build records | | | ✓ | The release workflow: checksums, SBOM and signed build provenance |
| Validation | Check screenshots and the demo against the design and the usability goals | | ✓ | ✓ | Screenshots in the pull request |
| Validation | Accessibility checks: keyboard, screen reader, contrast | | ✓ | ✓ | `test_a11y`, `tools/gen_tokens.py`; VoiceOver, Narrator and Orca by hand before each release ([accessibility.md](accessibility.md)) |
| Operation | Monitor reported problems; `vibetype doctor` | ✓ | ✓ | ✓ | Issues |
| Maintenance | Repeat the tasks for the level of each part a change touches | ✓ | ✓ | ✓ | As above |

## 4. Anomalies

An anomaly is anything that differs from a requirement or an expectation. It is recorded as an issue with its severity (see the [test plan](test-plan.md#8-defects-and-regressions)). Critical and major anomalies block a release.

## 5. Reporting

The V&V result of each change is its CI run and its review. The result of each release is its release workflow run plus the changelog entry. Maintainers review this plan at each minor release and whenever a part changes integrity level.
