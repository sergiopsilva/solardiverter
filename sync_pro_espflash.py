"""Sync PRO build artifacts and web files to espflash directories."""
import shutil
import hashlib
import os

base = os.path.dirname(os.path.abspath(__file__))

def md5(path):
    return hashlib.md5(open(path, 'rb').read()).hexdigest()

def copy_and_verify(src, dst, label):
    shutil.copy2(src, dst)
    h1, h2 = md5(src), md5(dst)
    status = 'OK' if h1 == h2 else 'MISMATCH!'
    print(f'  {label}: {status} ({h1[:12]}...)')
    return h1 == h2

print('=== Syncing PRO firmware ===')
all_ok = True

# PRO firmware.bin -> espflash_pro/firmware_pro.bin and pro/espflash/firmware_pro.bin
fw_src = os.path.join(base, 'pro', '.pio', 'build', 'esp32dev', 'firmware.bin')
for dst in [
    os.path.join(base, 'espflash_pro', 'firmware_pro.bin'),
    os.path.join(base, 'pro', 'espflash', 'firmware_pro.bin'),
]:
    all_ok &= copy_and_verify(fw_src, dst, os.path.relpath(dst, base))

# PRO spiffs.bin -> espflash_pro/spiffs.bin and pro/espflash/spiffs.bin
sp_src = os.path.join(base, 'pro', '.pio', 'build', 'esp32dev', 'spiffs.bin')
for dst in [
    os.path.join(base, 'espflash_pro', 'spiffs.bin'),
    os.path.join(base, 'pro', 'espflash', 'spiffs.bin'),
]:
    all_ok &= copy_and_verify(sp_src, dst, os.path.relpath(dst, base))

# Sync PRO web files to espflash/data_pro/ and pro/espflash/data_pro/
print('\n=== Syncing PRO web files ===')
web_files = ['index.html.gz', 'script.js.gz', 'i18n.json.gz', 'style.css.gz',
             'inverter_profiles.json.gz', 'tz.json.gz', 'setup.html.gz',
             'setup.html', 'integrations_list.md']

pro_data = os.path.join(base, 'pro', 'data')
for dst_dir in [
    os.path.join(base, 'espflash_pro', 'data_pro'),
    os.path.join(base, 'pro', 'espflash', 'data_pro'),
]:
    for f in web_files:
        src = os.path.join(pro_data, f)
        dst = os.path.join(dst_dir, f)
        if os.path.exists(src):
            all_ok &= copy_and_verify(src, dst, os.path.relpath(dst, base))

print(f'\n=== {"ALL OK" if all_ok else "ERRORS DETECTED"} ===')
print(f'PRO firmware size: {os.path.getsize(fw_src):,} bytes')
print(f'PRO SPIFFS size: {os.path.getsize(sp_src):,} bytes')
