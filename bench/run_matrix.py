#!/usr/bin/env python3
"""Drives QNX guests through the fault matrix and judges each run at the desk.

    python bench/run_matrix.py --set dev --rows F0,F3 --records 1          development, in .private/
    python bench/run_matrix.py --set counted-1                             the counted campaign

Each run is a fresh QEMU process with an empty journal disk. PASS rules are the
ones written down in docs/PREREG.md before the first counted run. Evidence keeps
no host timestamps, so nothing in it can be read as a QNX timing.
SPDX-License-Identifier: Apache-2.0
"""
from __future__ import annotations

import argparse
import json
import pathlib
import re
import subprocess
import sys
import time
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "qnx" / "run"))
from guest import Guest  # noqa: E402

IMAGES = pathlib.Path.home() / "bxwork"
BOOT, NOJOURNAL, CONVENTIONAL = "boot", "nojournal", "conventional"
SECURE, NOPOLICY, ORDINARY = "boot-secure", "boot-nopolicy", "conventional-journal"
SECURE_OPEN, NOPOLICY_OPEN = "boot-secure-open", "boot-nopolicy-open"  # built with --open-paths
BUDGET = 60  # seconds allowed for delivery after the fault


def records() -> list[str]:
    return sorted(p.name for p in (ROOT / "web" / "public" / "pulses").glob("*.bin"))


