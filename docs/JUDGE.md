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
3. Read `core/src/journal.c`, then `core/src/fsm.c`, then `qnx/ecalld/ecalld.c`.

## What is and is not proven
The QNX services have not yet been compiled or run on a guest. Every number published comes from a computer build and
says so.
