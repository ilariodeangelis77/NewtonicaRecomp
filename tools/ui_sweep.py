"""Launcher screenshot + text-overflow sweep (LAUNCHER_PLAN.md N3/N9).

For every launcher screen and both themes (real = from the imported game files, fallback = procedural),
starts a portable copy of NewtonicaLauncher.exe with NUI_SCREEN / NUI_SHOT / NUI_OVERFLOW_LOG=1, saves a
960x640 canvas screenshot and collects the 'NUI-OVERFLOW' log lines. Writes one contact sheet per theme.
The copy lives in the output folder: the repository's build folder and your real %APPDATA% are never
written to (shortcuts are sandboxed with NEWTONICA_SHORTCUT_DIR).

Usage: python -I tools/ui_sweep.py --out <folder> [--screens home,display,...] [--themes real,fallback]
       [--data <data dir template>]   (default: port/build/data, which must hold the imported game files)
Needs: port/build (NewtonicaLauncher.exe, newtonica.exe, fonts/), PIL for the contact sheets (optional).
"""
import concurrent.futures as cf
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "port", "build")
SCREENS = ["wizard.welcome", "wizard.locate", "wizard.locate.empty", "wizard.browser", "wizard.checking",
           "wizard.result", "wizard.unknown", "wizard.importing", "wizard.setup", "wizard.done",
           "home", "display", "audio", "controls", "controls.buttons", "controls.keyboard", "controls.test",
           "controls.capture", "game", "game.dev", "shortcuts", "data", "data.saves", "data.restore", "about",
           "crash", "keep", "cfgerror", "remove", "clear", "notice", "import.save", "gallery"]
# extra variants: (name, screen, env)
VARIANTS = [("display.bottom", "display", {"NUI_FOCUS": "d.orient"}),
            ("game.bottom", "game", {"NUI_FOCUS": "g.dev"}),
            ("controls.bottom", "controls", {"NUI_FOCUS": "c.wheel"}),
            ("home.chick", "home", {"NUI_CHICK": "1", "NUI_SHOT_MS": "4000"}),
            ("home.bigtext", "home", {"NUI_TEXT_SCALE": "2"}),
            ("display.bigtext", "display", {"NUI_TEXT_SCALE": "2"}),
            ("data.bigtext", "data", {"NUI_TEXT_SCALE": "2"}),
            ("home.ps", "home", {"NUI_KEYS": "100:device:ps"}),
            ("home.nintendo", "home", {"NUI_KEYS": "100:device:nintendo"})]


def find_dll(name):
    gcc = shutil.which("gcc")
    for d in [BUILD, os.path.join(os.environ.get("MINGW_PREFIX", "/nonexistent"), "bin"),
              os.path.dirname(gcc) if gcc else "/nonexistent", r"C:\msys64\mingw64\bin"]:
        p = os.path.join(d, name)
        if os.path.isfile(p):
            return p
    return None


def prepare(app, data_template):
    if os.path.isdir(app):
        shutil.rmtree(app)
    os.makedirs(app)
    for f in ("NewtonicaLauncher.exe", "newtonica.exe"):
        if os.path.isfile(os.path.join(BUILD, f)):
            shutil.copy2(os.path.join(BUILD, f), app)
    for dll in ("SDL3.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll"):
        p = find_dll(dll)
        if p:
            shutil.copy2(p, app)
    shutil.copytree(os.path.join(BUILD, "fonts"), os.path.join(app, "fonts"))
    if data_template and os.path.isdir(data_template):
        shutil.copytree(data_template, os.path.join(app, "data"), ignore=shutil.ignore_patterns("logs", "backups", "reference"))
    open(os.path.join(app, "portable.txt"), "w").close()


def run_one(app, out, theme, name, screen, extra):
    png = os.path.join(out, "%s_%s.png" % (theme, name))
    env = dict(os.environ, NUI_SCREEN=screen, NUI_SHOT=png, NUI_OVERFLOW_LOG="1",
               NEWTONICA_SHORTCUT_DIR=os.path.join(out, "shortcut_sandbox"))
    env.pop("NUI_FORCE_FALLBACK", None)
    if theme == "fallback":
        env["NUI_FORCE_FALLBACK"] = "1"
    env.update(extra)
    try:
        p = subprocess.run([os.path.join(app, "NewtonicaLauncher.exe"), "--portable"], cwd=app, env=env,
                           capture_output=True, text=True, timeout=60, encoding="utf-8", errors="replace")
        log = p.stdout + p.stderr
        rc = p.returncode
    except subprocess.TimeoutExpired:
        log, rc = "TIMEOUT", -1
    over = ["%s/%s: %s" % (theme, name, l.split("NUI-OVERFLOW", 1)[1].strip()) for l in log.splitlines() if "NUI-OVERFLOW" in l]
    if rc != 0 or not os.path.isfile(png):
        over.append("%s/%s: NO SCREENSHOT (rc=%s) %s" % (theme, name, rc, log.strip().splitlines()[-1:] if log else ""))
    return png, over


def contact(files, out, cols=4, scale=3):
    try:
        from PIL import Image, ImageDraw
    except ImportError as e:
        print("(PIL not available: no contact sheet: %s)" % e)
        return
    tiles = [(f, Image.open(f).convert("RGB")) for f in files if os.path.isfile(f)]
    if not tiles:
        return
    tw, th = 960 // scale, 640 // scale + 14
    rows = (len(tiles) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * tw, rows * th), (30, 30, 30))
    d = ImageDraw.Draw(sheet)
    for k, (f, im) in enumerate(tiles):
        x, y = (k % cols) * tw, (k // cols) * th
        sheet.paste(im.resize((tw, th - 14), Image.LANCZOS), (x, y + 14))
        d.text((x + 3, y + 1), os.path.basename(f)[:-4], fill=(220, 220, 220))
    sheet.save(out)


def main():
    out, screens, themes, data = None, None, ["real", "fallback"], os.path.join(BUILD, "data")
    a = sys.argv[1:]
    while a:
        k = a.pop(0)
        if k == "--out":
            out = a.pop(0)
        elif k == "--screens":
            screens = a.pop(0).split(",")
        elif k == "--themes":
            themes = a.pop(0).split(",")
        elif k == "--data":
            data = a.pop(0)
    if not out:
        print("--out <folder> is required (use a temp/scratch folder, not the repository)")
        return 2
    os.makedirs(out, exist_ok=True)
    jobs = [(n, n, {}) for n in SCREENS] + VARIANTS
    if screens:
        jobs = [j for j in jobs if j[0] in screens]
    total = []
    for theme in themes:
        app = os.path.join(out, "app_" + theme)
        prepare(app, data)
        with cf.ThreadPoolExecutor(max_workers=4) as ex:
            res = list(ex.map(lambda j: run_one(app, out, theme, j[0], j[1], j[2]), jobs))
        pngs = [r[0] for r in res]
        over = sorted(set(o for r in res for o in r[1]))
        contact(pngs, os.path.join(out, "sheet_%s.png" % theme))
        print("sheet:", os.path.join(out, "sheet_%s.png" % theme), os.path.isfile(os.path.join(out, "sheet_%s.png" % theme)))
        print("== %s: %d screens, %d problem(s)" % (theme, len(pngs), len(over)))
        for o in over:
            print("   " + o)
        total += over
    print("TOTAL PROBLEMS:", len(total))
    return 1 if total else 0


if __name__ == "__main__":
    sys.exit(main())
