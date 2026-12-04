"""Put the screen preview pictures side by side in one PNG.

Usage: python3 make_sheet.py <folder of .pbm files> <output.png>
"""

import glob
import os
import sys

from PIL import Image

SCALE = 2      # the real screen is 200x200; show it double size
GAP = 12
COLUMNS = 4


def main(folder: str, output: str) -> None:
    files = sorted(glob.glob(os.path.join(folder, "*.pbm")))
    rows = (len(files) + COLUMNS - 1) // COLUMNS
    cell = 200 * SCALE + GAP
    sheet = Image.new("RGB", (COLUMNS * cell + GAP, rows * cell + GAP), (120, 120, 120))
    for i, path in enumerate(files):
        screen = Image.open(path).convert("RGB").resize((200 * SCALE, 200 * SCALE), Image.NEAREST)
        sheet.paste(screen, (GAP + (i % COLUMNS) * cell, GAP + (i // COLUMNS) * cell))
    sheet.save(output)
    print(f"wrote {output} ({len(files)} screens)")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
