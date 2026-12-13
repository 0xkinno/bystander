#!/usr/bin/env python3
"""Every published number comes from here. Writes docs/FACTS.json from the
committed result files; --check fails if the committed file is out of date."""
from __future__ import annotations

import argparse
import collections
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
RESULTS = ROOT / "docs" / "results"


def load(path: pathlib.Path):
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else None


def facts() -> dict:
    manifest = load(ROOT / "data" / "nhtsa" / "manifest.json")
    host = load(RESULTS / "host_matrix.json")
    noncrash = load(RESULTS / "noncrash.json")
    qnx = load(RESULTS / "qnx_matrix.json")
    families = collections.Counter(t["family"] for t in manifest["tests"])
    h = host["rows"]
    injected = ("H0", "H1", "H2", "H3", "H4")
    return {
        "crash_records": len(manifest["tests"]),
        "crash_families": dict(sorted(families.items())),
        "host": {
            "runs": sum(h[k]["runs"] for k in injected),
            "exactly_one": sum(h[k]["exactly_one_incident"] for k in injected),
            "fault_cases": len(injected),
            "rows": {k: {x: h[k][x] for x in ("description", "runs", "exactly_one_incident", "no_incident", "two_or_more")}
                     for k in h},
        },
        "noncrash": {
            "recorded_events": noncrash["recorded"]["events"],
            "recorded_events_that_called": noncrash["recorded"]["called"],
            "driving_minutes": round(sum(t["minutes"] for t in noncrash["whole_trips"]), 1),
            "driving_calls": sum(t["axis_pairs_that_called"] for t in noncrash["whole_trips"]),
            "hardest_peak_kmh": max(t["peak_delta_v_150ms_kmh"] for t in noncrash["whole_trips"]),
            "synthetic_events": noncrash["synthetic"]["events"],
            "synthetic_events_that_called": noncrash["synthetic"]["called"],
        },
        "qnx": qnx,
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    text = json.dumps(facts(), indent=1) + "\n"
    target = ROOT / "docs" / "FACTS.json"
    if args.check:
        if not target.exists() or target.read_text(encoding="utf-8") != text:
            sys.exit("docs/FACTS.json does not match the result files; run python -m bench.facts")
        print("FACTS.json matches the result files")
    else:
        target.write_text(text, encoding="utf-8", newline="\n")
        print(text)
