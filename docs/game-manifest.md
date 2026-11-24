# Heavenly Sword (BCUS98132) — what the disc holds

Facts about the title the port depends on, read from the player's own disc.
Nothing here is game data: names, sizes and addresses only.

## Disc

| | |
| --- | --- |
| Title ID | `BCUS98132`, version 01.00, category DG |
| PS3_SYSTEM_VER | 01.82 (a 2007 launch-window SDK) |
| Resolution / sound | `RESOLUTION` 0x15 (480p 4:3 and 16:9, 720p), `SOUND_FORMAT` 0x117 (LPCM and Dolby Digital bits) |
| EBOOT | disc SELF v2, key_rev 0x0001, APP, 18,379,720 bytes |
| Decrypted ELF | 18,377,288 bytes, entry OPD 0xE8E538, TOC 0xF44304 |
| PS3_UPDATE | firmware update only, no game patch on the disc |

Data: `USRDIR/HS/` — `global_wads/global.wad` (custom compressed archive,
magic `0DAW`, 144 MB), `content_neutral/` (Bink movies under `fmv/`, music,
levels ch0–ch6 and purgatory), `content_ps3/` (audio, entities, Cg shaders
precompiled as `.sho` under `cg/rsx/`, game and save data descriptors).

## PPU

- Segments: text 0x10000 + 0xE606A0 (R-X), data 0xE80000 + 0xC62D8,
  0x10000000 + 0x12CA80 (R), 0x10130000 + 0x29C6B0 (RW, 0x19C96C BSS).
- 48,220 OPD functions (53,305 after the lifter's call-target discovery).
- 165 firmware imports in 13 libraries: cellGcmSys 22, cellSpurs 22,
  sys_io 22, cellSysutil 17, sysPrxForUser 16, sys_fs 15, sys_net 14,
  cellAtrac 14, cellAudio 7, cellNetCtl 4, cellSysmodule 4, cellSync 4,
  cellKey2char 4.

## SPU

Embedded in the EBOOT (`tools/rebuild.sh spu` extracts and lifts them):

| Image | What |
| --- | --- |
| `spu_0000` | Havok physics, collide (SPURS task) |
| `spu_0001` | FMOD Ex SPU mixer (`fmodex_spu.elf`) |
| `spu_0002` | Havok physics, integrate (SPURS task) |

The rest of the title's SPU code runs under the **WWS Job Manager** (Sony
WWS's job system, a SPURS policy module added with `cellSpursAddWorkload`):
modules named `*_spu_ps3.mod` — renderer, army, army2, army3, clipper,
aclipper, hair, flags, bren, bs — which are not in the EBOOT and are loaded
from `global.wad` at run time.
