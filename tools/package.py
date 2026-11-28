"""Build a self-contained Windows zip of the native port.

    python -I tools/package.py [--no-build] [--no-launcher] [--mingw <prefix>] [--selftest]

Creates dist/NewtonicaPC-<version>-windows-x64.zip with newtonica.exe, NewtonicaLauncher.exe (when the
launcher sources exist; --no-launcher leaves it out), the runtime DLLs they import, the launcher's
fallback fonts (fonts/: Poiret One + Josefin Sans Light, SIL OFL, with their licence texts), a README
and licences. No game resources (PNG/CAF/IPA) are put in the zip: they are imported from the user's
own .ipa at first start.

No game data is compiled in: the original data tables are read at runtime from the user's own copy.

The release build uses -DNEWTONICA_TEST_HOOKS=OFF (no NEWTONICA_* test hooks compiled in).
--selftest unzips into a temp folder (portable mode, PATH = Windows only), imports the dump from the
IPA next to the repo, runs the game for a few seconds and checks the log for a clean start, then
starts the launcher (if packaged) for a few seconds: it must stay up and log no errors.
"""
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PORT = os.path.join(ROOT, "port")
BUILD = os.path.join(PORT, "build_release")
FONTS = os.path.join(PORT, "res", "fonts")
GAME_EXE, LAUNCHER_EXE = "newtonica.exe", "NewtonicaLauncher.exe"
FORBIDDEN = re.compile(r"\.(png|caf|ipa|plist|nib|jpg)$|itunesartwork|touchhle", re.I)


def arg(name):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv and sys.argv.index(name) + 1 < len(sys.argv) else None


def find_mingw():
    cand = arg("--mingw") or os.environ.get("MINGW_PREFIX")
    if cand:
        return os.path.normpath(cand)
    # the MinGW whose gcc / SDL3.dll is on PATH, then the default MSYS2 location
    found = shutil.which("SDL3.dll") or shutil.which("gcc")
    cands = [os.path.dirname(os.path.dirname(found))] if found else []
    cands.append(r"C:\msys64\mingw64")
    for p in cands:
        if os.path.exists(os.path.join(p, "bin", "SDL3.dll")):
            return p
    raise SystemExit("MinGW not found: pass --mingw <prefix> or set MINGW_PREFIX")


def version():
    m = re.search(r'kVersion = "([^"]+)"', open(os.path.join(PORT, "src", "core", "Version.h")).read())
    return m.group(1)


def pe_imports(path):
    b = open(path, "rb").read()
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    nsec, = struct.unpack_from("<H", b, pe + 6)
    optsz, = struct.unpack_from("<H", b, pe + 20)
    opt = pe + 24
    magic, = struct.unpack_from("<H", b, opt)
    dd = opt + (112 if magic == 0x20B else 96)
    imp_rva, = struct.unpack_from("<I", b, dd + 8)
    secs = [struct.unpack_from("<IIII", b, opt + optsz + i * 40 + 8) for i in range(nsec)]

    def off(rva):
        for vs, va, rs, rp in secs:
            if va <= rva < va + max(vs, rs):
                return rva - va + rp
        raise SystemExit("bad RVA")
    out, o = [], off(imp_rva) if imp_rva else None
    while o is not None:
        name_rva = struct.unpack_from("<I", b, o + 12)[0]
        if not name_rva:
            break
        n = off(name_rva)
        out.append(b[n:b.index(b"\0", n)].decode("ascii"))
        o += 20
    return out


def system_dll(name):
    sysdir = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")
    return name.lower().startswith(("api-ms-win-", "ext-ms-")) or os.path.exists(os.path.join(sysdir, name))


def launcher_wanted():
    return "--no-launcher" not in sys.argv and bool(glob.glob(os.path.join(PORT, "src", "launcher", "**", "*.cpp"),
                                                               recursive=True))


def readme(ver, with_launcher):
    """docs/README_DIST.txt: lines starting with "@L " are kept only with the launcher, "@N " only without."""
    out = []
    for line in open(os.path.join(ROOT, "docs", "README_DIST.txt"), encoding="utf-8").read().splitlines():
        if line == "@L" or line.startswith("@L "):
            if with_launcher:
                out.append(line[3:])
        elif line == "@N" or line.startswith("@N "):
            if not with_launcher:
                out.append(line[3:])
        else:
            out.append(line)
    return "\n".join(out).replace("{version}", ver) + "\n"


