import glob, sys
from PIL import Image, ImageDraw, ImageFont
src, dst = sys.argv[1], sys.argv[2]
files = sorted(glob.glob(src + "/*.ppm"))
names = [f.split("/")[-1][3:-4] for f in files]
cell, cols = 268, 5
rows = (len(files) + cols - 1) // cols
out = Image.new("RGB", (cell * cols, (cell + 30) * rows), (38, 40, 46))
draw = ImageDraw.Draw(out)
font = ImageFont.truetype("/usr/share/fonts/liberation/LiberationSans-Regular.ttf", 17)
for i, f in enumerate(files):
    im = Image.open(f).convert("RGB")
    mask = Image.new("L", (960, 960), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, 959, 959), fill=255)
    mask = mask.resize((240, 240), Image.LANCZOS)
    x, y = (i % cols) * cell, (i // cols) * (cell + 30)
    draw.ellipse((x + 8, y + 8, x + 260, y + 260), fill=(12, 12, 14))
    out.paste(im, (x + 14, y + 14), mask)
    w = draw.textlength(names[i], font=font)
    draw.text((x + (cell - w) / 2, y + 270), names[i], fill=(230, 230, 235), font=font)
out.save(dst)
