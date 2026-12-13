# Deviations from coding standards

VibeType's C code is checked against the SEI CERT C Coding Standard (2016 edition, with the rules on the CERT wiki), with clang-tidy's `cert-*`, `bugprone-*` and `clang-analyzer-*` checks. CI fails on any finding (see `.clang-tidy` and the `static-analysis` job). MISRA C:2025 is followed as guidance, not claimed in full; cppcheck's MISRA report is published with every CI run for review.

This page lists every check that is turned off, and why. It follows MISRA Compliance:2020's idea of a *deviation record*: what is not followed, where, why, and what makes it safe.

## Checks turned off for the whole code

| ID | Check | Standard | Reason | What keeps it safe |
|---|---|---|---|---|
| D-01 | `clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling` | CERT STR07-C (a recommendation) | It asks for the C11 Annex K `_s` functions (`memcpy_s`, `snprintf_s`). These are optional in C11, and glibc and macOS do not have them, so code using them would not build on two of VibeType's three systems | Every copy is bounded: `snprintf` with the buffer size, `memcpy` with a length checked beforehand. AddressSanitizer runs every test |
| D-02 | `clang-analyzer-optin.performance.Padding` | None (performance) | Suggests reordering struct fields to save bytes. Not a safety rule | None |
| D-03 | `bugprone-easily-swappable-parameters` | None (style) | Flags any function with two neighbouring parameters of the same type, which is most of C | Parameter names, and tests for each function |
| D-04 | `bugprone-narrowing-conversions` | CERT INT31-C | The compiler already enforces this: every build uses `-Wconversion -Werror` (GCC, Clang) and `/W4 /WX` (MSVC). The extra findings were value-preserving ASCII arithmetic such as `(char)(c - 'A' + 'a')` | Compiler warnings as errors |
| D-05 | `bugprone-casting-through-void` | None (style) | The SIMD code casts through `void *` on purpose, to load key sets with unaligned vector loads (`_mm256_loadu_si256`), and the window passes key sets through opaque byte arrays | `test_simd` compares every SIMD path with the scalar code on random input |
| D-06 | `bugprone-multi-level-implicit-pointer-conversion` | None (style) | Flags `free(char **)` and D-Bus calls that take the address of a string, which are correct C | AddressSanitizer |
| D-07 | `bugprone-assignment-in-if-condition` | None (style) | `if ((p = strchr(s, '\n')))` is idiomatic C; the compiler already asks for the second pair of brackets (`-Wparentheses`) | Compiler warnings as errors |
| D-08 | `bugprone-branch-clone` | None (style) | Flags tables written as `if`/`switch` branches where two entries have the same value (for example two keys at the same keyboard position) | Tests of those tables |
| D-09 | LeakSanitizer: allocations inside `libfontconfig.so` (`tests/lsan.supp`, `test_fonts` only) | None | fontconfig parses its configuration once and keeps it, with its caches, for the life of the process; it has no safe way to release them while other code may use it | Only that library's allocations are suppressed, only for the test that loads it; leaks in VibeType's own code still fail |

`cert-dcl51-cpp` is also off: it is the C++ version of the reserved-identifier rule, and VibeType is written in C. Reserved identifiers (CERT DCL37-C) are checked, with an allow-list for the names that POSIX and X11 define and that a program must use as they are: `_GNU_SOURCE`, `_POSIX_C_SOURCE`, `_XOPEN_SOURCE`, `_DEFAULT_SOURCE`, `_DARWIN_C_SOURCE` and `_XDisplay`.

## Linking

