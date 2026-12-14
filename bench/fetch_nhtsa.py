#!/usr/bin/env python3
"""Fetch real crash-test pulses from the NHTSA Vehicle Crash Test Database.

The database is United States government data. For every chosen test this script
keeps the vehicle-mounted accelerometer in X and Y, cuts the window from 50 ms
before impact to 350 ms after it, and writes it as little-endian int16 pairs in
units of 0.01 g. data/nhtsa/manifest.json records where every byte came from.

    python bench/fetch_nhtsa.py            # pick tests and download
    python bench/fetch_nhtsa.py --verify   # re-check committed files against the manifest
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import hashlib
import json
import pathlib
import struct
import sys
import time
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "data" / "nhtsa"
RAW = OUT / "raw"
API = "https://nrd.api.nhtsa.dot.gov/nhtsa/vehicle/api/v1/vehicle-database-test-results"
FS_HZ = 10000
T0_S, T1_S = -0.050, 0.350
QUOTA = {"frontal": 16, "offset": 8, "side_barrier": 10, "side_pole": 8, "rear": 6}
SCAN_FROM, SCAN_TO = 10999, 8000


def get(url: str, tries: int = 4) -> bytes:
    cached = RAW / hashlib.sha256(url.encode()).hexdigest()
    if cached.exists():
        return cached.read_bytes()
    blob = _download(url, tries)
    RAW.mkdir(parents=True, exist_ok=True)
    cached.write_bytes(blob)
    return blob


def _download(url: str, tries: int) -> bytes:
    last: Exception | None = None
    for attempt in range(tries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "research-client/1.0"})
            with urllib.request.urlopen(req, timeout=90) as response:
                return response.read()
        except Exception as exc:  # network errors are retried, then raised
            last = exc
            time.sleep(1.5 * (attempt + 1))
    raise RuntimeError(f"{url}: {last}")


def results(path: str) -> list[dict]:
    return json.loads(get(f"{API}/{path}")).get("results") or []


def classify(detail: dict) -> str | None:
    """Sort a test into a crash family from its published configuration."""
    title = str(detail.get("contractorStudyTitle") or "").upper()
    config = str(detail.get("testConfiguration") or "").upper()
    try:
        angle = float(detail.get("impactAngle"))
    except (TypeError, ValueError):
        angle = None
    if "STATIC" in config or "STATIC" in title:
        return None
    if angle == 180.0 and "IMPACTOR" in config:
        return "rear"  # FMVSS 301 style: a barrier strikes the stationary car from behind
    if "OFFSET" in title or "OVERLAP" in title or "OBLIQUE" in title:
        return "offset"
    if "POLE" in title or "POLE" in config:
        return "side_pole" if angle in (75.0, 90.0, 270.0, 285.0) else None
    if "IMPACTOR" in config and angle in (90.0, 270.0):
        return "side_barrier"
    if config == "VEHICLE INTO BARRIER" and angle == 0.0:
        return "frontal"
    return None


LOCATION_RANK = ["VEHICLE CG", "CENTER OF GRAVITY", "SILL - LEFT REAR", "SILL - RIGHT REAR",
                 "REAR SEAT", "CROSSMEMBER", "SILL", "FLOOR"]


def rank(curve: dict) -> int | None:
    where = f"{curve.get('sensorLocation')} | {curve.get('sensorAttachment')}".upper()
    if any(word in where for word in ("HEAD", "CHEST", "PELVIS", "DUMMY", "BARRIER", "POLE",
                                      "ENGINE", "IMPACTOR")):
        return None
    for index, word in enumerate(LOCATION_RANK):
        if word in where:
            return index
    return None


def vehicle_curves(test_no: int, vehicle_no: int) -> dict[str, list[dict]]:
    curves = results(f"get-instrumentation-info/{test_no}?count=3000")
    out: dict[str, list[dict]] = {"X": [], "Y": []}
    for curve in curves:
        if curve.get("sensorType") != "ACCELEROMETER" or curve.get("vehicleNo") != vehicle_no:
            continue
        axis = str(curve.get("axisDirofSensor", ""))[:1]
        score = rank(curve)
        if axis in out and score is not None and curve.get("dataMeasurementUnits") == "G'S":
            out[axis].append({**curve, "_score": score})
    for axis in out:
        out[axis].sort(key=lambda c: (c["_score"], c["curveNo"]))
    return out


def read_tsv(blob: bytes) -> list[tuple[float, float]]:
    rows = []
    for line in blob.decode("ascii", "replace").splitlines():
        parts = line.split()
        if len(parts) == 2:
            rows.append((float(parts[0]), float(parts[1])))
    return rows


def window(rows: list[tuple[float, float]]) -> list[float] | None:
    """Resample onto the fixed 10 kHz grid by nearest earlier sample."""
    if len(rows) < 100 or rows[0][0] > 0.0 or rows[-1][0] < 0.15:
        return None
    count = int(round((T1_S - T0_S) * FS_HZ))
    out, j = [], 0
    for i in range(count):
        t = T0_S + i / FS_HZ
        while j + 1 < len(rows) and rows[j + 1][0] <= t + 1e-9:
            j += 1
        out.append(rows[j][1] if rows[0][0] <= t <= rows[-1][0] else 0.0)
    return out


def peak_delta_v_kmh(x: list[float], y: list[float]) -> float:
    """Largest change of velocity inside any 150 ms window, both axes combined."""
    n = int(0.150 * FS_HZ)
    best = sx = sy = 0.0
    for i in range(len(x)):
        sx += x[i]
        sy += y[i]
        if i >= n:
            sx -= x[i - n]
            sy -= y[i - n]
        best = max(best, (sx * sx + sy * sy) ** 0.5 * 9.80665 / FS_HZ * 3.6)
    return best


def pick_channel(test_no: int, candidates: list[dict]) -> tuple[dict, list[float], bytes] | None:
    for curve in candidates[:3]:
        detail = results(f"get-instrumentation-detail-info/{curve['curveNo']}/{test_no}")
        if not detail or not detail[0].get("asciiFile"):
            continue
        blob = get(detail[0]["asciiFile"])
        samples = window(read_tsv(blob))
        if samples is None or max(abs(v) for v in samples) > 300:
            continue
        meta = {"curve_no": curve["curveNo"], "location": curve["sensorLocation"],
                "attachment": curve["sensorAttachment"], "url": detail[0]["asciiFile"],
                "source_sha256": hashlib.sha256(blob).hexdigest()}
        return meta, samples, blob
    return None


def plausibility(dv_kmh: float, closing_speed_kmh: float | None) -> str | None:
    """A crash cannot change a car's speed by much more than the speed the two
    things closed at. Above 1.25 times that, plus 3 km/h, the channel is bad."""
    if not closing_speed_kmh or dv_kmh <= 1.25 * closing_speed_kmh + 3:
        return None
    return f"speed change {dv_kmh / closing_speed_kmh:.1f} x closing speed: channel fault"


def mark(record: dict) -> dict:
    reason = plausibility(record["peak_delta_v_150ms_kmh"], record.get("closing_speed_kmh"))
    record.pop("plausible", None)
    record.pop("reason", None)
    if reason:
        record.update(plausible=False, reason=reason)
    return record


def fetch_test(test_no: int, family: str, detail: dict) -> dict | None:
    vehicles = results(f"get-vehicle-info/{test_no}")
    if not vehicles:
        return None
    # The struck or crashed car is the first real vehicle that carries usable sensors.
    for vehicle in sorted(vehicles, key=lambda v: v.get("vehicleNo") or 0):
        # A test barrier is not a car: its pulse is never what a car's computer would feel.
        if str(vehicle.get("vehicleMake") or "").upper() == "NHTSA" or "IMPACTOR" in str(vehicle.get("vehicleModel") or "").upper():
            continue
        curves = vehicle_curves(test_no, vehicle["vehicleNo"])
        axis_main = "Y" if family.startswith("side") else "X"
        axis_other = "X" if axis_main == "Y" else "Y"
        main = pick_channel(test_no, curves[axis_main])
        if main is None:
            continue
        other = pick_channel(test_no, curves[axis_other])
        if other and other[0]["source_sha256"] == main[0]["source_sha256"]:
            continue  # the database holds one signal under both axes: unusable
        samples = {axis_main: main[1], axis_other: other[1] if other else [0.0] * len(main[1])}
        x, y = samples["X"], samples["Y"]
        dv = peak_delta_v_kmh(x, y)
        if not 8.0 <= dv <= 120.0:
            continue  # a channel that integrates to nonsense is a bad sensor, not a crash
        clamp = lambda v: max(-32767, min(32767, int(round(v * 100))))
        payload = b"".join(struct.pack("<hh", clamp(a), clamp(b)) for a, b in zip(x, y))
        (OUT / "pulses").mkdir(parents=True, exist_ok=True)
        (OUT / "pulses" / f"{test_no}.bin").write_bytes(payload)
        channels = {axis_main: main[0]}
        if other:
            channels[axis_other] = other[0]
        return {
            "test_no": test_no, "family": family,
            "title": detail.get("contractorStudyTitle"), "test_type": detail.get("testType"),
            "configuration": detail.get("testConfiguration"), "impact_angle": detail.get("impactAngle"),
            "closing_speed_kmh": detail.get("closingSpeed"), "test_date": str(detail.get("testDate"))[:10],
            "vehicle_no": vehicle["vehicleNo"], "make": vehicle.get("vehicleMake"),
            "model": vehicle.get("vehicleModel"), "model_year": vehicle.get("modelYear"),
            "fs_hz": FS_HZ, "t0_ms": int(T0_S * 1000), "samples": len(x), "scale_g": 0.01,
            "peak_delta_v_150ms_kmh": round(dv, 2), "channels": channels,
            "file": f"pulses/{test_no}.bin", "sha256": hashlib.sha256(payload).hexdigest(),
        }
    return None


def collect() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    chosen: list[dict] = []
    have = {k: 0 for k in QUOTA}

    def probe(test_no: int):
        try:
            detail = results(f"get-test-detail/{test_no}")
            if not detail:
                return None
            family = classify(detail[0])
            if family is None or have[family] >= QUOTA[family]:
                return None
            return fetch_test(test_no, family, detail[0])
        except Exception as exc:
            print(f"  {test_no}: skipped ({str(exc)[:80]})", file=sys.stderr)
            return None

    with cf.ThreadPoolExecutor(max_workers=8) as pool:
        for start in range(SCAN_FROM, SCAN_TO, -16):
            for record in pool.map(probe, range(start, start - 16, -1)):
                if record and have[record["family"]] < QUOTA[record["family"]]:
                    have[record["family"]] += 1
                    chosen.append(record)
                    print(f"{record['test_no']} {record['family']:12s} "
                          f"dv={record['peak_delta_v_150ms_kmh']:6.1f} {record['title'][:60]}", flush=True)
            if all(have[k] >= QUOTA[k] for k in QUOTA):
                break
            write(chosen)
    write(chosen)
    print("counts:", have, "total", len(chosen))


def write(chosen: list[dict]) -> None:
    manifest = {
        "source": "NHTSA Vehicle Crash Test Database, https://www.nhtsa.gov/research-data",
        "licence": "United States government data, public domain",
        "selection_rule": "test numbers scanned from high to low; first tests per family with a "
                          "vehicle-mounted accelerometer whose 150 ms delta-V lies in 8..120 km/h; tests "
                          "whose X and Y files are byte-identical are left out",
        "tests": sorted(map(mark, chosen), key=lambda r: r["test_no"]),
    }
    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n", encoding="utf-8", newline="\n")


def verify() -> int:
    manifest = json.loads((OUT / "manifest.json").read_text(encoding="utf-8"))
    bad = [r["test_no"] for r in manifest["tests"]
           if hashlib.sha256((OUT / r["file"]).read_bytes()).hexdigest() != r["sha256"]]
    print(f"{len(manifest['tests'])} tests, {len(bad)} hash mismatches {bad}")
    return 1 if bad else 0


if __name__ == "__main__":
    args = argparse.ArgumentParser()
    args.add_argument("--verify", action="store_true")
    args.add_argument("--mark", action="store_true", help="apply the plausibility rule to the stored manifest")
    chosen_action = args.parse_args()
    if chosen_action.verify:
        sys.exit(verify())
    if chosen_action.mark:
        path = OUT / "manifest.json"
        manifest = json.loads(path.read_text(encoding="utf-8"))
        manifest["tests"] = [mark(r) for r in manifest["tests"]]
        path.write_text(json.dumps(manifest, indent=1) + "\n", encoding="utf-8", newline="\n")
        for r in manifest["tests"]:
            if r.get("plausible") is False:
                print(r["test_no"], r["reason"], r["peak_delta_v_150ms_kmh"], r["closing_speed_kmh"])
    else:
        collect()
