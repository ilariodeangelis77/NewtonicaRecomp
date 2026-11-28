"""Make Ghidra's Newtonica pseudo-C readable.

Usage: python -I tools/clean_decomp.py <newtonica binary> <decomp_dir> <out_dir>

* literal-pool words (DAT_xxxx in __text) are replaced by what they mean:
    *DAT -> selector     @sel(name:)        (value points into __objc_selrefs)
    *DAT -> ivar offset  IV(Class.ivar=0x40) (value is an _OBJC_IVAR_$ symbol)
    *DAT -> class        CLS(Name)           (value points into __objc_classrefs)
    DAT  -> CFString     @"text"
    DAT  -> data symbol  &meteoParams+0x10
    DAT  -> number       0x3f000000 /*0.5f*/  (float/int annotation)
  DAT_xxxx in __DATA becomes the global's symbol name.
* CONCAT44(hi,lo) of two literal words -> double literal.
* libgcc VFP helper calls become operators:  ___mulsf3vfp(a,b) -> (a * b),
  ___ltdf2vfp(a,b) -> (a < b), ___extendsfdf2vfp(x) -> (double)(x) ...
  Float vs double stays visible: sf ops print float literals with 'f', df ops print doubles.
* (float)((int)x + -0x80000000) -> (-x)
* param_1 -> self, param_2 -> _cmd
Also writes <out_dir>/ivars.txt (Class.ivar offsets) and <out_dir>/symbols.txt (data symbols).
"""
import os, re, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import macho  # noqa: E402

OPS = {"add": "+", "sub": "-", "mul": "*", "div": "/"}
CMP = {"eq": "==", "ne": "!=", "lt": "<", "le": "<=", "gt": ">", "ge": ">=", "unord": "UNORDERED"}


def fmt_float(v):
    f = struct.unpack("<f", struct.pack("<I", v))[0]
    r = repr(f)
    for prec in range(1, 10):
        c = "%.*g" % (prec, f)
        if struct.unpack("<f", struct.pack("<f", float(c)))[0] == f:
            r = c
            break
    if "e" not in r and "." not in r:
        r += ".0"
    return r + "f"


def plausible_float(v):
    e = (v >> 23) & 0xFF
    return v == 0 or v == 0x80000000 or (0x60 <= e <= 0x9E and (v & 0xFFF) == 0) or (0x70 <= e <= 0x90)


