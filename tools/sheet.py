"""Contact sheet: python -I tools/sheet.py <out.png> <dir> [cols]  (all frame_*.png, half size)"""
import glob, sys
from PIL import Image
fs = sorted(glob.glob(sys.argv[2] + "/frame_*.png"))
cols = int(sys.argv[3]) if len(sys.argv) > 3 else 7
ims = [Image.open(f).convert("RGB") for f in fs]
w, h = ims[0].size
rows = (len(ims) + cols - 1) // cols
s = Image.new("RGB", (cols * w // 2, rows * h // 2))
for i, im in enumerate(ims):
    s.paste(im.resize((w // 2, h // 2)), ((i % cols) * w // 2, (i // cols) * h // 2))
s.save(sys.argv[1])
