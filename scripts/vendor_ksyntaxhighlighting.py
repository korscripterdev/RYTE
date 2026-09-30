"""Vendors KDE's KSyntaxHighlighting (library + syntax definitions) into third_party/.

Usage:
    git clone --branch v6.20.0 --depth 1 https://github.com/KDE/syntax-highlighting.git /tmp/ksh
    python scripts/vendor_ksyntaxhighlighting.py /tmp/ksh

- Library sources are MIT licensed and copied unmodified, except for the small
  additions marked "RYTE addition" (see patch_sources below).
- Syntax definitions are copied as separate data files. Definitions whose license is
  GPL-only are skipped; RYTE ships its own replacements for the important ones
  (resources/syntax/*.xml).
- Definitions that KDE generates at build time with Perl are generated here once.
"""
import glob
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEST = os.path.join(ROOT, "third_party", "ksyntaxhighlighting")

LIB_SKIP = {"definitiondownloader.cpp", "definitiondownloader.h"}
NL = "\n"


def license_of(text):
	m = re.search(r'<language[^>]*\blicense="([^"]*)"', text[:6000], re.S)
	if m and m.group(1).strip():
		return m.group(1).strip()
	s = re.search(r"SPDX-License-Identifier:\s*([^\n]+)", text)
	return s.group(1).strip() if s else ""


def is_gpl_only(lic):
	up = lic.upper()
	return ("GPL" in up or "GENERAL PUBLIC" in up) and "LGPL" not in up and "LESSER" not in up


def generate(src, out_dir):
	gen = os.path.join(src, "data", "generators")
	syn = os.path.join(src, "data", "syntax")
	jobs = []
	for merged, subs in (("php", ["html", "css", "javascript", "javascript-react", "typescript", "mustache"]),
						 ("twig", ["html", "css", "javascript", "javascript-react", "typescript"])):
		for sub in subs:
			jobs.append(("generate-html.pl", f"{merged}-{sub}.xml", f"{sub}.xml"))
	jobs.append(("generate-doxygenlua.pl", "doxygenlua.xml", "doxygen.xml"))
	for generator, target, source in jobs:
		subprocess.run(["perl", os.path.join(gen, generator), os.path.join(syn, source), os.path.join(out_dir, target)],
					   check=True, cwd=gen)


def _patch(path, old, new):
	with open(path, encoding="utf-8") as f:
		text = f.read()
	if new in text:
		return
	if old not in text:
		raise SystemExit(f"patch anchor not found in {path}: {old[:50]!r}")
	with open(path, "w", encoding="utf-8", newline=NL) as f:
		f.write(text.replace(old, new, 1))


def _append(path, text):
	with open(path, "a", encoding="utf-8", newline=NL) as f:
		f.write(text)


