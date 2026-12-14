# Pre-registration

Written and committed before the first counted QNX run. This file is append-only: lines are added, never changed
or removed. Development runs made while building the harness are not counted and are not published.

## Campaign counted-1

**Target.** QNX 8.0 x86_64 guest under QEMU software emulation on a Windows laptop. Not vehicle hardware. No QNX
timing is measured or published; every rule below is a yes or no judged at the desk and on the guest console.

**Records.** 42 NHTSA crash records, listed with hashes in data/nhtsa/manifest.json:
10153, 10187, 10188, 10190, 10344, 10567, 10662, 10670, 10770, 10778, 10797, 10818, 10826, 10828, 10829, 10837, 10911, 10913, 10917, 10921, 10925, 10926, 10927, 10962, 10963, 10966, 10967, 10970, 10977, 10982, 10983, 10988, 10993, 10996, 10997, 9779, 9802, 9804, 9805, 9806, 9807, 9942. A row that runs on fewer takes every n-th record of this list in name order.

**Images.**
- boot: services in the boot image, journal on a disk of its own, kernel priority cap (procnto -P 22).
- nojournal: the same image with the journal turned off (ablation).
- conventional: the same programs on /system, started after the rest of the system, no journal, no priority cap.
No image in this campaign enables a QNX security policy.

**One run** is a fresh emulator with an empty journal disk. Budget: the outcome must appear within 60 s of the
guest being up (again). A second incident at the desk is a FAIL.

**Rows and PASS rules.**

| Row | Fault | PASS | Images and records |
|---|---|---|---|
| F0 | none | exactly one incident at the desk | boot all, conventional 10 |
| F1 | infotainment program killed at the trigger | as F0 | boot 5 |
| F2 | infotainment program, confined, saturating the CPUs and asking for priority 63 | as F0 and the request refused | boot 5 |
| F3 | warm reset right after the journal line; desk unreachable until after the reset | after the reboot, exactly one incident with the id written before it | boot all, nojournal all, conventional all |
| F4 | warm reset after the desk received the call but before it answered | one incident, at least two attempts, delivered after reboot | boot 10, nojournal 10 |
| F5 | emulator killed (power cut) after the journal line, started again | one incident with the id written before | boot 10, nojournal 10 |
| F6 | call service killed | restarted, one incident with the same id | boot 10, nojournal 10 |
| F7 | call service stopped (hung) | watchdog kills it, restarted, one incident with the same id | boot 10 |
| F8 | desk unreachable for 20 s | delivered afterwards, one incident | boot 10 |
| F9 | desk asks for new data | update with message number 2 on the same incident | boot 1 |
| F10 | every sensor frame damaged | no call, and status reports the fault | boot 5 |
| F11 | infotainment user tries 100 times to open the modem and send a call | 100 refused, no incident | boot 1 |
| F13 | second impact 3 s after the first | one incident, message number 2 or higher | boot 1 |
| F14 | manual SOS | one manual incident | boot 1 |

F12 (torn journal write) is a unit test on the host, not a guest run.

**VOID** means the emulator or the harness failed, not the system under test (the guest did not boot, or the test
shell stopped answering). A VOID run is run again once; runs still VOID are listed as VOID.

**Publication.** Every counted run's console log, desk log and verdict is committed under evidence/counted-1/,
including every FAIL. Desk logs carry no host timestamps.

## Campaign counted-2

Written and committed before the first counted-2 run. The counted-1 section above is unchanged.

**What changed since counted-1.** Each program now runs as its own user. The images below that say "policy" enforce
`qnx/image/bystander.secpol`. In the boot images the modem link (random, io-sock and its modules) is also in the boot
image, with a fixed address. Development runs of every row were made before this section was written.

**Target, records, one run, VOID.** As counted-1. A row that runs on n records takes every (42 / n)-th record of the
list above in name order. Test 10911 stays in: its speed change is flagged as implausible, its call is not.

**Images.**
- boot-secure: services, their data and the modem link in the boot image; journal on a disk of its own; priority cap;
  policy.
- conventional-journal: the same programs, data and modem link script on /system, started after the rest of the
  system; the same journal disk; the same policy.
- boot-secure-open: boot-secure with the modem path and the trigger path made world writable, and `secpolmonitor`
  recording refusals.
- boot-nopolicy-open: boot-secure-open without any policy.

**Rows and PASS rules.** Delivery must happen within 60 s of the guest being up again.

| Row | Fault | PASS | Images and records |
|---|---|---|---|
| F0 | none | exactly one incident at the desk | boot-secure 10, conventional-journal 10 |
| F2 | infotainment program saturates the CPUs and asks for priority 63 | one incident and the request refused | boot-secure 5 |
| F3 | warm reset right after the journal line; desk unreachable until after the reset | one incident with the id written before it | boot-secure 10 |
| F4k | warm reset while the call service is held by the kernel with the INVITE out and unanswered | one incident, at least two attempts, delivered | boot-secure 5 |
| F6 | call service killed | restarted, one incident with the same id | boot-secure 5 |
| F6k | call service killed while held by the kernel with the INVITE out and unanswered | one incident, at least two attempts, delivered | boot-secure 10 |
| F7 | call service stopped (hung) | watchdog kills it, restarted, one incident with the same id | boot-secure 5 |
| F11 | infotainment user tries 100 forged calls at the modem path and 100 forged SOS at the trigger path | 200 refused, no incident (the policy image also records the kernel's refusal lines) | boot-secure-open 1, boot-nopolicy-open 1 |
| F15 | after the journal line, the machine is restarted with the system file system wiped | one incident with the id written before | boot-secure 10, conventional-journal 10 |
| F16 | a damaged state file makes the system start-up hang after a warm reset | as F15 | boot-secure 10, conventional-journal 10 |

**Expected.** boot-secure passes every row. conventional-journal passes F0 and fails F15 and F16, because nothing
started from /system comes back. boot-nopolicy-open fails F11: with the permissions open and no policy, the forged
calls are expected to reach the desk. These expected failures are the point of those rows and are published.

**F4k and F6k.** The fault is placed by kernel state, not by time: `bxhold` stops the call service after the desk has
logged the INVITE, prints the state the kernel reports for its first thread, then kills it or holds it for the reset.
The desk answers no INVITE until that is done, and a fresh desk answers afterwards.

**Publication.** Console log, desk log, status, incident text and verdict of every counted run under
evidence/counted-2/, including every FAIL. No host timestamps.
