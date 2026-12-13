# Bystander

[![tests](https://github.com/0xkinno/bystander/actions/workflows/tests.yml/badge.svg)](https://github.com/0xkinno/bystander/actions/workflows/tests.yml)
![licence](https://img.shields.io/badge/licence-Apache--2.0-8C3A14)
![target](https://img.shields.io/badge/target-QNX%20SDP%208.0-15110E)

When a car crashes on an empty road at night, Bystander makes sure the car itself calls 112 with where it is and how
hard it hit, even when the crash has just reset the car's computer.

![A car off a country road at night, its call arcing to the 112 desk](docs/img/banner.png)

A driver alone leaves the road at 01:40 and cannot reach a phone. The car has to make the call, on a computer the
same crash has just disturbed. Bystander writes the call to disk before it sends it, starts the call service from
the QNX boot image after a reset, and finishes the same call.

> **Where this stands.** The six services run on a QNX 8.0 guest under QEMU software emulation, and 277 fault runs
> are recorded in [evidence/counted-1](evidence/counted-1). Sensor, modem, position and 112 desk are stand-ins.
> Nothing here has run on vehicle hardware.

| | |
|---|---|
| Live site | [bystander-nine.vercel.app](https://bystander-nine.vercel.app) · [desk](https://bystander-nine.vercel.app/desk) · [crash lab](https://bystander-nine.vercel.app/lab) |
| Category | Automotive and Mobility |
| Built with | C on QNX SDP 8.0 targets, Python (desk and checks), React and WebAssembly (site) |
| Licence | Apache-2.0 |

| Desk replay | Crash lab |
|---|---|
| ![The 112 call-taker's screen](docs/img/desk.png) | ![The crash lab with a movable reset](docs/img/lab.png) |
| **Evidence** | **The moment** |
| ![The evidence page](docs/img/evidence.png) | ![The landing page](docs/img/moment.png) |

## The problem

A car leaves a rural road. Nobody sees it. The driver's phone is under the seat.

| What is true | Source |
|---|---|
| 52% of EU road deaths in 2023 were on rural roads | [European Commission](https://transport.ec.europa.eu/news-events/news/eu-road-fatalities-drop-3-2024-progress-remains-slow-2025-03-18_en) |
| eCall is estimated to speed emergency response by 40% in towns and 50% in the countryside | [European Commission](https://transport.ec.europa.eu/transport-themes/smart-mobility/road/its-directive-and-action-plan/interoperable-eu-wide-ecall_en) |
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
serious injury. They can ask the car for fresh data. They decide what to send; the software never does.

## Try it in two minutes

Open the [crash lab](https://bystander-nine.vercel.app/lab), or run the site locally:

```bash
cd web && npm install && npm run dev
```

Open the crash lab, drag the reset along the time axis, switch the journal off, and watch the call disappear. Set the
reset to 0 ms to see the case this design cannot save.

Run the tests (any computer, no QNX licence):

```bash
pip install -r requirements.txt
make -C core test
python -m pytest
```

## How it works

```mermaid
flowchart LR
  subgraph car["Car computer (QNX 8.0 target)"]
    rcm[rcmsim<br/>crash sensor stand-in] -->|message pass| ecalld[ecalld<br/>trigger, journal, call]
    gnss[gnssd<br/>position stand-in] --> ecalld
    ecalld <--> journal[(two-slot journal)]
    ecalld -->|message pass| modem[modemd<br/>modem stand-in]
    ivi[ivisim<br/>hostile neighbour] -. refused by file permissions .-x modem
    tech[ecallctl<br/>technician] --> ecalld
  end
  modem <-->|SIP, RFC 8147| desk[112 desk stand-in]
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

## Evidence of QNX use

Compiled with SDP 8.0 and run on a guest. Kernel trace events are emitted but the campaign does not read them.

| QNX feature | Where | What breaks without it |
|---|---|---|
| Resource manager and message passing | [qnx/common/rm.c](qnx/common/rm.c) | No single owner for the trigger and incident files |
| High availability manager client and heartbeat | [qnx/ecalld/ecalld.c](qnx/ecalld/ecalld.c) | A hung call service is never restarted |
| Raw block journal with `fsync` | [qnx/ecalld/ecalld.c](qnx/ecalld/ecalld.c) | A reset erases the call |
| `TraceEvent` user events | [qnx/ecalld/ecalld.c](qnx/ecalld/ecalld.c) | The order of events cannot be checked from the kernel log |
| Boot image services, restarted by SLM | [qnx/image/build.py](qnx/image/build.py) | The call waits for the rest of the system |
| Kernel priority cap (`procnto -P`) | [qnx/image/build.py](qnx/image/build.py) | Other software can take the top priorities |
| Real-time priority on the sensor path | [qnx/rcmsim/rcmsim.c](qnx/rcmsim/rcmsim.c) | Load can delay the crash pulse |
| Neighbour that attacks: forged calls, priority grab | [qnx/ivisim/ivisim.c](qnx/ivisim/ivisim.c) | Refusals are claimed and never attempted |

## Measured

Numbers come from [docs/FACTS.json](docs/FACTS.json), generated from committed result files. No QNX timing is
published.

### On a QNX 8.0 guest

Each run is a fresh emulator. Pass rules were written down before the first run in [docs/PREREG.md](docs/PREREG.md).
No run is void; one was void at first and run again.

| Image | Row | What is done | Passed |
|---|---|---|---|
| Bystander | F0 | no fault | 42 of 42 |
| Bystander | F1 | infotainment program killed at the trigger | 5 of 5 |
| Bystander | F2 | infotainment program saturates the processors and asks for priority 63 | 5 of 5 |
| Bystander | F3 | reset right after the journal write; desk unreachable until after the reset | 42 of 42 |
| Bystander | F4 | reset after the desk received the call, before it answered | 10 of 10 |
| Bystander | F5 | emulator killed (power cut) after the journal write | 10 of 10 |
| Bystander | F6 | call service killed | 10 of 10 |
| Bystander | F7 | call service stopped, as if hung | 10 of 10 |
| Bystander | F8 | desk unreachable for 20 s | 10 of 10 |
| Bystander | F9 | desk asks for new data | 1 of 1 |
| Bystander | F10 | every sensor frame damaged | 5 of 5 |
| Bystander | F11 | infotainment user tries 100 times to send a call itself | 1 of 1 |
| Bystander | F13 | second impact 3 s after the first | 1 of 1 |
| Bystander | F14 | manual SOS | 1 of 1 |
| Journal removed | F3 | reset right after the journal write; desk unreachable until after the reset | 0 of 42 |
| Journal removed | F4 | reset after the desk received the call, before it answered | 0 of 10 |
| Journal removed | F5 | emulator killed (power cut) after the journal write | 0 of 10 |
| Journal removed | F6 | call service killed | 0 of 10 |
| Ordinary layout | F0 | no fault | 10 of 10 |
| Ordinary layout | F3 | reset right after the journal write; desk unreachable until after the reset | 0 of 42 |

The ordinary layout also has no journal, so its 0 of 42 shows what the journal does, not what the boot image does.
No kernel security policy is enabled; the forged calls are refused by file permissions.

### On a computer

A build of [core/](core/) with a simulated car, network and desk.

**Faults, across 42 real crash recordings**

| Case | What is done | Exactly one incident |
|---|---|---|
| H0 | nothing | 42 of 42 |
| H1 | reset 10 ms after the trigger | 42 of 42 |
| H2 | reset while the desk's answer is in flight | 42 of 42 |
| H3 | reset after delivery | 42 of 42 |
| H4 | desk unreachable for 4 s | 42 of 42 |
| Journal removed | reset 10 ms after the trigger | 0 of 42 |

**It should not call, and did not**

| Input | Calls |
|---|---|
| 169 recorded braking, turning and pothole events | 0 |
| 62.4 minutes of recorded driving (hardest 150 ms window: 5.94 km/h, trigger at 8) | 0 |
| 13 generated jolts | 0 |

Crash data: [NHTSA Vehicle Crash Test Database](https://www.nhtsa.gov/research-data), accelerometers on real cars,
listed with file hashes in [data/nhtsa/manifest.json](data/nhtsa/manifest.json). Driving data:
[Driving Events Dataset](https://zenodo.org/records/6570972), CC BY 4.0.

## What it will not do

It will not cancel an automatic call. It will not decide dispatch. It will not send voice. It cannot help when the
computer resets before the crash is detected.

## Real and replayed

| Part | Status |
|---|---|
| Trigger, encoder, journal, state machine | Real code, tested on a computer |
| SIP and the eCall data format | Real messages, checked against an independent decoder |
| Crash accelerometer data | Real NHTSA recordings, replayed |
| Satellite position, modem, 112 desk, crash sensor | Stand-ins |
| QNX services | Real code, run on a QNX 8.0 guest under QEMU emulation |

## Judging criteria

| Criterion | Where to look |
|---|---|
| Technological Implementation | [core/](core/), [qnx/](qnx/), [tests/](tests/) |
| Design | the site's desk and crash lab, [DESIGN.md](DESIGN.md) |
| Potential Impact | [docs/MOMENT.md](docs/MOMENT.md) |
| Innovation and AI Creativity | [docs/THESIS.md](docs/THESIS.md), [docs/FINDINGS.md](docs/FINDINGS.md) |

## Build and run

**Host (tests and site):** Python 3.11 or later, a C11 compiler, Node 20 or later. Commands above.

**QNX:** QNX SDP 8.0, target x86_64 on QEMU, toolchain `qcc -Vgcc_ntox86_64` from the SDP.

```bash
source ~/qnx800/qnxsdp-env.sh
make -C qnx
```

Binaries land in `qnx/build/x86_64`. To build the three guest images and run the campaign (Windows, SDP in
`~/qnx800`, QEMU in `~/qemu`, HAM package installed):

```bash
python qnx/image/build.py --out ~/bxwork/boot
python qnx/image/build.py --out ~/bxwork/nojournal --journal off
python qnx/image/build.py --out ~/bxwork/conventional --layout conventional --journal off
python bench/run_matrix.py --set my-run
```

## Repository map

| Path | Contents |
|---|---|
| `core/` | Portable C: trigger, injury estimate, data encoder, journal, SIP, state machine |
| `qnx/` | QNX services and the technician tool |
| `psap/` | 112 desk stand-in |
| `bench/` | Data fetch, fault runs, fact generation |
| `evidence/` | Console log, desk log and verdict of every counted QNX run |
| `data/` | Crash recordings, driving events, position track |
| `web/` | Site |
| `docs/` | Rules, standards, findings, judge walk-through |

## Standards and sources

See [docs/STANDARDS.md](docs/STANDARDS.md).

## Licence

Apache-2.0. See [LICENSE](LICENSE). Map data © OpenStreetMap contributors.
