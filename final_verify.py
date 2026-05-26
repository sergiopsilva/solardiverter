import shutil, hashlib, os

base = r"d:\1002copiacopia2002ok"

def cp(src, dst):
    s = os.path.join(base, src)
    d = os.path.join(base, dst)
    if os.path.exists(s):
        shutil.copy2(s, d)
        print(f"  COPIED: {src} -> {dst}")
    else:
        print(f"  MISSING: {src}")

def md5(path):
    full = os.path.join(base, path)
    if not os.path.exists(full):
        return "MISSING", 0
    data = open(full, "rb").read()
    return hashlib.md5(data).hexdigest(), len(data)

print("=" * 60)
print("STEP 1: Copy PRO spiffs.bin to espflash as spiffs_pro.bin")
print("=" * 60)
cp("pro/.pio/build/esp32dev/spiffs.bin", "espflash/spiffs_pro.bin")
cp("pro/.pio/build/esp32dev/spiffs.bin", "pro/espflash/spiffs_pro.bin")

print()
print("=" * 60)
print("FINAL VERIFICATION - ALL FILES")
print("=" * 60)

checks = [
    ("LITE FIRMWARE", [
        (".pio/build/esp32dev/firmware.bin", "BUILD"),
        ("espflash/firmware.bin", "espflash/"),
        ("pro/espflash/firmware.bin", "pro/espflash/"),
    ]),
    ("PRO FIRMWARE", [
        ("pro/.pio/build/esp32dev/firmware.bin", "BUILD"),
        ("espflash/firmware_pro.bin", "espflash/"),
        ("pro/espflash/firmware_pro.bin", "pro/espflash/"),
    ]),
    ("LITE SPIFFS IMAGE", [
        (".pio/build/esp32dev/spiffs.bin", "BUILD"),
        ("espflash/spiffs.bin", "espflash/"),
    ]),
    ("PRO SPIFFS IMAGE", [
        ("pro/.pio/build/esp32dev/spiffs.bin", "BUILD"),
        ("espflash/spiffs_pro.bin", "espflash/"),
        ("pro/espflash/spiffs_pro.bin", "pro/espflash/"),
    ]),
    ("PARTITIONS LITE", [
        (".pio/build/esp32dev/partitions.bin", "BUILD"),
        ("espflash/partitions.bin", "espflash/"),
    ]),
]

all_ok = True
for group_name, files in checks:
    print(f"\n  {group_name}:")
    hashes = []
    for path, label in files:
        h, s = md5(path)
        hashes.append(h)
        print(f"    {label:20s} {h}  {s:>10,} bytes")
    
    if len(set(hashes)) == 1 and "MISSING" not in hashes:
        print(f"    -> ALL MATCH")
    else:
        print(f"    -> MISMATCH!")
        all_ok = False

# GZ files verification
print(f"\n  WEB ASSETS (gz):")
gz_files = ["i18n.json.gz", "index.html.gz", "inverter_profiles.json.gz", 
            "script.js.gz", "setup.html.gz", "style.css.gz", "tz.json.gz"]
gz_ok = True
for f in gz_files:
    locations = {
        "data/": md5(f"data/{f}")[0],
        "espflash/": md5(f"espflash/{f}")[0],
        "espflash/data_pro/": md5(f"espflash/data_pro/{f}")[0],
        "pro/data/": md5(f"pro/data/{f}")[0],
        "pro/espflash/data_pro/": md5(f"pro/espflash/data_pro/{f}")[0] if os.path.exists(os.path.join(base, f"pro/espflash/data_pro/{f}")) else "N/A",
    }
    unique = set(v for v in locations.values() if v not in ("MISSING", "N/A"))
    if len(unique) == 1:
        print(f"    {f:30s} ALL MATCH ({list(unique)[0][:12]})")
    else:
        print(f"    {f:30s} MISMATCH! {locations}")
        gz_ok = False
        all_ok = False

print()
print("=" * 60)
if all_ok:
    print("RESULT: ALL FILES SYNCHRONIZED AND UP TO DATE")
else:
    print("RESULT: SOME FILES NEED ATTENTION")
print("=" * 60)
