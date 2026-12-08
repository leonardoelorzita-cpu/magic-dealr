#!/usr/bin/env python3
"""Checks the ten effect colours of Magic Dealr against every skin.

- Contrast (WCAG 2.x) of each colour on the card surface of each skin: the "glow" tone is used on
  dark skins, the "ink" tone on light ones (same rule as md::ui::fxcolours::forSkin).
- Perceptual distance (OKLab) between every pair of glow tones, so no two effects look alike.

Run: python3 tools/palette_check.py   (exits with 1 if a check fails)
"""
import itertools, math, re, sys, pathlib

ROOT = pathlib.Path(__file__).resolve().parents[1]

def hex_rgb(h):
    h = h.lower().replace("#", "")[-6:]
    return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))

def lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

def luminance(rgb):
    r, g, b = (lin(c) for c in rgb)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b

def contrast(a, b):
    la, lb = sorted((luminance(a), luminance(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)

def oklab(rgb):
    r, g, b = (lin(c) for c in rgb)
    l = (0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b) ** (1 / 3)
    m = (0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b) ** (1 / 3)
    s = (0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b) ** (1 / 3)
    return (0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
            1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s)

def perceived_brightness(rgb):   # juce::Colour::getPerceivedBrightness
    r, g, b = rgb
    return math.sqrt(r * r * 0.241 + g * g * 0.691 + b * b * 0.068)

# Colours, straight from the C++ table.
src = (ROOT / "Source/ui/FxColours.cpp").read_text()
fx = re.findall(r'\{\s*"([^"]+)",\s*0x([0-9a-fA-F]{8}),\s*0x([0-9a-fA-F]{8})', src)
assert len(fx) == 10, f"expected 10 colours, found {len(fx)}"

# Skins: name, face, faceLight (card surface is a gradient between them).
lnf = (ROOT / "Source/ui/CustomLookAndFeel.cpp").read_text()
skins = []
for m in re.finditer(r'\{\s*"([^"]+)",\s*c \(0x(\w+)\), c \(0x(\w+)\), c \(0x(\w+)\)', lnf):
    skins.append((m.group(1), hex_rgb(m.group(3)), hex_rgb(m.group(4))))

ok = True
print(f"{'effect':12s}" + "".join(f"{s[0][:17]:>19s}" for s in skins))
def for_skin(glow, ink, face, face_light):
    """Same rule as fxcolours::forSkin: the skin's tone, eased towards white (dark skins) or
    towards black (light skins) only as far as needed for 3:1 on the card."""
    light = perceived_brightness(face) > 0.5
    base = hex_rgb(ink if light else glow)
    target = (0.0, 0.0, 0.0) if light else (1.0, 1.0, 1.0)
    t = 0.0
    while True:
        col = tuple(b + (x - b) * t for b, x in zip(base, target))
        cr = min(contrast(col, face), contrast(col, face_light))
        if cr >= 3.0 or t >= 1.0:
            return col, cr, t, light
        t = min(1.0, t + 0.05)

for name, glow, ink in fx:
    row = f"{name:12s}"
    for skin, face, face_light in skins:
        col, cr, eased, light = for_skin(glow, ink, face, face_light)
        need = 3.0
        flag = "" if cr >= need else " !"
        ok &= cr >= need
        tag = ('ink' if light else 'glow') + (f"+{int(eased * 100)}%" if eased > 0 else "")
        row += f"{tag + ' ' + format(cr, '.2f') + flag:>19s}"
    print(row)

print("\nclosest pair of the tones each skin really shows (eased tones per skin, need >= 0.06):")
for skin, face, face_light in skins:
    shown = {n: oklab(for_skin(g, i, face, face_light)[0]) for n, g, i in fx}
    d, a, b = min((math.dist(shown[a], shown[b]), a, b) for a, b in itertools.combinations(shown, 2))
    print(f"  {skin:18s} {a:11s} - {b:11s} {d:.3f}{'' if d >= 0.06 else '  !'}")
    ok &= d >= 0.06

print("\nclosest pairs (OKLab distance of the glow tones, need >= 0.09):")
labs = {n: oklab(hex_rgb(g)) for n, g, _ in fx}
pairs = sorted((math.dist(labs[a], labs[b]), a, b) for a, b in itertools.combinations(labs, 2))
for d, a, b in pairs[:5]:
    print(f"  {a:11s} - {b:11s} {d:.3f}{'' if d >= 0.09 else '  !'}")
ok &= pairs[0][0] >= 0.09

print("\nall checks passed" if ok else "\nSOME CHECKS FAILED")
sys.exit(0 if ok else 1)
