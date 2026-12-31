"""Turns the interface font into src/game/font_data.hpp, so the game stays a single file.

    pip install fonttools
    python tools/embed_font.py

Only the characters the interface uses are kept (plain ASCII), about a tenth of the font.
"""
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "third_party/barlow/BarlowCondensed-SemiBold.ttf"
SMALL = ROOT / "third_party/barlow/subset.ttf"
OUT = ROOT / "src/game/font_data.hpp"

subprocess.run(["pyftsubset", SOURCE, "--unicodes=U+0020-007E", "--layout-features=kern", "--no-hinting",
                f"--output-file={SMALL}"], check=True)
data = SMALL.read_bytes()
SMALL.unlink()
rows = [", ".join(str(b) for b in data[i:i + 24]) for i in range(0, len(data), 24)]
OUT.write_text("#pragma once\n// Barlow Condensed SemiBold (SIL Open Font License, see third_party/barlow/OFL.txt).\n"
               "// Made by tools/embed_font.py: don't edit by hand.\n"
               f"inline constexpr unsigned char kFontData[{len(data)}] = {{\n    " + ",\n    ".join(rows) + "};\n")
print(f"{OUT.name}: {len(data)} bytes")