| ID | What | Where | Reason | What keeps it safe |
|---|---|---|---|---|
| L-01 | Two copies of Rust's `rust_eh_personality` in one program | `cmake/UiDeps.cmake`, programs that link AccessKit | AccessKit and wgpu-native are both prebuilt Rust static libraries, and each includes Rust's unwinding personality routine, the one Rust runtime symbol whose name carries no hash. On Linux, AccessKit's copy is made weak with `objcopy`, so wgpu-native's is used. The MSVC linker has no such switch, so on Windows those programs link with `/FORCE:MULTIPLE` and keep the first copy, wgpu-native's. macOS's linker accepts the pair as it is | Both copies implement the platform's unwinding ABI, which Rust keeps stable, and a Rust panic that reaches a C function in either library aborts rather than unwinding into VibeType (the rule since Rust 1.81). Only the programs that link AccessKit are affected, and the same code links without the switch on Linux and macOS, so a real duplicate symbol would still fail there. `test_a11y` runs the AccessKit code on all three systems |

## Writing

The documents follow the Microsoft Writing Style Guide (STD-MSSTYLE) through Vale's Microsoft package, except where a standard ranked above it says otherwise.

| ID | Rule turned off | Standard that wins | Reason | What keeps it consistent |
|---|---|---|---|---|
| W-01 | `Microsoft.Contractions` (use *don't*, *can't*) | ASD-STE100 (STD-STE) | Simplified Technical English does not allow contractions, because readers who are not native speakers find the full forms easier. VibeType writes *do not* and *cannot* | None needed: no rule asks for contractions, and the full forms are used throughout |
| W-02 | `Microsoft.Quotes` (punctuation inside quotation marks) | British English, the language of VibeType's documents | British usage puts a full stop or comma inside the quotation marks only when it belongs to the quoted text. A quoted command or message must not gain punctuation it does not have | Quoted window text and commands go in code spans where possible |

## Single findings accepted in the code

Each is marked `NOLINTNEXTLINE(check)` next to a comment that says why.

| Check | Where | Why it is safe |
|---|---|---|
| `cert-env33-c` (calls the command processor) | `src/daemon/cli.c`: starting, and uninstalling, the service | Fixed commands to the system's service manager; any path in a command is refused if it contains a quote |
| `cert-env33-c` | `src/daemon/update.c`: `vibetype update` | Fixed `curl` commands, HTTPS only; the release tag must be exactly `vN.N.N` and the install folder free of quotes ([threat model](threat-model.md) T-09) |
| `cert-env33-c` | `src/platform/linux/xkb_map.c` | A fixed `gsettings` query |
| `cert-env33-c` | `src/platform/posix/spawn.c` | Runs a command from the user's own chord file: that is what a shell action is. Imported chord files cannot add one without the user's consent (T-04) |
| `clang-analyzer-security.ArrayBound` | Read loops in `ipc.c`, `sys.c`, `actions_linux.c`, `spawn.c` | The analyzer cannot follow the loop invariant `len + 1 <= cap`: the buffer always grows by at least 4097 bytes before 4096 are read |
| `clang-analyzer-security.ArrayBound` | `dict.c` and `sys.c` (end of a read), `config_edit.c` (import blocks), `app.c` (drill list) | The index was checked just before, or is bounded by how the array was sized; each comment says how |
| `clang-analyzer-optin.core.EnumCastOutOfRange` | `src/ui/gpu.c` | `webgpu.h`'s own `WGPU_VERTEX_ATTRIBUTE_INIT` leaves the format at 0; VibeType sets every format before use |

## Ignored return values (CERT ERR33-C)

ERR33-C asks that the result of every library call that can fail is checked. Where VibeType ignores a result on purpose, the call is cast to `(void)` as the rule's exception ERR33-C-EX1 allows. This is done only where a failure cannot change what VibeType does next:

- `snprintf` into a buffer whose size is passed, where a shortened message is acceptable;
- `fprintf` and `fflush` to the terminal or the log;
- `fclose` on a file opened for **reading** (for files that are written, `ferror` and `fclose` are always checked);
- `remove` of a file that is about to be replaced, or of a temporary file after an error that is already being reported;
- writes in the developer tools under `tools/`, which only make demo files.

## Review

Any new deviation is added here in the same pull request, and a reviewer must agree with it.
