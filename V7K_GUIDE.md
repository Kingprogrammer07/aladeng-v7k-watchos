# Aladeng V7K (MT6261) — Bare-Metal OS & Firmware Development Guide

> **Purpose:** Complete hardware findings, memory map, build/flash workflow, stock restore procedure, and **strict safety rules** for developers and AI agents working in `c:\Users\Admin\Desktop\smart`.

---

## 1. Strict Safety Rules (READ FIRST)

1. **NEVER touch Bootloader (`0x000000 – 0x01FFFF`)**
   - Flashing or erasing below `0x020000` bricks the device (only recoverable via test-point/hardware programmer if BROM entry is damaged).
2. **NEVER touch NVRAM / FAT12 (`0x6F6000 – 0xFFFFFF`)**
   - Contains calibration, IMEI/RF, and user filesystem data.
3. **Custom OS Flash Window: `0x020000 – 0x45FFFF` ONLY**
   - Always pack with `scripts/gfh_pack.py` and verify with `scripts/verify_build.py` before flashing.
4. **NEVER modify or overwrite `backup_v7k.bin`**
   - `backup_v7k.bin` (`16,777,216` bytes = full 16 MB SPI NOR dump) is the Read-Only golden backup.
5. **TCM / SRAM Limit: MAX `12 KB` (`0x70008000 – 0x7000B000`)**
   - On `MT6261`, TCM ends at `0x7000B000` (NOT `0x7000E000`). Exceeding `12K` causes silent stack corruption / crash on flash boot.
6. **Do NOT use `65 MHz` (`PLL_CLK_CONDH` `0 << 4`) or `2-lane` (`0xE7=0x10`) for LCD commands**
   - `65 MHz 2-lane` corrupts LCD commands, shifts display by 80px, and freezes touch. Always keep `52 MHz` (`1 << 4`) 1-lane for commands.
7. **Always verify `_start` / GFH entry alignment**
   - Linker `FLASH` origin must be `0x10020500` (matching `gfh_pack.py` header size `0x500`), otherwise `entry` jumps 4+ bytes off and crashes at boot.

---

## 2. Hardware Profile (Verified)

| Component | Details |
|---|---|
| **Device** | Aladeng V7K Smartwatch (`E55_V2.0`) |
| **SoC** | MediaTek `MT6261_S00` (`HW=6261`, ARM7EJ-S) |
| **SPI NOR Flash** | 16 MB (`JEDEC ID: c22538`, Macronix MX25U128 / compatible) |
| **PSRAM** | 4 MB mapped at `0x00000000` |
| **TCM (Internal SRAM)** | `0x70008000 – 0x7000B000` (`12 KB`) |
| **LCD Controller** | `ST7789V` (Chip ID `0x8552`, 240×240 RGB565, `LCD_Y_OFS = 80`) |
| **Touch Controller** | `CST716` (I2C addr `0x15`, `GPIO43/44` SDA/SCL, `GPIO20` RST, `GPIO52` INT) |
| **Accelerometer** | I2C addr `0x12` (`QMA` series, `ID12 = B0`) |
| **USB BROM** | VID:PID `0E8D:0003` |

---

## 3. Verified Peripheral Bringup Notes

### 3.1 LCD (`os/hal/lcd_gc9305.c`)
- **Reset Power Domain:** `GPIO41` (`LCD_RST`) lives in the `VSIM2` domain! It will NOT toggle unless:
  - `VSIM2_CON2 (PMU_BASE + 0x0198) |= 0x0002` (`VSIM2_GPLDO_EN`)
  - `VSIM2_CON0 (PMU_BASE + 0x0190) = 0x0011` (`2.8V`)
  - `VMC_CON0 (PMU_BASE + 0x01C0) = 0x0803` (`1.8V + ON_SEL + SS_BYPASS`)
- **Clocks & Power Domains:**
  - `REG32(0xA0400318) = 0xFFFFFFFF` (`MMSYS CG_CLR0`)
  - `REG32(0xA0400320) = 0xFFFFFFFF` (`MMSYS CG_CLR1`)
  - `CNFG_PDN_CON0/1/2_CLR = 0xFFFF`
  - `GPIO_DRV1 (GPIO_BASE + 0x0810)` bits `23:22 = 2`
