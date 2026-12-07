# Handoff

## State (2026-12-08)
* Engine, front end, parameters (703, `params.lock`), skin (23 pages), arm64 build, offline test: done.
* The offline test passes with the real firmware and **silent** wave data (`JADE_SILENT_WAVES`, test builds only).
* **Never run with the real wave chips, never installed on a device.** Sound, level, MIDI timing and the skin on glass are unverified.
* The skin has only been seen as mock-ups (`docs/skin-preview/`).

## Next
1. Wave chips into `~/roms/jd990/` (`python3 -I ~/jade-upstream/findwave.py <dirs>` finds them by MD5).
2. `./build-sdk.sh test` with them; add sound checks (level against upstream's console, notes on any channel, velocity, bend).
3. Mock-up feedback, then `./build-sdk.sh beta` on the Live III (`mpc_remote.py ... update`, ask before the restart).
4. Check on the device: CPU, underruns while loading patches (the effect DSPs recompile), the card refit gap.
5. Force (armv7): the effect DSPs have no 32-bit JIT. Measure before deciding.

## Notes
* The engine's copy of the 486-byte temp patch is the truth; the board is only written to (whole patch on load, DT1 runs on
  edit, gated by `firmwareDigested()`).
* Benchmarks on the Live III with silent waves: one A76 core, about 13 % idle and 19 % with 12 notes; patch loads spike well
  over 100 % for a block, so the ring runs ahead (`host_block` + 256 frames). The emulator thread is pinned to the fast cores.
* Validator error "missing file32" is expected while this is Gen2 only.
* `params.lock` may still be rebuilt (`gen_params.py --relock`) until the first release, never after.
