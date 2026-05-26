import hashlib, os

base = r"d:\1002copiacopia2002ok"

def md5(path):
    full = os.path.join(base, path)
    if not os.path.exists(full):
        return None, 0
    data = open(full, "rb").read()
    return hashlib.md5(data).hexdigest(), len(data)

print("=" * 60)
print("FIRMWARE FILES")
print("=" * 60)

fw_files = [
    (".pio/build/esp32dev/firmware.bin", "BUILD LITE"),
    ("espflash_lite/firmware_lite.bin", "ESPFLASH LITE"),
    ("espflash_pro/firmware_pro.bin", "ESPFLASH PRO"),
    ("pro/espflash/firmware_pro.bin", "PRO/ESPFLASH PRO"),
]

for path, label in fw_files:
    h, s = md5(path)
    if h:
        print(f"  {label:25s} {h}  {s:>10,} bytes")
    else:
        print(f"  {label:25s} MISSING")

# Check PRO build
pro_build = os.path.join(base, "pro", ".pio", "build", "esp32dev", "firmware.bin")
if os.path.exists(pro_build):
    data = open(pro_build, "rb").read()
    h = hashlib.md5(data).hexdigest()
    print(f"  {'BUILD PRO':25s} {h}  {len(data):>10,} bytes")
else:
    print(f"  {'BUILD PRO':25s} NOT BUILT YET")

print()
print("=" * 60)
print("SPIFFS/DATA FILES")
print("=" * 60)

# Compare data/ gz files with espflash/ gz files
gz_files = ["i18n.json.gz", "index.html.gz", "inverter_profiles.json.gz", 
            "script.js.gz", "setup.html.gz", "style.css.gz", "tz.json.gz"]

for f in gz_files:
    h1, s1 = md5(f"data/{f}")
    h2, s2 = md5(f"espflash_lite/{f}")
    h3, s3 = md5(f"espflash_pro/{f}")
    h4, s4 = md5(f"pro/data/{f}")
    
    match_lite = "OK" if h1 == h2 else "MISMATCH"
    match_pro = "OK" if h1 == h3 else "MISMATCH"
    match_prodata = "OK" if h1 == h4 else "MISMATCH"
    
    print(f"  {f:30s} lite/={match_lite:8s} pro/={match_pro:8s} pro/data/={match_prodata}")

print()
print("=" * 60)
print("PARTITION FILES")
print("=" * 60)

part_files = [
    (".pio/build/esp32dev/partitions.bin", "BUILD LITE partitions"),
    ("espflash_lite/partitions.bin", "ESPFLASH LITE partitions"),
    ("espflash_pro/partitions.bin", "ESPFLASH PRO partitions"),
]
for path, label in part_files:
    h, s = md5(path)
    if h:
        print(f"  {label:25s} {h}  {s:>10,} bytes")
    else:
        print(f"  {label:25s} MISSING")

print()
print("=" * 60)
print("SPIFFS IMAGE FILES")  
print("=" * 60)

spiffs_files = [
    (".pio/build/esp32dev/spiffs.bin", "BUILD LITE spiffs"),
    ("espflash_lite/spiffs.bin", "ESPFLASH LITE spiffs"),
    ("espflash_pro/spiffs.bin", "ESPFLASH PRO spiffs"),
]
for path, label in spiffs_files:
    h, s = md5(path)
    if h:
        print(f"  {label:25s} {h}  {s:>10,} bytes")
    else:
        print(f"  {label:25s} MISSING")
