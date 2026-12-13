#!/usr/bin/env python3
"""Run the crash trigger over real driving that is not a crash. None may call.

Recordings: "Driving Events Dataset", Zenodo record 6570972, CC BY 4.0: three
trips in a passenger car, smartphone linear acceleration, labelled events that
include aggressive braking, turns and lane changes. The phone's orientation is
not published, so every pair of its three axes is tried as the horizontal
plane, and a trigger on any pair counts.

    python -m bench.noncrash --fetch    download, cut the labelled events, score
    python -m bench.noncrash            score the committed event windows
"""
from __future__ import annotations

import argparse
import bisect
import csv
import ctypes
import hashlib
import json
import math
import pathlib
import struct
import urllib.request

from bench import lab

ROOT = pathlib.Path(__file__).resolve().parents[1]
DIR = ROOT / "data" / "noncrash"
RAW = DIR / "raw"
BASE = "https://zenodo.org/api/records/6570972/files/{}/content"
FILES = [f"Linear_Acceleration_{i}.csv" for i in (1, 2, 3)] + [f"Labeled_events_{i}.csv" for i in (1, 2, 3)]
PAIRS = ((0, 1), (0, 2), (1, 2))
PAD_S = 1.0
SCALE = 0.01  # m/s^2 per count


def scan(lib, rows: list[tuple[float, float, float]], fs: float) -> tuple[int, float]:
    calls, peak = 0, 0.0
    for a, b in PAIRS:
        flat = (ctypes.c_float * (2 * len(rows)))()
        for i, row in enumerate(rows):
            flat[2 * i] = row[a]
            flat[2 * i + 1] = row[b]
        value = ctypes.c_double()
        calls += lib.bx_lab_scan(flat, len(rows), fs, ctypes.byref(value)) > 0
        peak = max(peak, value.value)
    return calls, peak


def fetch(lib) -> None:
    RAW.mkdir(parents=True, exist_ok=True)
    for name in FILES:
        if not (RAW / name).exists():
            urllib.request.urlretrieve(BASE.format(name), RAW / name)
    events, trips = [], []
    (DIR / "events").mkdir(parents=True, exist_ok=True)
    for trip in (1, 2, 3):
        source = (RAW / f"Linear_Acceleration_{trip}.csv").read_bytes()
        table = [tuple(map(float, r)) for r in list(csv.reader(source.decode().splitlines()))[1:]]
        times = [r[0] for r in table]
        rows = [r[1:4] for r in table]
        fs = (len(times) - 1) / (times[-1] - times[0])
        calls, peak = scan(lib, rows, fs)
        trips.append({"trip": trip, "minutes": round((times[-1] - times[0]) / 60, 1), "fs_hz": round(fs, 2),
                      "axis_pairs_that_called": calls, "peak_delta_v_150ms_kmh": round(peak, 2),
                      "source_sha256": hashlib.sha256(source).hexdigest()})
        labels = list(csv.DictReader((RAW / f"Labeled_events_{trip}.csv").read_text(encoding="utf-8").splitlines()))
        for number, label in enumerate(labels):
            # Label times are on the video clock; timesync is its offset to the sensor clock.
            start = float(label["start"]) + float(label["timesync"]) - PAD_S
            end = float(label["end"]) + float(label["timesync"]) + PAD_S
            i, j = bisect.bisect_left(times, start), bisect.bisect_right(times, end)
            if j - i < 100:
                start, end = float(label["start"]) - PAD_S, float(label["end"]) + PAD_S
                i, j = bisect.bisect_left(times, start), bisect.bisect_right(times, end)
            if j - i < 100:
                continue
            payload = b"".join(struct.pack("<hhh", *(max(-32767, min(32767, round(v / SCALE))) for v in r))
                               for r in rows[i:j])
            name = f"events/t{trip}e{number:03d}.bin"
            (DIR / name).write_bytes(payload)
            events.append({"file": name, "trip": trip, "label": label["event"], "samples": j - i,
                           "fs_hz": round(fs, 2), "sha256": hashlib.sha256(payload).hexdigest()})
    manifest = {"source": "Driving Events Dataset, https://zenodo.org/records/6570972", "licence": "CC BY 4.0",
                "scale_ms2": SCALE, "whole_trips": trips, "events": events}
    (DIR / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n", encoding="utf-8", newline="\n")


def synthetic() -> list[tuple[str, float, list[tuple[float, float, float]]]]:
    """Jolts no public recording here contains. Labelled as synthetic wherever shown."""
    fs = 10000.0

    def half_sine(peak_g: float, ms: float) -> list[tuple[float, float, float]]:
        n = int(fs * ms / 1000)
        pulse = [(-peak_g * 9.80665 * math.sin(math.pi * i / n), 0.0, 0.0) for i in range(n)]
        return [(0.0, 0.0, 0.0)] * 500 + pulse + [(0.0, 0.0, 0.0)] * 3000

    out = []
    for g in (10, 20, 30, 40):
        out.append((f"door slam {g} g 4 ms", fs, half_sine(g, 4)))
    for g in (3, 5, 8):
        out.append((f"pothole {g} g 18 ms", fs, half_sine(g, 18)))
    for g in (2, 3, 4):
        out.append((f"kerb strike {g} g 40 ms", fs, half_sine(g, 40)))
    for g in (0.8, 1.0, 1.2):
        out.append((f"emergency braking {g} g 2 s", fs, [(-g * 9.80665, 0.0, 0.0)] * 2000 + [(0.0, 0.0, 0.0)] * 100))
    return out


def score(lib) -> dict:
    manifest = json.loads((DIR / "manifest.json").read_text())
    by_label: dict[str, dict] = {}
    for event in manifest["events"]:
        payload = (DIR / event["file"]).read_bytes()
        assert hashlib.sha256(payload).hexdigest() == event["sha256"], event["file"]
        rows = [tuple(v * manifest["scale_ms2"] for v in r) for r in struct.iter_unpack("<hhh", payload)]
        calls, peak = scan(lib, rows, event["fs_hz"])
        label = event["label"].strip()
        label = "non-aggressive event" if label.startswith("evento") else label
        row = by_label.setdefault(label, {"events": 0, "called": 0, "peak_delta_v_150ms_kmh": 0.0})
        row["events"] += 1
        row["called"] += calls > 0
        row["peak_delta_v_150ms_kmh"] = round(max(row["peak_delta_v_150ms_kmh"], peak), 2)
    jolts = []
    for name, fs, rows in synthetic():
        calls, peak = scan(lib, rows, fs)
        jolts.append({"name": name, "called": int(calls > 0), "peak_delta_v_150ms_kmh": round(peak, 2)})
    return {
        "recorded": {"events": sum(r["events"] for r in by_label.values()),
                     "called": sum(r["called"] for r in by_label.values()), "by_label": by_label},
        "whole_trips": manifest["whole_trips"],
        "synthetic": {"events": len(jolts), "called": sum(j["called"] for j in jolts), "rows": jolts},
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fetch", action="store_true")
    args = parser.parse_args()
    lib = lab.load()
    lib.bx_lab_scan.restype = ctypes.c_int
    lib.bx_lab_scan.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_double, ctypes.c_void_p]
    if args.fetch:
        fetch(lib)
    result = score(lib)
    out = ROOT / "docs" / "results" / "noncrash.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(result, indent=1) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps({k: result[k] for k in ("recorded", "whole_trips")}, indent=1))
    print("synthetic:", result["synthetic"]["events"], "called", result["synthetic"]["called"])


if __name__ == "__main__":
    main()
