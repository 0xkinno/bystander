# For judges

## 60 seconds
1. Open the site and press **Watch the call**.
2. Watch one crash become one incident across a reset.

## 3 minutes
1. Open **Crash lab**.
2. Drag the reset along the time axis.
3. Switch the journal off: the call disappears.
4. Set the reset to 0 ms: the case this design cannot save.

## 10 minutes
1. Clone the repository.
2. `pip install -r requirements.txt && make -C core test && python -m pytest`
3. `python tools/check_claims.py` recounts every number in the README from the result files.
4. Read `core/src/journal.c`, then `core/src/fsm.c`, then `qnx/ecalld/ecalld.c`, then `qnx/image/bystander.secpol`.
5. Open `evidence/counted-2/`: the `F11` folders show the kernel refusing forged calls, and the same forgeries accepted
   without the policy.

## The codelab
Read it on the site under **Codelab**, or as the [pull request to qnx/codelabs](https://github.com/qnx/codelabs/pull/161).

## What is and is not proven
The services run on a QNX 8.0 guest under software emulation; every counted run is in `evidence/`, with the pass
rules in `docs/PREREG.md`, written before each campaign. Other numbers come from a computer build and say so. Nothing
has run on vehicle hardware, the sensor, modem, position and desk are stand-ins, the security policy was drafted for
these test images and is not a certified one, and no QNX timing is published.
