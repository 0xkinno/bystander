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
