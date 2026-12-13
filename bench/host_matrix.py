#!/usr/bin/env python3
"""Every real crash record under each fault the host build can express.

This exercises the portable core (trigger, journal, encoder, state machine) on
a PC with a simulated car, network and desk. It is not a QNX result and is
never reported as one; the QNX campaign is bench/run_matrix.py.
"""
from __future__ import annotations

import json
import pathlib

from bench import lab

ROOT = pathlib.Path(__file__).resolve().parents[1]

# name, description, options relative to the trigger instant, passes when
CASES = [
    ("H0", "no fault", {}),
    ("H1", "reset 10 ms after the trigger, before anything is sent", {"reset_after": 10}),
    ("H2", "reset while the desk's answer is in flight", {"reset_after": 280}),
    ("H3", "reset after delivery", {"reset_after": 900}),
    ("H4", "desk unreachable for the first 4 s", {"desk_up_ms": 4000}),
]
ABLATIONS = [("A-journal", "journal removed, reset 10 ms after the trigger", {"reset_after": 10, "journal": False})]


def run_case(lib, record, options, trigger_ms):
    kwargs = {"journal": options.get("journal", True)}
    if "reset_after" in options:
        kwargs["reset_ms"] = trigger_ms + options["reset_after"]
    if "desk_up_ms" in options:
        kwargs["desk_up_ms"] = options["desk_up_ms"]
    return lab.run(lib, lab.pulse_of(record), **kwargs)


def main() -> None:
    lib = lab.load()
    records = lab.records()
    rows = {name: {"description": d, "runs": 0, "exactly_one_incident": 0, "no_incident": 0,
                   "two_or_more": 0, "misses": []} for name, d, _ in CASES + ABLATIONS}
    per_test = []
    for record in records:
        base = lab.run(lib, lab.pulse_of(record))
        entry = {"test_no": record["test_no"], "trigger_ms": base["trigger_ms"],
                 "injury_band": base["injury_band"], "outcomes": {}}
        for name, _, options in CASES + ABLATIONS:
            result = run_case(lib, record, options, base["trigger_ms"])
            row = rows[name]
            row["runs"] += 1
            key = {0: "no_incident", 1: "exactly_one_incident"}.get(result["incidents"], "two_or_more")
            row[key] += 1
            if key != "exactly_one_incident":
                row["misses"].append(record["test_no"])
            entry["outcomes"][name] = {"incidents": result["incidents"], "attempts": result["attempts"]}
        per_test.append(entry)
    out = ROOT / "docs" / "results" / "host_matrix.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"where": "host build of core/, simulated car, network and desk",
                               "records": len(records), "rows": rows, "per_test": per_test}, indent=1) + "\n",
                   encoding="utf-8", newline="\n")
    for name, row in rows.items():
        print(f"{name:10s} {row['exactly_one_incident']:3d}/{row['runs']}  {row['description']}")


if __name__ == "__main__":
    main()
