"""The guest service and the crash lab must describe the same car."""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[1]


def test_guest_and_lab_take_the_vehicle_from_the_core():
    for path in ("qnx/ecalld/ecalld.c", "core/src/lab.c"):
        source = (ROOT / path).read_text(encoding="utf-8")
        assert "bx_vehicle_default()" in source, path
        # no second definition: a vehicle written out by hand would start with its VIN
        assert not re.search(r"bx_vehicle_t\s+\w+\s*=\s*\{", source), path