- **LCDIF Pinmux:** `G45=0` (IO), `G46=1` (`LSCE_B0`), `G47=1` (`LSCK0`), `G48=1` (`LSDA0`), `G49=1` (`LSA0DA0`), `G41=0` (RST). Enable `GPIO_IES1_SET` for `G48/G49`.
- **Orientation:** `MADCTL (0x36) = 0xD0` (`MY=1, MX=1, ML=1, RGB=0`) + `LCD_Y_OFS = 80`.
- **SIF0:** 3-wire (`1 << 3`), `HW_CS` (`1 << 24`), `SIZE8B`, `52 MHz` (`PLL_CLK_CONDH` `1 << 4`).
- **Known Working Blit:** `lcd_blit_rgb565()` (8-row SRAM strip CPU loop) is 100% verified on hardware.
- **Known Issue (DMA):** Hardware `LCDIF` DMA (`lcd_dma_composite` using PSRAM `0x00100000`/`0x00140000`) is experimental and produced partial/corrupted output on hardware (`LCDIF` 8-bit SIF0 DMA timing / PSRAM init in bare-metal flash boot needs further debugging if revisited).

### 3.2 PMU, Battery, Charging, RTC & 1-Click USB Update (`os/hal/pmu_key.c`)
- **Battery Voltage:** 10-bit `AUXADC` -> `(raw & 0x3FF) * 5600 / 1023` mV.
- **Charger:** `pmu_is_charging()` reads `CHR_CON0 bit 5`; `pmu_charger_tick()` configures `CHR_CON1 = 0x1003` (4.20V CV / 3.30V CC).
- **1-Click USB Update Mode (`pmu_reboot_usbdl`):**
  - Sets `STRUP_CON0 = 0xC000`, `CHR_CON10 = 0x4000`, `WDT_SWRST = 0x1209` -> reboots straight into `0E8D:0003` BROM without disconnecting battery.

---

## 4. Flash Memory Map & Project Layout

| Address Range | Region | Rule |
|---|---|---|
| `0x000000 – 0x01FFFF` | Bootloader | **DO NOT TOUCH** |
| `0x020000 – 0x45FFFF` | Stock VIVA / Custom OS (`_start = 0x10020500`) | Safe flash zone |
| `0x6F6000 – 0xFFFFFF` | NVRAM / FAT12 | **DO NOT TOUCH** |

### Key Files
- `backup_v7k.bin` — Full 16 MB stock backup (Read-Only!).
- `brom_tool.py` — USB BROM flasher (`probe`, `dump`, `run_ram`, `flash_os`, `restore`).
- `os/link_flash.ld` — Linker script (`FLASH 0x10020500`, `SRAM 0x70008000 LEN 12K`).
- `os/start_flash.S`, `os/main_flash.c` — Bare-metal startup & main loop.
- `os/hal/` — `mt6261_regs.h`, `lcd_gc9305.c`, `touch_cst.c`, `pmu_key.c`.
- `os/ui/` — `gfx.c` (RGB565 + 5x7 font + 7-seg digits), `watchos.c` (3 watch faces, 6 apps, Control Center, Sleep/Wake, Power Off, USB Update).
- `os/build_flash.ps1` — Builds `os/build/watchos_gfh.bin`.
- `scripts/gfh_pack.py`, `scripts/verify_build.py` — Packs & verifies GFH header + entry point.

---

## 5. Commands Cheat Sheet

### Build & Verify Custom OS
```powershell
powershell -ExecutionPolicy Bypass -File "c:\Users\Admin\Desktop\smart\os\build_flash.ps1"
python "c:\Users\Admin\Desktop\smart\scripts\verify_build.py" "c:\Users\Admin\Desktop\smart\os\build\watchos_gfh.bin"
```

### Flash Custom OS (only `0x020000+`)
```powershell
python -u "c:\Users\Admin\Desktop\smart\brom_tool.py" --wait 180 flash_os "c:\Users\Admin\Desktop\smart\os\build\watchos_gfh.bin"
```

### Restore Stock OS from `backup_v7k.bin` (Safe: restores `0x020000` to end of VIVA)
```powershell
python -u "c:\Users\Admin\Desktop\smart\brom_tool.py" --wait 180 restore "c:\Users\Admin\Desktop\smart\backup_v7k.bin"
```