def patch_sources(lib_dir):
	"""RYTE: let the app build a highlighting Theme from JSON generated at runtime."""
	_patch(os.path.join(lib_dir, "theme.h"),
		   "    Theme &operator=(const Theme &other);",
		   NL.join([
			   "    Theme &operator=(const Theme &other);",
			   "",
			   "    /** RYTE addition: create a theme from the contents of a .theme JSON document. */",
			   "    static Theme fromJsonData(const QByteArray &json);",
		   ]))
	_patch(os.path.join(lib_dir, "themedata_p.h"),
		   "    bool load(const QString &filePath);",
		   NL.join([
			   "    bool load(const QString &filePath);",
			   "",
			   "    // RYTE addition: load a complete theme from in-memory JSON.",
			   "    bool loadFromJson(const QByteArray &json);",
		   ]))
	_patch(os.path.join(lib_dir, "themedata_p.h"),
		   "    bool m_completelyLoaded = true;",
		   "    bool m_completelyLoaded = true;" + NL + "    QByteArray m_inlineJson; // RYTE addition")
	_patch(os.path.join(lib_dir, "themedata.cpp"),
		   NL.join([
			   "    QFile loadFile(m_filePath);",
			   "    if (!loadFile.open(QIODevice::ReadOnly)) {",
			   "        return;",
			   "    }",
			   "    const QByteArray jsonData = loadFile.readAll();",
		   ]),
		   NL.join([
			   "    QByteArray jsonData = m_inlineJson; // RYTE addition",
			   "    if (jsonData.isEmpty()) {",
			   "        QFile loadFile(m_filePath);",
			   "        if (!loadFile.open(QIODevice::ReadOnly)) {",
			   "            return;",
			   "        }",
			   "        jsonData = loadFile.readAll();",
			   "    }",
		   ]))
	_append(os.path.join(lib_dir, "themedata.cpp"), NL.join([
		"",
		"// RYTE addition",
		"bool ThemeData::loadFromJson(const QByteArray &json)",
		"{",
		"    const QJsonDocument doc = QJsonDocument::fromJson(json);",
		"    if (!doc.isObject()) {",
		"        return false;",
		"    }",
		"    const QJsonObject metadata = doc.object().value(QLatin1String(\"metadata\")).toObject();",
		"    m_name = metadata.value(QLatin1String(\"name\")).toString();",
		"    m_revision = metadata.value(QLatin1String(\"revision\")).toInt();",
		"    m_inlineJson = json;",
		"    m_completelyLoaded = false;",
		"    loadComplete();",
		"    return true;",
		"}",
		"",
	]))
	_append(os.path.join(lib_dir, "theme.cpp"), NL.join([
		"",
		"// RYTE addition",
		"Theme Theme::fromJsonData(const QByteArray &json)",
		"{",
		"    auto *data = new ThemeData;",
		"    if (!data->loadFromJson(json)) {",
		"        delete data;",
		"        return Theme();",
		"    }",
		"    return Theme(data);",
		"}",
		"",
	]))


def main(src):
	# generated/ and README.md are maintained by hand and kept.
	for sub in ("src", "syntax", "LICENSES"):
		if os.path.isdir(os.path.join(DEST, sub)):
			shutil.rmtree(os.path.join(DEST, sub))
	lib_dir = os.path.join(DEST, "src")
	os.makedirs(lib_dir)
	for f in os.listdir(os.path.join(src, "src", "lib")):
		if f.endswith((".cpp", ".h", ".hpp")) and f not in LIB_SKIP:
			shutil.copy2(os.path.join(src, "src", "lib", f), lib_dir)
	patch_sources(lib_dir)

	shutil.copytree(os.path.join(src, "LICENSES"), os.path.join(DEST, "LICENSES"))
	themes = os.path.join(DEST, "themes")
	os.makedirs(themes, exist_ok=True)
	for name in ("breeze-dark.theme", "breeze-light.theme"):
		shutil.copy2(os.path.join(src, "data", "themes", name), themes)

	syntax_out = os.path.join(DEST, "syntax")
	os.makedirs(syntax_out)
	generated = os.path.join(DEST, "_generated")
	os.makedirs(generated)
	generate(src, generated)

	skipped = []
	sources = sorted(glob.glob(os.path.join(src, "data", "syntax", "*.xml"))) + sorted(glob.glob(os.path.join(generated, "*.xml")))
	for path in sources:
		with open(path, encoding="utf-8") as f:
			text = f.read()
		if is_gpl_only(license_of(text)):
			skipped.append(os.path.basename(path))
			continue
		shutil.copy2(path, syntax_out)
	shutil.rmtree(generated)

	with open(os.path.join(DEST, "SKIPPED_GPL_DEFINITIONS.txt"), "w", encoding="utf-8", newline=NL) as f:
		f.write("GPL-only syntax definitions that are not shipped with RYTE:" + NL + NL.join(skipped) + NL)
	print(f"vendored {len(os.listdir(syntax_out))} definitions, skipped {len(skipped)} GPL-only")


if __name__ == "__main__":
	main(sys.argv[1])
