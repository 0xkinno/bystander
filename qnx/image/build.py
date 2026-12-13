#!/usr/bin/env python3
"""Builds Bystander's QNX 8.0 image for QEMU x86_64 with mkqnximage, on a Windows host.

    python qnx/image/build.py --out DIR [--layout boot|conventional] [--journal on|off]

  boot          the services live in the boot image and start before disks are mounted
  conventional  the same programs live on /system and start after the rest of the system
  --journal off the ablation: the call service writes nothing down

Compile first (make -C qnx). QNX_SDP names the SDP (default ~/qnx800).
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import argparse
import os
import pathlib
import shutil
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[2]
SDP = pathlib.Path(os.environ.get("QNX_SDP", pathlib.Path.home() / "qnx800"))
PROGRAMS = ("ecalld", "modemd", "gnssd", "rcmsim", "ecallctl", "ivisim")


def path(p: pathlib.Path) -> str:
    return p.resolve().as_posix()


def entry(name: str, source: pathlib.Path, perms: int = 755) -> str:
    return f"[uid=0 gid=0 perms={perms}] {name}={path(source)}"


def snippets(layout: str, journal: bool) -> dict[str, str]:
    build = ROOT / "qnx" / "build" / "x86_64"
    target = SDP / "target" / "qnx" / "x86_64"
    records = sorted((ROOT / "web" / "public" / "pulses").glob("*.bin"))
    for required in [build / p for p in PROGRAMS] + records[:1]:
        if not required.is_file():
            raise SystemExit(f"missing {required}")

    data = [entry("track.csv", ROOT / "data" / "gnss" / "track.csv", 444)]
    data += [entry(r.name, r, 444) for r in records]
    libraries = [entry("libham.so.2", target / "usr" / "lib" / "libham.so.2")]
    ham = entry("ham", target / "usr" / "sbin" / "ham")
    flags = "" if journal else " -n"

    if layout == "boot":
        xml = (ROOT / "qnx" / "image" / "slm-bystander.xml").read_text(encoding="utf-8")
        if not journal:
            xml = xml.replace("<SLM:command>/proc/boot/ecalld</SLM:command>",
                              "<SLM:command>/proc/boot/ecalld</SLM:command>\n    <SLM:args>-n</SLM:args>")
        launch = ROOT / "qnx" / "build" / f"slm-{'on' if journal else 'off'}.xml"
        launch.write_text(xml, encoding="utf-8", newline="\n")
        ifs = [entry(p, build / p) for p in PROGRAMS] + libraries + data + [ham]
        ifs += [entry("slm", target / "usr" / "sbin" / "slm"),
                entry("libexpat.so.2", target / "usr" / "lib" / "libexpat.so.2"),
                entry("slm-bystander.xml", launch, 444)]
        return {
            "ifs_files.custom": "\n".join(ifs) + "\n",
            "ifs_start.custom": "/proc/boot/slm -R 120/min /proc/boot/slm-bystander.xml &\n",
            "system_files.custom": "",
            "post_start.custom": "",
        }

    system = [entry(f"bin/{p}", build / p) for p in PROGRAMS]
    system += [entry("bin/ham", target / "usr" / "sbin" / "ham"),
               entry("lib/libham.so.2", target / "usr" / "lib" / "libham.so.2")]
    system += [entry(f"etc/bystander/{e.split('] ')[1].split('=')[0]}",
                     pathlib.Path(e.rsplit("=", 1)[-1]), 444) for e in data]
    start = [
        "/system/bin/ham",
        "/system/bin/modemd &",
        "/system/bin/gnssd -f /system/etc/bystander/track.csv &",
        f"/system/bin/ecalld{flags} &",
        "/system/bin/rcmsim -d /system/etc/bystander &",
    ]
    return {
        "ifs_files.custom": "",
        "ifs_start.custom": "",
        "system_files.custom": "\n".join(system) + "\n",
        "post_start.custom": "\n".join(start) + "\n",
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("--layout", choices=("boot", "conventional"), default="boot")
    parser.add_argument("--journal", choices=("on", "off"), default="on")
    args = parser.parse_args()

    # mkqnximage keeps an image it thinks is current, so every build starts from nothing.
    shutil.rmtree(args.out / "output", ignore_errors=True)
    directory = args.out / "local" / "snippets"
    directory.mkdir(parents=True, exist_ok=True)
    for name, text in snippets(args.layout, args.journal == "on").items():
        (directory / name).write_text(text, encoding="utf-8", newline="\n")

    command = (f'call "{SDP / "qnxsdp-env.bat"}" >nul && mkqnximage --noprompt --force --type=qemu --arch=x86_64 '
               '--graphics=no --hostname=bystander --cpu=4 --ram=2G '
               + ("--proc='procnto-smp-instr -P 22' " if args.layout == "boot" else "") + "--build")
    done = subprocess.run(f'cmd /s /c "{command}"', cwd=args.out, capture_output=True, text=True, errors="replace")
    (args.out / "mkqnximage.log").write_text(done.stdout + done.stderr, encoding="utf-8")
    image = args.out / "output" / "ifs.bin"
    if done.returncode or not image.is_file():
        print((done.stdout + done.stderr)[-3000:])
        raise SystemExit(f"image build failed ({done.returncode})")
    print(f"built {image} ({image.stat().st_size} bytes), layout {args.layout}, journal {args.journal}")


if __name__ == "__main__":
    main()
