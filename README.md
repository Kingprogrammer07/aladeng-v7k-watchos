# Aladeng V7K (MT6261) — Bare-Metal WatchOS & DJTalk/ZPTT Toolkit

Bare-metal C firmware, USB BROM flasher, stock VIVA host/port patcher, and custom `DJTalk` (`ZMAEE` / `ZPTT 2.00`) prototype servers for the **Aladeng V7K (`E55_V2.0`, MediaTek `MT6261`)** smartwatch.

## Quick Links
- **[V7K_GUIDE.md](V7K_GUIDE.md)** — Full hardware reverse-engineering notes, pinmux, safety rules, flash memory map, and DJTalk/ZPTT findings.
- **[server/README_VPS.md](server/README_VPS.md)** — Isolated VPS deployment guide (`git pull` into `/opt/v7k_djtalk/`).

## Repository Layout
- `os/` — Bare-metal WatchOS (`ST7789V` LCD, `CST716` touch, `PMU/AUXADC/RTC`, UI & 1-click USB Update Mode).
- `brom_tool.py` — USB BROM (`0E8D:0003`) probe, dump, RAM runner, `flash_os` (`0x020000+`), and `restore`.
- `scripts/` — `gfh_pack.py`, `verify_build.py`, `prep_media.py`, `zmaee_inspect.py`, `patch_viva_host.py`.
- `server/` — `djtalk_server.py` (HTTP JSON endpoints) & `zptt_server.py` (`ZPTT 2.00` TCP sniffer/server).

## Safety Rules
1. **NEVER** flash below `0x020000` (Bootloader) or touch `0x6F6000–0xFFFFFF` (NVRAM/FAT12).
2. **NEVER** overwrite or commit `backup_v7k.bin`.
3. Keep `MT6261` TCM usage within `12 KB` (`0x70008000–0x7000B000`).
