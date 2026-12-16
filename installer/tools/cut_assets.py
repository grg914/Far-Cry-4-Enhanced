"""Cut the owner's 4K graphics pack into the installer's assets.

Run once on the two packs (unzipped): FC4-Enhanced-Pack-Graphique-4K.zip
(sheets) and FC4-Enhanced-Fenetres-4K.zip (the six window mock-ups):
    python3 -I installer/tools/cut_assets.py <pack>/assets <windows> installer/assets
Boxes are pixel boxes in the 4K sheets (left, top, right, bottom). Outputs are
sized for twice the installer's logical layout (sharp at 200 % Windows scaling).
Needs Pillow only. Items the pack does not hold (blank step tabs, panels,
progress bar, window buttons) are drawn by the installer itself.
"""
import os
import sys

from PIL import Image

ICON_NAMES = [
    ["folder", "layers", "dll", "shield"],
    ["download", "gamepad", "flag", "mountain"],
    ["gear", "clipboard", "check_circle", "info"],
    ["checkbox_on", "checkbox_off", "radio_on", "radio_off"],
]
ICON_BOXES = [
    (168, 200, 936, 1000), (1128, 200, 1792, 1000), (2072, 200, 2704, 1000), (2968, 200, 3664, 1000),
    (208, 1144, 872, 1840), (1056, 1144, 1912, 1840), (2056, 1144, 2752, 1840), (2888, 1144, 3760, 1840),
    (184, 2008, 904, 2752), (1160, 2008, 1816, 2752), (2056, 2008, 2720, 2752), (2960, 2008, 3624, 2752),
    (256, 2976, 840, 3600), (1176, 2976, 1760, 3600), (2080, 2976, 2680, 3600), (3008, 2976, 3600, 3600),
]
# name: (sheet, box, output width in pixels)
PIECES = {
    "btn_install": ("05_planche_controles", (192, 240, 3656, 816), 640),
    "btn_back": ("05_planche_controles", (144, 912, 1400, 1320), 320),
    "btn_next": ("05_planche_controles", (1456, 912, 2720, 1320), 320),
    "btn_browse": ("05_planche_controles", (2792, 968, 3704, 1272), 220),
    "pill_ok": ("05_planche_controles", (136, 1944, 792, 2208), 120),
    "corner_tl": ("06_planche_ornements", (80, 160, 1200, 744), 300),
    "corner_tr": ("06_planche_ornements", (2656, 160, 3768, 744), 300),
    "divider_gold": ("06_planche_ornements", (104, 976, 1272, 1184), 480),
    "mountains": ("06_planche_ornements", (2632, 1288, 3752, 1440), 440),
    "divider_lotus": ("06_planche_ornements", (56, 1456, 3784, 1984), 1200),
    "lotus": ("06_planche_ornements", (80, 2368, 464, 2664), 160),
}
# Smaller ornaments that sit inside a big corner's box (sheet coordinates).
HOLES = {
    "corner_tl": [(700, 400, 1200, 744)],
    "corner_tr": [(2656, 400, 3150, 744)],
}
# Pieces of the window mock-ups (3840x2160, 3x the 1280x720 layout).
# name: (mock-up, box, output width, format)
MOCKUP = {
    "header": ("02-Composants", (0, 0, 3840, 500), 2560, "jpg"),
    "badge_game": ("01-Emplacements", (585, 966, 1116, 1104), 360, "jpg"),
    "badge_golden": ("01-Emplacements", (585, 1140, 1116, 1290), 360, "jpg"),
    "badge_graphics": ("01-Emplacements", (585, 1320, 1116, 1464), 360, "jpg"),
    "badge_nvidia": ("01-Emplacements", (585, 1500, 1116, 1650), 360, "jpg"),
    "side_castle": ("02-Composants", (186, 696, 825, 1800), 430, "jpg"),
    "side_nvidia": ("03-DLL-NVIDIA", (360, 735, 990, 1185), 420, "jpg"),
    "progress": ("05-Installation-en-cours", (744, 966, 3375, 1044), 1760, "jpg"),
    "done_check": ("06-Installation-terminee", (1620, 750, 2220, 1050), 400, "png"),
}
PHOTOS = {  # name: (sheet, width, JPEG quality)
    "background": ("01_fond_kyrat", 2400, 82),
}


