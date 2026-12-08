# Handoff

## State (2026-12-08): 0.1.0
* Both CPUs build with SDK 1.1 (`release/release.sh`); catalog check, install smoke test and offline host test pass.
* **Live III (MPC 3.11.0):** a beta ("Jade Beta") ran inside MPC: skin, notes, RANDOM, banks, board refits, 13 % idle / 18 % with
  six notes of one A76 core. The released 0.1.0 is installed there as "Jade" and loads in MPC (PLAY page checked; "Jade Beta" is still installed too).
  So there is **no `tested.json` yet**: add one after the released build is loaded in MPC.
* **32-bit: untested on hardware.** It makes sound under emulation. The effect DSPs are interpreted there.
* Level (test host on the device, velocity 100, medians; one note / four-note chord peak, dBFS): Jade -19 / -12,
  JV-880 -20 / -14, Osirus -16 / -10. Jade's scale is upstream's (1/131072), so no make-up gain.
* Not checked on a device: clicks on patch changes by ear (render() waits for a late emulator, so the underrun count would not
  show them; patch loads cost up to ~480 % of one block, the ring now runs ahead for them), MIDI timing, project save / reload,
  favourites.

## Next
1. Listening test of the release build on the Live III, then add `tested.json`
   (`[{ "id": "jade", "version": "0.1.0", "device": "MPC Live III (Gen2)", "firmware": "...", "date": "..." }]`).
2. Force: measure the 32-bit build.

## Notes
* The engine's copy of the 486-byte temp patch is the truth; the board is only written to (whole patch on load, DT1 runs on
  edit, gated by `firmwareDigested()`).
* The emulator thread is pinned to the fast cores.
* `params.lock` is now frozen: append only, never `gen_params.py --relock`.
* The package ships no `jade-roms/` (the installer keeps it as user data); the plugin makes it on first load.
