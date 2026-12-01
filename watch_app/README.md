# Stock-runtime feasibility probe

This is the first implementation checkpoint for the V7K text-client plan.
It builds **our own** small ARM module, not a replacement OS. The native entry
ABI is exercised locally; watch installation and the UI/keyboard/storage gates
are **not passed**. No Telegram account is connected.

## What is implemented

- `scripts/zmaee_app.py`: bounded offline `.app` inspection, ROM candidate scan
  and optional extraction restricted to ignored `var/`. The source is read-only.
- `probe.S`: independent position-independent ARMv5TE entry and event handler.
  Entry returns an 80-byte context and a descriptor containing its handler.
  Init reads the loader's ROOT slot, obtains Shell, and calls CloseApplet(false).
  Teardown and unknown events make no host calls. Missing ROOT/Shell is handled.
  Host context bytes 0..71 are preserved. There is no filesystem, network,
  display, flash, peripheral or memory-dump access.
- `emulate_probe.py`: runs the **compiled ARM instructions** with Unicorn at
  three load addresses and a deliberately small mock host. It checks native
  call arguments, 8-byte stack alignment, callee-saved registers, context and
  descriptor bounds, null ROOT/Shell, teardown and unknown events.

The 564-byte package is a diagnostic artifact, **not a chat app**. It has no
visual success signal. A successful emulator run does not prove native loading,
modem access, working storage, TLS or touch on the watch.

## Reproduce on this Windows workstation

```powershell
python scripts/zmaee_app.py backup_v7k.bin --scan-rom --extract-dir var/stock-applets
python watch_app/build_probe.py
python -m venv tools/.v7k-probe-venv
tools/.v7k-probe-venv/Scripts/python.exe -m pip install -r watch_app/requirements-test.txt
tools/.v7k-probe-venv/Scripts/python.exe -m unittest discover -s watch_app/tests -v
tools/.v7k-probe-venv/Scripts/python.exe watch_app/emulate_probe.py var/stock-applets/00000515-00253834.app --stock-descriptor-only
python -m unittest discover -s scripts/tests -v
python -m unittest discover -s server/tests -v
```

Build needs the Arm GNU toolchain already used in `os/build_flash.ps1`.
`--toolchain` can select its bin directory. Outputs are under `var/probe-build/`.
These `.app` packages are **not GFH images** and must never be passed to
`brom_tool.py flash_os`, `restore`, or a raw flash writer.

## Evidence from this V7K ROM

| Finding | File offsets / evidence |
|---|---|
| DJTalk `.app` header | `0x253834`, size `0x188`; preceding `0x10` is outside it |
| App metadata | id `0x515`, version `0x19`, flags `0x02000001`, 240x240 bounds |
| ARM payload | `[0x2539bc, 0x279944)`, length `0x25f88` |
| Entry descriptor | `0x2539bc -> 0x25587c`: context 80B, reserved words zero, handler `0x2557e4` |
| Event handler | `(context, event, param1, param2)`; init event 0, teardown event 1 |
| ROOT import | `0x276270`: loader-populated slot at payload entry minus 8 |
| GetShell | first ROOT function pointer |
| CloseApplet(false) | `0x2541a8..0x2541c0`: Shell vtable slot `+0x24`, second argument 0 |
| Scatter initialization | anchor `0x253a98`, tables ending at `0x279944`, then bitmap `ZMBM` |
| DLL differs from app | header `0x27f0c4`, entry `0x27f24c -> 0x281b48`; object/vtable descriptor, not app handler |
| Filesystem candidate path | `0x242c74`, `0x243c44`: `%c:\zmaee\%08x\%08x.app`, drive/file existence checks |

The last row proves a candidate filename lookup, **not** an arbitrary `.app`
file-manager launch, installation registry format or filesystem-over-ROM
precedence. These must not be treated as established facts.

## Existing DJTalk implementation path

The selected implementation now patches the existing DJTalk app additively.
See [DJTALK_TEXT.md](DJTALK_TEXT.md) for the native text editor hook, exact-image
verification, rollback and pending hardware test. The separate probe below is
research only; arbitrary app installation is not required for the selected path.

## Probe-only remaining gate and next diagnostic

The runtime launch path is not yet proven. Locate the implementation/binding
behind StartApplet and its registry/class-id resolution, or obtain a V7K-native
runtime trace showing the actual app path and ROOT pointers. We must establish
how to register/load an unused app id before copying or launching the probe.
There is no validated installation command included here.

After launch is proven, add observable native display/touch diagnostics, then
native file write/read/reopen verification through the app API, then the
`Salom` network round trip. The existing DJTalk native file anomaly remains
unresolved. Only after all four hardware checks pass should the keyboard,
draft cache and authenticated/encrypted personal-account transport proceed.

## Provenance and handling

The header layout was cross-checked against the primary `zm_emu` research
repository, locally pinned to `fedb7c24e60373507220516504f6b986cc97d258`:
<https://gitcode.com/z9426q74/zm_emu>. Its README claims MIT but no license file
was found in this checkout; none of its implementation, bundled firmware,
applets, assets or fonts is copied into this repository. Its other-device
runtime addresses are not V7K addresses. Our own ROM's entry/scatter/resource
boundaries and the executed stock entry independently corroborate the layout.

Unicorn API reference: <https://www.unicorn-engine.org/docs/tutorial.html>.
Unicorn runs only locally in an ignored isolated venv. Extracted stock code,
USB snapshots and binary build outputs remain under ignored paths and must
never be committed. Bootloader, NVRAM/FAT and `backup_v7k.bin` are unchanged.
