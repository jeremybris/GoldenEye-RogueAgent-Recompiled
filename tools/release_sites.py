"""Finds what must change in the European release's default.xbe to lay it out as the USA one, which the port's hooks are
written for. The two are the same program but for one function, shorter in the European one, so what follows it stands
lower. Writes the places that hold an address, and no byte of either program, for src/common/europe.cpp.

Usage: release_sites.py <USA default.xbe> <European default.xbe> <out.inc>   (needs capstone)
"""
import base64
import hashlib
import struct
import sys

from capstone import CS_ARCH_X86, CS_MODE_32, Cs

HEADERS = 0x1000
TEXT = 0x11000
CHANGED, CHANGED_END = 0xACFE0, 0xAD1F8  # the function, in the European release
TAIL = 0xAD200                           # what follows it there
TEXT_END = 0x38461C                      # there
IMAGE_END = 0x917000
CODE_SHIFT, DATA_SHIFT = 0x50, 0x60


def moved(address):
    if address < TAIL:
        return address
    return address + (CODE_SHIFT if address < TEXT_END else DATA_SHIFT)


def sections(d):
    count, table = struct.unpack_from("<II", d, 0x11C)
    for i in range(count):
        _, va, _, raw, size = struct.unpack_from("<5I", d, table - 0x10000 + 56 * i)
        yield va, raw, size


def main(us_path, eu_path, out_path):
    us, eu = open(us_path, "rb").read(), open(eu_path, "rb").read()
    d = bytearray(eu)
    tail, end = TAIL - TEXT + HEADERS, TEXT_END - TEXT + HEADERS
    d[tail + CODE_SHIFT:end + CODE_SHIFT] = eu[tail:end]
    d[tail:tail + CODE_SHIFT] = b"\xCC" * CODE_SHIFT
    u32 = lambda b, at: struct.unpack_from("<I", b, at)[0]

    sites = {}  # file offset, in the USA layout: is it relative to itself?
    odd = []

    def absolute(at):
        return TEXT <= u32(d, at) < IMAGE_END and moved(u32(d, at))

    # the changed function has no counterpart: its own instructions say
    lo, hi = CHANGED - TEXT + HEADERS, CHANGED_END - TEXT + HEADERS
    for i in Cs(CS_ARCH_X86, CS_MODE_32).disasm(eu[lo:hi], CHANGED):
        at = i.address - TEXT + HEADERS + i.size - 4
        if i.bytes[0] in (0xE8, 0xE9):
            target = (i.address + i.size + u32(d, at)) & 0xFFFFFFFF
            if moved(target) != target:
                sites[at] = True
        elif i.size > 4 and absolute(at) and absolute(at) != u32(d, at):
            sites[at] = False

    # everywhere else the first byte that differs is the lowest of an address
    spans = [(0x104, 0x180 - 0x104 + 4, None)]
    count, table = struct.unpack_from("<II", us, 0x11C)
    spans.append((table - 0x10000, 56 * count, None))
    for (va, raw, size), (eu_va, _, _) in zip(sections(us), sections(eu)):
        spans.append((raw, size, (va, eu_va)))
    for start, size, vas in spans:
        at = start
        while at < start + size:
            if us[at] == d[at] or lo <= at < tail + CODE_SHIFT:
                at += 1
                continue
            if at + 4 <= start + size:
                if absolute(at) == u32(us, at):
                    sites[at] = False
                    at += 4
                    continue
                if vas:
                    here = vas[0] + at - start + 4
                    if vas[0] == TEXT:
                        there = here if at < tail else here - CODE_SHIFT
                    else:
                        there = vas[1] + at - start + 4
                    if moved((there + u32(d, at)) & 0xFFFFFFFF) == (here + u32(us, at)) & 0xFFFFFFFF:
                        sites[at] = True
                        at += 4
                        continue
            odd.append(at)
            at += 1

    packed = bytearray()
    last = 0
    for at in sorted(sites):
        n = (at - last) << 1 | sites[at]
        last = at
        while n >= 0x80:
            packed.append(n & 0x7F | 0x80)
            n >>= 7
        packed.append(n)
    text = base64.b64encode(packed).decode()
    with open(out_path, "w", newline="\n") as f:
        f.write("// written by tools/release_sites.py: where the European default.xbe holds an address\n")
        for i in range(0, len(text), 116):
            f.write(f'"{text[i:i + 116]}"\n')
    print(f"{len(sites)} places, {len(packed)} bytes; European SHA-1 {hashlib.sha1(eu).hexdigest()}")
    print("differ and hold no address:", " ".join(f"{at:X}" for at in odd))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    main(*sys.argv[1:])
