#!/usr/bin/env python3
"""Checks that every requirement in docs/requirements.md is verified.

Each requirement row must name at least one way it is verified, and each
name must exist: a CTest test (tests/CMakeLists.txt), a CI job
(ci:<job id> in .github/workflows/ci.yml), or a document (doc:<path>).
gap:step N marks verification that is planned but missing; gaps are listed
but do not fail the check. IDs must be unique.

Usage: python3 tools/check_trace.py [repo root]
"""
import glob
import os
import re
import sys


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def ctest_names(root):
    names = set()
    for rel in ("tests/CMakeLists.txt", "CMakeLists.txt", "bench/CMakeLists.txt"):
        path = os.path.join(root, rel)
        if not os.path.exists(path):
            continue
        text = read(path)
        names.update(re.findall(r"vt_add_test\(\s*([A-Za-z0-9_]+)", text))
        names.update(re.findall(r"add_test\(\s*NAME\s+([A-Za-z0-9_]+)", text))
        if rel.startswith("bench/"):  # benchmarks CI runs directly
            names.update(re.findall(r"add_executable\(\s*(bench_[A-Za-z0-9_]+)", text))
    return names


def ci_jobs(root):
    """Job IDs of every workflow, so `ci:<job>` may name any of them."""
    jobs = set()
    for path in sorted(glob.glob(os.path.join(root, ".github", "workflows", "*.yml"))):
        jobs |= workflow_jobs(read(path))
    return jobs


def workflow_jobs(text):
    jobs = set()
    in_jobs = False
    for line in text.splitlines():
        if re.match(r"^jobs:\s*$", line):
            in_jobs = True
            continue
        if in_jobs:
            if re.match(r"^\S", line):
                break
            m = re.match(r"^  ([A-Za-z0-9_-]+):\s*$", line)
            if m:
                jobs.add(m.group(1))
    return jobs


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(
        os.path.dirname(os.path.abspath(__file__)))
    tests = ctest_names(root)
    jobs = ci_jobs(root)
    text = read(os.path.join(root, "docs/requirements.md"))
    errors, gaps, seen = [], [], set()
    count = 0
    for line in text.splitlines():
        m = re.match(r"^\|\s*(VT-REQ-[A-Z]+-\d{3})\s*\|(.*)\|\s*([TAID])\s*\|(.*)\|\s*$", line)
        if not m:
            if re.match(r"^\|\s*VT-REQ-", line):
                errors.append("malformed row: " + line.strip())
            continue
        rid, verified = m.group(1), m.group(4)
        count += 1
        if rid in seen:
            errors.append(rid + ": duplicate ID")
        seen.add(rid)
        refs = [r.strip() for r in verified.split(",") if r.strip()]
        real = 0
        for ref in refs:
            if ref.startswith("gap:"):
                gaps.append("%s: %s" % (rid, ref[4:].strip()))
            elif ref.startswith("ci:"):
                if ref[3:] in jobs:
                    real += 1
                else:
                    errors.append("%s: no CI job '%s'" % (rid, ref[3:]))
            elif ref.startswith("doc:"):
                if os.path.exists(os.path.join(root, ref[4:])):
                    real += 1
                else:
                    errors.append("%s: no document '%s'" % (rid, ref[4:]))
            elif ref in tests:
                real += 1
            else:
                errors.append("%s: no CTest test '%s'" % (rid, ref))
        if real == 0 and not any(r.startswith("gap:") for r in refs):
            errors.append(rid + ": nothing verifies it")
    print("%d requirements, %d CTest tests, %d CI jobs" % (count, len(tests), len(jobs)))
    if gaps:
        print("Planned verification (gaps, %d):" % len(gaps))
        for g in gaps:
            print("  " + g)
    if count == 0:
        errors.append("no requirements found")
    for e in errors:
        print("error: " + e)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
