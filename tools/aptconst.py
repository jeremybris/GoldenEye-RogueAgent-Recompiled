"""Prints an EA Apt .const file's constants. usage: aptconst.py <file.const>"""
import struct, sys
d = open(sys.argv[1], 'rb').read(); print(d[:20]); aptoff, n, start = struct.unpack_from('<III', d, 0x14); print('apt data at', hex(aptoff), 'count', n, 'start', hex(start))
for i in range(n):
    t, v = struct.unpack_from('<II', d, start + 8 * i)
    print(i, (d[v:d.index(b'\0', v)].decode('latin1') if t == 1 else f'type{t} {v}'), end=' | ')
print()
