"""Run the compiled C core on recorded pulses from Python (native build)."""
from __future__ import annotations

import ctypes
import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCES = sorted((ROOT / "core" / "src").glob("*.c"))
LIB = ROOT / "build" / ("bxcore.dll" if sys.platform == "win32" else "libbxcore.so")


def compiler() -> list[str]:
    try:
        import ziglang  # noqa: F401  (a C compiler that installs with pip)
        return [sys.executable, "-m", "ziglang", "cc"]
    except ImportError:
        return ["cc"]


def build() -> pathlib.Path:
    if LIB.exists() and all(s.stat().st_mtime <= LIB.stat().st_mtime for s in SOURCES):
        return LIB
    LIB.parent.mkdir(exist_ok=True)
    exports = ["-rdynamic"] if sys.platform == "win32" else ["-fPIC"]
    subprocess.check_call(compiler() + ["-std=c11", "-O2", "-shared", *exports, f"-I{ROOT / 'core' / 'include'}",
                                        *map(str, SOURCES), "-o", str(LIB), "-lm"])
    return LIB


def load() -> ctypes.CDLL:
    lib = ctypes.CDLL(str(build()))
    lib.bx_lab_run.restype = ctypes.c_char_p
    lib.bx_lab_run.argtypes = [ctypes.c_void_p] + [ctypes.c_int] * 6
    return lib


def run(lib: ctypes.CDLL, pulse: bytes, *, t0_ms: int = -50, reset_ms: int = -1,
        journal: bool = True, desk_up_ms: int = -1000, ask_ms: int = -1) -> dict:
    n = len(pulse) // 4
    buffer = ctypes.create_string_buffer(pulse, len(pulse))
    return json.loads(lib.bx_lab_run(ctypes.addressof(buffer), n, t0_ms, reset_ms, int(journal), desk_up_ms, ask_ms))


def records() -> list[dict]:
    return json.loads((ROOT / "data" / "nhtsa" / "manifest.json").read_text())["tests"]


def pulse_of(record: dict) -> bytes:
    return (ROOT / "data" / "nhtsa" / record["file"]).read_bytes()
