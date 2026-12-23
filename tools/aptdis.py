"""Disassembles the scripts of an EA Apt movie. usage: aptdis.py <path without extension>   (reads .apt and .const)"""
import struct, sys
A = open(sys.argv[1] + '.apt', 'rb').read(); C = open(sys.argv[1] + '.const', 'rb').read()
main, n, st = struct.unpack_from('<III', C, 0x14)
u32 = lambda o: struct.unpack_from('<I', A, o)[0]
def cs(d, o): return d[o:d.index(b'\0', o)].decode('latin1')
K = []
for i in range(n):
    t, v = struct.unpack_from('<II', C, st + 8 * i); K.append(repr(cs(C, v)) if t == 1 else f'<{t}:{v}>')
N = {0:'end',4:'nextframe',5:'prevframe',6:'play',7:'stop',0xA:'add',0xB:'sub',0xC:'mul',0xD:'div',0xE:'eq',0xF:'lt',0x10:'and',0x11:'or',0x12:'not',0x13:'streq',0x17:'pop',0x18:'toint',0x1C:'getvar',0x1D:'setvar',0x21:'concat',0x22:'getprop',0x23:'setprop',0x26:'trace',0x34:'gettime',0x3A:'delete',0x3C:'deflocal',0x3D:'callfunc',0x3E:'return',0x3F:'mod',0x40:'newobj',0x41:'var',0x42:'initarray',0x43:'initobj',0x44:'typeof',0x47:'add2',0x48:'lt2',0x49:'eq2',0x4A:'tonum',0x4B:'tostr',0x4C:'dup',0x4D:'swap',0x4E:'getmember',0x4F:'setmember',0x50:'inc',0x51:'dec',0x52:'callmethod',0x53:'newmethod',0x56:'this',0x58:'global',0x59:'zero',0x5A:'true',0x5B:'false',0x5C:'null',0x5D:'undef',0x67:'gt',0x70:'x70',0x71:'x71',0x72:'x72',0x73:'x73',0x74:'x74',0x75:'x75',0x76:'x76',0x77:'tracestart'}
def dis(o, end=None, ind='  '):
    pool = []; al = lambda p: (p + 3) & ~3; maxj = 0; ends = []
    P = lambda i: pool[i] if i < len(pool) else f'pool{i}'
    while True:
        while ends and o >= ends[-1]: ends.pop(); ind = ind[:-2]; print(f'{ind}}}')
        if end is not None and o >= end: return
        a = o; op = A[o]; o += 1; t = N.get(op, f'op{op:02X}')
        if op == 0 and not ends and a >= maxj: print(f'{ind}{a:05X} end'); return
        if op in (0x81, 0x87): o = al(o); t = {0x81:'gotoframe',0x87:'setreg'}[op] + f' {u32(o)}'; o += 4
        elif op == 0x83: o = al(o); t = f'geturl {cs(A,u32(o))!r} {cs(A,u32(o+4))!r}'; o += 8
        elif op in (0x88, 0x96):
            o = al(o); c, p = u32(o), u32(o + 4); o += 8; v = [K[u32(p + 4 * i)] if u32(p + 4 * i) < n else '?' for i in range(c)]
            if op == 0x88: pool = v; t = f'pool[{c}]'
            else: t = 'push ' + ', '.join(P(int(x[3:-1])) if x.startswith('<8:') else f'reg{x[3:-1]}' if x.startswith('<4:') else x for x in v)
        elif op in (0x8B, 0x8C, 0xA1, 0xA4, 0xA5, 0xA6, 0xA7): o = al(o); t = {0x8B:'settarget',0x8C:'gotolabel',0xA1:'pushstr',0xA4:'getstrvar',0xA5:'getstrmember',0xA6:'setstrvar',0xA7:'setstrmember'}[op] + ' ' + repr(cs(A, u32(o))); o += 4
        elif op in (0x99, 0x9D, 0xB8): o = al(o); j = struct.unpack_from('<i', A, o)[0]; o += 4; t = {0x99:'jmp',0x9D:'jtrue',0xB8:'jfalse'}[op] + f' {o + j:05X}'; maxj = max(maxj, o + j)
        elif op == 0x9A or op == 0x9F: t = ('geturl2 ' if op == 0x9A else 'gotoframe2 ') + str(A[o]); o += 1
        elif op in (0x9B, 0x8E):
            o = al(o); nm = cs(A, u32(o)); np = u32(o + 4)
            if op == 0x9B: pp, sz = u32(o + 8), u32(o + 12); o += 24
            else: pp, sz = u32(o + 12), u32(o + 16); o += 28
            ps = [cs(A, u32(pp + (4 * i if op == 0x9B else 8 * i + 4))) for i in range(np)] if np < 20 else ['?']
            print(f'{ind}{a:05X} function {nm}({", ".join(ps)}) {{'); ind += '  '; ends.append(o + sz); continue
        elif op in (0xA2, 0xAE, 0xAF, 0xB0, 0xB1, 0xB2, 0xB3): t = {0xA2:'push',0xAE:'pushvar',0xAF:'getmember',0xB0:'callfuncpop',0xB1:'callfunc',0xB2:'callmethodpop',0xB3:'callmethod'}[op] + ' ' + P(A[o]); o += 1
        elif op == 0xA3: t = 'push ' + P(struct.unpack_from('<H', A, o)[0]); o += 2
        elif op == 0xB4: t = f"pushf {struct.unpack_from('<f', A, o)[0]}"; o += 4
        elif op == 0xB5: t = f'pushb {A[o]}'; o += 1
        elif op == 0xB6: t = f"pushs {struct.unpack_from('<h', A, o)[0]}"; o += 2
        elif op == 0xB7: t = f'pushl {u32(o)}'; o += 4
        elif op == 0xB9: t = f'pushreg {A[o]}'; o += 1
        elif op == 0x94: o = al(o) + 4
        print(f'{ind}{a:05X} {t}')
        if o >= len(A): return
