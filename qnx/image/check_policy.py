#!/usr/bin/env python3
"""Fails if one of the security rules written at the top of bystander.secpol is lost.

    python qnx/image/check_policy.py [POLICY]

Reads the policy text only, so it runs without the SDP. secpolcompile, run by the
image build, is what checks the syntax.
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import collections
import pathlib
import re
import sys

POLICY = pathlib.Path(__file__).with_name("bystander.secpol")
SERVICES = ("ecall_t", "modem_t", "gnss_t", "rcm_t", "ham_t")
NAMES = {"/dev/ecall/trigger": "ecall_t", "/dev/ecall/status": "ecall_t", "/dev/ecall/incident": "ecall_t",
         "/dev/modem0": "modem_t", "/dev/gnss": "gnss_t", "/dev/rcm": "rcm_t"}
FORBIDDEN_FOR_INFOTAINMENT = ("priority", "spawn", "mem_phys", "settypeid", "io", "interrupt", "signal",
                              "xprocess_debug")
OWN_USER = "710"  # it may give up root for this user and nothing else


class Policy:
    def __init__(self, text: str):
        text = re.sub(r"#[^\n]*", "", text)
        self.connect: dict[str, set[str]] = collections.defaultdict(set)   # target -> sources
        self.abilities: dict[str, set[str]] = collections.defaultdict(set)  # type -> ability names
        self.settype: dict[str, set[str]] = collections.defaultdict(set)    # target type -> who may set it
        self.values: dict[tuple[str, str], set[str]] = collections.defaultdict(set)
        self.attach: dict[str, set[str]] = collections.defaultdict(set)     # path -> types
        for source, target in re.findall(r"\ballow\s+(\w+)\s+(\w+):channel\s+connect\s*;", text):
            self.connect[target].add(source)
        for source, body in re.findall(r"\ballow\s+(\w+)\s+self:ability\s*\{([^}]*)\}", text):
            for item in body.split():
                name, _, values = item.partition(":")
                self.abilities[source].add(name)
                self.values[source, name] |= set(filter(None, values.split(","))) or {"any"}
                for value in filter(None, values.split(",")):
                    if name == "channel_connect":
                        self.connect[value].add(source)
                    if name == "settypeid":
                        self.settype[value].add(source)
        for source, body in re.findall(r"\ballow_attach\s+(\w+)\s*(\{[^}]*\}|[^;{]+);", text):
            for path in body.strip("{}").split():
                self.attach[path.split(":", 1)[-1]].add(source)


def problems(text: str) -> list[str]:
    p = Policy(text)
    bad = []
    for target in ("modem_t", "gnss_t"):
        if p.connect[target] != {"ecall_t"}:
            bad.append(f"rule 1: connections to {target} come from {sorted(p.connect[target])}, not only ecall_t")
    if p.connect["ecall_t"] != {"rcm_t", "tech_t"}:
        bad.append(f"rule 2: connections to ecall_t come from {sorted(p.connect['ecall_t'])}, not rcm_t and tech_t")
    for name, owner in NAMES.items():
        if p.attach[name] != {owner}:
            bad.append(f"rule 3: {name} may be attached by {sorted(p.attach[name])}, not only {owner}")
    held = [a for a in FORBIDDEN_FOR_INFOTAINMENT if a in p.abilities["ivi_t"]]
    if held:
        bad.append(f"rule 4: ivi_t holds {held}")
    for name in ("setuid", "setgid"):
        if name in p.abilities["ivi_t"] and p.values["ivi_t", name] != {OWN_USER}:
            bad.append(f"rule 4: ivi_t may {name} to {sorted(p.values['ivi_t', name])}, not only {OWN_USER}")
    reached = [t for t in SERVICES + ("slm_t",) if "ivi_t" in p.connect[t]]
    if reached:
        bad.append(f"rule 4: ivi_t may connect to {reached}")
    if "signal" not in p.abilities["ham_t"]:
        bad.append("rule 5: ham_t may not signal a hung service")
    for service in SERVICES:
        if p.settype[service] != {"slm_t"}:
            bad.append(f"rule 5: {service} may be set by {sorted(p.settype[service])}, not only slm_t")
    return bad


def main() -> int:
    path = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else POLICY
    bad = problems(path.read_text(encoding="utf-8"))
    for line in bad:
        print(line)
    print(f"{path.name}: {'FAILED, ' + str(len(bad)) + ' rule(s) broken' if bad else 'all five rules hold'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
