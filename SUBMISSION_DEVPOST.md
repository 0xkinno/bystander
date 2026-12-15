# Devpost submission text

Mirrors the fields of the live form. Numbers come from the result files; `python tools/check_claims.py` recounts the
ones in the README.

## Project name
Bystander

## Elevator pitch
When a car crashes on an empty road, the car itself calls 112, even when the crash has just reset its computer.

## Category
Automotive & Mobility

## Bonus categories
Best use of QNX-specific Technologies · Best Codelab

## Inspiration
Picture a road in County Mayo at twenty to two in the morning. A driver leaves it, strikes a pole, and her phone is under the seat. Nobody saw it. The only thing that knows is the car.

Then we asked what the car's computer does in the half second after the crash. The same impact that should trigger the call can reset that computer, and a call that exists only in memory when the restart comes never happens. Europe will require cars to place this call on modern networks from 1 January 2027, so the question is practical, not hypothetical. We wanted a design where the answer is "it finishes the same call", and we wanted to prove it by taking parts away, not by describing it.

## What it does
Bystander is the emergency call for a crashed car.

- It notices the crash, **writes the call to disk first**, then calls 112 with the standard eCall data (RFC 8147).
- After a reset it **comes back first, reads its journal and finishes the same call**: one crash, one incident.
- The call-taker sees position, heading, vehicle and, when it was measured, the speed change. They choose what to send. **No model makes that call.**
- A forged call from the infotainment software is refused by the kernel, not by our code.
- The live site lets anyone drag a reset onto a real crash recording, switch the journal off, and watch the call disappear.

The demo film walks through all of it with a driver (Aoife), a call-taker (Declan) and a technician (Ruth).

## How we built it
- **Six C services on QNX 8.0**: a crash trigger, a call service (`ecalld`), a modem and position stand-in, a technician tool and a deliberately hostile infotainment program.
- **QNX features doing real work**: resource managers and message passing at the sender's priority along the call path, services in the boot image started by the System Launch and Monitor service, a High Availability Manager heartbeat, an enforced security policy with one type per program, raw block access with `fsync` for the journal, and kernel trace events to read back the order of what happened.
- **A two-slot, checksummed journal** on its own raw disk, so a torn write leaves the previous record intact.
- **A portable core** in C that also runs in the browser as WebAssembly, so anyone can replay a crash without a QNX licence.
- **A Python stand-in** plays the 112 desk over real SIP messages.
- **A test bench** that boots a fresh QNX 8.0 guest under QEMU for every run and injects faults by the state the kernel reports. Pass rules were written down before the first run.
- **The site** is React and TypeScript. The film was made with Playwright, Blender and ffmpeg, from our own 3D car.

## Evidence of QNX use
- Services in the boot image, started by SLM: with the system file system wiped or the start-up hung, the call was
  still delivered in 10 of 10 runs each; the ordinary layout with the same journal delivered 0 of 10 each.
- Security policy (secpol), one type and one user per program: 200 forged calls refused with the file permissions
  opened; 200 accepted without the policy.
- Resource managers and message passing at the sender's priority along the whole call path.
- High Availability Manager heartbeat: a stopped call service is killed and restarted, 5 of 5.
- procnto priority cap, procmgr_ability, raw block access with fsync for the journal, TraceEvent user events.
- DCMD_PROC_TIDSTATUS and thread state: a fault is injected while the kernel holds the service with its call out.

## What we measured
102 runs on a QNX 8.0 guest under QEMU in the second campaign, plus 277 in the first, each a fresh emulator, with
the pass rules written down before the first run.

- Reset right after the journal write: 10 of 10 ended in one incident. Without the journal (first campaign): 0 of 42.
- Call service killed while the kernel held it, call out and unanswered: 10 of 10.
- Crash calls from 169 recorded driving events, 62.4 minutes of recorded driving and 13 generated jolts: 0.

No QNX timing is published. The rows that fail are the designs with a part removed.

## Challenges we ran into
- **Our first security policy broke the network** and left the watchdog unable to end a hung service. Confinement and recovery pull against each other, and the policy had to be rewritten until both held.
- **The priority cap was silently lost to shell quoting.** The run looked fine and the cap was not there. We now check for the effect, not the command.
- **Timing luck is a poor way to inject a fault.** We stopped guessing and used the thread state the kernel reports to place the fault at the worst instant: service held, call out, unanswered.
- **A policy drafted for one boot layout did not fit another.**
- **Honest reporting.** The QNX licence does not allow published timings, so we publish pass and fail counts only, and we label what is a stand-in.

Each is written up in `docs/FINDINGS.md`.

## Accomplishments that we're proud of
- **Every claim has a row where the part is removed.** With the journal: 10 of 10 resets ended in one incident. Without it: 0 of 42.
- **The boot image brings the call back** with the system disk wiped or the start-up hung, 10 of 10 each. Started the ordinary way with the same journal: 0 of 10 each.
- **200 forged calls refused** by the security policy with the file permissions opened. Without the policy, 200 accepted.
- **379 counted runs** on a real QNX 8.0 guest, each in a fresh emulator, and 0 crash calls from 169 recorded driving events and 62.4 minutes of recorded driving.
- **A codelab** that teaches any developer to make a QNX service finish its job after a reset, offered upstream as a pull request to qnx/codelabs.

## What we learned
- **Write before you act.** The order of two steps is the whole design.
- **A watchdog needs permission to kill.** Security and recovery must be designed together.
- **A refusal is only real once you have tried the forgery with the permissions opened.** Otherwise the file permissions were doing the work.
- **State the limits first.** It runs on an emulator, not yet in a car. Sensor, modem, position and desk are stand-ins. Saying so made every other number easier to trust.

## What's next for Bystander
- Run it on vehicle hardware with a real IMS modem and voice channel.
- eCall conformance testing against the published standards.
- Move the safety-relevant services to QNX OS for Safety.
- Get the codelab merged, so the next developer starts from our mistakes, not their own.

## Built with
c · qnx · qnx-neutrino · python · webassembly · react · typescript · sip

## Links
- Repository: https://github.com/0xkinno/bystander
- Live site: https://bystander-nine.vercel.app
- Codelab (bonus): https://github.com/qnx/codelabs/pull/161 (pull request to qnx/codelabs; rendered at https://bystander-nine.vercel.app/codelab)
- Video (2:50): https://youtu.be/TZe-fPY598Q

## Build instructions, in short
QNX SDP 8.0 with the High Availability and Security Policy packages, target x86_64 on QEMU. `make -C qnx`, then
`python qnx/image/build.py --out <dir>`, then `python bench/run_matrix.py --set my-run`. The host tests need no QNX
licence: `make -C core test && python -m pytest`.
