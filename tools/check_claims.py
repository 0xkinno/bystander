#!/usr/bin/env python3
"""Recounts every number the README states, from the raw result files.

A checked number is written in the README as <!--=key-->value<!--/-->. The value for each key is worked out here from
the evidence folders and result files, not from docs/FACTS.json. Exit code 1 on any difference.
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
MARK = re.compile(r"<!--=([^>]*?)-->(.*?)<!--/-->", re.S)


def load(path: pathlib.Path):
    return json.loads(path.read_text(encoding="utf-8"))


def campaign(name: str) -> list[dict]:
    return [load(p) for p in sorted((ROOT / "evidence" / name).glob("*/meta.json"))]


def count(runs: list[dict], image: str, row: str) -> str:
    chosen = [m for m in runs if m["image"] == image and m["row"] == row]
    if not chosen:
        raise KeyError(f"no runs of {image} {row}")
    return f"{sum(m['verdict'] == 'PASS' for m in chosen)} of {len(chosen)}"


def value(key: str) -> str:
    """qnx1|qnx2.<image>.<row>, qnx1|qnx2.runs|void|refused|accepted, host.<row>, records, tests.c,
    noncrash.recorded|synthetic|minutes|calls"""
    part = key.split(".")
    if part[0] in ("qnx1", "qnx2"):
        runs = campaign("counted-1" if part[0] == "qnx1" else "counted-2")
        if part[1] == "runs":
            return str(len(runs))
        if part[1] == "void":
            return str(sum(m["verdict"] == "VOID" for m in runs))
        if part[1] in ("refused", "accepted"):  # forged attempts, in the image named next
            said = next(m["guest_said"] for m in runs if m["row"] == "F11" and m["image"] == part[2])
            return str(sum(int(re.search(rf"(\d+) {part[1]}", line)[1]) for line in said if "tried" in line))
        return count(runs, part[1], part[2])
    if part[0] == "host":
        row = load(ROOT / "docs" / "results" / "host_matrix.json")["rows"][part[1]]
        return f"{row['exactly_one_incident']} of {row['runs']}"
    if key == "records":
        return str(len(load(ROOT / "data" / "nhtsa" / "manifest.json")["tests"]))
    if key == "tests.c":
        source = (ROOT / "core" / "tests" / "test_core.c").read_text(encoding="utf-8")
        return str(len(re.findall(r"^    RUN\(", source, re.M)))
    if part[0] == "noncrash":
        data = load(ROOT / "docs" / "results" / "noncrash.json")
        return str({
            "recorded": data["recorded"]["events"],
            "synthetic": data["synthetic"]["events"],
            "minutes": round(sum(t["minutes"] for t in data["whole_trips"]), 1),
            "calls": data["recorded"]["called"] + data["synthetic"]["called"]
                     + sum(t["axis_pairs_that_called"] for t in data["whole_trips"]),
        }[part[1]])
    raise KeyError(f"unknown key {key}")


def site_facts() -> int:
    """The site's pages print web/src/data/facts.json; its fault tables must agree with the evidence."""
    facts, wrong = load(ROOT / "web" / "src" / "data" / "facts.json"), 0
    for block, name in (("qnx", "qnx1"), ("qnx2", "qnx2")):
        for row in (facts.get(block) or {}).get("rows", []):
            found = count(campaign("counted-1" if name == "qnx1" else "counted-2"), row["image"], row["row"])
            if found != f"{row['passed']} of {row['runs']}":
                wrong += 1
                print(f"[MISMATCH] site {name} {row['image']} {row['row']}: page shows {row['passed']} of "
                      f"{row['runs']}, the files give {found}")
    for name, row in facts["host"]["rows"].items():
        if value(f"host.{name}") != f"{row['exactly_one_incident']} of {row['runs']}":
            wrong += 1
            print(f"[MISMATCH] site host {name} differs from docs/results/host_matrix.json")
    if not wrong:
        print("[ok] site fault tables match the result files")
    return wrong


def main() -> int:
    text = (ROOT / "README.md").read_text(encoding="utf-8")
    marks = MARK.findall(text)
    bad = 0
    for key, stated in marks:
        try:
            found = value(key)
        except (KeyError, StopIteration, OSError) as error:
            found = f"not found ({error})"
        ok = stated == found
        bad += not ok
        print(f"[{'ok' if ok else 'MISMATCH'}] {key}: README says {stated!r}, the files give {found!r}")
    if not marks:
        print("[MISMATCH] README.md has no checked numbers")
        return 1
    total = len(campaign("counted-1")) + len(campaign("counted-2"))
    for label, pattern, found in (("badge: guest runs", r"QNX%20guest%20runs-(\d+)", str(total)),
                                  ("badge: C tests", r"C%20tests-(\d+)", value("tests.c"))):
        stated = re.search(pattern, text)
        ok = bool(stated) and stated[1] == found
        bad += not ok
        print(f"[{'ok' if ok else 'MISMATCH'}] {label}: README says {stated and stated[1]!r}, the files give {found!r}")
    bad += site_facts()
    print(f"{len(marks) - bad} of {len(marks)} stated numbers match the result files")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
