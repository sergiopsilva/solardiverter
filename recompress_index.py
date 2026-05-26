import gzip
import os

src = r'd:\1002copiacopia2002ok\pro\data_src\index.html'
dst = r'd:\1002copiacopia2002ok\pro\data\index.html.gz'

print(f'Reading from: {src}')
with open(src, 'rb') as fin:
    data = fin.read()
    
print(f'Source size: {len(data)} bytes')

# Check for markers
has_resistencia = 'Resistência (Termoacumulador)'.encode('utf-8') in data
has_temp_display = b'ch-temp-display' in data
print(f'Has Resistência: {has_resistencia}')
print(f'Has ch-temp-display: {has_temp_display}')

print(f'Writing to: {dst}')
with gzip.open(dst, 'wb', compresslevel=9) as fout:
    fout.write(data)
    
dst_size = os.path.getsize(dst)
print(f'Compressed size: {dst_size} bytes ({100*dst_size//len(data)}%)')
print('Done!')
