# Thesis

A 112 call-taker receives one decoded emergency call from a crashed car, because the call was written down before it
was made and comes back first from the QNX boot image after the crash resets the computer.

**Assumption being tested.** That a car's emergency call works after a crash. It runs on the computer the crash has
just disturbed.

**Three mechanisms.**

1. *Written before it is made.* Two slots, a sequence number and a checksum. A write that is cut short leaves the
   previous record intact.
2. *First back after a reset.* The call service is part of the QNX boot image.
3. *Nothing delays it or fakes it.* Message passing carries priority along the call path, and a security policy
   decides which program may reach the modem.

Mechanism 1 is tested on a computer. Mechanisms 2 and 3 are design and code that still have to be proven on a QNX
8.0 guest.

**Where judgement sits.** Deterministic C decides whether to call, what to send and whether the call arrived. A
published injury model only informs the person at the desk. That person decides dispatch.

**The guarantee.** A crash above the trigger reaches the desk as exactly one incident with decodable data, even if
the computer resets after the trigger. Nothing below the trigger calls.
