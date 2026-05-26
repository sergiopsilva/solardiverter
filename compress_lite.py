import gzip
import os

base = os.path.dirname(os.path.abspath(__file__))
src_dir = os.path.join(base, 'data_src')
dst_dir = os.path.join(base, 'data')

files = ['index.html', 'script.js', 'style.css', 'i18n.json',
         'inverter_profiles.json', 'tz.json', 'setup.html']

for f in files:
    src = os.path.join(src_dir, f)
    if not os.path.exists(src):
        print(f'{f}: SKIP (not found)')
        continue
    dst = os.path.join(dst_dir, f + '.gz')
    with open(src, 'rb') as fin:
        data = fin.read()
    with gzip.open(dst, 'wb', compresslevel=9) as fout:
        fout.write(data)
    sz_src = len(data)
    sz_dst = os.path.getsize(dst)
    print(f'{f}: {sz_src} -> {sz_dst} bytes ({100*sz_dst//sz_src}%)')

print('Done!')
