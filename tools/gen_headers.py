"""Generate C++ class headers for the Newtonica game classes from the binary's ObjC metadata.

Usage: python -I tools/gen_headers.py <newtonica binary> <out_dir>

Writes <out_dir>/Types.h (all struct types decoded from the type encodings, with the original
field names) and one <Class>.h per game class: same ivars (same order, same types) and one member
function per method. Selector -> C++ name: keywords joined by '_' (play:position:volume: ->
play_position_volume). ObjC id -> NSObject*. Class methods are static.
Skipped (replaced by the platform layer): EAGLView, newtonicaAppDelegate, Texture2D.
"""
import os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import macho  # noqa: E402

SKIP = {"EAGLView", "newtonicaAppDelegate", "Texture2D"}
PRIM = {"c": "char", "C": "uint8_t", "i": "int", "I": "unsigned", "s": "short", "S": "unsigned short",
        "l": "int", "L": "unsigned", "q": "long long", "Q": "unsigned long long", "f": "float",
        "d": "double", "B": "bool", "v": "void", "*": "char*", "#": "Class", ":": "SEL", "?": "void"}
# canonical (name-less) struct encodings -> type name
NAMED = {"fff": "Vec3", "ffff": "Color4f", "CCCC": "Color4ub"}
FIELDNAMES = {"Vec3": ["x", "y", "z"], "Color4f": ["r", "g", "b", "a"], "Color4ub": ["r", "g", "b", "a"]}
# ivar/field path -> preferred struct name for anonymous structs
PREFERRED = {
    "newtonica.mSaveData": "SaveData", "SaveData.core": "CoreSaveInfo", "SaveData.meteo": "MeteosSaveInfo",
    "MeteosSaveInfo.meteo": "MeteoSaveInfo", "CPanel.dead": "PanelDead",
}
structs = {}      # name -> list of (field, ctype, arraysuffix)
order = []


class P:
    def __init__(self, s):
        self.s, self.i = s, 0

    def peek(self):
        return self.s[self.i] if self.i < len(self.s) else ""

    def get(self):
        c = self.s[self.i]
        self.i += 1
        return c


def canon(enc):
    return re.sub(r'"[^"]*"', "", enc)


def parse(p, ctx):
    """returns (ctype, arraysuffix)"""
    while p.peek() in "rnNoORV":
        p.get()
    c = p.get()
    if c == "@":
        if p.peek() == '"':
            p.get()
            j = p.s.index('"', p.i)
            nm = p.s[p.i:j]
            p.i = j + 1
            if nm.startswith("<"):
                return "NSObject*", ""
            return nm + "*", ""
        return "NSObject*", ""
    if c == "^":
        t, a = parse(p, ctx)
        if a:
            return "%s(*)%s" % (t, a), ""
        return t + "*", ""
    if c == "[":
        n = ""
        while p.peek().isdigit():
            n += p.get()
        t, a = parse(p, ctx)
        assert p.get() == "]"
        return t, "[%s]%s" % (n, a)
    if c == "{":
        start = p.i - 1
        depth, j = 0, start
        while True:
            ch = p.s[j]
            if ch == '"':
                j = p.s.index('"', j + 1)
            elif ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    break
            j += 1
        enc = p.s[start:j + 1]
        key = canon(enc)
        head = key[1:key.index("=")] if "=" in key else key[1:-1]
        inner = key[key.index("=") + 1:-1] if "=" in key else ""
        if head and head != "?":
            tname = head
        elif inner in NAMED:
            tname = NAMED[inner]
        elif key in NAMED:
            tname = NAMED[key]
        else:
            tname = PREFERRED.get(ctx) or (ctx.replace(".", "_") if ctx else "Anon%d" % len(NAMED))
            NAMED[key] = tname
        p.i = j + 1
        if tname not in structs and tname not in FIELDNAMES and tname not in ("CGSize", "CGPoint", "CGRect") and "=" in enc:
            structs[tname] = None
            q = P(enc)
            q.get()
            while q.peek() not in "=}":
                q.get()
            q.get()
            fields, k = [], 0
            while q.peek() != "}":
                fname = None
                if q.peek() == '"':
                    q.get()
                    e = q.s.index('"', q.i)
                    fname = q.s[q.i:e]
                    q.i = e + 1
                fname = fname or "f%d" % k
                t, a = parse(q, "%s.%s" % (tname, fname))
                fields.append((fname, t, a))
                k += 1
            structs[tname] = fields
            order.append(tname)
        return tname, ""
    return PRIM[c], ""


