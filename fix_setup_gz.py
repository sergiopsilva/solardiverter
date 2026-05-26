import gzip, os, shutil

# Verify existing setup.html.gz
gz_path = r'd:\1002copiacopia2002ok\pro\data\setup.html.gz'
try:
    with gzip.open(gz_path, 'rb') as f:
        data = f.read()
    print(f'setup.html.gz OK: decompresses to {len(data)} bytes')
    print('First 200 chars:', data[:200].decode('utf-8', errors='replace'))
except Exception as e:
    print(f'setup.html.gz CORRUPT: {e}')

# Check data_src version
src = r'd:\1002copiacopia2002ok\pro\data_src\setup.html'
with open(src, 'rb') as f:
    src_data = f.read()
print(f'\ndata_src/setup.html: {len(src_data)} bytes')

# Recompress from data_src (newer version)
dst = r'd:\1002copiacopia2002ok\pro\data\setup.html.gz'
with gzip.open(dst, 'wb', compresslevel=9) as f:
    f.write(src_data)
print(f'Recompressed: {os.path.getsize(dst)} bytes')

# Also update the uncompressed copy
shutil.copy2(src, r'd:\1002copiacopia2002ok\pro\data\setup.html')
print('Updated data/setup.html from data_src')