def main(binpath, src, out):
    data = open(binpath, "rb").read()
    s = macho.Slice(data, 0, len(data), "thin")
    sect = s.sects

    def in_sect(v, name):
        a, size, fo = sect[name]
        return a <= v < a + size

    selrefs = {}
    a, size, fo = sect[("__DATA", "__objc_selrefs")]
    for off in range(0, size, 4):
        selrefs[a + off] = s.strva(struct.unpack_from("<I", s.d, fo + off)[0])
    syms = {}       # addr -> name (defined, non-stab)
    ivars = {}      # addr -> (name, offset)
    for name, t, v in s.all_symbols():
        if not name or v == 0:
            continue
        if t & 0xE0 and t not in (0x26, 0x20):
            continue
        if name.startswith("_OBJC_IVAR_$_"):
            ivars[v] = (name[len("_OBJC_IVAR_$_"):], s.u32(v))
        else:
            syms.setdefault(v, name.lstrip("_") if not name.startswith("_OBJC") else name)
    classrefs = {}
    a, size, fo = sect[("__DATA", "__objc_classrefs")]
    for off in range(0, size, 4):
        p = struct.unpack_from("<I", s.d, fo + off)[0]
        nm = syms.get(p)
        if nm is None:
            # external class: bound through the reloc table; use the symbol at the classref if any
            nm = "ext_%x" % p
        classrefs[a + off] = nm.replace("OBJC_CLASS_$_", "").lstrip("_")
    # external classrefs: resolve via external relocations (indirect symbols)
    try:
        symoff, nsyms, stroff, strsize = s.symtab
        # LC_DYSYMTAB extrel parsing (minimal)
        off = 28
        ncmds = struct.unpack_from("<I", s.d, 16)[0]
        allsyms = s.all_symbols()
        for _ in range(ncmds):
            cmd, sz = struct.unpack_from("<2I", s.d, off)
            if cmd == 0xB:
                f = struct.unpack_from("<18I", s.d, off + 8)
                extreloff, nextrel = f[14], f[15]
                for i in range(nextrel):
                    raddr, info = struct.unpack_from("<2I", s.d, extreloff + i * 8)
                    symnum = info & 0xFFFFFF
                    nm = allsyms[symnum][0]
                    va = raddr
                    for base in (0, 0x1000, 0x18000):
                        if any(in_sect(va + base, k) for k in [("__DATA", "__objc_classrefs")]):
                            classrefs[va + base] = nm.replace("_OBJC_CLASS_$_", "")
            off += sz
    except Exception as e:  # noqa
        print("extrel parse failed:", e)
    cfstr = {}
    a, size, fo = sect[("__DATA", "__cfstring")]
    for off in range(0, size, 16):
        isa, flags, ptr, length = struct.unpack_from("<4I", s.d, fo + off)
        o = s.v2o(ptr)
        cfstr[a + off] = s.d[o:o + length].decode("latin1").replace("\n", "\\n").replace('"', '\\"')
    text = sect[("__TEXT", "__text")]
    tlo, thi = text[0], text[0] + text[1] + 0x2000

    def data_name(v):
        if v in syms:
            return syms[v]
        best = None
        for addr, nm in syms.items():
            if addr <= v < addr + 0x400 and (best is None or addr > best[0]):
                best = (addr, nm)
        if best and not best[1].startswith(("-[", "+[")):
            return "%s+0x%x" % (best[1], v - best[0])
        return None

    def lit(addr, deref):
        v = s.u32(addr)
        if v is None:
            return None
        if deref:
            if v in selrefs:
                return "@sel(%s)" % selrefs[v]
            if v in ivars:
                return "IV(%s=0x%x)" % ivars[v]
            if v in classrefs:
                return "CLS(%s)" % classrefs[v]
            w = s.u32(v) if v >= 0x18000 else None
            if w is not None and w in syms and w >= 0x18000:
                return "&" + syms[w]   # literal -> address of a pointer slot -> global's address
            nm = data_name(v)
            if nm:
                return "*&%s" % nm
            return None
        if v in cfstr:
            return '@"%s"' % cfstr[v]
        if v in selrefs:
            return "&@sel(%s)" % selrefs[v]
        if v in ivars:
            return "&IV(%s=0x%x)" % ivars[v]
        if v in classrefs:
            return "&CLS(%s)" % classrefs[v]
        nm = data_name(v)
        if nm and v >= 0x18000:
            return "&" + nm
        ann = []
        if plausible_float(v):
            ann.append(fmt_float(v))
        if v < 0x10000 or v > 0xFFFF0000:
            ann.append(str(struct.unpack("<i", struct.pack("<I", v))[0]))
        return "0x%x /*%s*/" % (v, " ".join(ann)) if ann else "0x%x" % v

    dre = re.compile(r"(\*?)DAT_([0-9a-f]{8})")

    def sub_dat(m):
        addr = int(m.group(2), 16)
        if tlo <= addr < thi:
            r = lit(addr, bool(m.group(1)))
            if r is None and m.group(1):
                r2 = lit(addr, False)
                return "*(" + r2 + ")" if r2 else m.group(0)
            return r if r else m.group(0)
        nm = data_name(addr)
        return (m.group(1) + nm) if nm else m.group(0)

    concat = re.compile(r"\(double\)CONCAT44\(DAT_([0-9a-f]{8}),DAT_([0-9a-f]{8})\)|CONCAT44\(DAT_([0-9a-f]{8}),DAT_([0-9a-f]{8})\)")

    def sub_concat(m):
        hi = int(m.group(1) or m.group(3), 16)
        lo = int(m.group(2) or m.group(4), 16)
        h, l = s.u32(hi), s.u32(lo)
        if h is None or l is None:
            return m.group(0)
        d = struct.unpack("<d", struct.pack("<II", l, h))[0]
        return repr(d)

    def split_args(t, i):
        # t[i] == '(' ; returns (args, end_index_after_close)
        depth, j, start, args = 0, i, i + 1, []
        while j < len(t):
            c = t[j]
            if c in "([":
                depth += 1
            elif c in ")]":
                depth -= 1
                if depth == 0:
                    args.append(t[start:j].strip())
                    return args, j + 1
            elif c == "," and depth == 1:
                args.append(t[start:j].strip())
                start = j + 1
            j += 1
        return None, i

    hre = re.compile(r"_{2,3}(add|sub|mul|div|eq|ne|lt|le|gt|ge|unord|extend|trunc|fix|fixuns|float)(sf|df|sfdf|dfsf|sisf|sidf|si|unssfsi|unsdfsi)?(3|2)?vfp\(")
    helper = re.compile(r"_{2,3}(addsf3|subsf3|mulsf3|divsf3|adddf3|subdf3|muldf3|divdf3|eqsf2|nesf2|ltsf2|lesf2|gtsf2|gesf2|unordsf2|eqdf2|nedf2|ltdf2|ledf2|gtdf2|gedf2|unorddf2|extendsfdf2|truncdfsf2|fixsfsi|fixdfsi|fixunssfsi|fixunsdfsi|floatsisf|floatsidf)vfp\(")

    def par(a):
        a = a.strip()
        if re.fullmatch(r"[\w\.\[\]\->]+|\(.*\)|0x[0-9a-f]+ /\*[^*]*\*/|-?[\d\.e\+\-]+f?", a):
            return a
        return "(" + a + ")"

    def to_float_lit(a, dbl):
        m = re.fullmatch(r"0x([0-9a-f]+) /\*([^*]*)\*/", a) or re.fullmatch(r"0x([0-9a-f]+)", a)
        if m and not dbl:
            v = int(m.group(1), 16)
            if v <= 0xFFFFFFFF:
                return fmt_float(v)
        return a

    def rewrite_helpers(t):
        for _ in range(100000):
            m = helper.search(t)
            if not m:
                return t
            name = m.group(1)
            args, end = split_args(t, m.end() - 1)
            if args is None:
                return t
            dbl = "df" in name and not name.startswith("extendsf") and not name.startswith("floatsisf")
            if name[:3] in ("add", "sub", "mul", "div") and len(args) == 2:
                a0, a1 = (par(to_float_lit(x, dbl)) for x in args)
                r = "(%s %s %s)" % (a0, OPS[name[:3]], a1)
            elif name.endswith("2") and name[:-3] in CMP and len(args) == 2:
                a0, a1 = (par(to_float_lit(x, dbl)) for x in args)
                op = CMP[name[:-3]]
                r = "isunordered(%s, %s)" % (a0, a1) if op == "UNORDERED" else "(%s %s %s)" % (a0, op, a1)
            elif name == "extendsfdf2":
                r = "(double)(%s)" % to_float_lit(args[0], False)
            elif name == "truncdfsf2":
                r = "(float)(%s)" % args[0]
            elif name.startswith("fixuns"):
                r = "(unsigned)(%s)" % args[0]
            elif name.startswith("fix"):
                r = "(int)(%s)" % args[0]
            elif name == "floatsisf":
                r = "(float)(%s)" % args[0]
            elif name == "floatsidf":
                r = "(double)(%s)" % args[0]
            else:
                r = None
            if r is None:
                t = t[:m.start()] + "HELPER_" + t[m.start():]
                continue
            t = t[:m.start()] + r + t[end:]
        return t

    intops = re.compile(r"_{2,3}(modsi3|divsi3|udivsi3|umodsi3)\(")

    def rewrite_intops(t):
        for _ in range(100000):
            m = intops.search(t)
            if not m:
                return t
            args, end = split_args(t, m.end() - 1)
            if args is None or len(args) != 2:
                return t
            op = "%" if "mod" in m.group(1) else "/"
            if m.group(1).startswith("u"):
                r = "((unsigned)(%s) %s (unsigned)(%s))" % (args[0], op, args[1])
            else:
                r = "(%s %s %s)" % (par(args[0]), op, par(args[1]))
            t = t[:m.start()] + r + t[end:]
        return t

    neg = re.compile(r"\(float\)\(\(int\)([A-Za-z_][\w\[\]\.]*) \+ -0x80000000\)|\(float\)\(\(uint\)([A-Za-z_][\w\[\]\.]*) \^ 0x80000000\)")
    os.makedirs(out, exist_ok=True)
    n = 0
    for dp, _, files in os.walk(src):
        for fn in files:
            if not fn.endswith(".c"):
                continue
            t = open(os.path.join(dp, fn), encoding="utf-8").read()
            t = concat.sub(sub_concat, t)
            t = dre.sub(sub_dat, t)
            t = rewrite_helpers(t)
            t = rewrite_intops(t)
            t = neg.sub(lambda m: "(-%s)" % (m.group(1) or m.group(2)), t)
            t = re.sub(r"\bparam_1\b", "self", t)
            t = re.sub(r"\bparam_2\b", "_cmd", t)
            t = re.sub(r"\(SEL\)@sel", "@sel", t)
            t = t.replace("_objc_msgSend(", "msg(")
            rel = os.path.relpath(dp, src)
            od = os.path.join(out, rel)
            os.makedirs(od, exist_ok=True)
            open(os.path.join(od, fn), "w", encoding="utf-8").write(t)
            n += 1
    with open(os.path.join(out, "ivars.txt"), "w") as f:
        for addr, (nm, offv) in sorted(ivars.items(), key=lambda x: x[1]):
            f.write("%s\t0x%x\n" % (nm, offv))
    with open(os.path.join(out, "symbols.txt"), "w") as f:
        for addr, nm in sorted(syms.items()):
            f.write("0x%x\t%s\n" % (addr, nm))
    print("cleaned", n, "files; selrefs", len(selrefs), "ivars", len(ivars), "classrefs", len(classrefs), "cfstrings", len(cfstr))


if __name__ == "__main__":
    main(*sys.argv[1:4])
