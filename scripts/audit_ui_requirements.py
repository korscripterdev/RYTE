"""Print a static inventory for the menu/icon requirements review.

    python3 scripts/audit_ui_requirements.py

Counts describe bundled source data, not every format the running application can
open. Qt plugins and extensions can add formats. XML parsing does not validate SVG
rendering, resource safety, or visual distinctness.
"""
from collections import Counter
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parent.parent


def svg_inventory():
    paths = sorted((ROOT / "resources/icons").glob("*.svg"))
    errors = []
    for path in paths:
        try:
            if ET.parse(path).getroot().tag.rsplit("}", 1)[-1] != "svg":
                errors.append({"path": str(path.relative_to(ROOT)), "error": "root is not svg"})
        except ET.ParseError as error:
            errors.append({"path": str(path.relative_to(ROOT)), "error": str(error)})
    source = (ROOT / "src/explorer/ExplorerPanel.cpp").read_text()
    body = source.split("QIcon ExplorerModel::iconFor(", 1)[1].split("QVariant ExplorerModel::data(", 1)[0]
    names = {path.stem for path in paths}
    glyphs = sorted(set(re.findall(r'QStringLiteral\("([^"\n]+)"\)', body)) & names)
    return {"svg_files": len(paths), "xml_errors": errors, "explorer_base_glyphs": glyphs}


def format_inventory():
    config = json.loads((ROOT / "resources/languages/languages.json").read_text())
    definitions = sorted((ROOT / "third_party/ksyntaxhighlighting").glob("**/syntax/*.xml"))
    suffixes = set()
    errors = []
    for path in definitions:
        try:
            patterns = ET.parse(path).getroot().get("extensions", "").split(";")
        except ET.ParseError as error:
            errors.append({"path": str(path.relative_to(ROOT)), "error": str(error)})
            continue
        for pattern in patterns:
            if pattern.startswith("*.") and not any(char in pattern[2:] for char in "*?[]/\\"):
                suffixes.add(pattern[2:].lower())
    return {
        "syntax_definitions": len(definitions),
        "literal_syntax_suffixes": len(suffixes),
        "syntax_xml_errors": errors,
        "configured_media_suffixes": {key: len(value) for key, value in config["fileTypes"].items()},
    }


def korean_collaboration_menu():
    source = (ROOT / "src/ui/MainWindowTools.cpp").read_text()
    commands = re.findall(r'QT_TR_NOOP\("(Collaborate: [^"\n]+)"\)', source)
    translated = {}
    tree = ET.parse(ROOT / "translations/ryte_ko.ts")
    for context in tree.getroot().findall("context"):
        if context.findtext("name") != "MainWindow":
            continue
        for message in context.findall("message"):
            translation = message.find("translation")
            if translation is not None and translation.get("type") != "unfinished":
                translated[message.findtext("source")] = translation.text
    prefixes = Counter()
    ungrouped = []
    for command in commands:
        label = translated.get(command) or command
        match = re.match(r"^(.{1,32}): (.+)$", label)
        if match:
            prefixes[match[1]] += 1
        else:
            ungrouped.append({"command": command, "label": label})
    return {
        "source_commands_including_optional_webrtc": len(commands),
        "prefix_counts": dict(sorted(prefixes.items())),
        "without_groupable_prefix": ungrouped,
    }


def main():
    print(json.dumps({
        "scope": "Static bundled-source inventory; not a complete supported-format or icon-coverage registry",
        "icons": svg_inventory(),
        "formats": format_inventory(),
        "korean_collaboration_menu": korean_collaboration_menu(),
    }, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
