# Handoff

## State (2026-12-08)
* Engine, front end, parameters (708, `params.lock`), skin (23 pages, blue LCD), arm64 build, offline test: done.
* **Jade Beta runs on the Live III (MPC 3.11.0)**: skin draws, plays, RANDOM and card refits work, emulator thread SCHED_FIFO on
  an A76 core, 13 % idle / 18 % with six notes. A test track needs REC ARM (and monitoring) to take the remote's MIDI.
* Level (same test host on the device, velocity 100, medians over patches; one note / four-note chord peak, dBFS):
  Jade -19 / -12, JV-880 -20 / -14, Osirus -16 / -10, Mono-101 -16 / -16, Model-72 -9 / -9. Jade's scale is upstream's
  (1/131072) and its loudest chord reached -3, so no make-up gain.
* The envelope fix on PLAY (Pitch widget; the ADSR widget drew its decay dot off the line) is built, **not yet installed**.
* Not checked: glitches by ear on patch changes (render() waits for a late emulator, so the underrun count would not show
  them; patch loads cost up to ~480 % of one block), MIDI timing, project save / reload on the device, favourites there.

## Next
1. `./build-sdk.sh beta`, `mpc_remote.py 192.168.2.217 update --yes --drive nvme <folder>`, ask before the restart.
2. User's listening test. If patch changes click, raise the ring target while a load is pending.
3. Force (armv7): the effect DSPs have no 32-bit JIT. Measure before deciding.

## Notes
* The engine's copy of the 486-byte temp patch is the truth; the board is only written to (whole patch on load, DT1 runs on
  edit, gated by `firmwareDigested()`).
* Benchmarks on the Live III with silent waves: one A76 core, about 13 % idle and 19 % with 12 notes; patch loads spike well
  over 100 % for a block, so the ring runs ahead (`host_block` + 256 frames). The emulator thread is pinned to the fast cores.
* Validator error "missing file32" is expected while this is Gen2 only.
* `params.lock` may still be rebuilt (`gen_params.py --relock`) until the first release, never after.
