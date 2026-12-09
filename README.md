# Jade for MPC

A native MPC OS instrument built on **Jade**, The Usual Suspects' emulation of the Roland JD-990
([gearmulator](https://github.com/dsp56300/gearmulator)). It runs the unit's own firmware, so you need your own ROMs:
none are included.

More from SD88ME: [sd88me.github.io](https://sd88me.github.io/)

| Build | Devices | Status |
| --- | --- | --- |
| 64-bit (aarch64) | MPC Live III and other Gen2 | Tested on an MPC Live III, MPC OS 3.11.0 |
| 32-bit (armv7) | Gen1 MPCs and Force, MPC OS 3.x | Runs on an Akai Force with no audio dropouts in short tests, but with little headroom: **use one instance, see [Using Jade on Gen1](#using-jade-on-gen1)** |

![PLAY](docs/screenshots/play.png)

## Features

* The JD-990's firmware, voices, filters and effects, from upstream Jade
* Internal, Preset A and Preset B banks; SR-JV80 expansion boards, PCM cards and your own SysEx / MIDI files as more banks
* Pop-up lists for destinations, sources, effect types, waveforms and routing order
* Tile browser for banks and patches, RANDOM, 64 named favourites in the MPC's PRESET list
* PLAY page macros that move all four tones together, with draggable amp and filter envelopes
* The whole patch on the touchscreen: common, zones, structures, both effect groups, EQ, and per tone TVF, TVA, pitch,
  three envelopes, two LFOs, control assignments and a wave picker with names
* Q-Links on every page, CC and NRPN control, program change
* Your edits are saved with the MPC project

## Screenshots

| | |
| --- | --- |
| ![BANKS](docs/screenshots/banks.png) | ![TONE](docs/screenshots/tone.png) |
| ![COMMON](docs/screenshots/common.png) | ![FX](docs/screenshots/fx.png) |
| ![LFO](docs/screenshots/lfo.png) | ![CTRL](docs/screenshots/ctrl.png) |
| ![WAVES](docs/screenshots/waves.png) | ![Naming keyboard](docs/screenshots/keyboard.png) |

PLAY, BANKS, TONE and LFO are from an MPC Live III; the others are rendered from the skin with sample values.

## Install

Download the zip for your CPU from [Releases](https://github.com/sd88me/mpc-vst-jade/releases):
`...-mpc-aarch64.zip` for Gen2, `...-mpc-armv7.zip` for Gen1 and Force.

* **With the installer (root access needed):** unzip it on the device and run `sh install.sh`. It stops MPC, installs and
  starts it again, and keeps your ROMs and favourites when you update. `INSTALL.md` in the zip has the details.
* **By hand, MPC OS 3.10.1 or later:** copy the folder from the zip's `portable/` into `VST2 Plugins` on a drive, then turn
  on *Preferences > Enhancements > External Plugin Support*. When updating by hand, keep your `jade-roms/` folder and
  `jade-favourites.dat`.

Then add your ROMs (below) and load **Jade** on a track again, or restart MPC.

## ROMs

Put these in `jade-roms/roms/` inside the plugin folder (`sd88me - VST - Jade`). Jade makes the folder the first time it is
loaded; you can also create it yourself. The names of the first four don't matter.

| What | Size | MD5 |
| --- | --- | --- |
| Firmware, OS 1.05 | 512 KB | `be3afccc67e5de6e44b81675819569d9` (in CPU byte order; either order loads) |
| Wave ROM A | 2 MB | `f11ddecc8638b7c384170b79c58c035b` |
| Wave ROM B | 2 MB | `15f7111543fa9e5686a1e5cbd329d63e` |
| Wave ROM C | 2 MB | `68aba5ad943a52b00dcb1d3491a3bc0b` |

If something is missing, the display says what ("No wave ROM A", "Need JD-990 OS 1.05"). Optional boards, cards and
patch files are covered below.

## Banks and patches

### What you get
| Banks | Where they come from |
| --- | --- |
| Internal, Preset A, Preset B | The firmware ROM. Nothing to add |
| Expansion boards (SR-JV80) and PCM cards | Board and card ROMs in `jade-roms/roms/` |
| Your own banks | Patch files in `jade-roms/banks/` |

Banks are listed in that order.

### Where the folders are
Both are inside the plugin's own folder:

    <drive>/VST2 Plugins/sd88me - VST - Jade/
        jade-roms/
            roms/     firmware, wave ROMs, expansion boards, PCM cards
            banks/    patch files

On a Live III's internal drive that is `/nvme/VST2 Plugins/sd88me - VST - Jade/`. If you installed with `install.sh` on an MPC OS
older than 3.10.1, the plugin folder is in your `Synths` folder instead (the installer prints where). Jade makes
`jade-roms/` the first time it is loaded.

### Adding patch files
1. Copy the files straight into `jade-roms/banks/`: on the drive from your computer, or over the network
   (`scp "My Pads.syx" "root@<device-ip>:'/nvme/VST2 Plugins/sd88me - VST - Jade/jade-roms/banks/'"`, root access needed).
2. Load Jade again (remove it from the track and add it back, or restart MPC). Files are read only when Jade starts.
3. Open the **BANKS** tab. Each file is one bank, named after the file.

* **Formats:** JD-990 or JD-800 SysEx, as `.syx` or as a MIDI file (`.mid`). JD-800 patches are converted as they load.
  Upstream's importer also reads Roland's `.svz`, `.sdz` and JD-08 `.svd` backups; these have not been tried on the MPC.
* Subfolders are not searched, and files over 4 MB are skipped.
* Only patches are used: performances and rhythm sets are ignored. A file with no patches does not appear.
* There is room for 64 banks in total, built-in and boards included. Banks are sorted by file name.
* Unzip downloads first.

### Adding expansion boards and PCM cards
Copy the ROM files into `jade-roms/roms/`, then load Jade again. The file name tells Jade what each one is:

* **SR-JV80 board:** the name contains `SR-JV` or `SRJV`. `SR-JV80-04 Vintage Synth.bin` shows as "Vintage Synth".
  A board that also has JV-80 patches adds a second bank marked "(JV)".
* **PCM card:** the name contains `so-pcm`, `so-jd80` or `pcm-card` (for example `SO-PCM1-05.bin`).
* **Roland's JD-800 sound library:** put the card in `roms/` as `SO-JD80-01...` and its patch file in `banks/` as
  `sl-jd80-01...` (same number). Picking that bank then fits the card by itself.

The first start after adding boards takes longer, while their patch names are read.

### Loading a patch
* **BANKS** tab: tap a bank on the left, then a patch on the right. The keys under each list turn its pages.
* The arrows beside the bank and patch names at the top of every page step one at a time.
* **RANDOM** picks from every bank. A MIDI program change picks a patch in the current bank.
* The MPC's **PRESET** list holds your favourites (**+FAV**), not the banks.

The MPC project keeps the patch you picked, with your edits.

## Manual

### The top bar (every page)
* **Bank** and **patch** display. Tap the arrows to step, or select the name and use the data wheel or a Q-Link.
* **RANDOM** picks any patch from any bank.
* **+FAV** saves the patch as it is now, edits included. Type a name and tap SAVE.
* **-FAV** deletes the favourite picked in the MPC's PRESET list.

Favourites appear in the MPC's **PRESET** list at the top of the screen and are shared by all projects.
"Current patch" there means no favourite.

### Tabs
The screen shows five tabs at a time; **>** shows the rest. Tap a tab again to step through its sub-pages.

| Tab | Sub-pages | What is on it |
| --- | --- | --- |
| PLAY | | Filter, envelope, output and effect macros; amp and filter envelope graphs; tone switches; effect blocks; solo and portamento |
| BANKS | | Tap a bank to look at it, tap a patch to load it. Page keys under each list |
| COMMON | Common, Zones | Level, pan, bend, portamento, structures A-B and C-D; key range and velocity zone of each tone |
| FX | Group A, Group B, EQ | Distortion, phaser, spectrum, enhancer; chorus, delay, reverb; three-band EQ and effect control |
| TONE | A, B, C, D | Wave, TVF, TVA, FXM and pitch; pitch, filter and amp envelopes |
| LFO | A, B, C, D | Both LFOs and their depths |
| CTRL | A, B, C, D | Control source destinations and depths, velocity and key follow, bias, tone delay |
| WAVES | A, B, C, D | Pick a tone's wave from a named list: internal, card or expansion board |

### Controls
* Drag a knob, or touch a section and use the Q-Links: the framed sections are the Q-Link groups. Double-tap a knob for the
  large view.
* A blue box with a ▼ is a list: tap it, then tap a choice. **X** or a tap outside closes it.
* Drag the dots on an envelope graph to change times and levels.
* **PLAY macros** move that control on all four tones together and keep the differences between them.

### MIDI
Notes, bend, aftertouch and controllers on any channel play the patch. Program change picks a patch in the current bank.

| CC | Controls | CC | Controls |
| --- | --- | --- | --- |
| 20 | Cutoff | 26 | Sustain |
| 21 | Resonance | 27 | Release |
| 22 | Filter env depth | 28 | Reverb level |
| 23 | LFO depth | 29 | Chorus level |
| 24 | Attack | 30 | Patch level |
| 25 | Decay | 31 | Patch pan |

NRPN reaches every parameter: CC 99 and CC 98 give the parameter number (its position in [params.lock](params.lock),
counting from 0), CC 6 (and CC 38 for 14 bits) the value.

## Limitations
* Patch mode only: no Performance or Rhythm Set mode.
* One expansion board and one PCM card are fitted at a time. Moving to a bank that needs another restarts the emulated
  unit, with a short silence.
* On a Live III one instance uses about 13 % of one fast core idle and 18 % with six notes. Each further instance adds the
  same.
* The 32-bit build is heavy: see [Using Jade on Gen1](#using-jade-on-gen1). Reports from other Gen1 devices are welcome.

## Using Jade on Gen1
Gen1 MPCs and the Force are 32-bit, and upstream has no 32-bit code generator, so the effects run on an interpreter. Jade
then needs most of one CPU core all the time, whether or not notes are playing.

On an Akai Force (4 cores at 1.8 GHz) the emulator thread used about 85 % of one core, with no audio underruns in short tests
with 16-note chords and patch changes. That leaves little headroom, so:

* **Use one instance of Jade per project.** A second one will not fit. Each instance adds the same load.
* **Keep the rest of the project light** while Jade plays: fewer heavy plugins and effects, and no other emulator synths.
* **Expect extra load when you change patches,** and a short silence when a bank needs another expansion board or PCM card.
* **If you hear crackle or drop-outs,** freeze or bounce the track to audio (record it to a new track), or turn off other
  plugins. Jade logs `Jade: audio underruns N` to the system log when it falls behind.
* **Fewer simultaneous notes do not help.** The cost is the emulated hardware itself, not the polyphony.

Other Gen1 models (MPC X, Live, One, Key) have not been measured. The Live III (Gen2) uses a 64-bit build with a code
generator and needs far less (see above).

## Building

    ./build-sdk.sh test     # offline host test under ASan/UBSan (needs your ROMs in ~/roms/jd990, see JADE_ROMS)
    ./build-sdk.sh          # both CPUs, into build/sdk/ (Docker)
    ./build-sdk.sh beta     # "Jade Beta" with your ROMs inside, for a device test
    release/release.sh      # the release zips, into dist/

Needs Akai's MPC plugin builder SDK 1.1 (`MPC_SDK`), a checkout of
[mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins) for packaging (`MPC_VST`), Docker and Python with Pillow.

## Credits
* **[The Usual Suspects](https://dsp56300.com)** and the [gearmulator](https://github.com/dsp56300/gearmulator) contributors:
  Jade itself, the JD-990 emulation. The knobs, logo and routing pictures in this skin come from Jade's "Beely" skin.
* **Johannes Schultz**: [JDTools](https://github.com/sagamusix/JDTools), used to import JD-800 patches (BSD-3-Clause).
* **Rich Geldreich** and others: miniz (MIT).
* **Petr Kobalicek**: [AsmJit](https://asmjit.com) (zlib), the effect code generator.
* **Dominic Mazzoni** and **Julius O. Smith**: libresample.
* **Christian Robertson / Google**: Roboto Condensed (SIL Open Font License, [tools/fonts](tools/fonts)).
* MPC port, front end and skin layout: sd88me, built on the Mini-JV port and Akai's MPC plugin builder SDK.

Support the original authors. If you like this port, you can [buy me a coffee](https://ko-fi.com/sd88me).

## Licence
GPL-3.0 ([LICENSE.md](LICENSE.md)), as gearmulator. The vendored upstream code is listed in [VENDORED.md](VENDORED.md); third-party licence texts are in
[THIRD_PARTY.md](THIRD_PARTY.md).

This project is not affiliated with or endorsed by Roland, Akai Professional or inMusic. Product names are used only to say
what the software emulates and runs on. No ROMs are included or will be provided.
