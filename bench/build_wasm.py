#!/usr/bin/env python3
"""Compiles core/src to the WebAssembly module the site runs (web/public/core.wasm).

    python -m bench.build_wasm
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import subprocess

from bench.lab import ROOT, SOURCES, compiler

EXPORTS = ("bx_lab_run", "bx_lab_pulse_buffer", "bx_lab_pulse_capacity")


def main() -> None:
    target = ROOT / "web" / "public" / "core.wasm"
    subprocess.check_call(compiler() + [
        "-target", "wasm32-wasi", "-mexec-model=reactor", "-std=c11", "-Oz", "-s",
        f"-I{ROOT / 'core' / 'include'}", *map(str, SOURCES), "-o", str(target),
        *[f"-Wl,--export={name}" for name in EXPORTS], "-lm"])
    print(f"built {target.relative_to(ROOT)}, {target.stat().st_size} bytes")


if __name__ == "__main__":
    main()