def reparse_fields(enc, tname):
    p = P(enc)
    p.get()  # {
    while p.peek() not in "=}":
        p.get()
    p.get()  # =
    fields = []
    while p.peek() != "}":
        assert p.get() == '"'
        e = p.s.index('"', p.i)
        fname = p.s[p.i:e]
        p.i = e + 1
        t, a = parse(p, "%s.%s" % (tname, fname))
        fields.append((fname, t, a))
    structs[tname] = fields
    order.append(tname)


def method_decl(sel, types, static):
    p = P(types)
    ret, _ = parse(p, None)
    while p.peek().isdigit():
        p.get()
    args = []
    while p.i < len(p.s):
        t, a = parse(p, None)
        while p.peek().isdigit():
            p.get()
        args.append(t)
    args = args[2:]  # self, _cmd
    parts = sel.split(":")
    name = "_".join(x if x else "" for x in parts[:len(args)]) if args else sel
    name = re.sub(r"_+$", "", name) or parts[0]
    if args and not parts[0]:
        name = "fn"
    params = ", ".join("%s a%d" % (t, i + 1) for i, t in enumerate(args))
    return "%s%s %s(%s);  // %s%s" % ("static " if static else "", ret, name, params, "+" if static else "-", sel)


def main(binpath, out):
    data = open(binpath, "rb").read()
    s = macho.Slice(data, 0, len(data), "thin")
    classes = s.objc_classes()
    # pre-register the save structs with field names first, so method params resolve to them
    for c in classes:
        for n, t in c["ivars"]:
            parse(P(t), "%s.%s" % (c["name"], n))
    os.makedirs(out, exist_ok=True)
    names = [c["name"] for c in classes if c["name"] not in SKIP]
    with open(os.path.join(out, "Types.h"), "w") as f:
        f.write("// GENERATED by tools/gen_headers.py from the binary's ObjC type encodings. Do not edit.\n")
        f.write("#pragma once\n#include \"ios/ios.h\"\n\n")
        for n in names:
            f.write("class %s;\n" % n)
        f.write("\n")
        for tname in order:
            fields = structs[tname]
            f.write("struct %s {\n" % tname)
            for fn, t, a in fields:
                f.write("    %s %s%s;\n" % (t, fn, a))
            f.write("};\n")
    for c in classes:
        if c["name"] in SKIP:
            continue
        sup = c["super"] or "NSObject"
        if sup in ("NSObject", None):
            sup = "NSObject"
        lines = ["// GENERATED by tools/gen_headers.py then refined by hand where the types needed it.",
                 "// Original: @interface %s : %s, instance size %d" % (c["name"], sup, c["size"]),
                 "#pragma once", '#include "game/Types.h"']
        if sup != "NSObject":
            lines.append('#include "game/%s.h"' % sup)
        lines.append("")
        lines.append("class %s : public %s {" % (c["name"], sup))
        lines.append("public:")
        mnames = {m[0].split(":")[0] for m in c["imethods"]}
        for n, t in c["ivars"]:
            ty, arr = parse(P(t), "%s.%s" % (c["name"], n))
            cn = n + "_" if n in mnames else n  # ivar named like its property getter
            lines.append("    %s %s%s;  // %s%s" % (ty, cn, arr, t, "  (ivar '%s')" % n if cn != n else ""))
        lines.append("")
        seen = set()
        for n, t, imp in c["cmethods"]:
            if n == "initialize":
                continue
            lines.append("    " + method_decl(n, t, True).replace("//", "// imp 0x%x " % (imp & ~1), 1))
        for n, t, imp in c["imethods"]:
            if n in seen:
                continue
            seen.add(n)
            d = method_decl(n, t, False)
            if n == "dealloc":
                d = "void dealloc() override;  // -dealloc"
            lines.append("    " + d.replace("//", "// imp 0x%x " % (imp & ~1), 1))
        lines.append("};")
        open(os.path.join(out, c["name"] + ".h"), "w").write("\n".join(lines) + "\n")
    print("structs:", len(order), "classes:", len(names))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
