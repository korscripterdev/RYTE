"""Generates RYTE's UI icon set (single-color SVGs) and the application icon.

Run from the repository root:  python scripts/generate_icons.py
Requires Pillow; the application icons are built from resources/brand/logo.png.
Only the macOS icon (ryte.icns, the Dock) has a background plate; every other icon is the bare logo.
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
	"bug": f'<path {STROKE} d="M8 8.5a4 4 0 0 1 8 0V14a4 4 0 0 1-8 0z"/><path {STROKE} d="M12 10v8M8 12H4.5M19.5 12H16M8.5 16.5l-3 2M15.5 16.5l3 2M8.5 8l-3-2M15.5 8l3-2M9.5 5l-1-2M14.5 5l1-2"/>',
	"continue": f'<path {STROKE} d="M6 5v14"/><path fill="currentColor" d="M10 5.9v12.2a.9.9 0 0 0 1.4.8l9-6.1a.9.9 0 0 0 0-1.5l-9-6.1a.9.9 0 0 0-1.4.7z"/>',
	"pause": '<rect x="6.5" y="5" width="3.6" height="14" rx="1.2" fill="currentColor"/><rect x="13.9" y="5" width="3.6" height="14" rx="1.2" fill="currentColor"/>',
	"step-over": f'<path {STROKE} d="M4 13a8 8 0 0 1 15-3.8"/><path {STROKE} d="M19.5 4.5v5h-5"/><circle cx="12" cy="18" r="2.2" fill="currentColor"/>',
	"step-into": f'<path {STROKE} d="M12 3v10M7.5 8.5 12 13l4.5-4.5"/><circle cx="12" cy="19" r="2.2" fill="currentColor"/>',
	"step-out": f'<path {STROKE} d="M12 14V4M7.5 8.5 12 4l4.5 4.5"/><circle cx="12" cy="19" r="2.2" fill="currentColor"/>',
	"restart": f'<path {STROKE} d="M4.5 12a7.5 7.5 0 1 0 2.2-5.3"/><path {STROKE} d="M4.5 4.5V9H9"/>',
	"stop": '<rect x="6" y="6" width="12" height="12" rx="2.2" fill="currentColor"/>',
	"breakpoint": '<circle cx="12" cy="12" r="6" fill="currentColor"/>',
	"copy": f'<rect {STROKE} x="8" y="8" width="12" height="12" rx="2.5"/><path {STROKE} d="M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2"/>',
	"save": f'<path {STROKE} d="M5 4h11l3 3v11a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2z"/><path {STROKE} d="M8 4v5h7V4M8 20v-6h8v6"/>',
	"music": f'<path {STROKE} d="M9 18V6l11-2v12"/><circle {STROKE} cx="6.5" cy="18" r="2.5"/><circle {STROKE} cx="17.5" cy="16" r="2.5"/>',
	"video": f'<rect {STROKE} x="3" y="6" width="13" height="12" rx="2.5"/><path {STROKE} d="M16 10.5l5-3v9l-5-3z"/>',
	"volume": f'<path {STROKE} d="M4 9.5h3.5L12 5.5v13l-4.5-4H4z"/><path {STROKE} d="M15.5 9a4 4 0 0 1 0 6M18 6.5a7.5 7.5 0 0 1 0 11"/>',
	"volume-off": f'<path {STROKE} d="M4 9.5h3.5L12 5.5v13l-4.5-4H4z"/><path {STROKE} d="M16 9.5l5 5M21 9.5l-5 5"/>',
	"repeat": f'<path {STROKE} d="M4 11V9a3 3 0 0 1 3-3h12M16 3l3 3-3 3"/><path {STROKE} d="M20 13v2a3 3 0 0 1-3 3H5M8 21l-3-3 3-3"/>',
	"zoom-in": f'<circle {STROKE} cx="10.5" cy="10.5" r="6"/><path {STROKE} d="M15 15l5 5M8 10.5h5M10.5 8v5"/>',
	"zoom-out": f'<circle {STROKE} cx="10.5" cy="10.5" r="6"/><path {STROKE} d="M15 15l5 5M8 10.5h5"/>',
	"fullscreen": f'<path {STROKE} d="M4 9V5a1 1 0 0 1 1-1h4M15 4h4a1 1 0 0 1 1 1v4M20 15v4a1 1 0 0 1-1 1h-4M9 20H5a1 1 0 0 1-1-1v-4"/>',
	"help": f'<circle {STROKE} cx="12" cy="12" r="9"/><path {STROKE} d="M9.5 9.5a2.5 2.5 0 1 1 3.5 2.3c-.6.3-1 .9-1 1.6v.6"/><circle cx="12" cy="17" r="1.1" fill="currentColor"/>',
	"pipette": f'<path {STROKE} d="M14.5 6.5l3 3M13 8l-8 8v3h3l8-8"/><path {STROKE} d="M15.5 4.5a2.1 2.1 0 0 1 3 0l1 1a2.1 2.1 0 0 1 0 3l-2 2-4-4z"/>',
	"globe": f'<circle {STROKE} cx="12" cy="12" r="9"/><path {STROKE} d="M3 12h18M12 3c2.6 2.6 3.8 5.6 3.8 9s-1.2 6.4-3.8 9c-2.6-2.6-3.8-5.6-3.8-9S9.4 5.6 12 3z"/>',
	"home": f'<path {STROKE} d="M4 11l8-7 8 7"/><path {STROKE} d="M6 9.5V19a1 1 0 0 0 1 1h3.5v-5h3v5H17a1 1 0 0 0 1-1V9.5"/>',
	"pdf": f'<path {STROKE} d="M7 3h7l5 5v11a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path {STROKE} d="M14 3v5h5"/><path {STROKE} d="M8.5 13h7M8.5 16.5h5"/>',
	"thumbnails": f'<rect {STROKE} x="4" y="3.5" width="6.5" height="7.5" rx="1.5"/><rect {STROKE} x="13.5" y="3.5" width="6.5" height="7.5" rx="1.5"/><rect {STROKE} x="4" y="13" width="6.5" height="7.5" rx="1.5"/><rect {STROKE} x="13.5" y="13" width="6.5" height="7.5" rx="1.5"/>',
	"chevron-up": f'<path {STROKE} d="M6 15l6-6 6 6"/>',
	"fit-width": f'<rect {STROKE} x="3" y="5" width="18" height="14" rx="2.5"/><path {STROKE} d="M7 12h10M9.5 9.5L7 12l2.5 2.5M14.5 9.5L17 12l-2.5 2.5"/>',
	"fit-page": f'<rect {STROKE} x="6" y="3" width="12" height="18" rx="2"/><path {STROKE} d="M9 7h6M9 10.5h6M9 14h4"/>',
	"arrow-left": f'<path {STROKE} d="M19 12H5M11 6l-6 6 6 6"/>',
	"arrow-right": f'<path {STROKE} d="M5 12h14M13 6l6 6-6 6"/>',
	"external": f'<path {STROKE} d="M14 4h6v6M20 4l-9 9"/><path {STROKE} d="M18 14v4a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4"/>',
	"devtools": f'<rect {STROKE} x="3" y="4.5" width="18" height="15" rx="3"/><path {STROKE} d="M3 9h18M9 13l-2 2 2 2M15 13l2 2-2 2"/>',
	"live": f'<circle cx="12" cy="12" r="3" fill="currentColor"/><path {STROKE} d="M7.5 7.5a6.4 6.4 0 0 0 0 9M16.5 7.5a6.4 6.4 0 0 1 0 9M4.6 4.6a10.5 10.5 0 0 0 0 14.8M19.4 4.6a10.5 10.5 0 0 1 0 14.8"/>',
	"code-js": f'<rect {STROKE} x="3" y="3" width="18" height="18" rx="3"/><path {STROKE} d="M10 9v6a2 2 0 0 1-3.5 1.3M17 9.5a2 2 0 0 0-3.5.5c0 2.5 4 1.5 4 4a2 2 0 0 1-3.8.7"/>',
	"clock": f'<circle {STROKE} cx="12" cy="12" r="8.5"/><path {STROKE} d="M12 7.5V12l3 2"/>',
	"record": '<circle cx="12" cy="12" r="6.5" fill="currentColor"/>',
	"bookmark": f'<path {STROKE} d="M7 3.5h10a1 1 0 0 1 1 1V20l-6-4-6 4V4.5a1 1 0 0 1 1-1z"/>',
	"logo":'<rect x="2" y="2" width="20" height="20" rx="6" fill="currentColor" opacity="0.18"/><path fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round" d="M8.5 17.5V6.5h4.2a3.1 3.1 0 0 1 0 6.2H8.5M12.3 12.7l3.4 4.8"/>',
}


def write_svgs():
	os.makedirs(ICONS, exist_ok=True)
	for name, body in ICON_BODIES.items():
		with open(os.path.join(ICONS, name + ".svg"), "w", encoding="utf-8", newline="\n") as f:
			f.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">{body}</svg>\n')
	# Pre-colored variant used directly from the style sheet (tab close buttons).
	with open(os.path.join(ICONS, "close-muted.svg"), "w", encoding="utf-8", newline="\n") as f:
		f.write('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">'
				+ ICON_BODIES["close"].replace("currentColor", "#8a8a8a") + "</svg>\n")


BRAND = os.path.join(ROOT, "resources", "brand", "logo.png")


def logo_mark():
	"""The designer's logo cropped to its visible content."""
	from PIL import Image
	logo = Image.open(BRAND).convert("RGBA")
	return logo.crop(logo.getbbox())


