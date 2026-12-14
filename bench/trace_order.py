#!/usr/bin/env python3
"""One reset run with the kernel trace logger on. Commits only the order of the call service's own events.

    python bench/trace_order.py          (image ~/bxwork/boot-trace, built with --trace)

Writes evidence/counted-2/trace-order.txt. No time from the trace is kept.
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import pathlib
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / "bench"), str(ROOT / "tools")]

from redact_timing import collapse, events  # noqa: E402
from run_matrix import Run, incidents  # noqa: E402

READ = "traceprinter -f /dev/shmem/boot.kev 2>/dev/null | grep USR"


def capture(run: Run) -> list[str]:
    """Waits for the logger to finish its window, then reads our events back inside the guest."""
    end = time.time() + 180
    while "tracelogger" in run.sh("pidin -f N | grep tracelogger | grep -v grep", 60):
        if time.time() > end:
            raise RuntimeError("tracelogger did not finish")
        time.sleep(5)
    return collapse(events(run.sh(READ, 300).splitlines()))


def main() -> int:
    run = Run("boot-trace", ROOT / ".private" / "trace")
    run.policy = True
    try:
        run.guest.start()
        run.boot()
        run.online()
        run.replay("10662.bin")
        if not run.guest.wait_for("ecalld: journalled", 0, 30):
            raise RuntimeError("no trigger")
        before = capture(run)
        mark = run.guest.reset()
        run.desk.start()
        run.boot(mark)
        if not run.delivered(mark):
            raise RuntimeError("not delivered")
        after = capture(run)
        one = len(incidents(run.desk.events())) == 1
    finally:
        run.guest.stop()
        run.desk.stop()
    if not (one and "journalled" in before and "resumed" in after and "delivered" in after):
        print("before:", before, "after:", after, "one incident:", one)
        return 1
    lines = ["Order of the call service's kernel trace events on one run: image boot-secure with the trace logger,",
             "record 10662, reset right after the journal write. Times removed by tools/redact_timing.py.", "",
             "Trace taken before the reset:", *[f"  {n}. {e}" for n, e in enumerate(before, 1)], "",
             "Trace taken after the reset (same journal disk, one incident at the desk):",
             *[f"  {n}. {e}" for n, e in enumerate(after, 1)]]
    target = ROOT / "evidence" / "counted-2" / "trace-order.txt"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(target.read_text(encoding="utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
