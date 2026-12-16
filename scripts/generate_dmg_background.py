"""Export the approved DMG artwork at 660x420 and Retina 1320x840.

    python scripts/generate_dmg_background.py

The source artwork is kept separately so regeneration preserves the design.
Finder supplies the icons at (165, 205) and (495, 205).
"""
from pathlib import Path
import subprocess
import sys

OUT = Path(__file__).resolve().parent.parent / "resources" / "installer"


def main():
    if sys.platform == "darwin":
        for scale, suffix in ((1, ""), (2, "@2x")):
            subprocess.run([
                "sips", "-z", str(420 * scale), str(660 * scale),
                str(OUT / "dmg-background-source.png"), "--out",
                str(OUT / f"dmg-background{suffix}.png"),
            ], check=True)
        return

    from PIL import Image

    with Image.open(OUT / "dmg-background-source.png") as source:
        artwork = source.convert("RGB")
        for scale, suffix in ((1, ""), (2, "@2x")):
            artwork.resize((660 * scale, 420 * scale), Image.Resampling.LANCZOS).save(
                OUT / f"dmg-background{suffix}.png"
            )
    print("written to", OUT)


if __name__ == "__main__":
    main()
