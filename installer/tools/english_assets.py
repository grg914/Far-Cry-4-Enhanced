"""Text-free copies of the pack images that carry French text, for the English UI.

The French pages keep the owner's original images. In English, Skin.cs draws the
text itself over these copies. Usage (from the repository root):
    python3 -I installer/tools/english_assets.py installer/assets
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter


def erase(image, box, threshold, grow=3, iterations=600):
    """Removes bright text inside box and fills the holes from the surrounding pixels."""
    a = np.asarray(image.convert("RGB")).astype(np.float32)
    x0, y0, x1, y1 = box
    lum = a[..., :3].mean(2)
    mask = np.zeros(lum.shape, bool)
    mask[y0:y1, x0:x1] = lum[y0:y1, x0:x1] > threshold
    m = Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(grow * 2 + 1))
    mask = np.asarray(m) > 0
    out = a.copy()
    out[mask] = 0
    # Harmonic fill: holes take the mean of their neighbours until stable.
    for _ in range(iterations):
        s = np.zeros_like(out)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            s += np.roll(out, (dy, dx), (0, 1))
        out[mask] = (s / 4)[mask]
    result = Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))
    if image.mode == "RGBA":
        result.putalpha(image.getchannel("A"))
    return result


def main(assets):
    assets = Path(assets)
    jobs = [
        ("btn_next.png", "btn_dark_blank.png", (76, 22, 272, 72), 80),
        ("btn_install.png", "btn_install_blank.png", (240, 22, 500, 84), 150),
        ("btn_browse.png", "btn_browse_blank.png", (78, 12, 206, 56), 90),
    ]
    for source, target, box, threshold in jobs:
        erase(Image.open(assets / source), box, threshold).save(assets / target)
    header = erase(Image.open(assets / "header.jpg"), (1036, 230, 1534, 294), 150, grow=4, iterations=900)
    header.convert("RGB").save(assets / "header_blank.jpg", quality=92)
    Image.open(assets / "side_nvidia.jpg").crop((0, 0, 420, 108)).save(assets / "side_nvidia_logo.jpg", quality=92)


if __name__ == "__main__":
    main(sys.argv[1])
