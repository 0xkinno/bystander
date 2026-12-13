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
   priorities other software can ask for, and the infotainment user is refused at the modem by file permissions.

Mechanism 1 is tested on a computer and on a QNX 8.0 guest. Mechanism 2 is built and run on the guest, without a
timing comparison. Mechanism 3 is run on the guest for the priority cap and the refusal; no kernel security policy is
enabled.

**Where judgement sits.** Deterministic C decides whether to call, what to send and whether the call arrived. A
published injury model only informs the person at the desk. That person decides dispatch.

**The guarantee.** A crash above the trigger reaches the desk as exactly one incident with decodable data, even if
the computer resets after the trigger. Nothing below the trigger calls.
