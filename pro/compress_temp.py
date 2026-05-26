import gzip, os, glob
src='data_src'
dst='data'
for f in sorted(glob.glob(os.path.join(src,'*'))):
    bn = os.path.basename(f)
    out = os.path.join(dst, bn+'.gz')
    with open(f,'rb') as fi:
        data = fi.read()
    compressed = gzip.compress(data, 9)
    with open(out,'wb') as fo:
        fo.write(compressed)
    sz = os.path.getsize(out)
    print('Compressed: %s (%d -> %d bytes)' % (bn, len(data), sz))
print('Done.')
