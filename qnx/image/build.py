#!/usr/bin/env python3
"""Builds Bystander's QNX 8.0 image for QEMU x86_64 with mkqnximage.

    python qnx/image/build.py --out DIR [--layout boot|conventional] [--journal on|off]
                              [--secpol secure|open|none] [--policy FILE]

  boot          the services and the modem link live in the boot image and start before disks are mounted
  conventional  the same programs live on /system and start after the rest of the system
  --journal off the ablation: the call service writes nothing down
  --secpol      secure enforces the policy (default), open lets secpolgenerate record one, none has none
  --monitor     also record policy refusals with secpolmonitor (the forgery rows)
  --trace       also start tracelogger before the services (order of events only, never timings)
  --desk IP     send the call to another SIP server instead of the host at 10.0.2.2

Compile first (make -C qnx). QNX_SDP names the SDP (default ~/qnx800). Every image also carries the
step that lets a test hang the system start-up after a reset.
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SDP = pathlib.Path(os.environ.get("QNX_SDP", pathlib.Path.home() / "qnx800"))
PROGRAMS = ("ecalld", "modemd", "gnssd", "rcmsim", "ecallctl", "ivisim", "bxhold")
TYPES = {"ham": "ham_t", "modemd": "modem_t", "gnssd": "gnss_t", "ecalld": "ecall_t", "rcmsim": "rcm_t"}
PRIORITY_CAP = "procnto-smp-instr -P 22"
HUNG_FLAG = "/data/var/ivi-state-damaged"
# Stands in for an infotainment launcher that hangs on state damaged by the crash.
HANG_STEP = [f"if [ -e {HUNG_FLAG} ]; then",
             "  echo 'infotainment: start-up hung on damaged state'",
             "  waitfor /dev/shmem/never-created 100000",
             "fi"]


def path(p: pathlib.Path) -> str:
    return p.resolve().as_posix()


def entry(name: str, source: pathlib.Path, perms: int = 755) -> str:
    return f"[uid=0 gid=0 perms={perms}] {name}={path(source)}"


def inline(name: str, lines: list[str], perms: int = 555) -> str:
    return f"[uid=0 gid=0 perms={perms}] {name} = {{\n" + "\n".join(lines) + "\n}"


def as_type(secure: bool, type_name: str) -> str:
    return f"on -T {type_name} " if secure else ""


def slm_xml(journal: bool, secpol: str, desk: str | None, open_paths: bool = False) -> str:
    xml = (ROOT / "qnx" / "image" / "slm-bystander.xml").read_text(encoding="utf-8")
    args = {"ecalld": " ".join(a for a in ("" if journal else "-n", "-w" if open_paths else "") if a),
            "modemd": " ".join(a for a in (f"-h {desk}" if desk else "", "-w" if open_paths else "") if a)}
    for name, type_name in TYPES.items():
        command = f"<SLM:command>/proc/boot/{name}</SLM:command>"
        extra = ""
        if args.get(name):
            extra += f"\n    <SLM:args>{args[name]}</SLM:args>"
        if secpol != "none":
            extra += f"\n    <SLM:type>{type_name}</SLM:type>"
        xml = xml.replace(command, command + extra)
    return xml


def link_script(secure: bool) -> list[str]:
    """The modem link, brought up from the boot image with a fixed address: no system disk needed."""
    script = [
        "#!/bin/sh",
        "waitfor /dev/shmem/pci-ready 60",
        as_type(secure, "random_t") + "random -U 22:22 -s /dev/shmem/random-seed",
        "waitfor /dev/random 30",
        as_type(secure, "io_sock_t") + "io-sock -m phy -m pci -d vtnet_pci",
        "waitfor /dev/socket 30",
        "if_up -p -r 20 vtnet0",
        "ifconfig vtnet0 10.0.2.15 netmask 255.255.255.0 up",
    ]
    return script


def snippets(layout: str, journal: bool, secpol: str, trace: bool, desk: str | None,
             open_paths: bool = False, monitor: bool = False) -> dict[str, str]:
    build = ROOT / "qnx" / "build" / "x86_64"
    target = SDP / "target" / "qnx" / "x86_64"
    records = sorted((ROOT / "web" / "public" / "pulses").glob("*.bin"))
    for required in [build / p for p in PROGRAMS] + records[:1]:
        if not required.is_file():
            raise SystemExit(f"missing {required}")
    secure = secpol != "none"

    data = [entry("track.csv", ROOT / "data" / "gnss" / "track.csv", 444)]
    data += [entry(r.name, r, 444) for r in records]
    tracing = []
    if trace:
        tracing = [entry("tracelogger", target / "usr" / "sbin" / "tracelogger"),
                   entry("traceprinter", target / "usr" / "bin" / "traceprinter"),
                   entry("libtracelog.so.1", target / "lib" / "libtracelog.so.1")]
    flags = "" if journal else " -n"
    modem_flags = f" -h {desk}" if desk else ""

    if layout == "boot":
        launch = ROOT / "qnx" / "build" / f"slm-{'on' if journal else 'off'}-{secpol}{'-open' if open_paths else ''}.xml"
        launch.write_text(slm_xml(journal, secpol, desk, open_paths), encoding="utf-8", newline="\n")
        ifs = [entry(p, build / p) for p in PROGRAMS] + data + tracing
        ifs += [entry("libham.so.2", target / "usr" / "lib" / "libham.so.2"),
                entry("ham", target / "usr" / "sbin" / "ham"),
                entry("slm", target / "usr" / "sbin" / "slm"),
                entry("libexpat.so.2", target / "usr" / "lib" / "libexpat.so.2"),
                entry("slm-bystander.xml", launch, 444)]
        # What the call needs to leave the car, taken off the system disk into the boot image.
        ifs += [entry("random", target / "usr" / "sbin" / "random"),
                entry("io-sock", target / "sbin" / "io-sock"),
                entry("ifconfig", target / "sbin" / "ifconfig"),
                entry("if_up", target / "usr" / "sbin" / "if_up"),
                entry("mods-pci.so", target / "lib" / "dll" / "mods-pci.so"),
                entry("mods-phy.so", target / "lib" / "dll" / "mods-phy.so"),
                entry("devs-vtnet_pci.so", target / "lib" / "dll" / "devs-vtnet_pci.so"),
                inline("bxlink.sh", link_script(secure))]
        start = []
        if trace:
            start.append(as_type(secure, "trace_t") + "tracelogger -n 0 -s 90 -f /dev/shmem/boot.kev &")
        if monitor and secure:
            ifs.append(entry("secpolmonitor", target / "bin" / "secpolmonitor"))
            start.append("on -T mon_t secpolmonitor -a -O -p -r -o /dev/shmem/mon.txt &")
        start.append(as_type(secure, "slm_t") + "/proc/boot/slm -R 120/min /proc/boot/slm-bystander.xml &")
        start.append(as_type(secure, "link_t") + "ksh /proc/boot/bxlink.sh &")
        return {
            "ifs_files.custom": "\n".join(ifs) + "\n",
            "ifs_start.custom": "\n".join(start) + "\n",
            "system_files.custom": "",
            "post_start.custom": "\n".join(HANG_STEP) + "\n",
        }

    system = [entry(f"bin/{p}", build / p) for p in PROGRAMS]
    system += [entry("bin/ham", target / "usr" / "sbin" / "ham"),
               entry("lib/libham.so.2", target / "usr" / "lib" / "libham.so.2")]
    system += [entry(f"etc/bystander/{e.split('] ')[1].split('=')[0]}",
                     pathlib.Path(e.rsplit("=", 1)[-1]), 444) for e in data]
    # The same modem link script as the boot image, started here with everything else.
    system.append(inline("bin/bxlink.sh", link_script(secure)))
    start = HANG_STEP + [
        as_type(secure, "link_t") + "ksh /system/bin/bxlink.sh &",
        as_type(secure, "ham_t") + "/system/bin/ham",
        as_type(secure, "modem_t") + f"/system/bin/modemd{modem_flags} &",
        as_type(secure, "gnss_t") + "/system/bin/gnssd -f /system/etc/bystander/track.csv &",
        as_type(secure, "ecall_t") + f"/system/bin/ecalld{flags} &",
        as_type(secure, "rcm_t") + "/system/bin/rcmsim -d /system/etc/bystander &",
    ]
    return {
        "ifs_files.custom": "",
        "ifs_start.custom": "",
        "system_files.custom": "\n".join(system) + "\n",
        "post_start.custom": "\n".join(start) + "\n",
    }


def take_link_from_system(out: pathlib.Path) -> None:
    """The image's own link script starts random and the network, so the standard start-up must not."""
    startup = out / "output" / "build" / "startup.sh"
    text = startup.read_text(encoding="utf-8")
    text, random_lines = re.subn(r"(?m)^.*\brandom (?:-t \S+ )?-U .*$", "# random: started from the boot image", text)
    text, socket_lines = re.subn(r"(?m)^.*\bio-sock(?:-diag)? -m .*$", "waitfor /dev/socket 30", text)
    text, net_lines = re.subn(r"(?m)^start_net\.sh$", "# network: configured from the boot image", text)
    text, pci = re.subn(r'(?m)^(echo "---> Starting fsevmgr")', r"echo ready >/dev/shmem/pci-ready\n\1", text)
    if (random_lines, socket_lines, net_lines, pci) != (1, 1, 1, 1):
        raise SystemExit(f"startup.sh is not as expected: {(random_lines, socket_lines, net_lines, pci)}")
    startup.write_text(text, encoding="utf-8", newline="\n")


