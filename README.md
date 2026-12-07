# Jade for MPC

A native MPC OS VST2 instrument built on **Jade**, The Usual Suspects' emulator of the Roland JD-990
([gearmulator](https://github.com/dsp56300/gearmulator), GPL-3.0).

**Work in progress, not released.** MPC Gen2 (64-bit) only so far. No ROMs are included: see [docs/ROMS.md](docs/ROMS.md).

![PLAY](docs/skin-preview/play.png)

## Features

* Internal, Preset A and Preset B banks, SR-JV80 expansion banks and your own SysEx files, browsed as tile lists
* PLAY macros across all four tones, with draggable amp and filter envelopes; a wave picker with names
* The full patch: common, zones, structures, both effect groups, EQ; TONE, LFO, CTRL and WAVES tabs, each with sub-tabs A-D
* Favourites in the MPC's PRESET list with a naming keyboard, RANDOM, CC 20-31 and NRPN control
* Edits are saved with the project

## Build

    ./build-sdk.sh        # the plugin folder, in build/sdk/ (Docker)
    ./build-sdk.sh beta   # "Jade Beta" with your ROMs inside, for a device test
    ./build-sdk.sh test   # offline host test under ASan/UBSan

Needs Akai's plugin builder SDK (`MPC_SDK`) and Python with Pillow.
