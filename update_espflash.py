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
        return "MISSING"
    return hashlib.md5(open(full, "rb").read()).hexdigest()

print("=" * 60)
print("STEP 1: Sync script.js.gz to data_pro and pro/data")
print("=" * 60)
cp("data/script.js.gz", "espflash/data_pro/script.js.gz")
cp("data/script.js.gz", "pro/data/script.js.gz")
cp("data/script.js.gz", "pro/espflash/data_pro/script.js.gz")

print()
print("=" * 60)
print("STEP 2: Copy LITE firmware to espflash")
print("=" * 60)
cp(".pio/build/esp32dev/firmware.bin", "espflash/firmware.bin")
cp(".pio/build/esp32dev/firmware.bin", "pro/espflash/firmware.bin")

print()
print("=" * 60)
print("STEP 3: Copy LITE SPIFFS image to espflash")
print("=" * 60)
cp(".pio/build/esp32dev/spiffs.bin", "espflash/spiffs.bin")

print()
print("=" * 60)
print("STEP 4: Build PRO SPIFFS and update")
print("=" * 60)
# Check if PRO spiffs needs rebuild - pro/data/ files changed
print("  PRO spiffs.bin needs rebuild via `pio run -t buildfs` in pro/")
print("  (will handle separately)")

print()
print("=" * 60)
print("STEP 5: Verify all files")
print("=" * 60)

checks = [
    (".pio/build/esp32dev/firmware.bin", "espflash/firmware.bin", "LITE FW espflash"),
    (".pio/build/esp32dev/firmware.bin", "pro/espflash/firmware.bin", "LITE FW pro/espflash"),
    ("espflash/firmware_pro.bin", "pro/espflash/firmware_pro.bin", "PRO FW sync"),
    (".pio/build/esp32dev/spiffs.bin", "espflash/spiffs.bin", "LITE SPIFFS"),
    ("data/script.js.gz", "espflash/data_pro/script.js.gz", "script.js.gz data_pro"),
    ("data/script.js.gz", "pro/data/script.js.gz", "script.js.gz pro/data"),
    ("data/script.js.gz", "pro/espflash/data_pro/script.js.gz", "script.js.gz pro/espflash/data_pro"),
]

all_ok = True
for src, dst, label in checks:
    h1 = md5(src)
    h2 = md5(dst)
    status = "OK" if h1 == h2 else "MISMATCH"
    if status != "OK":
        all_ok = False
    print(f"  {label:40s} {status}  {h1[:12]}={'=' if h1==h2 else '!='}{h2[:12]}")

# Also check all gz files
print()
gz_files = ["i18n.json.gz", "index.html.gz", "inverter_profiles.json.gz", 
            "script.js.gz", "setup.html.gz", "style.css.gz", "tz.json.gz"]
print("  ALL data/ vs espflash/ gz files:")
for f in gz_files:
    h1 = md5(f"data/{f}")
    h2 = md5(f"espflash/{f}")
    h3 = md5(f"espflash/data_pro/{f}")
    h4 = md5(f"pro/data/{f}")
    s1 = "OK" if h1==h2 else "MISMATCH"
    s2 = "OK" if h1==h3 else "MISMATCH"
    s3 = "OK" if h1==h4 else "MISMATCH"
    print(f"    {f:30s} espflash={s1} data_pro={s2} pro/data={s3}")

print()
print("RESULT:", "ALL OK" if all_ok else "NEEDS ATTENTION")
