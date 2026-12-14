#!/usr/bin/env python3
"""The pass rules may only ever be added to.

Every committed version of docs/PREREG.md must begin with the whole of the version before it, and so must the file as
it is now. Needs the full git history.
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
FILE = "docs/PREREG.md"


def git(*args: str) -> str:
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, encoding="utf-8").stdout


def main() -> int:
    commits = git("log", "--reverse", "--format=%h", "--", FILE).split()
    versions = [(c, git("show", f"{c}:{FILE}")) for c in commits]
    versions.append(("the working copy", (ROOT / FILE).read_text(encoding="utf-8")))
    for (before, old), (after, new) in zip(versions, versions[1:]):
        if not new.replace("\r\n", "\n").startswith(old.replace("\r\n", "\n").rstrip("\n")):
            print(f"[MISMATCH] {FILE}: {after} changes text that {before} had already registered")
            return 1
    print(f"[ok] {FILE}: {len(commits)} committed version(s), each only adds to the one before")
    return 0


if __name__ == "__main__":
    sys.exit(main())
