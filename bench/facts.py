#!/usr/bin/env python3
"""Every published number comes from here. Writes docs/FACTS.json from the
committed result files; --check fails if the committed file is out of date."""
from __future__ import annotations

import argparse
import collections
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
RESULTS = ROOT / "docs" / "results"
EVIDENCE = ROOT / "evidence"
IMAGES = ("boot", "nojournal", "conventional")
IMAGES2 = ("boot-secure", "conventional-journal", "boot-secure-open", "boot-nopolicy-open")
ROW_TEXT = {
    "F0": "no fault",
    "F1": "infotainment program killed at the trigger",
    "F2": "infotainment program saturates the processors and asks for priority 63",
    "F3": "reset right after the journal write; desk unreachable until after the reset",
    "F4": "reset after the desk received the call, before it answered",
    "F5": "emulator killed (power cut) after the journal write",
    "F6": "call service killed",
    "F7": "call service stopped, as if hung",
    "F8": "desk unreachable for 20 s",
    "F9": "desk asks for new data",
    "F10": "every sensor frame damaged",
    "F11": "infotainment user tries 100 times to send a call itself",
    "F13": "second impact 3 s after the first",
    "F14": "manual SOS",
    "F15": "restarted with the system file system wiped",
    "F16": "system start-up hangs after the reset",
    "F4k": "reset while the kernel holds the call service, INVITE out and unanswered",
    "F6k": "call service killed while the kernel holds it, INVITE out and unanswered",
}
ROW_TEXT2 = {**ROW_TEXT, "F11": "infotainment forges 100 calls and 100 SOS presses, paths world writable"}


def load(path: pathlib.Path):
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else None


def row_order(row: str) -> tuple[int, str]:
    digits = re.match(r"F(\d+)(.*)", row)
    return int(digits[1]), digits[2]


def qnx_runs(campaign: str, images: tuple[str, ...], text: dict[str, str]) -> dict | None:
    """Tallies the verdict files of one counted QNX campaign."""
    metas = [load(p) for p in sorted((EVIDENCE / campaign).glob("*/meta.json"))]
    if not metas:
        return None
    tally: dict = collections.defaultdict(collections.Counter)
    for m in metas:
        tally[m["image"], m["row"]][m["verdict"]] += 1
    order = sorted(tally, key=lambda k: (images.index(k[0]), row_order(k[1])))
    out = {
        "campaign": campaign,
        "runs": len(metas),
        "void": sum(m["verdict"] == "VOID" for m in metas),
        "run_again_after_void": sum(m["attempt"] > 1 for m in metas),
        "rows": [{"image": i, "row": r, "description": text[r], "runs": sum(tally[i, r].values()),
                  "passed": tally[i, r]["PASS"]} for i, r in order],
    }
    forged = {m["image"]: {"said": m["guest_said"], "kernel": m.get("kernel_said", []), "incidents_at_desk": m["incidents_at_desk"]}
              for m in metas if m["row"] == "F11" and "incidents_at_desk" in m}
    if forged:
        out["forgery"] = forged
    states = collections.Counter(m["kernel_state"] for m in metas if m.get("kernel_state"))
    if states:
        out["kernel_states"] = dict(sorted(states.items()))
    return out


def facts() -> dict:
    manifest = load(ROOT / "data" / "nhtsa" / "manifest.json")
    host = load(RESULTS / "host_matrix.json")
    noncrash = load(RESULTS / "noncrash.json")
    families = collections.Counter(t["family"] for t in manifest["tests"])
    h = host["rows"]
    injected = ("H0", "H1", "H2", "H3", "H4")
    return {
        "crash_records": len(manifest["tests"]),
        "crash_families": dict(sorted(families.items())),
        "records_flagged_implausible": [t["test_no"] for t in manifest["tests"] if t.get("plausible") is False],
        "tests": {"c_unit": len(re.findall(r"^    RUN\(", (ROOT / "core" / "tests" / "test_core.c").read_text(encoding="utf-8"), re.M))},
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
        "qnx": qnx_runs("counted-1", IMAGES, ROW_TEXT),
        "qnx2": qnx_runs("counted-2", IMAGES2, ROW_TEXT2),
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
