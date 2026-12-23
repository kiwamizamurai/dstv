# Notice

dstv is licensed under the GNU General Public License, version 3 or (at your option) any later version.

## Third-party code in `src/`

| Files | Origin | License |
|---|---|---|
| `encryption.c`, `encryption.h`, `read_card.c`, `read_card.h` | NitroHax, Copyright (C) 2008 Michael "Chishm" Chisholm | GPL-3.0-or-later |
| `ndsheaderbanner.h` | libnds, Copyright (C) 2005 Michael Noland (joat) and Jason Rogers (dovoto) | zlib-style, see the header |
| `tonccpy.h`, `tonccpy.itcm.c` | tonccpy by Gericom / Cearn / the TWiLight Menu++ authors | see the file headers |

If you redistribute dstv, keep these notices.

## `key1.h` is fetched, not shipped

Building dstv needs the DS card (NTR) KEY1 table as `src/key1.h`. **This repository does not contain it.** `scripts/fetch-key1.sh` downloads it from the public `DS-Homebrew/GodMode9i` repository at a pinned commit and verifies its SHA-256 first; the file is git-ignored. The table is not part of dstv's own code and has its own origin and terms, which are those of that project. Whoever runs the script is the one who fetches it. Check that this is allowed where you live.

dstv needs only this table, because the DS TV cartridge is a DS (NTR) card. The tables for DSi-mode cards and for development units (`key2.h`, `key2_dev.h` in NitroHax) are not used and not fetched; a build without them cannot start a DSi-mode card.

dstv is distributed as source only. Prebuilt `.nds` files are not published, because a built file would contain the table.

## Not included, on purpose

No file in this repository comes from a cartridge, a console, or a broadcast: no firmware, no fonts, no station table, no captured video, audio or program data.
