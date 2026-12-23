"""Lists or unpacks an EA .big archive. usage: bigf.py <file.big> [outdir]"""
import os, struct, sys
d = open(sys.argv[1], 'rb').read(); print(d[:4], len(d)); n, = struct.unpack_from('>I', d, 8); p = 16
for i in range(n):
    o, s = struct.unpack_from('>II', d, p); e = d.index(b'\0', p + 8); name = d[p + 8:e].decode('latin1'); p = e + 1
    print(f'{o:8X} {s:8X} {name}  {d[o:o+8]!r}')
    if len(sys.argv) > 2:
        t = os.path.join(sys.argv[2], name.replace(':', '').replace('..', '').lstrip('\\/').replace('\\', '/')); os.makedirs(os.path.dirname(t), exist_ok=True); open(t, 'wb').write(d[o:o+s])