### Entering BROM (`0E8D:0003`)
1. Turn watch completely off (if UI is frozen, hold **Power 15–20s** or disconnect/reconnect battery).
2. Plug USB cable (if BROM doesn't appear immediately, short-press **Power** once).

---

## 6. Work Log Summary

1. **Full 16 MB Backup:** Dumped `backup_v7k.bin` via BROM.
2. **Hardware Reverse-Engineering & RAM Bringup:** Identified `ST7789V` (`0x8552`), `VSIM2` `GPIO41` reset power domain, `MADCTL=0xD0`, `Y_OFS=80`, `CST716` touch, `10-bit` AUXADC battery, `RTC`, and `WDT/STRUP` USB Update reboot.
3. **Custom WatchOS Build & Flash Boot Fix:** Fixed `0x10020500` GFH alignment, `12 KB` TCM limit (`0x70008000`), and `MMSYS/PDN` clocks. Verified working WatchOS booting from flash with 8-row SRAM strip rendering (`lcd_blit_rgb565`) and 1-click USB Update Mode.
4. **Experimental DMA Animation Attempt:** Attempted PSRAM dual-framebuffer + `LCDIF` DMA (`lcd_dma_composite`). `65 MHz 2-lane` caused 80px shift/freeze; reverting to `52 MHz 1-lane` 8-bit DMA still showed partial/corrupted screen update (likely PSRAM init or `LCDIF` SIF0 DMA config in bare-metal flash boot).
5. **Stock Restore & Documentation:** Restored stock firmware from `backup_v7k.bin` and documented all findings/rules here.

---

## 7. DJTalk (`ZMAEE` / `ZPTT`), Media & VPS Handoff (Verified)

### 7.1 Stock USB Mass Storage (`E:\`, 5 MB FAT12)
- **Wallpapers (`E:\Photos\`):** Baseline (non-progressive) `240×240` `.jpg` works (`E:\Photos\wall_v7k.jpg` verified on watch).
- **Video (`E:\`):** `176×144` `10 fps` MJPEG `.avi` works (`E:\test_v7k.avi` verified on watch via `scripts/prep_media.py`). Note: `MT6261` has NO H.264 decoder; only low-res MJPEG `.avi` / MPEG4-SP `.3gp` works.
- **ZMAEE Configs on `E:\zmaee\`:** `register.dat` (JSON + QR matrix hex), `wuserinfo.dat` (IMSI/IMEI), `00000514\assets\res\GetCmdData.ini`, `00000515\` (`InterPhoneDll` DBs: `contact.db`, `chatroom.db`, `watch_verify.cfg`).

### 7.2 `wad.zmapp.com` Slots & Port Patching (`scripts/zmaee_inspect.py`, `scripts/patch_viva_host.py`)
In `backup_v7k.bin` (`0x020000–0x45FFFF`), `11` `wad.zmapp.com` slots (`16` bytes each, **max 15 ASCII chars**) have their 32-bit LE port stored **4 bytes before** the hostname (`addr - 4`):
- `0x23af38` (`port 8088`): `/addresslist/watch/phone`
- `0x23b4d0` (`port 9029`): `/dev_manage/watch/upload_photo`
- `0x23cc5c` (`port 9100`): `/course_list/watch/get_course_list`
- `0x23e28c` (`port 9032`): `/app_manage/watch/report_fspace`
- `0x242470` (`port 9029`): `/dev_manage/watch/login`
- `0x245190` (`port 9800`): **`ZFWL 5.00`** binary TCP socket (same header format as `ZPTT`: `ZFWL` + `len=12` + `cmd=1001` + `"5.00"` + `uid`)
- `0x246284` (`port 9032`): `/app_manage/watch/get_cmd`
- `0x248624` (`port 9029`): `/dev_manage/watch/register`
- `0x248acc` (`port 9030`): `/time/watch/sync_time`
- `0x24928c` (`port 9029`): `/dev_manage/watch/update_watchinfo`
- `0x28121c` (`port 9028`): **`ZPTT 2.00` (`InterPhoneDll.dll` / `DJTalk` voice chat)**

### 7.3 Live 2G GPRS & VPS Deployment (Verified)
- **Public GitHub Repo:** `https://github.com/Kingprogrammer07/aladeng-v7k-watchos` (excludes `backup_v7k.bin`, `os/build/`, `tools/`, secrets).
- **DNS:** `v7k.softhub.uz` -> `A` `178.238.228.77` (**DNS-only / gray cloud** on Cloudflare).
- **Tez Cargo VPS (`178.238.228.77`, SSH key `~/.ssh/tezcargo_deploy`):**
  - Existing `nginx` (`80/443`) and `8443` **untouched**.
  - Isolated repo at `/opt/v7k_djtalk/` (deploy updates via `git pull`).
  - `v7k-djtalk.service` (`0.0.0.0:9022` HTTP) and `v7k-zptt.service` (`0.0.0.0:9028` TCP) running via `systemd` (`ufw allow 9022/tcp`, `ufw allow 9028/tcp`).
- **Flashed VIVA (`viva_patched.bin`):** `scripts/patch_viva_host.py v7k.softhub.uz --port 9022 --zptt-host v7k.softhub.uz --zptt-port 9028`.
- **Captured `ZPTT 2.00` Binary Protocol (`server/zptt_server.py`):**
  - Watch sends `20`-byte login: `5a 50 54 54 | 0c 00 00 00 (len=12) | e9 03 00 00 (cmd=1001) | 32 2e 30 30 ("2.00") | a1 86 01 00 (uid=100001)`.
  - Historical transport finding: `0x281774` recognizes **`cmd = 1005` (`0x3ed`)** in the **default callback path**. **This is not DJTalk's application login response**: its registered callback interprets 1005 as a message. See corrected flow in section 7.6. Other `InterPhoneDll` commands observed at `0x27547c..0x2754f4`: `1003`, `1007`, `1010`, `1011`, `1012`, `1014`.

### 7.4 Next Steps for Next AI Agent (Telegram Bridge)
1. Verify `DJTalk` passes `"Logining..."` with the corrected **1002 redirect** (section 7.6), then capture `1010 -> 1011`, `1007`, `1003` and `.amr` voice frames in `journalctl -u v7k-zptt -f`.
2. Separate `0x245190` (`ZFWL 5.00`, originally `port 9800`) from HTTP `:9022` if needed so `ZFWL` packets don't hit `djtalk_server.py`.
3. Add **Telegram Bot** bridge (`watch .amr -> Telegram voice`, `Telegram voice -> watch .amr`) in `/opt/v7k_djtalk/server/` and deploy via `git push` -> `ssh ... git -C /opt/v7k_djtalk pull`.
4. Optional QR Code fix: generate `qrcode_url` hex matrix in `/dev_manage/watch/register`.

### 7.5 VPS Operations, Logs & ROM Disassembly Runbook
- **SSH into VPS (uses local key `~/.ssh/tezcargo_deploy`, zero passwords):**
  ```powershell
  ssh -i "$env:USERPROFILE\.ssh\tezcargo_deploy" -o IdentitiesOnly=yes root@178.238.228.77
  ```
- **Deploy code updates from GitHub to VPS (`git pull` + restart):**
  ```bash
  git -C /opt/v7k_djtalk pull && systemctl restart v7k-djtalk.service v7k-zptt.service
  ```
- **Check live logs & service health (only touch `v7k-*` services):**
  ```bash
  systemctl is-active v7k-djtalk.service v7k-zptt.service
  journalctl -u v7k-djtalk -n 50 --no-pager
  journalctl -u v7k-zptt -n 50 --no-pager
  ```
- **Check ports & firewall (verify `80/443/8443` untouched, `9022/9028` open):**
  ```bash
  ss -tulpn | grep -E ':(80|443|8443|9022|9028)\b'
  ufw status
  ```
- **External smoke tests (from local PC):**
  ```powershell
  curl.exe -i http://178.238.228.77:9022/app_manage/watch/get_cmd
  python -c "import socket; s=socket.create_connection(('178.238.228.77',9028),5); s.sendall(b'ZPTT_TEST'); s.close(); print('OK')"
  ```
- **ROM Disassembly & Endpoint Inspection (how `ZPTT`/`ZFWL`/ports were verified):**
  - `python scripts/zmaee_inspect.py` -> lists all `13` `zmapp.com` slots + HTTP endpoints.
  - `InterPhoneDll` / `ZPTT` transport lives at `0x280e00–0x281a50` (ARM32, `-b binary -m arm --adjust-vma=...` with `arm-none-eabi-objdump.exe`); `InterPhoneDll` packet dispatch (`1003, 1007, 1010..1014`) lives at `0x275200–0x275500`.

### 7.6 DJTalk Login Correction & Voice Capture (2026-11-30)
- The user confirmed `1005 + result=1` still leaves DJTalk at **Logining...**. The VPS captured that ACK but no subsequent commands.
- ROM analysis establishes that DJTalk installs an application callback at `0x274a28..0x274a3c` (`0x281298`). This bypasses the default transport login ACK logic; application command **1005 means an incoming message** (`0x274584 -> 0x273d14`).
- Initial `1001` must receive **1002**, normal versioned header: `ZPTT + u32(body_len+8) + u32(cmd) + "2.00"`. Body: `host_length, host bytes, port, result=0, offline_count=0` (`0x274354`). For `v7k.softhub.uz:9028`: total 46 bytes, length 38.
- The watch closes/reopens the socket after redirect (`0x272e00..0x272e1c`). Transport flag +36 is already set, so it does **not** send another 1001; UI event 0 requests **1010**. Keep both phases on 9028; do not require per-connection login.
- Server implements framed TCP reads, 1002 redirect, 1007/1008 heartbeat, 1010/1011 contacts with **Bridge (100002)** and private 1003 captures. The user confirmed login/Bridge works on hardware.
- Captures: `/opt/v7k_djtalk/var/v7k/`, max 32 MiB / 2,048 files, ignored by Git, directory 0700/files 0600. Never publish voice captures or device dumps. No firmware, HTTP service, firewall or other VPS project changes are required.
- **Telegram account connection remains deferred.** No credentials or Bot API calls are in use. See 7.7 for 1004 ACK findings and 7.8 for the requested text/personal-client direction. 1012..1014 still need further verification.
- Detailed packet bodies, evidence addresses, tests and deployment commands: `server/README_VPS.md`. Test with `python -m unittest discover -s server/tests -v`.

### 7.7 First Hardware Voice Capture
- Real watch trace: 1001 -> 1002 -> reconnect -> 1010 -> 1011 -> 1003. The first voice body is 2162 bytes, **all FF**, not AMR; metadata `(100001, 0, 100002, 0, 1, 2162)`. Timestamp is the watch's unsynchronized `20190101032445`. Keep captures private.
- The user reports DJTalk local playback failure, while the stock Voice recorder records/plays correctly and USB was disconnected. Thus USB mass-storage contention is not supported by this reproduction; DJTalk recording/file access needs investigation.
- Further attempts after normal app exit reproduced all-FF bodies (7048, 2372, 1476 bytes). Read-only current USB FAT12 inspection found no live/deleted DJTalk AMR entries or msg/voices paths, healthy reachable chains and ~4 MB free. Only the healthy stock 8.78-second recording has an AMR header. The private USB snapshot stays under ignored `var/usb-diagnostics/`; never publish it.
- `watch_verify.cfg` remains 298394 vs runtime UID 100001. Code at `0x275b4c..0x275bf0` resets DBs on mismatch and attempts to save the new UID. Native file wrappers pass paths/data unchanged; runtime imports prevent identifying the exact native implementation from the current disassembly. Exact cause remains unresolved; do not assume licensing failure or format the watch.

### 7.8 Text & Personal Telegram Client Direction
- User requests text composition and asks about a personal Telegram account bridge. No Telegram account is connected; setup remains deferred.
- Text is type 0 in 1003/1005. Server accepts bounded UTF-8 text (max 512 bytes), privately stores it and returns local acceptance. `incoming_text()` builds direct incoming 1005 packets. Hardware rendering remains untested.
- **Stock composer is absent:** ChatWin XML at `0x2832ab..0x283668` only has back/name/messages/record controls; handler `0x26f9e4..0x26fa9c` has no typing controls. XML changes alone cannot enable typing. An additive native-editor candidate is now prepared (section 7.10); hardware operation remains unverified.
- A new plugin using the stock native runtime needs its loader/package ABI proven first. Existing bare-metal WatchOS has no modem/network drivers, so adding a keyboard there does not retain stock GPRS.
- Proposed bridge: server-side MTProto session -> bounded dialogs/history -> small watch contact IDs mapped persistently to Telegram 64-bit peer IDs. Session/API credentials stay private on VPS. Current public ZPTT has a spoofable UID and plaintext transport; device authentication and transport protection are required before exposing personal chats/account send access.
- 1004 response is result + reference. Reference echoes the second 1003 field (message object+4), matched at `0x26f32c..0x26f338`. Result 0 marks acceptance; 4007 takes explicit failure path (`0x26faf8..0x26fc08`). Server now ACKs validated/stored AMR with 0 and rejects all-FF/malformed AMR with 4007. This acknowledges local server acceptance, not Telegram delivery. Opaque unknown formats remain captured without guessed success.

### 7.9 Stock-Runtime Implementation Checkpoint (2026-12-01)
- Approved first release: personal Telegram account, all cloud chats paginated, Latin QWERTY, offline cached reading and manually sent drafts, media placeholders, QR account login after hardware/security gates. **Not implemented end-to-end.**
- Implemented offline `.app` inspector/extractor (`scripts/zmaee_app.py`) with bounded parsing and private-only extraction. V7K DJTalk header is `0x253834`, header size `0x188`, payload `[0x2539bc,0x279944)` length `0x25f88`, entry branches to `0x25587c`. The preceding `0x10` is an outer record, not part of the header.
- Entry returns context size 80, descriptor reserved words 0, handler `0x2557e4`. Handler ABI `(context,event,param1,param2)`; events 0/1 initialize/tear down. Import ROOT slot is payload entry minus 8. CloseApplet(false) uses Shell vtable +0x24.
- Independently written diagnostic package in `watch_app/` builds to ignored `var/probe-build/00009001.app` (564 bytes). Actual ARM instructions run under Unicorn at three bases, check stack/register/context preservation and null native objects. Original stock entry also executes descriptor-only at three bases. These are **mock-host ABI tests**, not hardware/UI/modem/storage proof.
- 16 tests passed: 9 existing server, 4 parser and 3 compiled ARM probe tests. Probe ELF has no relocations. See `watch_app/README.md` for exact reproduction commands and evidence.
- Remaining gate: arbitrary app registration, native launch implementation and filesystem-vs-ROM precedence are unproven. ROM at `0x242c74`/`0x243c44` constructs `%c:\zmaee\%08x\%08x.app` and checks existence, but this is not proof of execution. No validated install command exists yet. Do not blindly copy/launch/flash the probe.
- `.app` is **not GFH**; never give it to a flash/restore writer. No watch files, firmware, VPS services or Telegram sessions were changed by this checkpoint. New UI/keyboard, draft persistence and secure personal-account transport remain behind the hardware gate.

### 7.10 Existing DJTalk Additive Text Candidate (2026-12-02)
- User clarified that the existing DJTalk must be modified. The standalone composer experiment is archived privately; the selected implementation preserves stock entry/chat/voice/DLL and hooks only the short-recording path into ROOT native InputText.
- Own ARM hook is 324 bytes at `0x276934`; short branch `0x26e680` redirects there. Long-voice branch is unchanged. Native input is capped at 128 UCS-2 units and feeds a stock kind-0 text model into existing send/UI/ACK handling. Keyboard layout, callback behavior and actual send require hardware testing.
- `scripts/patch_djtalk_text.py` builds and exactly verifies the stock VIVA candidate. It preserves original GFH/app header/zmr2 filename index and updates the app content MD5 at `0x286908`. The custom bare-metal GFH packer/verifier from section 5 must not repack this stock VIVA.
- `scripts/flash_djtalk_text.py` defaults to read-only verification. Explicit `--flash` fixes the write window to `[0x20000,0x460000)` and always verifies full readback; `--rollback` selects the existing host-only stock image. No raw/address/no-verify options are exposed.
- Actual ARM hook passes 36 mocked-host cases at three load addresses, not a hardware UI claim. Candidate, rollback and reports stay in ignored `var/djtalk-text-patch/`. Detailed reproduction and physical test: `watch_app/DJTALK_TEXT.md`.
- After user reported BROM ready, candidate `e626e745e563e8216835cca0744fe9a12f64275a0fe66474eac1174e7a935533` was flashed using the guarded writer. Hardware identified as MT6261 / JEDEC c22538; full readback returned **Verify OK**, then reboot was requested. Native editor/render/send tests remain pending user observation; this is not confirmation of UI operation. No VPS code/services were changed; v7k-zptt was active at the post-flash check.