def in_sdp(command: str, cwd: pathlib.Path, extra: dict[str, str] | None = None) -> subprocess.CompletedProcess:
    """Runs a command with the SDP's environment, on Windows or Linux."""
    if sys.platform == "win32":
        line = f'call "{SDP / "qnxsdp-env.bat"}" >nul && {command}'
        return subprocess.run(f'cmd /s /c "{line}"', cwd=cwd, env={**os.environ, **(extra or {})},
                              capture_output=True, text=True, errors="replace")
    line = f'source "{SDP / "qnxsdp-env.sh"}" >/dev/null && {command}'
    return subprocess.run(["bash", "-c", line], cwd=cwd, env={**os.environ, **(extra or {})},
                          capture_output=True, text=True, errors="replace")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("--layout", choices=("boot", "conventional"), default="boot")
    parser.add_argument("--journal", choices=("on", "off"), default="on")
    parser.add_argument("--secpol", choices=("secure", "open", "none"), default="secure")
    parser.add_argument("--policy", type=pathlib.Path, default=ROOT / "qnx" / "image" / "bystander.secpol")
    parser.add_argument("--trace", action="store_true")
    parser.add_argument("--monitor", action="store_true",
                        help="boot layout, test only: record the policy refusals in /dev/shmem/mon.txt")
    parser.add_argument("--open-paths", action="store_true",
                        help="boot layout, test only: modem and trigger paths are 0666, so only the policy refuses")
    parser.add_argument("--desk", help="address of the SIP server the modem sends to")
    args = parser.parse_args()
    if args.secpol == "secure" and not args.policy.is_file():
        raise SystemExit(f"--secpol secure needs a policy file, none at {args.policy}")

    # mkqnximage keeps an image it thinks is current, so every build starts from nothing.
    shutil.rmtree(args.out / "output", ignore_errors=True)
    directory = args.out / "local" / "snippets"
    directory.mkdir(parents=True, exist_ok=True)
    for name, text in snippets(args.layout, args.journal == "on", args.secpol, args.trace, args.desk, args.open_paths, args.monitor).items():
        (directory / name).write_text(text, encoding="utf-8", newline="\n")

    # The .bat wrapper passes arguments through a shell, hence the single quotes.
    command = ("mkqnximage --noprompt --force --type=qemu --arch=x86_64 --graphics=no --hostname=bystander "
               f"--cpu=4 --ram=2G --proc='{PRIORITY_CAP}' --secpol={'no' if args.secpol == 'none' else args.secpol} ")
    command += (f"--policy={path(args.policy)} " if args.secpol != "none" and args.policy.is_file()
                else "--policy=none ")
    done = in_sdp(command + "--build", args.out)
    log = done.stdout + done.stderr
    if done.returncode == 0:
        take_link_from_system(args.out)
        # mkifs searches MKFS_PATH; this is the value mkqnximage itself gives it.
        repo = path(SDP / "target" / "qnx")
        search = os.pathsep.join([f"{repo}/x86_64", f"{repo}/x86_64/boot/sys", repo, "."])
        done = in_sdp("mkifs -v output/build/ifs.build output/ifs.bin", args.out, {"MKFS_PATH": search})
        log += done.stdout + done.stderr
    (args.out / "mkqnximage.log").write_text(log, encoding="utf-8")
    image = args.out / "output" / "ifs.bin"
    if done.returncode or not image.is_file():
        print(log[-3000:])
        raise SystemExit(f"image build failed ({done.returncode})")
    if PRIORITY_CAP not in (args.out / "output" / "build" / "ifs.build").read_text(encoding="utf-8"):
        raise SystemExit("the priority cap is missing from the built image")
    print(f"built {image} ({image.stat().st_size} bytes): layout {args.layout}, journal {args.journal}, "
          f"secpol {args.secpol}")


if __name__ == "__main__":
    main()