def fit(img, width):
    height = max(1, round(img.height * width / img.width))
    return img.resize((width, height), Image.LANCZOS)


def clean_alpha(img):
    # Fully transparent pixels keep stray RGB from the generator (red halos
    # once filtered). Zero them so scaling never bleeds them in.
    r, g, b, a = img.split()
    mask = a.point(lambda v: 255 if v > 0 else 0)
    black = Image.new("RGB", img.size, (0, 0, 0))
    rgb = Image.composite(img.convert("RGB"), black, mask)
    out = rgb.convert("RGBA")
    out.putalpha(a)
    return out


def main(src, windows, dst):
    os.makedirs(dst, exist_ok=True)
    sheets = {}

    def sheet(name):
        if name not in sheets:
            sheets[name] = clean_alpha(Image.open(os.path.join(src, name + ".png")).convert("RGBA"))
        return sheets[name]

    icons = sheet("04_planche_icones")
    for i, box in enumerate(ICON_BOXES):
        name = ICON_NAMES[i // 4][i % 4]
        piece = icons.crop(box)
        bbox = piece.getchannel("A").point(lambda v: 255 if v > 24 else 0).getbbox()
        piece = piece.crop(bbox)
        side = max(piece.size)
        square = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        square.paste(piece, ((side - piece.width) // 2, (side - piece.height) // 2))
        square.resize((96, 96), Image.LANCZOS).save(os.path.join(dst, "icon_" + name + ".png"))
    for name, (sheet_name, box, width) in PIECES.items():
        piece = sheet(sheet_name).crop(box)
        for hole in HOLES.get(name, ()):  # a smaller ornament inside the box
            piece.paste((0, 0, 0, 0), (hole[0] - box[0], hole[1] - box[1], hole[2] - box[0], hole[3] - box[1]))
        bbox = piece.getchannel("A").point(lambda v: 255 if v > 24 else 0).getbbox()
        fit(piece.crop(bbox), width).save(os.path.join(dst, name + ".png"))
    for name, (sheet_name, width, quality) in PHOTOS.items():
        photo = Image.open(os.path.join(src, sheet_name + ".png")).convert("RGB")
        fit(photo, width).save(os.path.join(dst, name + ".jpg"), quality=quality, optimize=True, progressive=True)
    for name, (mock, box, width, fmt) in MOCKUP.items():
        piece = fit(Image.open(os.path.join(windows, mock + ".png")).convert("RGB").crop(box), width)
        if name == "done_check":  # cut from a flat mock-up: fade its square edges out
            w, h = piece.size  # disc around the check (centre 50 %, 52 %), soft edge
            mask = Image.new("L", (w, h))
            cx, cy, r = w * 0.5, h * 0.525, h * 0.47
            mask.putdata([max(0, min(255, int((r - ((x - cx) ** 2 + (y - cy) ** 2) ** 0.5) * 12)))
                          for y in range(h) for x in range(w)])
            piece = piece.convert("RGBA")
            piece.putalpha(mask)
        if fmt == "jpg":
            piece.save(os.path.join(dst, name + ".jpg"), quality=86, optimize=True, progressive=True)
        else:
            piece.save(os.path.join(dst, name + ".png"))
    # Window / file icon: the gold lotus on a dark disc, all Windows sizes.
    lotus = sheet("06_planche_ornements").crop((80, 2368, 464, 2664))
    lotus = lotus.crop(lotus.getchannel("A").point(lambda v: 255 if v > 24 else 0).getbbox())
    side = max(lotus.size) + 40
    canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    canvas.paste(lotus, ((side - lotus.width) // 2, (side - lotus.height) // 2), lotus)
    canvas.resize((256, 256), Image.LANCZOS).save(os.path.join(dst, "app.ico"),
                                                  sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: cut_assets.py <sheets folder> <windows folder> <output folder>")
    main(sys.argv[1], sys.argv[2], sys.argv[3])
