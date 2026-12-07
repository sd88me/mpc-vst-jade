# ROMs

Jade needs your own JD-990 ROMs. None are included, and none belong in this repository or in a release.

Put them in `jade-roms/roms/` inside the plugin folder. File names don't matter for the first four.

| What | Size | MD5 |
| --- | --- | --- |
| Firmware, OS 1.05 (either byte order) | 512 KB | `be3afccc67e5de6e44b81675819569d9` (CPU byte order) |
| Wave chip A | 2 MB | `f11ddecc8638b7c384170b79c58c035b` |
| Wave chip B | 2 MB | `15f7111543fa9e5686a1e5cbd329d63e` |
| Wave chip C | 2 MB | `68aba5ad943a52b00dcb1d3491a3bc0b` |

The LCD says what is missing ("No wave ROM A", "Need JD-990 OS 1.05").

## Optional

* **SR-JV80 expansion boards** (also in `jade-roms/roms/`): the file name must contain `SR-JV` or `SRJV`. Each adds its
  banks. A name like `SR-JV80-04 Vintage Synth - CS ....bin` shows as "Vintage Synth".
* **PCM cards** (SO-PCM1, SO-JD80): the file name must contain `pcm-card`, `so-pcm` or `so-jd80`.
* **Your own patches**: JD-990 / JD-800 SysEx or MIDI files in `jade-roms/banks/`, one bank per file.
* **Roland's JD-800 sound library**: name the patch files `sl-jd80-NN...` and their cards `SO-JD80-NN...`; picking such a
  bank fits its card.

One board and one card are fitted at a time, so moving to a bank that needs another restarts the emulated unit (a short gap).

For `./build-sdk.sh beta` and `test`, keep your set in `~/roms/jd990/` (firmware and wave chips), `expansions/` and `banks/` under it.