def frames(name, cnt, fp):
    for f in range(cnt):
        ni, ip = u32(fp + 8 * f), u32(fp + 8 * f + 4)
        for i in range(ni):
            it = u32(ip + 4 * i); ty = u32(it)
            if ty == 1: print(f'== {name} frame {f} action'); dis(u32(it + 4))
            elif ty == 2: print(f'== {name} frame {f} label {cs(A, u32(it + 4))!r}')
            elif ty == 8: print(f'== {name} frame {f} init of {u32(it+4)}'); dis(u32(it + 8))
            elif ty == 3:
                w = struct.unpack_from('<IiI6f', A, it + 4); nm = u32(it + 0x34); ca = u32(it + 0x3C)
                print(f'== {name} frame {f} place at {it:05X} flags {w[0]:X} depth {w[1]} char {w[2]} at {w[7]:.1f},{w[8]:.1f} name {cs(A,nm) if 0<nm<len(A) else ""!r} clipactions {ca:X}')
                if 0 < ca < len(A):
                    cn, cp = u32(ca), u32(ca + 4)
                    for q in range(cn if cn < 20 else 0): print(f'   on {u32(cp+12*q):08X} key {u32(cp+12*q+4):X}'); dis(u32(cp + 12 * q + 8), None, '    ')
print('main', [hex(u32(main + 4 * i)) for i in range(16)])
frames('movie', u32(main + 8), u32(main + 12))
cc, cp = u32(main + 0x14 + (0 if u32(main + 0x14) < 2000 else 4)), u32(main + 0x18 + (0 if u32(main + 0x14) < 2000 else 4))
for i in range(cc):
    c = u32(cp + 4 * i)
    if c and u32(c) == 5: frames(f'sprite{i}', u32(c + 8), u32(c + 12))
