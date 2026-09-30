"""Generates RYTE's UI icon set (single-color SVGs) and the application icon.

Run from the repository root:  python scripts/generate_icons.py
Requires Pillow for the .png/.ico/.icns application icons.
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ICONS = os.path.join(ROOT, "resources", "icons")
APP = os.path.join(ROOT, "resources", "app")

STROKE = 'fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"'

ICON_BODIES = {
	"files": f'<path {STROKE} d="M8 3h7l4 4v10a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path {STROKE} d="M15 3v4h4"/><path {STROKE} d="M6 7H5a2 2 0 0 0-2 2v10a2 2 0 0 0 2 2h8a2 2 0 0 0 2-2v-1"/>',
	"search": f'<circle {STROKE} cx="10.5" cy="10.5" r="6"/><path {STROKE} d="M15 15l5 5"/>',
	"git": f'<circle {STROKE} cx="6" cy="5.5" r="2.2"/><circle {STROKE} cx="6" cy="18.5" r="2.2"/><circle {STROKE} cx="18" cy="8" r="2.2"/><path {STROKE} d="M6 7.7v8.6"/><path {STROKE} d="M18 10.2c0 4-4 4.5-10.2 7"/>',
	"branch": f'<circle {STROKE} cx="7" cy="6" r="2"/><circle {STROKE} cx="7" cy="18" r="2"/><circle {STROKE} cx="17" cy="9" r="2"/><path {STROKE} d="M7 8v8M17 11c0 3-4 3-9.2 5.5"/>',
	"project": f'<path {STROKE} d="M12 3l8 4.5-8 4.5-8-4.5z"/><path {STROKE} d="M4 12l8 4.5 8-4.5"/><path {STROKE} d="M4 16.5L12 21l8-4.5"/>',
	"palette": f'<path {STROKE} d="M12 3a9 9 0 1 0 0 18c1.2 0 1.8-.8 1.8-1.7 0-.5-.2-.9-.5-1.2-.3-.3-.5-.7-.5-1.2 0-.9.8-1.7 1.7-1.7H16a5 5 0 0 0 5-5c0-4-4-7.2-9-7.2z"/><circle cx="7.5" cy="11" r="1.3" fill="currentColor"/><circle cx="10" cy="7.3" r="1.3" fill="currentColor"/><circle cx="14.5" cy="7.3" r="1.3" fill="currentColor"/><circle cx="17" cy="11" r="1.3" fill="currentColor"/>',
	"settings": f'<circle {STROKE} cx="12" cy="12" r="3"/><path {STROKE} d="M12 2.8v2.4M12 18.8v2.4M2.8 12h2.4M18.8 12h2.4M5.5 5.5l1.7 1.7M16.8 16.8l1.7 1.7M5.5 18.5l1.7-1.7M16.8 7.2l1.7-1.7"/><circle {STROKE} cx="12" cy="12" r="6.6"/>',
	"play": '<path fill="currentColor" d="M8 5.2v13.6a1 1 0 0 0 1.5.9l10.6-6.8a1 1 0 0 0 0-1.7L9.5 4.3A1 1 0 0 0 8 5.2z"/>',
	"build": f'<path {STROKE} d="M14.5 5.5l4 4-9.5 9.5a2.1 2.1 0 0 1-3-3z"/><path {STROKE} d="M13 4l2-1.5 6.5 6.5L20 11"/>',
	"terminal": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M7 9.5l3 2.5-3 2.5M12.5 15h4.5"/>',
	"close": f'<path {STROKE} d="M6.5 6.5l11 11M17.5 6.5l-11 11"/>',
	"plus": f'<path {STROKE} d="M12 5v14M5 12h14"/>',
	"minus": f'<path {STROKE} d="M5 12h14"/>',
	"folder": f'<path {STROKE} d="M3.5 7.5A2 2 0 0 1 5.5 5.5h4l2 2h7a2 2 0 0 1 2 2v7.5a2 2 0 0 1-2 2h-13a2 2 0 0 1-2-2z"/>',
	"folder-open": f'<path {STROKE} d="M3.5 17V7.5a2 2 0 0 1 2-2h4l2 2h6a2 2 0 0 1 2 2v1"/><path {STROKE} d="M3.5 17l2.4-5.3a2 2 0 0 1 1.8-1.2h12.6a1 1 0 0 1 .9 1.4l-2.4 5.3a2 2 0 0 1-1.8 1.3H5a1.5 1.5 0 0 1-1.5-1.5z"/>',
	"file": f'<path {STROKE} d="M7 3h7l5 5v11a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path {STROKE} d="M14 3v5h5"/>',
	"file-code": f'<path {STROKE} d="M7 3h7l5 5v11a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path {STROKE} d="M10 12l-2 2 2 2M14 12l2 2-2 2"/>',
	"font": f'<path {STROKE} d="M3 19L8.5 5l5.5 14M5.2 14h6.6"/><circle {STROKE} cx="18" cy="15.5" r="3"/><path {STROKE} d="M21 12.5V19"/>',
	"refresh": f'<path {STROKE} d="M19.5 12a7.5 7.5 0 1 1-2.2-5.3"/><path {STROKE} d="M19.5 4.5v4.5H15"/>',
	"check": f'<path {STROKE} d="M5 12.5l4.5 4.5L19 7.5"/>',
	"upload": f'<path {STROKE} d="M12 16V4M7 9l5-5 5 5M5 20h14"/>',
	"download": f'<path {STROKE} d="M12 4v12M7 11l5 5 5-5M5 20h14"/>',
	"chevron-right": f'<path {STROKE} d="M10 6l6 6-6 6"/>',
	"chevron-down": f'<path {STROKE} d="M6 10l6 6 6-6"/>',
	"trash": f'<path {STROKE} d="M4.5 7h15M10 4h4M6.5 7l1 12a2 2 0 0 0 2 1.8h5a2 2 0 0 0 2-1.8l1-12"/>',
	"sidebar": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M9 4.5v15"/>',
	"panel": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M3 14.5h18"/>',
	"image": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><circle {STROKE} cx="9" cy="10" r="1.6"/><path {STROKE} d="M4 18l5-5 3 3 3-3.5 5 5"/>',
	"undo": f'<path {STROKE} d="M9 14L4 9l5-5"/><path {STROKE} d="M4 9h10a6 6 0 0 1 0 12h-3"/>',
	"error": f'<circle {STROKE} cx="12" cy="12" r="8.5"/><path {STROKE} d="M9 9l6 6M15 9l-6 6"/>',
	"warning": f'<path {STROKE} d="M12 4l9 15.5H3z"/><path {STROKE} d="M12 10v4M12 17v.2"/>',
	"info": f'<circle {STROKE} cx="12" cy="12" r="8.5"/><path {STROKE} d="M12 11v5.5M12 7.8v.2"/>',
	"eye": f'<path {STROKE} d="M2.5 12S6 5.5 12 5.5 21.5 12 21.5 12 18 18.5 12 18.5 2.5 12 2.5 12z"/><circle {STROKE} cx="12" cy="12" r="3"/>',
	"layout": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M3 9.5h18M10 9.5v10"/>',
	"sidebar-left": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M9 4.5v15"/>',
	"sidebar-left-on": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path fill="currentColor" d="M6 5.4h3v13.2H6a2.1 2.1 0 0 1-2.1-2.1V7.5A2.1 2.1 0 0 1 6 5.4z"/>',
	"sidebar-right": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M15 4.5v15"/>',
	"sidebar-right-on": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path fill="currentColor" d="M15 5.4h3a2.1 2.1 0 0 1 2.1 2.1v9a2.1 2.1 0 0 1-2.1 2.1h-3z"/>',
	"panel-bottom": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M3 14h18"/>',
	"panel-bottom-on": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path fill="currentColor" d="M3.9 14h16.2v2.5a2.1 2.1 0 0 1-2.1 2.1H6a2.1 2.1 0 0 1-2.1-2.1z"/>',
	"split": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M12 4.5v15"/>',
	"list-tree": f'<path {STROKE} d="M5 6h14M9 12h10M9 18h10M5 6v12M5 12h2M5 18h2"/>',
	"logo": '<rect x="2" y="2" width="20" height="20" rx="6" fill="currentColor" opacity="0.18"/><path fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" d="M8.5 17.5V6.5h4.2a3.1 3.1 0 0 1 0 6.2H8.5M12.3 12.7l3.4 4.8"/>',
}


def write_svgs():
	os.makedirs(ICONS, exist_ok=True)
	for name, body in ICON_BODIES.items():
		with open(os.path.join(ICONS, name + ".svg"), "w", encoding="utf-8") as f:
			f.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">{body}</svg>\n')
	# Pre-colored variant used directly from the style sheet (tab close buttons).
	with open(os.path.join(ICONS, "close-muted.svg"), "w", encoding="utf-8") as f:
		f.write('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">'
				+ ICON_BODIES["close"].replace("currentColor", "#8e8ea0") + "</svg>\n")


def app_icon(size):
	from PIL import Image, ImageDraw, ImageFilter

	scale = 4
	s = size * scale
	img = Image.new("RGBA", (s, s), (0, 0, 0, 0))

	# Deep black rounded square with a violet glow gradient.
	grad = Image.new("RGBA", (s, s))
	gd = ImageDraw.Draw(grad)
	top, bottom = (22, 14, 48), (0, 0, 0)
	for y in range(s):
		t = y / (s - 1)
		c = tuple(int(top[i] * (1 - t) + bottom[i] * t) for i in range(3)) + (255,)
		gd.line([(0, y), (s, y)], fill=c)
	mask = Image.new("L", (s, s), 0)
	margin = int(s * 0.06)
	ImageDraw.Draw(mask).rounded_rectangle([margin, margin, s - margin, s - margin], radius=int(s * 0.23), fill=255)
	img.paste(grad, (0, 0), mask)

	# Accent glow + border.
	glow = Image.new("RGBA", (s, s), (0, 0, 0, 0))
	ImageDraw.Draw(glow).rounded_rectangle([margin, margin, s - margin, s - margin], radius=int(s * 0.23),
										   outline=(139, 123, 255, 200), width=max(2, s // 64))
	img = Image.alpha_composite(img, glow)

	# Stylized "R" mark.
	mark = Image.new("RGBA", (s, s), (0, 0, 0, 0))
	md = ImageDraw.Draw(mark)
	w = max(3, int(s * 0.085))
	x0, y0, y1 = s * 0.34, s * 0.26, s * 0.74
	ym = s * 0.53
	bx = s * 0.50
	r = (ym - y0) / 2
	cy = (y0 + ym) / 2
	col = (184, 172, 255, 255)
	md.line([(x0, y0), (x0, y1)], fill=col, width=w)
	md.line([(x0, y0), (bx, y0)], fill=col, width=w)
	md.line([(x0, ym), (bx, ym)], fill=col, width=w)
	# PIL strokes arcs inside the bbox, so grow it by half the width to center the stroke on r.
	md.arc([bx - r - w / 2, cy - r - w / 2, bx + r + w / 2, cy + r + w / 2], start=-90, end=90, fill=col, width=w)
	md.line([(bx + s * 0.02, ym), (s * 0.67, y1)], fill=col, width=w)
	for (px, py) in [(x0, y0), (x0, y1), (x0, ym), (s * 0.67, y1), (bx, y0), (bx, ym)]:
		md.ellipse([px - w / 2, py - w / 2, px + w / 2, py + w / 2], fill=col)
	shadow = mark.filter(ImageFilter.GaussianBlur(s * 0.03))
	img = Image.alpha_composite(img, shadow)
	img = Image.alpha_composite(img, mark)
	return img.resize((size, size), Image.LANCZOS)


def write_app_icons():
	os.makedirs(APP, exist_ok=True)
	big = app_icon(1024)
	big.save(os.path.join(APP, "ryte.png"))
	app_icon(256).save(os.path.join(ROOT, "resources", "icons", "app-256.png"))
	big.save(os.path.join(APP, "ryte.ico"), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
	big.save(os.path.join(APP, "ryte.icns"))


def write_qrc():
	files = sorted(os.listdir(ICONS))
	themes = sorted(f for f in os.listdir(os.path.join(ROOT, "resources", "themes")) if f.endswith(".json"))
	lines = ['<!DOCTYPE RCC><RCC version="1.0">', '<qresource prefix="/">']
	lines += [f'  <file alias="icons/{f}">icons/{f}</file>' for f in files]
	lines += [f'  <file alias="themes/{f}">themes/{f}</file>' for f in themes]
	lines += ['</qresource>', '</RCC>', '']
	with open(os.path.join(ROOT, "resources", "ryte.qrc"), "w", encoding="utf-8", newline="\n") as f:
		f.write("\n".join(lines))


if __name__ == "__main__":
	write_svgs()
	write_qrc()
	write_app_icons()
	print("icons generated")
