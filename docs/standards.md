# Standards registry

This is the list of every standard and published guideline that VibeType follows.
For each one it gives the exact edition, where it is applied in the project, and whether that work is done yet.
When a document names a standard, it cites the standard as written here, and the first mention links to this page.

**Status**

- **Applied**: the work is done, and something in the repository or in CI enforces it or records it.
- **Planned (step N)**: the work is scheduled. The step numbers come from the delivery plan in [DESIGN.md](../DESIGN.md#delivery).
- **Guide**: we follow the standard as guidance, and we do not claim conformance. Any deliberate exception is recorded with its reason.
- **Not applicable**: the standard was reviewed and does not apply. The reason is given.

The editions were checked on 2026-12-13. A newer edition replaces an older one only through a pull request that updates this page and the documents that cite it.

## 1. Software engineering

| ID | Area | Standard (edition) | Where it is applied | Status |
|---|---|---|---|---|
| STD-12207 | Development process | ISO/IEC/IEEE 12207:2017, *Software life cycle processes* | [CONTRIBUTING.md](../CONTRIBUTING.md#how-our-process-maps-to-isoiecieee-12207) maps our branch, review, CI and release process to its stages | Applied |
| STD-25010 | Product quality | ISO/IEC 25010:2023, *Product quality model* | The quality checklist in the [pull request template](../.github/pull_request_template.md) | Applied |
| STD-29119 | Testing | ISO/IEC/IEEE 29119-1:2022, -2:2021, -3:2021 and -4:2021, *Software testing* | [docs/test-plan.md](test-plan.md); coverage reported in CI | Applied (plan); coverage planned (step 2) |
| STD-1012 | Verification and validation | IEEE 1012-2024, *System, software, and hardware verification and validation* (replaces IEEE 1012-2016) | [docs/vv-plan.md](vv-plan.md), with an integrity level assigned | Applied |
| STD-29148 | Requirements | ISO/IEC/IEEE 29148:2018, *Requirements engineering* | [docs/requirements.md](requirements.md): numbered requirements, each traced to a test and checked in CI | Applied |
| STD-42010 | Architecture | ISO/IEC/IEEE 42010:2022, *Architecture description* | [docs/architecture.md](architecture.md) | Applied |
| STD-CERTC | C safety | SEI CERT C Coding Standard (2016 edition and its current wiki rules) | clang-tidy `cert-*` checks in CI | Planned (step 2) |
| STD-MISRA | C safety | MISRA C:2025 | cppcheck's MISRA add-on in CI. Rules the free add-on cannot check are reviewed by hand. Exceptions go in `docs/deviations.md` | Guide; planned (step 2) |
| STD-CWE | C safety | 2025 CWE Top 25 Most Dangerous Software Weaknesses (MITRE and CISA, published 2025-12-10) | The threat model maps each weakness that applies to the code and test that covers it | Planned (step 2) |
| STD-SSDF | Secure development | NIST SP 800-218, SSDF version 1.1 (2022). Version 1.2 (SP 800-218 Rev. 1) is still a draft and will be adopted once it is final | [SECURITY.md](../SECURITY.md); the practices are mapped in the threat model | Applied (policy); planned (step 2) |
| STD-SCORECARD | Secure development | OpenSSF Scorecard (current checks) | A Scorecard workflow, and every GitHub Action pinned to a commit | Planned (step 2) |
| STD-SLSA | Supply chain | SLSA v1.2, Build track | Each release ships a signed record of how it was built (GitHub artifact attestations) | Planned (step 2) |
| STD-SBOM | Supply chain | CycloneDX 1.6, published as ECMA-424 (1st edition, 2024) | Each release ships a list of every component inside it | Planned (step 2) |
| STD-SEMVER | Release conventions | Semantic Versioning 2.0.0 | Version numbers in `CMakeLists.txt` and on tags | Applied |
| STD-CC | Release conventions | Conventional Commits 1.0.0 | Pull request titles, which become the commit titles on `main`, are checked in CI. This applies from 2026-12-13 on; older commits are left as they are | Applied |
| STD-KAC | Release conventions | Keep a Changelog 1.1.0 | [CHANGELOG.md](../CHANGELOG.md) | Applied |
| STD-8601 | Dates and times | ISO 8601-1:2019 | Dates in the changelog, release notes, exports and logs use YYYY-MM-DD and 24-hour times | Applied |
| STD-MCP | Agent interface | Model Context Protocol | VibeType has no agent interface | Not applicable |

## 2. UI and UX design

| ID | Area | Standard (edition) | Where it is applied | Status |
|---|---|---|---|---|
| STD-HARC | Design system | Harc Design, the Harcorp Industries design system | [DESIGN.md](../DESIGN.md#harc-design) | Planned (steps 3 to 6) |
| STD-WCAG | Accessibility | W3C Web Content Accessibility Guidelines (WCAG) 2.2, level AA, applied to software as [WCAG2ICT](https://www.w3.org/TR/wcag2ict-22/) describes | Contrast, keyboard, focus order, target size (2.5.8) and the rule that colour is never the only signal, each with a test. The window's controls are exposed to screen readers through AccessKit | Planned (step 7) |
| STD-EN549 | Accessibility | ETSI EN 301 549 V4.1.1 (2026-09). The EU's Official Journal still cites V3.2.1 (2021-03) until V4.1.1 is listed there, so VibeType meets both | Clause 11 (software) is checked with the WCAG tests above, plus the user-preference requirements that V4.1.1 adds (reduced motion, contrast) | Planned (step 7) |
| STD-9241-171 | Accessibility | ISO 9241-171:2008, *Guidance on software accessibility* | The accessibility review in [DESIGN.md](../DESIGN.md#accessibility) | Planned (step 7) |
| STD-9241-110 | Interaction | ISO 9241-110:2020, *Interaction principles* | The seven-principle checklist in [DESIGN.md](../DESIGN.md#interaction-principles-iso-9241-1102020), used on every UI pull request | Applied |
| STD-9241-210 | Design process | ISO 9241-210:2019, *Human-centred design for interactive systems* | Personas, key tasks and the design cycle in [DESIGN.md](../DESIGN.md#who-vibetype-is-for) | Applied |
| STD-9241-11 | Usability | ISO 9241-11:2018, *Usability: definitions and concepts* | The usability goals in [DESIGN.md](../DESIGN.md#usability-goals-iso-9241-112018) | Applied |
| STD-9241-112 | Visual presentation | ISO 9241-112:2017, *Principles for the presentation of information* | Type, spacing and alignment rules drawn from Harc Design tokens | Planned (step 3) |
| STD-9241-125 | Visual presentation | ISO 9241-125:2017, *Guidance on visual presentation of information* | The same token rules, plus a CI check that rejects values typed directly into the UI code | Planned (step 3) |
| STD-DTCG | Design tokens | W3C Design Tokens Community Group, *Design Tokens Format Module 2025.10* | The Harc tokens are kept in this format and turned into a C header at build time | Planned (step 3) |
| STD-HIG | Platform conventions | Apple Human Interface Guidelines; Microsoft Fluent 2; GNOME Human Interface Guidelines (current online editions) | Native menus, shortcuts and file dialogs on each system | Planned (step 8) |
| STD-CIE | Charts and colour | CIE 015:2018, *Colorimetry*. Colour maps use the OKLab colour space (Ottosson, 2020) for even steps. Colour-blind safety is checked with the simulation model of Machado, Oliveira and Fernandes (2009) | The stats heatmap, the finger colours and a colour-blind simulation test on screenshots | Planned (steps 6 and 7) |
| STD-80000 | Units on screen | ISO 80000-1:2022 and *The International System of Units (SI)*, 9th edition (BIPM, 2019, with its later updates) | A space between a number and its unit ("140 ms"). Units that are not SI, such as words per minute, are spelled out the first time they appear | Planned (step 6) |

## 3. Documentation

| ID | Area | Standard (edition) | Where it is applied | Status |
|---|---|---|---|---|
| STD-26514 | User information | ISO/IEC/IEEE 26514:2022, *Design and development of information for users* | The documentation plan for each audience in [CONTRIBUTING.md](../CONTRIBUTING.md#documentation) | Applied |
| STD-26513 | User information | ISO/IEC/IEEE 26513:2017, *Testers and reviewers of information for users* | The documentation review checklist in the pull request template | Applied |
| STD-26511 | User information | ISO/IEC/IEEE 26511:2018, *Management of information for users* | Who owns each document, and when it is reviewed, in CONTRIBUTING.md | Applied |
| STD-DIATAXIS | Structure | Diátaxis (a framework, not a formal standard) | `docs/` arranged as tutorials, how-to guides, reference and explanation | Planned (step 9) |
| STD-24495 | Plain language | ISO 24495-1:2023, *Plain language: governing principles and guidelines* | Vale, a prose linter, in CI | Planned (step 9) |
| STD-STE | Controlled English | ASD-STE100 Simplified Technical English, Issue 9 (2025) | Used as a guide for step-by-step instructions | Guide; planned (step 9) |
| STD-MSSTYLE | Style | Microsoft Writing Style Guide (current online edition) | Vale's Microsoft rule package in CI. It was picked over the Google style guide because it matches Harc Design's writing rules | Planned (step 9) |
| STD-NOTATION | Units and notation | ISO 80000-1:2022; SI Brochure, 9th edition; NIST SP 811 (2008 edition) | A lint for units and number formats | Planned (step 9) |
| STD-690 | References | ISO 690:2021, *Guidelines for bibliographic references and citations* | The citation format used on this page and in the other documents | Applied |
| STD-MD | Markdown | CommonMark 0.31.2 and GitHub Flavored Markdown | markdownlint and the lychee link checker in CI | Planned (step 9) |

## Citation format (ISO 690:2021)

A standard is cited as: body, number:year, *title*. A web specification is cited as: body, *title*, version, date. For example:

- INTERNATIONAL ORGANIZATION FOR STANDARDIZATION. ISO 9241-110:2020, *Ergonomics of human-system interaction, Part 110: Interaction principles*. Geneva: ISO, 2020.
- WORLD WIDE WEB CONSORTIUM. *Web Content Accessibility Guidelines (WCAG) 2.2*. W3C Recommendation, 2023-10-05 (updated 2024-12-12). Available from: https://www.w3.org/TR/WCAG22/
