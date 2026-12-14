#!/usr/bin/env python3
"""One QNX guest under QEMU: a root shell on the serial port and the QEMU monitor for resets.

Software emulation (TCG), user-mode networking (the guest reaches the host desk at
10.0.2.2:5060/udp), and a second raw disk that holds the crash journal. The image
disk is opened as a snapshot, so every run starts from the same bytes; the journal
disk is a file of its own and survives resets.

    python qnx/run/guest.py IMAGE_DIR          boots and prints the console

QEMU names qemu-system-x86_64 (default ~/qemu/qemu-system-x86_64.exe).
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import os
import pathlib
import socket
import subprocess
import sys
import threading
import time

QEMU = os.environ.get("QEMU", str(pathlib.Path.home() / "qemu" / "qemu-system-x86_64.exe"))
# Two guests can run side by side if the second is given other ports.
SERIAL_PORT = int(os.environ.get("BX_SERIAL", 5520))
MONITOR_PORT = int(os.environ.get("BX_MONITOR", 5521))
QNX6_SYSTEM = 0xB2  # partition type mkqnximage gives the system file system


def without_system(disk: pathlib.Path, copy: pathlib.Path) -> None:
    """A copy of the disk whose system file system is all zeroes: the storage that did not come back."""
    data = bytearray(disk.read_bytes())
    for i in range(4):
        entry = data[446 + 16 * i:462 + 16 * i]
        if entry[4] == QNX6_SYSTEM:
            start = int.from_bytes(entry[8:12], "little") * 512
            length = int.from_bytes(entry[12:16], "little") * 512
            data[start:start + length] = bytes(length)
            copy.write_bytes(data)
            return
    raise RuntimeError("no system partition on the disk")


class Guest:
    def __init__(self, image: pathlib.Path, work: pathlib.Path):
        self.image = pathlib.Path(image).resolve() / "output"
        self.work = pathlib.Path(work).resolve()
        self.work.mkdir(parents=True, exist_ok=True)
        self.console = bytearray()
        self.stamps: list[tuple[float, int]] = []  # host time, console length
        self.journal = self.work / "journal.img"
        self.journal.write_bytes(bytes(1024 * 1024))
        self.process: subprocess.Popen | None = None
        self.serial: socket.socket | None = None
        self.monitor: socket.socket | None = None
        self.count = 0

    def start(self, system: bool = True) -> None:
        drive = "file=disk-qemu.vmdk,if=ide,index=0,snapshot=on"
        if not system:
            broken = self.work / "disk-broken.img"
            without_system(self.image / "disk-qemu", broken)
            drive = f"file={broken.as_posix()},if=ide,index=0,format=raw,snapshot=on"
        args = [
            QEMU, "-accel", "tcg", "-cpu", "max", "-machine", "pc", "-smp", "4", "-m", "2G",
            "-drive", drive,
            "-drive", f"file={self.journal.as_posix()},if=ide,index=1,format=raw,cache=writethrough",
            "-netdev", "user,id=net0", "-device", "virtio-net-pci,netdev=net0",
            "-object", "rng-builtin,id=rng0", "-device", "virtio-rng-pci,rng=rng0",
            "-kernel", "ifs.bin", "-display", "none", "-vga", "none",
            "-serial", f"tcp:127.0.0.1:{SERIAL_PORT},server=on,wait=on",
            "-monitor", f"tcp:127.0.0.1:{MONITOR_PORT},server=on,wait=off",
        ]
        self.error = open(self.work / "qemu.err", "wb")
        self.process = subprocess.Popen(args, cwd=self.image, stderr=self.error)
        self.serial = self._connect(SERIAL_PORT)
        self.monitor = self._connect(MONITOR_PORT)
        threading.Thread(target=self._read, daemon=True).start()

    def _connect(self, port: int) -> socket.socket:
        for _ in range(100):
            if self.process.poll() is not None:
                raise RuntimeError((self.work / "qemu.err").read_text(errors="replace"))
            try:
                return socket.create_connection(("127.0.0.1", port), timeout=1)
            except OSError:
                time.sleep(0.1)
        raise RuntimeError(f"QEMU did not open port {port}")

    def _read(self) -> None:
        self.serial.settimeout(None)
        while True:
            try:
                data = self.serial.recv(4096)
            except OSError:
                return
            if not data:
                return
            self.console += data
            self.stamps.append((time.time(), len(self.console)))

    def text(self, since: int = 0) -> str:
        return self.console[since:].decode("utf-8", "replace")

    def wait_for(self, needle: str, since: int = 0, timeout: float = 120) -> bool:
        end = time.time() + timeout
        while time.time() < end:
            if needle in self.text(since):
                return True
            time.sleep(0.1)
        return False

    def run(self, command: str, timeout: float = 30) -> str:
        """Types a command at the serial shell and returns what it printed."""
        self.count += 1
        tag = f"bx{self.count}done"
        since = len(self.console)
        # The tag is split so the shell's echo of the line does not look like the answer.
        joint = "" if command.rstrip().endswith("&") else ";"
        self.serial.sendall(f"{command}{joint} echo {tag[:2]}''{tag[2:]}\r".encode())
        if not self.wait_for(tag, since, timeout):
            raise TimeoutError(f"no answer to {command!r}: {self.text(since)[-400:]}")
        out = self.text(since).replace("\r", "")
        return out.split("\n", 1)[-1].split(tag)[0]

    def reset(self) -> int:
        """A warm reset, as after a power dip. Returns the console mark it happened at."""
        mark = len(self.console)
        self.monitor.sendall(b"system_reset\n")
        return mark

    def stop(self) -> None:
        (self.work / "console.log").write_bytes(bytes(self.console))
        if self.process and self.process.poll() is None:
            self.process.kill()
            self.process.wait(10)
        for held in (self.serial, self.monitor, getattr(self, 'error', None)):
            if held:
                held.close()


if __name__ == "__main__":
    guest = Guest(pathlib.Path(sys.argv[1]), pathlib.Path(".private/guest"))
    guest.start()
    try:
        print("booted" if guest.wait_for("Startup complete", timeout=180) else "no startup line")
        time.sleep(8)
        print(guest.text())
        for command in sys.argv[2:]:
            print(f"$ {command}\n{guest.run(command, 60)}")
    finally:
        guest.stop()
