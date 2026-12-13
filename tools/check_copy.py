#!/usr/bin/env python3
"""House style for everything a reader sees: no long dashes, no emoji, no hype."""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
TARGETS = [ROOT / "README.md", ROOT / "DESIGN.md", *sorted((ROOT / "docs").rglob("*.md")),
           *sorted((ROOT / "web" / "src").rglob("*.ts*")), ROOT / "web" / "index.html",
           *sorted((ROOT / "codelab").rglob("*.md"))]
BANNED = ["revolutionary", "seamless", "cutting-edge", "cutting edge", "world-class", "military-grade", "zero-trust",
          "bulletproof", "nanosecond", "fictional", "fiction"]
CHARS = re.compile("[–—\U0001F300-\U0001FAFF☀-➿]")


def main() -> int:
    bad = []
    words = re.compile(r"\b(" + "|".join(map(re.escape, BANNED)) + r")\b", re.I)
    for path in TARGETS:
        if not path.exists():
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for hit in [*CHARS.findall(line), *words.findall(line)]:
                bad.append(f"{path.relative_to(ROOT)}:{number}: {ascii(hit)}")
    print("\n".join(bad) if bad else f"copy check: {len(TARGETS)} files clean")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
