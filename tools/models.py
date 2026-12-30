"""Write the 3D model of the Media icon as an OBJ file, built from cubes.

Usage: models.py
"""
import sys
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT_DIR / "sdk" / "tools"))
from objmodel import AMBER, CREAM, INK, Model, write  # noqa: E402

OUTPUT_DIR = ROOT_DIR / "assets" / "models"


def video():
    """The board that is clapped in front of a camera, with a button to play"""
    m = Model().round(0, 0, 0, 17, 11, 3, 0x3a3f66).box(0, 9, 0, 17, 3, 3, INK)
    for x in range(17):
        for y in range(3):
            if (x + y) % 6 < 3:
                m.box(x, 9 + y, 0, 1, 1, 3, CREAM)
            if (x - y) % 6 < 3:
                m.box(x, 13 + y + x // 6, 0, 1, 1, 3, CREAM)
            else:
                m.box(x, 13 + y + x // 6, 0, 1, 1, 3, INK)
    m.box(0, 12, 0, 2, 1, 3, 0x9a9cb0)
    return m.art(["##.....", "####...", "######.", "#######", "######.", "####...", "##....."], {"#": AMBER}, 5, 1, 3)


if __name__ == "__main__":
    write(OUTPUT_DIR, "video", video())
