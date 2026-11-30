# Isolated VPS Deployment (`/opt/v7k_djtalk`)

Runs completely isolated from existing VPS apps (does not touch ports `80/443`, Nginx, or Docker).

## First-Time Setup
```bash
sudo mkdir -p /opt/v7k_djtalk
sudo chown $USER:$USER /opt/v7k_djtalk
git clone <PUBLIC_REPO_URL> /opt/v7k_djtalk
cd /opt/v7k_djtalk
```

## Update via `git pull`
```bash
cd /opt/v7k_djtalk && git pull
```

## Run Servers (Unused Ports `9022` HTTP + `9028` ZPTT TCP)
```bash
python3 -u /opt/v7k_djtalk/server/djtalk_server.py 9022
python3 -u /opt/v7k_djtalk/server/zptt_server.py 9028
```

## DJTalk application protocol (2026-11-30 correction)

The old `1005 + result=1` login ACK belongs to the transport's **default**
callback path. DJTalk installs its own callback (`0x274a28..0x274a3c` calls
`0x281298`), so it interprets `1005` as an incoming message. The application
login response is **1002**, parsed at `0x274354`:

```text
ZPTT | u32(body_length + 8) | u32(command) | "2.00" | body
1002 body: u32(host_length), host bytes, u32(port), u32(0 success), u32(0 offline_count)
```

For `v7k.softhub.uz:9028` this is a 46-byte packet (length field 38).
The watch reconnects to that endpoint. It does **not** send another `1001`:
transport flag +36 was already set (`0x2816c8..0x281724`). UI event 0 then
requests contacts with `1010` (`0x2719c8 -> 0x274f9c`). Both phases use 9028.

Implemented commands:

| Request | Response / handling |
|---|---|
| 1001: version + uid | 1002 redirect, default host `v7k.softhub.uz`, current listening port |
| 1007: uid | 1008: result 0; watch clears heartbeat flag regardless of value |
| 1010: uid, contacts version | 1011: result 1, version 1, one ASCII `Bridge` contact (100002), no groups |
| 1003: watch message | Private capture; validated AMR receives 1004 result 0, all-FF/malformed AMR receives 4007; reference echoes second request field |
| 1000, 1012..1014, others | Capture/log; no invented replies |

`1011` contacts have 96-byte fixed records: uid + 16/8/32/32 byte strings +
extra-length + optional extras (`0x273a78`). Names use ASCII pending encoding
verification. The configured watch uid is 100001. This protocol only carries
a uid; it does not authenticate possession of a watch or a Telegram account.

Incoming `1003` body (`0x274d94..0x274f98`): six u32 fields (session uid,
conversation id, recipient uid, group flag, type, data length), then data,
then a 14-byte `YYYYMMDDhhmmss` timestamp. Type 0 takes the text branch;
nonzero takes the voice branch. Direct messages must target Bridge/100002.
AMR-NB captures with `#!AMR\n` are validated up to 60 seconds; other voice
payloads stay opaque until a hardware capture establishes their format.

Incoming-to-watch `1005` body for later bridge work (`0x273d14..0x274060`):
five u32 fields (sender uid, recipient uid, group uid, type, data length),
then data and the timestamp. The first field is a sender identity, **not**
a message id. `1004` has result + opaque reference; reference meaning and
success convention are now resolved: reference echoes the second 1003 field;
result 0 means acceptance, 4007 means failure (`0x26f32c..338`, `0x26faf8..fc08`).
Acceptance here means stored by this server, not delivered to Telegram.

## Capture, tests and verification

The TCP parser supports fragmented and coalesced frames, validates lengths
before allocation, limits frames to 1 MiB and simultaneous connections to 32.
Logs use explicit UTC timestamps. Full frames and extracted messages go to
`/opt/v7k_djtalk/var/v7k/`, which is private (directory 0700/files 0600), ignored
by Git and capped at 32 MiB / 2,048 files. At the cap capture stops; existing files are kept.
TCP connections idle for 15 minutes are closed. No capture has an HTTP route.

Optional environment settings: `V7K_PUBLIC_HOST` (redirect host),
`V7K_DATA_DIR` (private capture directory). `Bridge` is a local test contact;
Telegram is **not connected**, per the user's request to configure it later.
No Bot API calls, bot polling, new ports or media dependencies are enabled.

```bash
python3 -m unittest discover -s server/tests -v
git -C /opt/v7k_djtalk pull --ff-only
systemctl restart v7k-zptt.service
systemctl is-active v7k-zptt.service v7k-djtalk.service
journalctl -u v7k-zptt -n 50 --no-pager
```

After a watch reconnect, look for `1001 -> 1002`, EOF/new CONNECT, then
`1010 -> 1011`. This trace and the watch UI must confirm the ROM-based login
fix. Socket tests simulate that sequence and cannot prove the hardware UI.
Select Bridge and record a short voice to obtain the first real `1003`/AMR
capture. Resolve `1014`/contact-detail or `1004` ACK behavior from subsequent
captures before wiring Telegram delivery.
