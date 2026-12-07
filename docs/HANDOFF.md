# Handoff

## State (2026-12-08)
* Engine, front end, parameters (707, `params.lock`), skin (23 pages, blue LCD), arm64 build, offline test: done.
* The offline test passes with the real firmware **and wave chips**, including sound checks. The full set (19 SR-JV80, cards,
  SysEx files) loads: 41 banks, 5228 patches.
* **Never installed on a device.** Level against hardware / upstream, MIDI timing and the skin on glass are unverified, and
  nobody has listened to it.
* The skin has only been seen as mock-ups (`docs/skin-preview/`).
* Tabs: PLAY, BANKS, COMMON, FX, TONE, LFO, CTRL, WAVES; the last four have sub-tabs A-D (8 sub-tabs a key at most, so the
  16 tone pages cannot share one).

## Next
1. `./build-sdk.sh beta` on the Live III (`mpc_remote.py ... update`, ask before the restart).
2. Check on the device: sound, CPU with real waves, underruns while loading patches (the effect DSPs recompile), the card
   refit gap, start-up time with all the boards.
3. Force (armv7): the effect DSPs have no 32-bit JIT. Measure before deciding.

## Notes
* The engine's copy of the 486-byte temp patch is the truth; the board is only written to (whole patch on load, DT1 runs on
  edit, gated by `firmwareDigested()`).
* Benchmarks on the Live III with silent waves: one A76 core, about 13 % idle and 19 % with 12 notes; patch loads spike well
  over 100 % for a block, so the ring runs ahead (`host_block` + 256 frames). The emulator thread is pinned to the fast cores.
* Validator error "missing file32" is expected while this is Gen2 only.
* `params.lock` may still be rebuilt (`gen_params.py --relock`) until the first release, never after.
