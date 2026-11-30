"""Inspect wad.zmapp.com / ZMAEE endpoints and patchable hostname slots in backup_v7k.bin."""
import re
import sys

ROM_PATH = sys.argv[1] if len(sys.argv) > 1 else r"c:\Users\Admin\Desktop\smart\backup_v7k.bin"
HOST_RE = re.compile(rb"(?:wad|watchplugin|appmanage)\.zmapp\.com")
PATH_RE = re.compile(rb"/[a-z_]{3,25}/[a-z_]{3,25}/[a-z_]{2,30}")

def main() -> None:
    with open(ROM_PATH, "rb") as f:
        data = f.read()

    print("=== HOSTNAME SLOTS ===")
    for m in HOST_RE.finditer(data):
        start = m.start()
        if start >= 0x6F6000:
            continue  # skip FAT12 user storage copy
        end = m.end()
        nul_end = end
        while nul_end < len(data) and data[nul_end] == 0:
            nul_end += 1
        slot_len = nul_end - start
        print(f"  {start:#08x}: {m.group(0).decode()} (slot={slot_len} bytes, max_host={slot_len - 1})")

    print("\n=== HTTP ENDPOINTS ===")
    seen = set()
    for m in PATH_RE.finditer(data):
        if m.start() >= 0x6F6000:
            continue
        p = m.group(0).decode("ascii", "ignore")
        if any(k in p for k in ("watch", "addresslist", "dev_manage", "app_manage", "course_list", "plugin_manager", "time/")):
            if p not in seen:
                seen.add(p)
                print(f"  {m.start():#08x}: {p}")

if __name__ == "__main__":
    main()
