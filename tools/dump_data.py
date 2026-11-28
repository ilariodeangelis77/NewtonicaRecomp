"""Dump every named static/global data object of newtonica with size and contents (words with
float annotations). Usage: python -I tools/dump_data.py <binary> <out.txt>"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import macho

data = open(sys.argv[1], "rb").read()
s = macho.Slice(data, 0, len(data), "thin")
syms = {}
for name, t, v in s.all_symbols():
    if name and v and t in (0x26, 0x0e, 0x0f, 0x1e) and not name.startswith(("-[", "+[", "_OBJC", "__OBJC")):
        a = sect = None
        for k, (sa, sz, fo) in s.sects.items():
            if sa <= v < sa + sz and k[1] in ("__data", "__const", "__cstring", "__bss", "__common"):
                sect = k[1]
        if sect:
            syms[v] = (name.lstrip("_"), sect)
addrs = sorted(syms)
ends = {}
for k, (sa, sz, fo) in s.sects.items():
    for v in addrs:
        if sa <= v < sa + sz:
            ends.setdefault(v, sa + sz)
with open(sys.argv[2], "w") as f:
    for i, v in enumerate(addrs):
        end = min(ends[v], addrs[i + 1] if i + 1 < len(addrs) else ends[v])
        name, sect = syms[v]
        f.write("== %s @0x%x size %d (%s)\n" % (name, v, end - v, sect))
        if sect in ("__bss", "__common") or sect == "__cstring":
            continue
        o = s.v2o(v)
        for j in range(0, end - v - (end - v) % 4, 4):
            w = struct.unpack_from("<I", s.d, o + j)[0]
            fl = struct.unpack("<f", struct.pack("<I", w))[0]
            f.write("  +%-4x %08x  %-14.7g %d\n" % (j, w, fl, struct.unpack("<i", struct.pack("<I", w))[0]))
print(len(addrs), "objects")
