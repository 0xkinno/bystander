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
A driver alone leaves a rural road at night and cannot reach a phone. The car has to make the call, on a computer the
same crash has just disturbed. A call that exists only in memory when the restart comes is a call that never happens.

## What it does
Bystander notices the crash, writes the call to disk, calls 112 with the standard eCall data (RFC 8147), and after a
reset finishes the same call: one crash, one incident. The call-taker sees position, heading, vehicle and, when it was
measured, the speed change and an injury estimate that informs triage only. They decide what to send.

## How we built it
Six C services on QNX 8.0: resource managers and message passing along the call path, services in the boot image
started by the System Launch and Monitor service, a High Availability Manager heartbeat, a two-slot checksummed
journal on a raw disk, one user per program and an enforced security policy. The portable core also runs in the
browser as WebAssembly. A Python stand-in plays the 112 desk.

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
The drafted security policy broke the network and left the watchdog unable to end a hung service; the priority cap
was silently lost to shell quoting; a drafted policy from one layout did not fit another. Each is written up in
docs/FINDINGS.md.

## Accomplishments we are proud of
Faults are placed by the state the kernel reports, not by timing luck. Every design claim has a row where the part is
removed and the failure is published.

## What we learned
Write before you act; a watchdog needs permission to kill; and a refusal is only real once you have tried the forgery
with the permissions opened.

## What's next
Vehicle hardware, a real IMS modem and voice channel, eCall conformance testing, and QNX OS for Safety.

## Built with
c · qnx · qnx-neutrino · python · webassembly · react · typescript · sip

## Links
- Repository: https://github.com/0xkinno/bystander
- Live site: https://bystander-nine.vercel.app
- Codelab (bonus): https://github.com/qnx/codelabs/pull/161 (pull request to qnx/codelabs; rendered at https://bystander-nine.vercel.app/codelab)
- Video: added with the submission

## Build instructions, in short
QNX SDP 8.0 with the High Availability and Security Policy packages, target x86_64 on QEMU. `make -C qnx`, then
`python qnx/image/build.py --out <dir>`, then `python bench/run_matrix.py --set my-run`. The host tests need no QNX
licence: `make -C core test && python -m pytest`.
