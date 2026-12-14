# Thesis

A 112 call-taker receives one decoded emergency call from a crashed car, because the call was written down before it
was made and comes back first from the QNX boot image after the crash resets the computer.

**Assumption being tested.** That a car's emergency call works after a crash. It runs on the computer the crash has
just disturbed.

**Three mechanisms.**

1. *Written before it is made.* Two slots, a sequence number and a checksum. A write that is cut short leaves the
   previous record intact.
2. *First back after a reset.* The call service is part of the QNX boot image.
3. *Nothing delays it or fakes it.* Message passing carries priority along the call path, the kernel caps the
   priorities other software can ask for, and a security policy decides which program may talk to which, whatever the
   file permissions say.

Mechanism 1 is tested on a computer and on a QNX 8.0 guest. Mechanism 2 is tested on the guest against the same
programs and journal started from the system disk, as pass or fail when that disk or its start-up does not come back.
Mechanism 3 is tested on the guest by forged calls with the file permissions opened, with and without the policy, and
by the priority request.

**Where judgement sits.** Deterministic C decides whether to call, what to send and whether the call arrived. A
published injury model only informs the person at the desk. That person decides dispatch.

**The guarantee.** A crash above the trigger reaches the desk as exactly one incident with decodable data, even if
the computer resets after the trigger. Nothing below the trigger calls.
