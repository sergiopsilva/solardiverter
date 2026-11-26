import shutil, hashlib, zipfile, os

BASE = r'd:\SolarDiverter_OK_01_06_2026'

def md5(path):
    h = hashlib.md5()
    with open(path,'rb') as f:
        for b in iter(lambda: f.read(65536), b''): h.update(b)
    return h.hexdigest()

def sha256(path):
    h = hashlib.sha256()
    with open(path,'rb') as f:
        for b in iter(lambda: f.read(65536), b''): h.update(b)
    return h.hexdigest().upper()

# ---- PRO ----
pro_build = BASE + r'\pro\.pio\build\esp32dev'
pro_rel   = BASE + r'\releases\v1.3.3-pro'

shutil.copy2(pro_build + r'\firmware.bin',   pro_rel + r'\firmware_pro.bin')
shutil.copy2(pro_build + r'\partitions.bin', pro_rel + r'\partitions.bin')
shutil.copy2(pro_build + r'\spiffs.bin',     pro_rel + r'\spiffs.bin')
print('PRO binaries copied')

boot_md5 = md5(pro_rel + r'\bootloader.bin')
ba0_md5  = md5(pro_rel + r'\boot_app0.bin')
fw_md5   = md5(pro_rel + r'\firmware_pro.bin')
pt_md5   = md5(pro_rel + r'\partitions.bin')
sp_md5   = md5(pro_rel + r'\spiffs.bin')
with open(pro_rel + r'\checksums.txt','w') as f:
    f.write(f'{boot_md5}  bootloader.bin\n')
    f.write(f'{ba0_md5}  boot_app0.bin\n')
    f.write(f'{fw_md5}  firmware_pro.bin\n')
    f.write(f'{pt_md5}  partitions.bin\n')
    f.write(f'{sp_md5}  spiffs.bin\n')
print(f'PRO checksums: fw={fw_md5}  pt={pt_md5}  sp={sp_md5}')

zip_path = pro_rel + r'\v1.3.3-pro.zip'
if os.path.exists(zip_path): os.remove(zip_path)
with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED) as z:
    for fn in os.listdir(pro_rel):
        if fn != 'v1.3.3-pro.zip':
            z.write(os.path.join(pro_rel, fn), fn)
print(f'PRO ZIP rebuilt: {os.path.getsize(zip_path)//1024} KB')

# ---- LITE ----
lite_build = BASE + r'\.pio\build\esp32dev'
lite_rel   = BASE + r'\releases\v1.1.3-lite'

shutil.copy2(lite_build + r'\spiffs.bin', lite_rel + r'\spiffs.bin')
print('LITE spiffs.bin copied')

bl_sha  = sha256(lite_rel + r'\bootloader.bin')
pt_sha  = sha256(lite_rel + r'\partitions.bin')
ba0_sha = sha256(lite_rel + r'\boot_app0.bin')
fw_sha  = sha256(lite_rel + r'\firmware_lite.bin')
sp_sha  = sha256(lite_rel + r'\spiffs.bin')
with open(lite_rel + r'\checksums.txt','w') as f:
    f.write(f'{bl_sha}  bootloader.bin\n')
    f.write(f'{pt_sha}  partitions.bin\n')
    f.write(f'{ba0_sha}  boot_app0.bin\n')
    f.write(f'{fw_sha}  firmware_lite.bin\n')
    f.write(f'{sp_sha}  spiffs.bin\n')
print(f'LITE checksums: fw={fw_sha[:16]}...  sp={sp_sha[:16]}...')

zip_path = lite_rel + r'\v1.1.3-lite.zip'
if os.path.exists(zip_path): os.remove(zip_path)
with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED) as z:
    for fn in os.listdir(lite_rel):
        if fn != 'v1.1.3-lite.zip':
            z.write(os.path.join(lite_rel, fn), fn)
print(f'LITE ZIP rebuilt: {os.path.getsize(zip_path)//1024} KB')
print('All done!')