def main():
    mingw = find_mingw()
    env = dict(os.environ)
    env["PATH"] = os.path.join(mingw, "bin") + os.pathsep + env.get("PATH", "")
    if "--no-build" not in sys.argv:
        subprocess.run(["cmake", "-S", PORT, "-B", BUILD, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
                        "-DNEWTONICA_TEST_HOOKS=OFF"], check=True, env=env, stdout=subprocess.DEVNULL)
        targets = ["newtonica"] + (["NewtonicaLauncher"] if launcher_wanted() else [])
        r = subprocess.run(["cmake", "--build", BUILD, "--target"] + targets, env=env, capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stdout[-4000:], r.stderr[-2000:])
            raise SystemExit("release build failed (%s); --no-launcher packages the game alone" % ", ".join(targets))
    ver = version()
    name = "NewtonicaPC-%s-windows-x64" % ver
    stage = os.path.join(ROOT, "dist", name)
    shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(stage)
    exes = [GAME_EXE]
    if launcher_wanted() and os.path.exists(os.path.join(BUILD, LAUNCHER_EXE)):
        exes.append(LAUNCHER_EXE)
    elif launcher_wanted():
        raise SystemExit(LAUNCHER_EXE + " was not built (use --no-launcher to package the game alone)")
    for e in exes:
        shutil.copy2(os.path.join(BUILD, e), stage)
    with_launcher = LAUNCHER_EXE in exes
    # the launcher's fallback fonts (SIL OFL) with their licence texts
    fonts = os.path.join(stage, "fonts")
    os.makedirs(fonts)
    for f in sorted(os.listdir(FONTS)):
        if f.lower().endswith((".ttf", ".otf", ".txt")):
            shutil.copy2(os.path.join(FONTS, f), fonts)
    if not glob.glob(os.path.join(fonts, "*.ttf")) or not glob.glob(os.path.join(fonts, "*OFL*.txt")):
        raise SystemExit("fonts or their OFL texts missing in " + FONTS)
    # copy every non-system DLL the exes (transitively) import from MinGW's bin
    todo, seen = list(exes), set()
    while todo:
        f = todo.pop()
        for d in pe_imports(os.path.join(stage, f)):
            if d.lower() in seen or system_dll(d):
                continue
            seen.add(d.lower())
            src = os.path.join(mingw, "bin", d)
            if not os.path.exists(src):
                raise SystemExit("runtime DLL not found: " + d)
            shutil.copy2(src, stage)
            todo.append(d)
    lic = os.path.join(stage, "LICENSES")
    os.makedirs(lic)
    for p, n in [(os.path.join(mingw, "share", "licenses", "SDL3", "LICENSE.txt"), "SDL3.txt"),
                 (os.path.join(ROOT, "LICENSE"), "NewtonicaRecomp.txt"),
                 (os.path.join(ROOT, "THIRD_PARTY_LICENSES.md"), "THIRD_PARTY_LICENSES.md")]:
        if os.path.exists(p):
            shutil.copy2(p, os.path.join(lic, n))
    with open(os.path.join(stage, "README.txt"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write(readme(ver, with_launcher))
    for dp, _, files in os.walk(stage):
        for fn in files:
            if FORBIDDEN.search(fn):
                raise SystemExit("game data in the package: " + fn)
    z = os.path.join(ROOT, "dist", name + ".zip")
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as zf:
        for dp, _, files in os.walk(stage):
            for fn in files:
                full = os.path.join(dp, fn)
                zf.write(full, os.path.join(name, os.path.relpath(full, stage)))
    print("package:", z, "(%d KB)" % (os.path.getsize(z) // 1024), "with launcher" if with_launcher else "game only")
    if "--selftest" in sys.argv:
        selftest(z, name)


def _stop_from(folder):
    # stop only processes started from THIS temp folder (other instances are left alone)
    ps = ("Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith('%s', 'OrdinalIgnoreCase') } | "
          "Stop-Process -Force" % folder.replace("'", "''"))
    subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True)


def _read_logs(logs, prefix):
    text = ""
    for f in sorted(glob.glob(os.path.join(logs, prefix + "*.log"))):
        text += open(f, encoding="utf-8", errors="replace").read()
    return text


def selftest(z, name):
    tmp = tempfile.mkdtemp(prefix="ntselftest_")
    with zipfile.ZipFile(z) as zf:
        zf.extractall(tmp)
    d = os.path.join(tmp, name)
    open(os.path.join(d, "portable.txt"), "w").close()
    ipa = [os.path.join(ROOT, f) for f in os.listdir(ROOT) if f.lower().endswith(".ipa")]
    if not ipa:
        raise SystemExit("selftest needs the original .ipa in " + ROOT)
    env = {k: v for k, v in os.environ.items() if k.upper() not in ("PATH",)}
    env["PATH"] = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")
    logs = os.path.join(d, "data", "logs")
    results = {}

    # 1) the game: imports the dump and starts cleanly
    p = subprocess.Popen([os.path.join(d, GAME_EXE), "--import", ipa[0]], cwd=d, env=env)
    time.sleep(8)
    p.terminate()
    p.wait(10)
    gtext = _read_logs(logs, "game") or _read_logs(logs, "")
    results["game"] = "import:" in gtext and "render target" in gtext and "applicationDidBecomeActive" in gtext
    results["fonts"] = bool(glob.glob(os.path.join(d, "fonts", "*.ttf")))

    # 2) the launcher (when packaged): must come up, stay up and log no errors
    lexe = os.path.join(d, LAUNCHER_EXE)
    ltext = ""
    if os.path.exists(lexe):
        lp = subprocess.Popen([lexe, "--portable"], cwd=d, env=env,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(6)
        alive = lp.poll() is None
        if alive:
            lp.kill()
            try:
                lp.wait(10)
            except subprocess.TimeoutExpired:
                pass
        else:
            print("launcher exited early with code", lp.returncode)
        _stop_from(d)
        ltext = _read_logs(logs, "launcher")
        results["launcher"] = alive and "[ERROR]" not in ltext and "[CRITICAL]" not in ltext
    else:
        print("selftest: no launcher in the package (skipped)")
    _stop_from(d)
    ok = all(results.values())
    print("selftest:", "PASS" if ok else "FAIL", results)
    if not ok:
        print(gtext[-3000:])
        print(ltext[-3000:])
        raise SystemExit(1)
    shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
