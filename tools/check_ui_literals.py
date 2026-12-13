#!/usr/bin/env python3
"""Keeps colours in the window's code coming from the design tokens.

A colour written as numbers (VT_RGBA(24, 24, 27, 255)) instead of a token
(HARC_COLOR_BG, or a theme field set from one) is counted in every file of
src/ui. design/literal-baseline.json holds the count each file may have.
A pull request may lower a count and must then lower the baseline too; it
may never raise one. When every count is 0 the baseline file is deleted and
any literal colour fails.

    python3 tools/check_ui_literals.py            check (CI)
    python3 tools/check_ui_literals.py --update   write the current counts
                                                  (only if none went up)
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASELINE = os.path.join(ROOT, "design", "literal-baseline.json")
LITERAL = re.compile(r"\bVT_RGBA\(\s*[0-9]")


def counts():
    out = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "src", "ui", "*.[cm]"))):
        rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
        with open(path, encoding="utf-8") as f:
            n = sum(1 for line in f if LITERAL.search(line) and "NOLINT-TOKENS" not in line)
        if n:
            out[rel] = n
    return out


def main():
    now = counts()
    base = {}
    if os.path.exists(BASELINE):
        with open(BASELINE, encoding="utf-8") as f:
            base = json.load(f)["files"]
    up = {k: (base.get(k, 0), v) for k, v in now.items() if v > base.get(k, 0)}
    down = {k: (v, now.get(k, 0)) for k, v in base.items() if now.get(k, 0) < v}
    for k, (was, is_) in sorted(up.items()):
        print(f"FAIL {k}: {is_} literal colours, the baseline allows {was}. Use a token from "
              f"src/ui/harc_tokens.h (design/tokens.json).")
    if "--update" in sys.argv[1:]:
        if up and os.path.exists(BASELINE):  # the first run creates it
            return 1
        if now:
            with open(BASELINE, "w", encoding="utf-8", newline="\n") as f:
                json.dump({"$description": "Literal colours left in src/ui, per file. "
                           "Only ever goes down: see tools/check_ui_literals.py.",
                           "files": now}, f, indent=2)
                f.write("\n")
        elif os.path.exists(BASELINE):
            os.remove(BASELINE)
        print(f"baseline: {sum(now.values())} literal colours in {len(now)} files")
        return 0
    for k, (was, is_) in sorted(down.items()):
        print(f"FAIL {k}: down from {was} to {is_}; lower the baseline too: "
              f"python3 tools/check_ui_literals.py --update")
    print(f"{sum(now.values())} literal colours in src/ui (baseline {sum(base.values())})")
    return 1 if up or down else 0


if __name__ == "__main__":
    sys.exit(main())
