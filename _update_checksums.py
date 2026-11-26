import hashlib, os

dst = r'd:\SolarDiverter_OK_01_06_2026\releases\v1.3.3-pro'
files = ['bootloader.bin', 'boot_app0.bin', 'firmware_pro.bin', 'partitions.bin', 'spiffs.bin']
lines = []
for f in files:
    path = os.path.join(dst, f)
    md5 = hashlib.md5(open(path,'rb').read()).hexdigest()
    size = os.path.getsize(path)
    lines.append(f'{md5}  {f}')
    print(f'{f}: {size} bytes  [{md5}]')

with open(os.path.join(dst, 'checksums.txt'), 'w') as out:
    out.write('\n'.join(lines) + '\n')
print('checksums.txt updated OK')
