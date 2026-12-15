# Bystander

[![tests](https://github.com/0xkinno/bystander/actions/workflows/tests.yml/badge.svg)](https://github.com/0xkinno/bystander/actions/workflows/tests.yml)
![licence](https://img.shields.io/badge/licence-Apache--2.0-8C3A14)
![target](https://img.shields.io/badge/target-QNX%20SDP%208.0-15110E)
![guest runs](https://img.shields.io/badge/QNX%20guest%20runs-379%20counted-15110E)
![C tests](https://img.shields.io/badge/C%20tests-21-15110E)
[![live site](https://img.shields.io/badge/live%20site-open-8C3A14)](https://bystander-nine.vercel.app)
[![demo video](https://img.shields.io/badge/demo%20video-2%3A50-8C3A14)](https://youtu.be/TZe-fPY598Q)

When a car crashes on an empty road at night, Bystander makes sure the car itself calls 112 with where it is and how
hard it hit, even when the crash has just reset the car's computer.

![A car off a country road at night, its call arcing to the 112 desk](docs/img/banner.png)

## For judges: one screen

- **The call survives the reset.** <!--=qnx2.boot-secure.F3-->10 of 10<!--/--> resets right after the journal write ended in one incident;
  the same service without its journal, <!--=qnx1.nojournal.F3-->0 of 42<!--/--> ([evidence](evidence)).
- **The boot image brings it back.** With the system file system gone, the boot image delivered
  <!--=qnx2.boot-secure.F15-->10 of 10<!--/-->; with the start-up hung, <!--=qnx2.boot-secure.F16-->10 of 10<!--/-->. Started from the system disk instead,
  with the same journal: <!--=qnx2.conventional-journal.F15-->0 of 10<!--/--> and <!--=qnx2.conventional-journal.F16-->0 of 10<!--/-->.
- **The kernel refuses forgeries.** <!--=qnx2.refused.boot-secure-open-->200<!--/--> forged calls refused by the security policy with
  the file permissions opened; without the policy, <!--=qnx2.accepted.boot-nopolicy-open-->200<!--/--> were accepted and reached the
  desk ([policy](qnx/image/bystander.secpol)).
- **The worst instant, found by the kernel.** Killed while the kernel held the service with its call out and
  unanswered, <!--=qnx2.boot-secure.F6k-->10 of 10<!--/--> still ended in one delivered incident ([tool](qnx/tools/bxhold.c)).
- **Nothing else calls.** <!--=noncrash.calls-->0<!--/--> calls from <!--=noncrash.recorded-->169<!--/--> recorded driving events,
  <!--=noncrash.minutes-->62.4<!--/--> minutes of recorded driving and <!--=noncrash.synthetic-->13<!--/--> generated jolts.

[Demo video, 2:50](https://youtu.be/TZe-fPY598Q) · [Live site](https://bystander-nine.vercel.app) · [codelab](https://bystander-nine.vercel.app/codelab) · [codelab pull request](https://github.com/qnx/codelabs/pull/161) ·
[evidence](evidence) · [claims checker](tools/check_claims.py): `python tools/check_claims.py`

## Three numbers

| | |
|---|---|
| Calls that survived a reset right after the journal write | **<!--=qnx2.boot-secure.F3-->10 of 10<!--/-->** (first campaign: <!--=qnx1.boot.F3-->42 of 42<!--/-->) |
| Forged calls the kernel refused, permissions opened | **<!--=qnx2.refused.boot-secure-open-->200<!--/-->** refused; **<!--=qnx2.accepted.boot-nopolicy-open-->200<!--/-->** accepted without the policy |
| Recorded non-crash events that started a call | **<!--=noncrash.calls-->0<!--/-->** of <!--=noncrash.recorded-->169<!--/--> |

A driver alone leaves the road at 01:40 and cannot reach a phone. The car has to make the call, on a computer the
same crash has just disturbed. Bystander writes the call to disk before it sends it, starts the call service from
the QNX boot image after a reset, and finishes the same call.

| | |
|---|---|
| Live site | [bystander-nine.vercel.app](https://bystander-nine.vercel.app) |
| Desk, replaying a recorded QNX run | [/desk](https://bystander-nine.vercel.app/desk) |
| Crash lab (move the reset yourself) | [/lab](https://bystander-nine.vercel.app/lab) |
| Codelab | [Make a QNX 8.0 service finish its job after a warm reset](https://bystander-nine.vercel.app/codelab) ([source](codelab/finish-the-job-after-a-reset/README.md), [pull request to qnx/codelabs](https://github.com/qnx/codelabs/pull/161)) |
| Category | Automotive & Mobility |
| Bonus entries | Best use of QNX-specific Technologies, Best Codelab |

| Desk replay of a guest run | Crash lab |
|---|---|
| ![The call-taker's screen with the recorded guest console](docs/img/desk.png) | ![The crash lab with a movable reset](docs/img/lab.png) |
| **Evidence, with the kernel's refusal** | **The moment** |
| ![The evidence page](docs/img/evidence.png) | ![The landing page](docs/img/moment.png) |

## The problem

A car leaves a rural road. Nobody sees it. The driver's phone is under the seat.

| What is true | Source |
|---|---|
| About 1.16 million people die in road crashes each year | [WHO](https://www.who.int/news-room/fact-sheets/detail/road-traffic-injuries) |
| 52% of EU road deaths in 2023 were on rural roads | [European Commission](https://transport.ec.europa.eu/news-events/news/eu-road-fatalities-drop-3-2024-progress-remains-slow-2025-03-18_en) |
| eCall is estimated to speed emergency response by 40% in towns and 50% in the countryside | [European Commission](https://transport.ec.europa.eu/transport-themes/smart-mobility/road/its-directive-and-action-plan/interoperable-eu-wide-ecall_en) |
| Emergency call centres already in service must handle the 4G/5G call from 1 January 2026 (Regulation 2024/1084) | [Interoperable Europe](https://interoperable-europe.ec.europa.eu/collection/rolling-plan-ict-standardisation/ecall-rp-2026) |
| From 1 January 2027, a new EU car approved since April 2018 without 4G/5G eCall loses its certificate of conformity | [2024/1180 Art. 2(3)](https://eur-lex.europa.eu/eli/reg_del/2024/1180/oj/eng), [2025/1871 Art. 3(3)](https://eur-lex.europa.eu/eli/reg_del/2025/1871/oj) |

The call runs on a computer in the car that the crash shakes: supply drops, restarts, other software failing. A call
that exists only in memory when the restart comes is a call that never happens.

## What it does

1. **Notices the crash.** A change of 8 km/h within 150 ms fires the trigger. Braking, potholes and door slams stay
   well below it.
2. **Writes the call down.** The Minimum Set of Data goes into a two-slot journal with a checksum before anything is
   sent.
3. **Calls 112.** A SIP INVITE ([RFC 8147](https://www.rfc-editor.org/rfc/rfc8147)) carries the data in its
   standard binary form. It retries until the desk acknowledges the data.
4. **Survives the reset.** After a restart the service reads the journal and sends the same incident again. The desk
   shows one incident, not two.
5. **Says only what it measured.** Speed change and impact side are added once the crash pulse is complete. If a
   reset lands first, the car sends position and vehicle data and no crash measurement, rather than a small one.

The call-taker sees position, heading, vehicle, occupants and, when measured, the speed change and an estimate of
serious injury; they can ask the car for fresh data, record a dispatch level and print the incident for the crew.

## Try it in two minutes

Open the [desk](https://bystander-nine.vercel.app/desk) to watch a recorded QNX run, then the
[crash lab](https://bystander-nine.vercel.app/lab): drag the reset along the time axis, switch the journal off and
watch the call disappear. Set the reset to 0 ms to see the case this design cannot save.

Or run it yourself (any computer, no QNX licence):

```bash
pip install -r requirements.txt
make -C core test
python -m pytest
cd web && npm install && npm run dev
```

## Why QNX

| What the call needs | QNX mechanism | Take it away and |
|---|---|---|
| The call written before it is made | raw block access and `fsync` from the call service | after a reset, <!--=qnx1.nojournal.F3-->0 of 42<!--/--> |
| The call back before anything else | services in the boot image, started by SLM | with the system file system gone, <!--=qnx2.conventional-journal.F15-->0 of 10<!--/--> |
| Only the call service may use the modem | security policy (`secpol`) | <!--=qnx2.accepted.boot-nopolicy-open-->200<!--/--> forged calls accepted |
| A hung service replaced | High Availability Manager heartbeat, SLM restart | not tested by removing it; F7 shows the replacement |
| Other software cannot take the top priorities | `procnto -P 22` | priority 63 is granted ([Finding 8](docs/FINDINGS.md)) |

## How it works

```mermaid
flowchart LR
  subgraph car["Car computer: QNX 8.0, programs in the boot image"]
    rcm["rcmsim (rcm_t, user 701)<br/>crash sensor stand-in"] -->|devctl| ecalld["ecalld (ecall_t, user 700)<br/>trigger, journal, call"]
    gnss["gnssd (gnss_t, user 702)<br/>position stand-in"] --> ecalld
    tech["ecallctl (tech_t, user 720)"] -->|devctl| ecalld
    ecalld <--> journal[("two-slot journal<br/>own disk")]
    ecalld -->|devctl| modem["modemd (modem_t, user 703)<br/>modem stand-in"]
    ivi["ivisim (ivi_t, user 710)<br/>hostile infotainment"] -. refused by the kernel .-x modem
    ham["ham (ham_t)"] -. ends a hung ecalld .-> ecalld
    slm["slm (slm_t)"] -. starts and restarts .-> ecalld
  end
  modem <-->|SIP, RFC 8147| desk["112 desk stand-in"]
```

```mermaid
sequenceDiagram
  participant S as Crash sensor
  participant E as Call service
  participant J as Journal
  participant D as 112 desk
  S->>E: crash pulse
  E->>J: write incident
  Note over E: computer resets
  E->>J: read incident after boot
  E->>D: INVITE with the same incident id
  D->>E: 200 OK, data acknowledged
  E->>J: mark delivered
```

```mermaid
stateDiagram-v2
  [*] --> ARMED
  ARMED --> JOURNALLED: crash or SOS, written to disk
  JOURNALLED --> CALLING: INVITE sent
  CALLING --> DELIVERED: data acknowledged
  CALLING --> RETRY: no answer
  RETRY --> CALLING
  DELIVERED --> CLOSED: desk ends the call
  CLOSED --> ARMED
```

## Evidence of QNX use

Compiled with SDP 8.0 and run on a guest.

| QNX feature | File and function | What breaks without it | Where the guest shows it |
|---|---|---|---|
| Resource manager | [`rm_add`, `io_devctl`](qnx/common/rm.c#L64-L145) | No single owner for the trigger and incident files | `cat /dev/ecall/status` |
| Message passing at the sender's priority | [`trigger_devctl`](qnx/ecalld/ecalld.c#L180) | The sensor's message waits behind other work | every run's console |
| SLM in the boot image | [`slm-bystander.xml`](qnx/image/slm-bystander.xml#L4-L27), [`snippets`](qnx/image/build.py#L88) | The call waits for the system disk | F15, F16 |
| High Availability Manager | [`main`](qnx/ecalld/ecalld.c#L316-L327) | A hung call service is never restarted | F7 |
| Priority cap | [`PRIORITY_CAP`](qnx/image/build.py#L33) | Other software takes the top priorities | F2 |
| `procmgr_ability` | [`drop_and_lock`](qnx/common/util.h#L25-L34) | A service keeps root after start-up | user ids in the console |
| Security policy | [`bystander.secpol`](qnx/image/bystander.secpol), [`check_policy.py`](qnx/image/check_policy.py) | Forged calls reach the desk | F11 |
| Raw block journal | [`ecalld.c`](qnx/ecalld/ecalld.c#L40-L54), [`bx_journal_commit`](core/src/journal.c#L50) | A reset erases the call | F3, F4, F5 |
| Kernel state of a thread | [`bxhold.c`](qnx/tools/bxhold.c) | The worst instant can only be guessed by time | F4k, F6k |
| `TraceEvent` user events | [`on_event`](qnx/ecalld/ecalld.c#L78-L84) | The order of events cannot be checked from the kernel | [trace order](evidence/counted-2/trace-order.txt) |

The call service's own status file, as recorded in a counted run:

```text
state:        DELIVERED
incident:     6c8c5d1aa5a6d5b708124a9d8351a3b1 (seq 1)
trigger:      automatic, delta-V 8 km/h within 150 ms
attempts:     3 across 2 boot(s); same incident
journal:      /dev/hd1, record present
desk:         200 OK, MSD acknowledged
sensor:       0 blocks, 0 refused
```

## The codelab

**[Make a QNX 8.0 service finish its job after a warm reset](https://bystander-nine.vercel.app/codelab)** teaches the
pattern behind Bystander on a job small enough to check by eye: counting to 120. A repeated, skipped or restarted
number shows at once, and then you break the service on purpose.

![The codelab rendered with claat: the security policy step](docs/img/codelab.png)

| Step | What you break | What you see |
|---|---|---|
| Put it in the boot image | nothing yet | the service starts from the IFS, before the rest of the system |
| Reset it in the middle | `system_reset` mid-count | it resumes from a two-slot journal on a raw disk |
| Cut a write short | 16 bytes of a record, then stop | the older slot is used, nothing is skipped |
| Replace it when it hangs | `slay -s STOP` | the High Availability Manager kills it, SLM restarts it, it resumes |
| Let only this service touch the journal | the same binary, run as root, under another type | `Operation not permitted` |
| Optional: choose the instant | a reset while the kernel reports the thread's state | the fault lands where the test says it did |

It stands alone: a QNX SDP 8.0 installation with the High Availability and Security Policy packages, QEMU and about
an hour. Every expected output was recorded on a guest. It is offered upstream as a
[pull request to qnx/codelabs](https://github.com/qnx/codelabs/pull/161), and rendered with `claat`, the tool that repository builds with:

```bash
claat export -f html -o docs codelab/finish-the-job-after-a-reset/README.md
```

Source: [the Markdown](codelab/finish-the-job-after-a-reset/README.md) and [src/](codelab/finish-the-job-after-a-reset/src).

## Measured

Every number is recounted from the result files by `python tools/check_claims.py`. No QNX timing is published.

**In short:** the car's one job, one incident at the desk for one crash, held on every counted row of the current
design; the rows that fail are the designs with a part removed, and they are printed here.

### On a QNX 8.0 guest

Each run is a fresh emulator. The pass rules of each campaign were written down before its first run
([docs/PREREG.md](docs/PREREG.md)).

| Image | Row | What is done | Passed |
|---|---|---|---|
| Bystander | F0 | no fault | <!--=qnx2.boot-secure.F0-->10 of 10<!--/--> |
| Bystander | F2 | infotainment program saturates the processors and asks for priority 63 | <!--=qnx2.boot-secure.F2-->5 of 5<!--/--> |
| Bystander | F3 | reset right after the journal write; desk unreachable until after the reset | <!--=qnx2.boot-secure.F3-->10 of 10<!--/--> |
| Bystander | F4k | reset while the kernel holds the call service, INVITE out and unanswered | <!--=qnx2.boot-secure.F4k-->5 of 5<!--/--> |
| Bystander | F6 | call service killed | <!--=qnx2.boot-secure.F6-->5 of 5<!--/--> |
| Bystander | F6k | call service killed while the kernel holds it, INVITE out and unanswered | <!--=qnx2.boot-secure.F6k-->10 of 10<!--/--> |
| Bystander | F7 | call service stopped, as if hung | <!--=qnx2.boot-secure.F7-->5 of 5<!--/--> |
| Bystander | F15 | restarted with the system file system wiped | <!--=qnx2.boot-secure.F15-->10 of 10<!--/--> |
| Bystander | F16 | system start-up hangs after the reset | <!--=qnx2.boot-secure.F16-->10 of 10<!--/--> |
| Ordinary layout, same journal | F0 | no fault | <!--=qnx2.conventional-journal.F0-->10 of 10<!--/--> |
| Ordinary layout, same journal | F15 | restarted with the system file system wiped | <!--=qnx2.conventional-journal.F15-->0 of 10<!--/--> |
| Ordinary layout, same journal | F16 | system start-up hangs after the reset | <!--=qnx2.conventional-journal.F16-->0 of 10<!--/--> |
| Paths opened, policy | F11 | infotainment forges 100 calls and 100 SOS presses, paths world writable | <!--=qnx2.boot-secure-open.F11-->1 of 1<!--/--> |
| Paths opened, no policy | F11 | infotainment forges 100 calls and 100 SOS presses, paths world writable | <!--=qnx2.boot-nopolicy-open.F11-->0 of 1<!--/--> |

First campaign, before the security policy (<!--=qnx1.runs-->277<!--/--> runs, <!--=qnx1.void-->0<!--/--> void):

| Image | Row | What is done | Passed |
|---|---|---|---|
| Bystander | F0 | no fault | <!--=qnx1.boot.F0-->42 of 42<!--/--> |
| Bystander | F1 | infotainment program killed at the trigger | <!--=qnx1.boot.F1-->5 of 5<!--/--> |
| Bystander | F2 | infotainment program saturates the processors and asks for priority 63 | <!--=qnx1.boot.F2-->5 of 5<!--/--> |
| Bystander | F3 | reset right after the journal write; desk unreachable until after the reset | <!--=qnx1.boot.F3-->42 of 42<!--/--> |
| Bystander | F4 | reset after the desk received the call, before it answered | <!--=qnx1.boot.F4-->10 of 10<!--/--> |
| Bystander | F5 | emulator killed (power cut) after the journal write | <!--=qnx1.boot.F5-->10 of 10<!--/--> |
| Bystander | F6 | call service killed | <!--=qnx1.boot.F6-->10 of 10<!--/--> |
| Bystander | F7 | call service stopped, as if hung | <!--=qnx1.boot.F7-->10 of 10<!--/--> |
| Bystander | F8 | desk unreachable for 20 s | <!--=qnx1.boot.F8-->10 of 10<!--/--> |
| Bystander | F9 | desk asks for new data | <!--=qnx1.boot.F9-->1 of 1<!--/--> |
| Bystander | F10 | every sensor frame damaged | <!--=qnx1.boot.F10-->5 of 5<!--/--> |
| Bystander | F11 | infotainment user tries 100 times to send a call itself | <!--=qnx1.boot.F11-->1 of 1<!--/--> |
| Bystander | F13 | second impact 3 s after the first | <!--=qnx1.boot.F13-->1 of 1<!--/--> |
| Bystander | F14 | manual SOS | <!--=qnx1.boot.F14-->1 of 1<!--/--> |
| Journal removed | F3 | reset right after the journal write; desk unreachable until after the reset | <!--=qnx1.nojournal.F3-->0 of 42<!--/--> |
| Journal removed | F4 | reset after the desk received the call, before it answered | <!--=qnx1.nojournal.F4-->0 of 10<!--/--> |
| Journal removed | F5 | emulator killed (power cut) after the journal write | <!--=qnx1.nojournal.F5-->0 of 10<!--/--> |
| Journal removed | F6 | call service killed | <!--=qnx1.nojournal.F6-->0 of 10<!--/--> |
| Ordinary layout, no journal | F0 | no fault | <!--=qnx1.conventional.F0-->10 of 10<!--/--> |
| Ordinary layout, no journal | F3 | reset right after the journal write; desk unreachable until after the reset | <!--=qnx1.conventional.F3-->0 of 42<!--/--> |

In the first campaign the ordinary layout also had no journal; the second campaign's ordinary layout has it.

### On a computer

A build of [core/](core/) with a simulated car, network and desk, over <!--=records-->42<!--/--> real crash recordings.

| Case | What is done | Exactly one incident |
|---|---|---|
| H0 | nothing | <!--=host.H0-->42 of 42<!--/--> |
| H1 | reset 10 ms after the trigger | <!--=host.H1-->42 of 42<!--/--> |
| H2 | reset while the desk's answer is in flight | <!--=host.H2-->42 of 42<!--/--> |
| H3 | reset after delivery | <!--=host.H3-->42 of 42<!--/--> |
| H4 | desk unreachable for 4 s | <!--=host.H4-->42 of 42<!--/--> |
| Journal removed | reset 10 ms after the trigger | <!--=host.A-journal-->0 of 42<!--/--> |

<!--=tests.c-->21<!--/--> named C tests cover the trigger's edges, torn journal writes, 10,000 encoded messages and 20,000 damaged
SIP inputs ([core/tests/test_core.c](core/tests/test_core.c)).

Crash data: [NHTSA Vehicle Crash Test Database](https://www.nhtsa.gov/research-data), accelerometers on real cars,
listed with file hashes in [data/nhtsa/manifest.json](data/nhtsa/manifest.json). Driving data:
[Driving Events Dataset](https://zenodo.org/records/6570972), CC BY 4.0.

## Real and replayed

| Part | Status |
|---|---|
| Trigger, encoder, journal, state machine | Real code, tested on a computer |
| SIP and the eCall data format | Real messages, checked against an independent decoder |
| QNX services, security policy, boot image | Real code, run on a QNX 8.0 guest under QEMU emulation |
| Crash accelerometer data | Real NHTSA recordings, replayed. Two records report a speed change no collision allows; their figure and injury estimate are not shown ([Finding 11](docs/FINDINGS.md)) |
| Satellite position, modem, 112 desk, crash sensor | Stand-ins |

It will not cancel an automatic call, decide dispatch or send voice, and it cannot help when the computer resets
before the crash is detected.

## Who it is for

A telematics or cockpit team weighing QNX for the eCall function that new EU cars need from 1 January 2027 gets a
working reference for how each piece maps onto QNX. A 112 centre's integrator can test what a crashed car sends.
A developer can learn, from the codelab, to make a QNX service finish its job after a reset.

## What is missing for real use

- EU type approval of the eCall system, including the full-scale impact test.
- A real 4G/5G IMS modem and the voice channel.
- End-to-end conformance testing against the current eCall standards.
- Satellite positioning hardware and the airbag unit's own crash signals.
- QNX OS for Safety, the certified variant, in place of the standard QNX 8.0 used here.
- Vehicle hardware: every run here is on an emulator.
- A security policy written for a production system; this one covers these test images.

## Claims

| Claim | Code | Test or evidence |
|---|---|---|
| One crash, one incident, across a reset | [journal.c](core/src/journal.c), [fsm.c](core/src/fsm.c) | F3, F4, F5 in [evidence](evidence) |
| A torn write never destroys the older record | [journal.c](core/src/journal.c) | [test_core.c](core/tests/test_core.c) |
| No measurement is invented | [fsm.c](core/src/fsm.c) | `test_a_reset_before_the_pulse_is_complete_sends_no_crash_measurement` in [test_msd_cross.py](tests/cross/test_msd_cross.py) |
| Only the call service reaches the modem | [bystander.secpol](qnx/image/bystander.secpol) | F11 with and without the policy; [test_policy.py](tests/test_policy.py) |
| The call comes back without the system disk | [build.py](qnx/image/build.py) | F15, F16 |
| A hung service is replaced | [ecalld.c](qnx/ecalld/ecalld.c) | F7 |
| Infotainment load does not stop the call | [ivisim.c](qnx/ivisim/ivisim.c) | F1, F2 |
| Braking and potholes do not call | [crash.c](core/src/crash.c) | [docs/results/noncrash.json](docs/results/noncrash.json) |
| The message decodes with a library we did not write | [codec.c](core/src/codec.c) | [psap/msd.py](psap/msd.py), [tests](tests) |
| The pass rules were not changed after the fact | [PREREG.md](docs/PREREG.md) | [check_prereg.py](tools/check_prereg.py) |

## For judges

| Criterion | Where it is answered |
|---|---|
| Technological Implementation | [core/](core/), [qnx/](qnx/), the policy, [evidence/](evidence), [tests/](tests/) |
| Design | the site's [desk](https://bystander-nine.vercel.app/desk) and [crash lab](https://bystander-nine.vercel.app/lab), [DESIGN.md](DESIGN.md) |
| Potential Impact | [the problem](#the-problem), [docs/MOMENT.md](docs/MOMENT.md) |
| Innovation and AI Creativity | [docs/THESIS.md](docs/THESIS.md), [docs/FINDINGS.md](docs/FINDINGS.md), the kernel-state fault placement |

[docs/JUDGE.md](docs/JUDGE.md) has a 60 second, a 3 minute and a 10 minute path.

## Build and run

**Host (tests and site), Windows or Linux:** Python 3.11 or later, a C11 compiler, Node 20 or later. Commands above.

**QNX:** QNX SDP 8.0, target x86_64 on QEMU, toolchain `qcc -Vgcc_ntox86_64`. SDP packages beyond the base: High
Availability and Security Policy.

Windows (PowerShell), with the SDP in `~/qnx800` and QEMU in `~/qemu`:

```powershell
cmd /c "%USERPROFILE%\qnx800\qnxsdp-env.bat && make -C qnx"
python qnx/image/build.py --out $HOME/bxwork/boot-secure
python qnx/image/build.py --out $HOME/bxwork/conventional-journal --layout conventional
python qnx/image/build.py --out $HOME/bxwork/boot-secure-open --open-paths --monitor
python qnx/image/build.py --out $HOME/bxwork/boot-nopolicy-open --secpol none --open-paths
python bench/run_matrix.py --set my-run --image boot-secure --rows F3
```

Linux: `source ~/qnx800/qnxsdp-env.sh && make -C qnx`, then the same `build.py` lines. The Linux image build has
not been run for this project.

## Repository map

| Path | Contents |
|---|---|
| `core/` | Portable C: trigger, injury estimate, data encoder, journal, SIP, state machine |
| `qnx/` | QNX services, tools, security policy and image build |
| `codelab/` | The codelab and its source files |
| `psap/` | 112 desk stand-in |
| `bench/` | Data fetch, fault runs, fact generation |
| `evidence/` | Console log, desk log and verdict of every counted QNX run |
| `tools/` | Copy, claims and pre-registration checkers |
| `data/` | Crash recordings, driving events, position track |
| `web/` | Site |
| `docs/` | Rules, standards, findings, judge walk-through |

[Standards and sources](docs/STANDARDS.md) · [Licence note on published results](docs/LICENCE_NOTE.md)

## Licence

Apache-2.0. See [LICENSE](LICENSE). Map data © OpenStreetMap contributors.
