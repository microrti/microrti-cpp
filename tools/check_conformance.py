#!/usr/bin/env python3
# Copyright 2026 The MicroRTI authors. Licensed under the Apache License, Version 2.0 (see LICENSE).
"""Checks docs/CONFORMANCE.md against the tests it cites.

Every link to a file of tests must name a TEST_CASE of that file, every row of a table must cite a test or say
"not tested", every other relative link must lead to a file, and the README must link to the page.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGE = ROOT / "docs" / "CONFORMANCE.md"
LINK = re.compile(r"\[([^\]]+)\]\(([^)\s]+)\)")
TEST_FILE = re.compile(r"_test\.cpp$")
TEST_CASE = re.compile(r'\bTEST_CASE(?:_TEMPLATE|_FIXTURE)?\(\s*(?:\w+\s*,\s*)?"((?:[^"\\]|\\.)*)"')


def tests_of(path, known={}):
    if path not in known:
        known[path] = set(TEST_CASE.findall(path.read_text(encoding="utf-8")))
    return known[path]


def is_test(target):
    return TEST_FILE.search(target) is not None


def main():
    errors = []
    cited = 0
    lines = PAGE.read_text(encoding="utf-8").splitlines()
    for number, line in enumerate(lines, 1):
        links = LINK.findall(line)
        for text, target in links:
            if "://" in target or target.startswith("#"):
                continue
            path = (PAGE.parent / target).resolve()
            if not path.is_file():
                errors.append(f"{number}: {target} does not exist")
            elif is_test(target):
                cited += 1
                if text not in tests_of(path):
                    errors.append(f'{number}: {target} has no test "{text}"')
        header = number < len(lines) and lines[number].startswith("| ---")
        if line.startswith("|") and not line.startswith("| ---") and not header:
            last = line.rstrip().rstrip("|").rsplit("|", 1)[-1].strip()
            if last != "not tested" and not any(is_test(target) for _, target in LINK.findall(last)):
                errors.append(f"{number}: a row without a test")
    if "docs/CONFORMANCE.md" not in (ROOT / "README.md").read_text(encoding="utf-8"):
        errors.append("README.md does not link to docs/CONFORMANCE.md")
    if cited == 0:
        errors.append("no test is cited: the page is not read as it should be")
    for error in errors:
        print(f"docs/CONFORMANCE.md:{error}", file=sys.stderr)
    print(f"docs/CONFORMANCE.md: {cited} citations of tests, {len(errors)} errors")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