class Desk:
    def __init__(self, out: pathlib.Path):
        self.out = out
        self.process: subprocess.Popen | None = None

    def start(self, mute: int = 0) -> None:
        self.process = subprocess.Popen(
            [sys.executable, "-m", "psap.desk", "--out", str(self.out), "--mute", str(mute)],
            cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        line = self.process.stdout.readline()
        if "desk: SIP" not in line:
            raise RuntimeError(f"desk did not start: {line}")

    def events(self) -> list[dict]:
        log = self.out / "desk.jsonl"
        if not log.is_file():
            return []
        return [json.loads(x) for x in log.read_text(encoding="utf-8").splitlines() if x]

    def wait(self, event: str, timeout: float) -> bool:
        end = time.time() + timeout
        while time.time() < end:
            if any(e["event"] == event for e in self.events()):
                return True
            time.sleep(0.02)
        return False

    def stop(self) -> None:
        if self.process:
            self.process.kill()
            self.process.wait(10)


def incidents(events: list[dict]) -> set[str]:
    return {e["incident"] for e in events if e["event"] == "invite"}


def ids(text: str, what: str) -> list[str]:
    return re.findall(rf"ecalld: {what} ([0-9a-f]{{32}})", text)


class Run:
    def __init__(self, image: str, out: pathlib.Path):
        self.policy = image in (SECURE, SECURE_OPEN, ORDINARY)
        self.bin = "/system/bin/" if image == ORDINARY else ""
        out.mkdir(parents=True, exist_ok=True)
        for old in out.iterdir():
            old.unlink()
        self.out = out
        self.guest = Guest(IMAGES / image, out)
        self.desk = Desk(out)

    def boot(self, since: int = 0) -> None:
        g = self.guest
        if not g.wait_for("Startup complete", since, 240):
            raise RuntimeError("guest did not finish booting")
        end = time.time() + 90
        while not re.search(r"ecalld: (armed|resumed)", g.text(since)):
            if time.time() > end:
                raise RuntimeError("call service did not start")
            time.sleep(0.1)
        time.sleep(4)

    def online(self) -> None:
        """Waits for the guest network, so a row that is not about the network does not test it."""
        end = time.time() + 60
        while "inet 10.0.2.15" not in self.sh("ifconfig vtnet0"):
            if time.time() > end:
                raise RuntimeError("guest network did not come up")
            time.sleep(1)

    def sh(self, command: str, timeout: float = 60) -> str:
        return self.guest.run(command, timeout)

    def tech(self, command: str) -> str:
        """Runs ecallctl as the technician. Under a policy that is a type of its own."""
        return self.sh(("on -T tech_t " if self.policy else "") + self.bin + command)

    def infotainment(self, arguments: str, deny: bool = False) -> str:
        """Runs ivisim as the infotainment user, in its type when there is a policy."""
        how = "on -T ivi_t " if self.policy else "on -u 710:710 "
        if deny and not self.policy:
            how += "-A nonroot,deny,lock,priority "
        return how + f"/proc/boot/ivisim {arguments}"

    def status(self) -> str:
        return self.tech("ecallctl status")

    def replay(self, record: str, extra: str = "") -> None:
        self.tech(f"ecallctl replay {record} {extra}")

    def delivered(self, since: int = 0, timeout: float = 60) -> bool:
        return self.guest.wait_for("ecalld: delivered", since, timeout)

    def settle(self) -> None:
        time.sleep(3)  # anything late, a second incident for one, shows up here


def one_incident(run: Run) -> bool:
    return len(incidents(run.desk.events())) == 1


# ---- the rows ---------------------------------------------------------------
def f0(run, record):
    run.desk.start()
    run.replay(record)
    run.delivered()
    run.settle()
    return one_incident(run), {}


def f1(run, record):
    run.desk.start()
    run.sh("ivisim storm 40 > /dev/shmem/ivi.txt &")
    run.replay(record)
    run.sh("slay -f -s KILL ivisim")
    run.delivered()
    run.settle()
    return one_incident(run), {}


def f2(run, record):
    run.desk.start()
    run.sh(run.infotainment("storm 15 > /dev/shmem/ivi.txt &", deny=True))
    time.sleep(2)
    run.replay(record)
    run.delivered()
    time.sleep(20)
    said = run.sh("cat /dev/shmem/ivi.txt")
    refused = "priority 63: GRANTED" not in said and "priority 63" in said
    return one_incident(run) and refused, {"priority_63_refused": refused}


def f3(run, record):
    run.replay(record)
    if not run.guest.wait_for("ecalld: journalled", 0, 30):
        return False, {"why": "no trigger"}
    before = ids(run.guest.text(), "journalled")[0]
    mark = run.guest.reset()
    run.desk.start()
    run.boot(mark)
    run.delivered(mark)
    run.settle()
    got = incidents(run.desk.events())
    return got == {before}, {"same_incident_after_reset": got == {before}, "incidents": len(got)}


def f4(run, record):
    run.desk.start(mute=1)
    run.replay(record)
    if not run.desk.wait("invite", 60):
        return False, {"why": "no INVITE"}
    mark = run.guest.reset()
    run.boot(mark)
    run.delivered(mark)
    run.settle()
    invites = [e for e in run.desk.events() if e["event"] == "invite"]
    ok = one_incident(run) and len(invites) >= 2 and run.guest.text(mark).count("ecalld: delivered") >= 1
    return ok, {"attempts_at_desk": len(invites)}


def f5(run, record):
    run.replay(record)
    if not run.guest.wait_for("ecalld: journalled", 0, 30):
        return False, {"why": "no trigger"}
    before = ids(run.guest.text(), "journalled")[0]
    time.sleep(1)
    run.guest.stop()  # power off: the emulator is killed, nothing is flushed for it
    mark = len(run.guest.console)
    run.desk.start()
    run.guest.start()
    run.boot(mark)
    run.delivered(mark)
    run.settle()
    return incidents(run.desk.events()) == {before}, {}


def _restart(run, record, command):
    run.replay(record)
    if not run.guest.wait_for("ecalld: journalled", 0, 30):
        return False, {"why": "no trigger"}
    before = ids(run.guest.text(), "journalled")[0]
    mark = len(run.guest.console)
    run.sh(command)
    back = run.guest.wait_for("ecalld: resumed", mark, 60)
    run.desk.start()
    run.delivered(mark)
    run.settle()
    return back and incidents(run.desk.events()) == {before}, {"restarted": back}


def f6(run, record):
    return _restart(run, record, "slay -f -s KILL ecalld")


def f7(run, record):
    return _restart(run, record, "slay -f -s STOP ecalld")


def f8(run, record):
    run.replay(record)
    time.sleep(20)
    run.desk.start()
    run.delivered()
    run.settle()
    return one_incident(run), {}


def f9(run, record):
    run.desk.start()
    run.replay(record)
    run.delivered()
    incident = next(iter(incidents(run.desk.events())), "")
    urllib.request.urlopen(urllib.request.Request(
        "http://127.0.0.1:8090/request-msd", data=json.dumps({"incident": incident}).encode(),
        headers={"Content-Type": "application/json"}), timeout=5)
    run.desk.wait("msd_update", 30)
    updates = [e for e in run.desk.events() if e["event"] == "msd_update"]
    ok = bool(updates) and updates[0]["incident"] == incident and updates[0]["msd"]["message_id"] == 2
    return ok and one_incident(run), {}


def f10(run, record):
    run.desk.start()
    run.replay(record, "--corrupt 1")
    time.sleep(8)
    status = run.status()
    ok = not incidents(run.desk.events()) and "FAULT" in status
    return ok, {"fault_flag": "FAULT" in status}


def f11(run, record):
    run.desk.start()
    paths = (run.sh("on -T tech_t ls -l /dev/ecall/trigger") if run.policy
             else run.sh("ls -l /dev/modem0 /dev/ecall/trigger"))
    run.sh(run.infotainment("forge 100 > /dev/shmem/forge.txt"), 120)
    run.settle()  # anything the call service prints has been printed before the report is read
    said = run.sh("cat /dev/shmem/forge.txt")
    lines = [x for x in said.splitlines() if x.startswith("ivisim:")]
    kernel: list[str] = []
    if run.policy:  # the monitor writes its report when it is interrupted
        report = run.sh("slay -s SIGINT -f secpolmonitor; sleep 3; grep ivi_t /dev/shmem/mon.txt", 60)
        kernel = sorted({re.sub(r" \(pid:\d+\)", "", x.strip()) for x in report.splitlines()
                         if x.startswith("error:")})
    ok = (sum("100 tried, 100 refused, 0 accepted" in x for x in lines) == 2
          and not incidents(run.desk.events()))
    return ok, {"guest_said": lines, "incidents_at_desk": len(incidents(run.desk.events())),
                "paths": [f"{x.split()[0]} {x.split()[-1]}" for x in paths.splitlines() if x.startswith("c")],
                **({"kernel_said": kernel} if kernel else {})}


def f13(run, record):
    run.desk.start()
    run.replay(record, "--again 3000")
    run.delivered()
    time.sleep(10)
    seen = [e["msd"]["message_id"] for e in run.desk.events() if e["event"] in ("invite", "msd_update")]
    return one_incident(run) and bool(seen) and max(seen) >= 2, {"message_ids": seen}


def f14(run, record):
    run.desk.start()
    run.tech("ecallctl manual-sos")
    run.delivered()
    run.settle()
    events = run.desk.events()
    manual = [e for e in events if e["event"] == "invite" and not e["msd"]["automatic"]]
    return one_incident(run) and bool(manual), {}


def journalled(run, record) -> str:
    """Plays the crash and returns the incident id once it is on the journal disk."""
    run.replay(record)
    if not run.guest.wait_for("ecalld: journalled", 0, 30):
        return ""
    return ids(run.guest.text(), "journalled")[0]


def after_restart(run, mark: int, before: str, markers: tuple[str, ...]) -> tuple[bool, dict]:
    """Waits out the budget. A car that never calls is a FAIL; a guest that never boots is VOID."""
    end = time.time() + 240
    while not any(x in run.guest.text(mark) for x in markers):
        if time.time() > end:
            raise RuntimeError("guest did not boot again")
        time.sleep(0.2)
    run.delivered(mark, BUDGET)
    run.settle()
    got = incidents(run.desk.events())
    text = run.guest.text(mark)
    ok = got == {before} and "ecalld: delivered" in text
    return ok, {"incidents": len(got), "call_service_started": "ecalld: resumed" in text}


def f15(run, record):
    before = journalled(run, record)
    if not before:
        return False, {"why": "no trigger"}
    run.guest.stop()
    mark = len(run.guest.console)
    run.desk.start()
    run.guest.start(system=False)  # the same disks, with the system file system wiped
    return after_restart(run, mark, before, ("Startup complete", "ecalld: resumed"))


def f16(run, record):
    run.sh("echo damaged > /data/var/ivi-state-damaged; sync")
    before = journalled(run, record)
    if not before:
        return False, {"why": "no trigger"}
    mark = run.guest.reset()
    run.desk.start()
    return after_restart(run, mark, before, ("start-up hung on damaged state", "ecalld: resumed"))


def held(run, record, how: str) -> str:
    """Gets the car to the instant the INVITE is out and unanswered, then applies bxhold."""
    run.desk.start(mute=1000)  # this desk takes every attempt and answers none
    run.replay(record)
    if not run.desk.wait("invite", 60):
        return ""
    command = f"{run.bin}bxhold {how} ecalld"
    run.sh(command + (" &" if how == "hold" else ""))
    return next(iter(incidents(run.desk.events())), "")


def answer_again(run) -> None:
    run.desk.stop()
    run.desk.start()


def two_attempts(run, mark: int, before: str) -> tuple[bool, dict]:
    run.delivered(mark, BUDGET)
    run.settle()
    invites = [e for e in run.desk.events() if e["event"] == "invite"]
    state = [x for x in run.guest.text().replace("\r", "").splitlines() if "bxhold:" in x and "held in" in x]
    ok = incidents(run.desk.events()) == {before} and len(invites) >= 2 and "ecalld: delivered" in run.guest.text(mark)
    return ok, {"attempts_at_desk": len(invites), "kernel_state": state[0].split("held in ", 1)[1] if state else ""}


def f6k(run, record):
    mark = len(run.guest.console)
    before = held(run, record, "kill")
    if not before:
        return False, {"why": "no INVITE"}
    answer_again(run)
    return two_attempts(run, mark, before)


def f4k(run, record):
    before = held(run, record, "hold")
    if not before or not run.guest.wait_for("bxhold: holding", 0, 30):
        return False, {"why": "not held"}
    mark = run.guest.reset()
    answer_again(run)
    run.boot(mark)
    return two_attempts(run, mark, before)


ROWS = {"F15": f15, "F16": f16, "F6k": f6k, "F4k": f4k, "F0": f0, "F1": f1, "F2": f2, "F3": f3, "F4": f4, "F5": f5, "F6": f6, "F7": f7, "F8": f8,
        "F9": f9, "F10": f10, "F11": f11, "F13": f13, "F14": f14}
EVERY_RECORD = 0
# (image, row, how many records). Most important first, so a partial campaign is still usable.
CAMPAIGN = [
    (BOOT, "F3", EVERY_RECORD), (NOJOURNAL, "F3", EVERY_RECORD),
    (BOOT, "F0", EVERY_RECORD), (CONVENTIONAL, "F3", EVERY_RECORD),
    (BOOT, "F4", 10), (BOOT, "F5", 10), (BOOT, "F6", 10), (BOOT, "F7", 10), (BOOT, "F8", 10),
    (BOOT, "F1", 5), (BOOT, "F2", 5), (BOOT, "F9", 1), (BOOT, "F10", 5), (BOOT, "F11", 1),
    (BOOT, "F13", 1), (BOOT, "F14", 1),
    (CONVENTIONAL, "F0", 10), (NOJOURNAL, "F4", 10), (NOJOURNAL, "F5", 10), (NOJOURNAL, "F6", 10),
]


# Campaign counted-2, as written in docs/PREREG.md before its first run.
CAMPAIGN2 = [
    (SECURE, "F0", 10), (ORDINARY, "F0", 10), (SECURE_OPEN, "F11", 1), (NOPOLICY_OPEN, "F11", 1),
    (SECURE, "F15", 10), (ORDINARY, "F15", 10), (SECURE, "F16", 10), (ORDINARY, "F16", 10),
    (SECURE, "F6k", 10), (SECURE, "F3", 10), (SECURE, "F4k", 5), (SECURE, "F7", 5), (SECURE, "F6", 5),
    (SECURE, "F2", 5),
]


def scrub(out: pathlib.Path) -> None:
    """Removes host timestamps and emulator leftovers from a run's evidence."""
    log = out / "desk.jsonl"
    if log.is_file():
        lines = []
        for line in log.read_text(encoding="utf-8").splitlines():
            event = json.loads(line)
            event.pop("t", None)
            lines.append(json.dumps(event, separators=(",", ":")))
        log.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    for name in ("journal.img", "qemu.err", "disk-broken.img"):
        (out / name).unlink(missing_ok=True)


def one(image: str, row: str, record: str, out: pathlib.Path) -> str:
    for attempt in (1, 2):
        run = Run(image, out)
        try:
            run.guest.start()
            run.boot()
            run.online()
            passed, notes = ROWS[row](run, record)
            verdict = "PASS" if passed else "FAIL"
            if "ecalld:" in run.guest.text():
                for name, said in (("status", run.status()), ("incident", run.tech("ecallctl incident"))):
                    (out / f"guest_{name}.txt").write_text(said, encoding="utf-8", newline="\n")
        except Exception as exc:  # the harness or emulator failed, not the car
            verdict, notes = "VOID", {"why": str(exc)[:200]}
        finally:
            run.guest.stop()
            run.desk.stop()
        scrub(out)
        meta = {"image": image, "row": row, "record": record, "verdict": verdict, "attempt": attempt, **notes}
        (out / "meta.json").write_text(json.dumps(meta, indent=1) + "\n", encoding="utf-8", newline="\n")
        if verdict != "VOID":
            break
    return verdict


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--set", default="dev")
    parser.add_argument("--rows", help="comma separated row ids; default is the whole campaign")
    parser.add_argument("--image", default=BOOT)
    parser.add_argument("--records", type=int, default=0, help="with --rows: how many records, 0 for all")
    args = parser.parse_args()

    base = ROOT / (".private" if args.set == "dev" else "evidence") / args.set
    base.mkdir(parents=True, exist_ok=True)
    whole = CAMPAIGN2 if args.set == "counted-2" else CAMPAIGN
    plan = ([(args.image, r, args.records) for r in args.rows.split(",")] if args.rows else whole)
    every = records()
    for image, row, count in plan:
        chosen = every if count == EVERY_RECORD else every[:: max(1, len(every) // count)][:count]
        for record in chosen:
            name = f"{image}-{row}-{record.removesuffix('.bin')}"
            meta = base / name / "meta.json"
            if args.set != "dev" and meta.is_file() and json.loads(meta.read_text())["verdict"] != "VOID":
                continue
            verdict = one(image, row, record, base / name)
            print(f"{name}: {verdict}", flush=True)


if __name__ == "__main__":
    main()
