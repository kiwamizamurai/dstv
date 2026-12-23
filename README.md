# dstv

<img src="docs/images/icon.png" width="96" align="right" alt="dstv icon">

A standalone viewer for the Nintendo **DS TV** one-seg tuner cartridge (NTR-016), running as a homebrew app on a **modded DSi**.

Video on the top screen, stereo audio, and a touch UI on the bottom screen: a channel list with station names, a program guide, and a signal meter. Everything that belongs to Nintendo or to a broadcaster (firmware, fonts, the station-name table) is read from **your own cartridge at run time**. None of it is in this repository.

> [!NOTE]
> Status: early, private pre-release. Works for the author on one DSi LL (system 1.4.5J) with one cartridge. Not tested on other models or other cartridges.

> [!IMPORTANT]
> Not affiliated with or endorsed by Nintendo. "DS", "DSi" and "DS TV" are trademarks of their owners.

## Screenshots

Rendered by running the app's own drawing code on a PC. Station names, titles and signal levels in these pictures are made up. The text is drawn with the cartridge's font, the same way the app does it on the console.

| Channel list | Touch buttons | Program guide |
|---|---|---|
| <img src="docs/images/list.png" width="260"> | <img src="docs/images/list-buttons.png" width="260"> | <img src="docs/images/program-guide.png" width="260"> |

| Help | Channel scan | Start-up (bottom / top) |
|---|---|---|
| <img src="docs/images/help.png" width="260"> | <img src="docs/images/scan.png" width="260"> | <img src="docs/images/boot-bottom.png" width="125"> <img src="docs/images/boot-top.png" width="125"> |

## Why dstv

The original DS TV application is a closed program on the cartridge. dstv is an open reimplementation of it for a modded DSi, built around what you actually do with a TV tuner every day: find what is on, pick it quickly, and get back to it later.

- **Automatic channel discovery.** dstv scans physical channels 13-62 by itself on first start and lists everything the tuner can really decode, including stations relayed from neighbouring areas. No manual area setup. Channels that only show RF noise are filtered out by checking that the broadcast time/tables arrive.
- **Sorting.** Switch the list between signal order (best reception first) and channel-number order with one touch or the Y button.
- **Program guide.** Current program (name and time) is always shown; START opens the guide for the channel under the cursor, with the present, following and later events the broadcaster sends. Japanese titles are rendered with the cartridge's own font.
- **Runs like any other homebrew app.** Put `dstv.nds` on the SD card and start it from your launcher (for example TWiLight Menu++), with its own icon. No change to the console beyond the usual DSi homebrew setup.
- **Open.** The source is GPL-3.0-or-later. A step-by-step write-up of the card-slot protocol, the video/audio framing and the broadcast tables is in the [how-it-works page](docs/index.html) (English and Japanese). Nothing from Nintendo or from broadcasters is redistributed.

## Features

- 256x192 video (RGB555), about 30-37 frames per second on the author's device, lower on weak channels. Frames that arrive damaged are dropped.
- Stereo audio, serviced from a timer interrupt. The tuner hands out one 1600-sample chunk about every 33.9 ms (that is about 47.2 kHz, not exactly 48 kHz), so the playback rate is trimmed to keep the buffer level steady. A chunk the tuner sends twice is played once, and a chunk that never arrives is replaced by silence, with the playing position kept from lapping the buffer.
- Channel scan (physical channels 13-62). Stations with no decodable stream are left out of the list, even when the RF level is high.
- Channel list sorted by signal strength or by channel number. The list and the last channel are cached in `sd:/dstv.cfg`, so later starts skip the scan.
- Station names, current program name and time, and a program guide. Japanese text is drawn with the cartridge's own font.
- Closed captions: the broadcast's ARIB caption text, as the tuner hands it out on its periodic data channel, drawn in the cartridge's font over the bottom of the picture. Captions appear only while the broadcaster sends them.
- Clock from the broadcast time (TOT).
- Touch or buttons for everything. A help button lists the controls.
- Modern touch UI: rounded buttons that sink when pressed, a gliding list highlight, a fade after a channel change, and long titles that scroll sideways instead of being cut off.
- Start-up animation on both screens, drawn in software; it covers the several seconds the tuner needs to come up.
- Sound effects for taps and selections. They are read from the cartridge's own sound data at run time; without a cartridge, or if the data is not found, dstv simply stays silent.

## Controls

| Input | Action |
|---|---|
| Touch a list row | Tune that channel |
| D-pad up/down, then A | Move the cursor, tune |
| D-pad left/right, L/R | Previous / next channel in the list |
| START | Program guide for the cursor's channel (tunes there first if needed); START or B to leave |
| Touch the program line | Program guide |
| B or [caption] | Captions on / off (B closes the guide when it is open) |
| [help] | Shows this list of controls on the console; touch or press anything to close |
| X or [scan] | Rescan |
| Y or [sort] | Signal order / channel order |
| SELECT | Quit |

## Requirements

- A DSi (or 3DS in DS mode is untested) that runs unsigned homebrew, with an SD card. dstv is a DSi-mode (TWL) program.
- A DS TV cartridge you own: Nintendo's one-seg receiver for the DS (model NTR-016, game code `UNSJ`). Cartridges whose start-up loader differs stop at start-up with a message.
- A launcher such as TWiLight Menu++, or anything that can start a `.nds` from SD.

## Building

dstv uses [BlocksDS](https://blocksds.skylyrac.net/). Set `BLOCKSDS` (default `/opt/wonderful/thirdparty/blocksds/core`) and run `make` in `src/`.

Nothing from the cartridge is needed at build time: the tuner firmware, the stage-1 loader, the fonts and the station table are all read from the cartridge in the slot when dstv starts.

The build needs one more file that this repository does **not** contain: the DS card (NTR) KEY1 table, `src/key1.h`. A script fetches it from the public GodMode9i repository at a pinned commit and checks its SHA-256 before using it:

```
./scripts/fetch-key1.sh      # once; writes src/key1.h (git-ignored)
cd src
make                         # -> build/dstv.nds
```

Without `key1.h`, `make` stops and tells you to run the script. dstv is distributed as source only, so everyone builds their own copy. By running the script you fetch that file yourself from its original source; see [NOTICE.md](NOTICE.md).

Copy `dstv.nds` anywhere on the SD card that your launcher lists, and start it with the DS TV cartridge in the slot.

## Tests

The parts that do not touch hardware (broadcast text and table parsing, channel list, caption layout, animation maths, drawing primitives, sound-data parsing, the web protocol) have host-side tests:

```
make -C tests
```

## How it works

The card-slot protocol, the video/audio framing and the program tables are explained step by step in [docs/index.html](docs/index.html) (English and Japanese; it is a static page that GitHub Pages can serve from `docs/`).

## Prior work and thanks

- [NitroHax](https://github.com/Chishm/NitroHax) by Chishm: the slot-1 card access and KEY1/KEY2 code (`encryption.*`, `read_card.*`) in `src/` come from it (GPL-3.0-or-later).
- [BlocksDS](https://github.com/blocksds/sdk), [libnds](https://github.com/blocksds/libnds) and [dswifi](https://github.com/blocksds/dswifi).
- [TWiLight Menu++](https://github.com/DS-Homebrew/TWiLightMenu), [nds-bootstrap](https://github.com/DS-Homebrew/nds-bootstrap) and [GodMode9i](https://github.com/DS-Homebrew/GodMode9i) for the homebrew ecosystem and for how a DSi tool is laid out and documented.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md).
