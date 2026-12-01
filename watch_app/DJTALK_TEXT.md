# Existing DJTalk: additive native text editor

This modifies the stock DJTalk app; it does not replace its entry, chat UI,
voice implementation or network DLL. A short tap/release of the record button
(the existing recording-too-short path) opens the native editor titled `Matn`.
Long recordings take the original voice branch. Existing all-FF voice/playback
failure is unresolved and is not claimed fixed by this text patch.

The independently written 324-byte ARM hook uses ROOT InputText, caps input at
128 UCS-2 units, rejects stale/closed chat callbacks and occupied pending slots,
then creates a stock kind-0 text model and enters the existing send/UI/ACK path.
Cancel allocates no model. Reference, peer, own UID and group fields follow the
stock message construction pattern. Server accepts at most 512 UTF-8 bytes;
128 UCS-2 units fit within that bound.

## Evidence and limits

ROM addresses are file offsets, with PC-relative calls preserving app relocation.

| Point | Evidence |
|---|---|
| Short-only hook | `0x26e680` branches to hook instead of too-short toast |
| Long-voice branch | `0x26e658 -> 0x26e6a8`, unchanged |
| SDK cave | `[0x276934,0x276ae0)`, no identified callers/references |
| Native editor wrapper | `0x276af4`, ROOT `+0x140`, seven arguments |
| Native callback | `(user, UCS2 text, count)` inferred from primary runtime research |
| Active chat guard | App `+0x60` -> TopWindow `0x260c44` -> `+4` -> controller `+12` |
| Text model and setter | `0x26d3ac(0)`, `0x26d574(model,text,count)` |
| Send handoff | `0x26e6a8`, same saved r4-r8/LR frame, r4=ChatWin, r8=0 |
| Container integrity | zmr2 index uses filename MD5; `0x286908` stores app content MD5 |

Actual hook instructions pass 36 mocked-host cases at three module addresses.
These validate stack/register preservation, editor arguments, metadata and guards.
They do not prove V7K native keyboard layout, callback timing/semantics, runtime
acceptance, modem transmission or on-watch rendering. Native type 0 is selected;
Latin QWERTY remains a hardware check. Telegram is not connected.

## Build and exact verification

From the repository root, with the existing GNU ARM toolchain:

```powershell
python scripts/patch_djtalk_text.py
python scripts/patch_viva_host.py v7k.softhub.uz --port 9022 --zptt-host v7k.softhub.uz --zptt-port 9028 --out var/djtalk-text-patch/viva_rollback.bin
python scripts/flash_djtalk_text.py
python scripts/flash_djtalk_text.py --rollback
python -m unittest discover -s scripts/tests -v
tools/.v7k-probe-venv/Scripts/python.exe -m unittest discover -s watch_app/tests -v
python -m unittest discover -s server/tests -v
```

Both images are exactly `0x440000` bytes, mapped only to `[0x20000,0x460000)`.
The verifier reconstructs every permitted change against the read-only golden
backup: existing eleven server host/port slots, short-branch instruction, hook
bytes and app content checksum. App header, archive index, original GFH and all
other bytes must match. The rollback contains only the existing server host/port
patch. All images/reports remain ignored under `var/`.

The guide's GFH packing commands apply to custom bare-metal OS builds. This
stock VIVA keeps its existing GFH byte-for-byte; repacking it with custom-OS
entry assumptions is inappropriate. Use the stock exact verifier above.

## Hardware flash and pending UI test

On 2026-12-02, the reviewed candidate was flashed after the user entered BROM.
MT6261 / JEDEC c22538 were identified, full readback returned `Verify OK`, and
reboot was requested. Candidate SHA-256 is
`e626e745e563e8216835cca0744fe9a12f64275a0fe66474eac1174e7a935533`.
Native editor behavior, actual text transmission and rendering remain unverified.
The following procedure is retained for reproduction/rollback.

Safely eject watch mass storage, disconnect USB, turn the watch fully off, then
connect USB (short-press power once if necessary) to enter BROM `0E8D:0003`.
Only after the concrete candidate passes review:

```powershell
python -u scripts/flash_djtalk_text.py --flash --wait 180
```

The guarded writer validates the exact immutable bytes before accessing USB,
fixes the address/end limits and always performs full readback verification.
There is no raw mode, custom address or readback bypass. Bootloader, radio
calibration/NVRAM/FAT and golden backup are outside the write operation.

After reboot: open DJTalk/Bridge, short-tap the record button, enter `Salom` and
confirm. Check editor layout, local text bubble, ACK and private server capture
with `journalctl -u v7k-zptt -n 50 --no-pager`. Also test cancel/empty input and
long-hold voice-path continuity. Acceptance by this server is not Telegram delivery.

If DJTalk fails to launch or the editor fails, enter BROM and restore the
verified host-only image with `python -u scripts/flash_djtalk_text.py --rollback
--flash --wait 180`. Do not use full-region restore or format the filesystem.