def app_icon(size):
	"""Logo on a dark rounded plate (macOS icon grid: 824px body on a 1024px canvas)."""
	from PIL import Image, ImageDraw

	canvas = 1024
	body = 824
	radius = 185
	img = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))

	plate = Image.new("RGBA", (body, body))
	pd = ImageDraw.Draw(plate)
	top, bottom = (22, 22, 22), (6, 6, 6)
	for y in range(body):
		t = y / (body - 1)
		pd.line([(0, y), (body, y)], fill=tuple(int(top[i] * (1 - t) + bottom[i] * t) for i in range(3)) + (255,))
	mask = Image.new("L", (body, body), 0)
	ImageDraw.Draw(mask).rounded_rectangle([0, 0, body - 1, body - 1], radius=radius, fill=255)
	offset = (canvas - body) // 2
	img.paste(plate, (offset, offset), mask)
	ImageDraw.Draw(img).rounded_rectangle([offset, offset, offset + body - 1, offset + body - 1], radius=radius,
										  outline=(255, 255, 255, 34), width=3)

	mark = logo_mark()
	target = int(body * 0.72)
	scale = target / max(mark.size)
	mark = mark.resize((max(1, int(mark.width * scale)), max(1, int(mark.height * scale))), Image.LANCZOS)
	img.alpha_composite(mark, ((canvas - mark.width) // 2, (canvas - mark.height) // 2))
	return img.resize((size, size), Image.LANCZOS)


def plain_icon(size):
	"""The logo alone on a transparent square: installer, splash, window and Windows / Linux icons.
	A soft dark halo keeps the light strokes readable on light taskbars."""
	from PIL import Image, ImageFilter

	canvas = 1024
	mark = logo_mark()
	target = int(canvas * 0.9)
	scale = target / max(mark.size)
	mark = mark.resize((max(1, int(mark.width * scale)), max(1, int(mark.height * scale))), Image.LANCZOS)
	pos = ((canvas - mark.width) // 2, (canvas - mark.height) // 2)
	alpha = Image.new("L", (canvas, canvas), 0)
	alpha.paste(mark.getchannel("A"), pos)
	halo = alpha.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(10)).point(lambda v: v * 120 // 255)
	img = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))
	img.putalpha(halo)
	img.alpha_composite(mark, pos)
	return img.resize((size, size), Image.LANCZOS)


def write_app_icons():
	os.makedirs(APP, exist_ok=True)
	plain = plain_icon(1024)
	plain.save(os.path.join(APP, "ryte.png"))
	plain_icon(256).save(os.path.join(ICONS, "app-256.png"))
	mark = logo_mark()
	mark.thumbnail((512, 512))
	mark.save(os.path.join(ICONS, "logo-mark.png"))
	plain.save(os.path.join(APP, "ryte.ico"), sizes=[(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)])
	# Only the macOS Dock / Finder icon keeps the rounded plate (Apple's icon grid).
	app_icon(1024).save(os.path.join(APP, "ryte.icns"))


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
