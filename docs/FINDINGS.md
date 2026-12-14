# Findings

Things learned while building. Computer build unless stated.

1. **A half-measured crash reads as a minor one.** The first design journalled the speed change at the moment of
   the trigger, when it was about 8 km/h. After an early reset the desk showed a small crash and "injury unlikely"
   for a 38 km/h pole strike. The car now sends no crash measurement until the pulse is complete.
   Test: `test_a_reset_before_the_pulse_is_complete_sends_no_crash_measurement`.
2. **Some public crash records are the barrier, not the car.** In several NHTSA side and offset tests the first
   vehicle listed is the moving barrier. Those signals are now excluded.
3. **Some public records hold one signal under both axes.** Files for X and Y with identical hashes are excluded.
4. **Rear tests.** The rear-impact tests checked carry no usable accelerometer signal, so none are included.
5. **A reset that lands before the trigger cannot be recovered.** The restarted service sees only the rest of the
   pulse. The crash lab shows this when the reset is set to 0 ms.
6. **The eCall additional data is not byte aligned** inside the message, so it must be checked as bits, not by
   searching the message for its bytes.
7. **QNX: a watchdog heartbeat shorter than one second is refused.** `ham_attach_self` with 250 ms returned
   `EINVAL`; `HAMHBEATMIN` is the floor.
8. **QNX: the priority cap was silently missing.** The `procnto -P 22` option was lost to quoting on the way through
   `mkqnximage`, and a development run saw priority 63 granted to the infotainment program. The F2 row checks the
   refusal itself for this reason.
9. **QNX: `mkqnximage` kept an old image** when the output directory existed. The build script removes it first.
10. **The ordinary-layout comparison is weaker than it looks.** It also lacks the journal, so it does not isolate
    what starting from the boot image changes, and without published timings this campaign cannot.
11. **One public crash record reports a speed change three times its closing speed.** NHTSA test 10911: 100.9 km/h
    within 150 ms at a closing speed of 32.5 km/h. No collision can do that, so the channel is bad. The rule now is:
    a record whose speed change exceeds 1.25 times the closing speed plus 3 km/h is flagged, and neither its speed
    change nor its injury band is shown. The rule also catches test 10993 (74.7 km/h at 56.4 km/h), only just over
    the line. Both stay in the counted runs, which judge whether the call arrived, and the car itself cannot apply
    the rule because it never knows the closing speed.
12. **The guest and the crash lab described different cars.** The guest had the driver on the left and the lab on the
    right, so one side-pole record read as driver side in one and the other side in the other, with a different injury
    estimate. Both now take the vehicle from one function in `core/`.
13. **QNX: the drafted policy broke the network.** `secpolgenerate` recorded no permissions for the derived type the
    network stack switches to after start-up (`io_sock_t__run`), and no program could open a socket once the switch
    happened. The test images now leave the stack in its start-up type and do not request the switch.
14. **QNX: a policy drafted from one layout does not fit another.** The standard start-up scripts use permissions
    that were never recorded once the boot image took over the network. The ordinary-layout image now runs the same
    link script as the boot image, started later from the system disk, so both run the same parts under one policy.
15. **QNX: a monitor inside an enforced system needs its own type.** `secpolmonitor` wrote nothing until it ran as
    its own type with the abilities to read the kernel trace; then it named each refusal (type, ability, target). It
    also showed that the watchdog lacked the priority range it needs to end a hung service, which no drafted policy
    had recorded because no hang happened while drafting.
16. **Where the call service waits.** Held by the kernel while its INVITE is unanswered, its first thread is in
    `STATE_RECEIVE` on its own channel: it never blocks on the modem, so the answer is something it collects later.
17. **Not run: the Linux build path and a third-party SIP server.** `build.py` has a Linux branch, but Linux does not
    start on the build machine, so it has not been run. For the same reason SIPp was not run against the car.
