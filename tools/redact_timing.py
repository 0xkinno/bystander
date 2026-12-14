#!/usr/bin/env python3
"""Keeps the order of this project's kernel trace events and removes every time.

    traceprinter -f FILE.kev | python tools/redact_timing.py

traceprinter lines carry clock counts. Only the text the call service itself inserted is kept, numbered in the order
the kernel recorded it, so nothing that could be read as a QNX timing is left.
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import re
import sys

EVENTS = ("armed", "resumed", "journalled", "incident_updated", "invite_sent", "invite_send_failed", "not_acknowledged",
          "delivered", "new_msd_sent", "closed")


def events(lines) -> list[str]:
    found = []
    for line in lines:
        if "USR" not in line:
            continue
        match = next((word for word in EVENTS if re.search(rf"\b{word}\b", line)), None)
        if match:
            found.append(match)
    return found


def collapse(names: list[str]) -> list[str]:
    """One line for a run of the same event: how often a retry fired would say how long it went on."""
    out: list[str] = []
    for name in names:
        if out and out[-1].split(" ")[0] == name:
            out[-1] = f"{name} (repeated)"
        else:
            out.append(name)
    return out


if __name__ == "__main__":
    for number, name in enumerate(collapse(events(sys.stdin)), 1):
        print(f"{number}. {name}")
