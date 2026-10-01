"""Draws the background of RYTE's macOS disk image (drag RYTE onto Applications).

    python scripts/generate_dmg_background.py

Writes resources/installer/dmg-background.png (660x420) and @2x. The icon
positions must match create-dmg in .github/workflows/macbuild.yml:
RYTE.app at (165, 205), Applications at (495, 205).
"""
import os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "resources", "installer")
FONT = os.path.join(ROOT, "resources", "fonts", "pretendard.ttf")

W, H = 660, 420
BACKGROUND = (10, 10, 10)
TEXT = (228, 228, 228)
LINE = (58, 58, 58)


def draw(scale):
	im = Image.new("RGB", (W * scale, H * scale), BACKGROUND)
	d = ImageDraw.Draw(im)
	s = lambda v: int(round(v * scale))

	# Soft glow behind the two icons.
	glow = Image.new("L", im.size, 0)
	g = ImageDraw.Draw(glow)
	for cx in (165, 495):
		r = 72
		g.ellipse((s(cx - r), s(205 - r), s(cx + r), s(205 + r)), fill=16)
	glow = glow.filter(ImageFilter.GaussianBlur(s(34)))
	im.paste((255, 255, 255), mask=glow)

	title = ImageFont.truetype(FONT, s(30))
	text = "RYTE"
	spacing = s(8)
	widths = [d.textlength(ch, font=title) for ch in text]
	x = (W * scale - (sum(widths) + spacing * (len(text) - 1))) / 2
	for ch, w in zip(text, widths):
		d.text((x, s(38)), ch, font=title, fill=TEXT)
		x += w + spacing

	# Dashed arrow from the app to Applications.
	y = s(205)
	x0, x1 = s(250), s(410)
	dash, gap = s(8), s(7)
	x = x0
	while x < x1 - s(12):
		d.line((x, y, min(x + dash, x1 - s(12)), y), fill=LINE, width=max(1, s(2)))
		x += dash + gap
	d.polygon([(x1, y), (x1 - s(14), y - s(8)), (x1 - s(14), y + s(8))], fill=LINE)

	return im


def main():
	os.makedirs(OUT, exist_ok=True)
	draw(1).save(os.path.join(OUT, "dmg-background.png"))
	draw(2).save(os.path.join(OUT, "dmg-background@2x.png"))
	print("written to", OUT)


if __name__ == "__main__":
	main()
