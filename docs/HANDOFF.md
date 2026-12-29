# Handoff

## 2026-12-30: freeze on a second Jade (#3), fixed in 0.1.5
* Cause (Live III, MPC 3.11): the plugin told the host about all its values at once; MPC copies each to 16 listeners on a
  10,240-slot queue and deadlocks when it is full. The queue held 10,235 Jade parameter notices. Same as JV-880 2.0.6.
* Fix: the JV-880 2.0.6 `HostBudget`. Offline: `tests/flood.sh` 36,080 messages before, 8,960 after; `tests/run.sh` OK.
  A patch change now takes up to 3 s to reach every host value.
* Live III with the fixed build: second Jade added (0.1.4 froze there), patch change, save and load of a two-Jade project: OK.
* Not tested: three or more Jades, Jade beside other large plugins, the "screen not shown" symptom of #3 (not reproduced).

## State (2026-12-10): 0.1.2 is Gen2 only (0.1.1: pop-up lists, sigil and mark)
* arm64 builds with SDK 1.1 (`release/release.sh`); catalog check, install smoke test and offline host test pass.
* **Live III (MPC 3.11.0):** 0.1.1 installed as "Jade" and checked by the user (`tested.json`). "Jade Beta" removed.
* **32-bit dropped (0.1.2).** Tried on a Force 2026-12-09: jade-emu thread ~85 % of a core flat out, MPC's CPU meter 400-490 % (19 % with
  Clementine-XT), because render() waits for the emulator; no underrun line is logged when it never catches up. Not usable.
* Level (test host on the device, velocity 100, medians; one note / four-note chord peak, dBFS): Jade -19 / -12,
  JV-880 -20 / -14, Osirus -16 / -10. Jade's scale is upstream's (1/131072), so no make-up gain.
* Not checked on a device: clicks on patch changes by ear (render() waits for a late emulator, so the underrun count would not
  show them; patch loads cost up to ~480 % of one block, the ring now runs ahead for them), MIDI timing, project save / reload,
  favourites.

## Next
1. Nothing open. 0.1.2 is not yet on the Live III (it is packaging only; tested.json still says 0.1.1).

## Notes
* `version.xml` `<uiversion>` is always 0.1.0.0, whatever the plugin's version. A higher one makes MPC refuse to load it.
* The MPC's own menu does not work for these pickers: they are drawn lists on `ui_open` (`skin_pages.py`, `pick_list`).
* The engine's copy of the 486-byte temp patch is the truth; the board is only written to (whole patch on load, DT1 runs on
  edit, gated by `firmwareDigested()`).
* The emulator thread is pinned to the fast cores.
* `params.lock` is now frozen: append only, never `gen_params.py --relock`.
* The package ships no `jade-roms/` (the installer keeps it as user data); the plugin makes it on first load.
