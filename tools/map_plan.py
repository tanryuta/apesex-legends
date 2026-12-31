"""Draws a plan of the arena from `match_sim --map`: the yard, and each floor of the
Packhouse. Needs Pillow (pip install pillow).

    build/bin/match_sim --map > map.csv
    python tools/map_plan.py map.csv docs/bananaworks_plan.png
"""
import sys

from PIL import Image, ImageDraw, ImageFont

# Surface numbers, as in src/sim/map.hpp.
GROUND, BOUNDARY, CONCRETE, SLAB, ROOF, CONTAINER, CRATE, METAL, TRIM = range(9)
COLOURS = {BOUNDARY: (70, 110, 74), CONCRETE: (226, 214, 182), SLAB: (196, 186, 164), ROOF: (168, 84, 64),
           CONTAINER: (60, 140, 150), CRATE: (170, 122, 72), METAL: (128, 140, 150), TRIM: (98, 104, 112)}


def font(size):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:  # older Pillow
        return ImageFont.load_default()


def load(path):
    rows = []
    for line in open(path):
        kind, n, *v = line.strip().split(",")
        rows.append((kind, int(n), [float(x) for x in v]))
    return rows


def plan(rows, x0, x1, z0, z1, scale, low, high, title):
    w, h = int((x1 - x0) * scale), int((z1 - z0) * scale)
    image = Image.new("RGB", (w, h + 40), (40, 44, 52))
    d = ImageDraw.Draw(image)
    px = lambda x, z: ((x - x0) * scale, (z1 - z) * scale + 40)  # north (+z) at the top
    d.rectangle([0, 40, w, h + 40], fill=(186, 174, 146))
    for kind, n, v in rows:
        if kind == "box" and n != GROUND:
            ax, ay, az, bx, by, bz = v
            if by <= low or ay >= high:
                continue
            d.rectangle([px(ax, bz), px(bx, az)], fill=COLOURS.get(n, (200, 200, 200)), outline=(30, 30, 30))
            if (bx - ax) * scale > 26 and (bz - az) * scale > 14 and n in (CONTAINER, CRATE, METAL, SLAB) and by > low + 0.4:
                d.text((px(ax, bz)[0] + 3, px(ax, bz)[1] + 2), f"{by:.1f}", fill=(255, 255, 255), font=font(11))
        elif kind == "ramp":
            ax, ay, az, bx, by, bz = v
            if by <= low or ay >= high:
                continue
            d.rectangle([px(ax, bz), px(bx, az)], fill=(120, 170, 110), outline=(30, 30, 30))
            up_x = n // 2 == 0
            hi_max = n % 2 == 1
            # An arrow pointing uphill.
            cx, cz = (ax + bx) / 2, (az + bz) / 2
            if up_x:
                a, b = (ax + 0.5, cz), (bx - 0.5, cz)
            else:
                a, b = (cx, az + 0.5), (cx, bz - 0.5)
            if not hi_max:
                a, b = b, a
            d.line([px(*a), px(*b)], fill=(20, 60, 20), width=3)
            d.ellipse([px(b[0] - 0.25, b[1] + 0.25), px(b[0] + 0.25, b[1] - 0.25)], fill=(20, 60, 20))
        elif kind == "door":
            ax, ay, az, bx, by, bz = v
            if by <= low or ay >= high:
                continue
            d.rectangle([px(ax - 0.15, bz + 0.15), px(bx + 0.15, az - 0.15)], fill=(220, 50, 50))
        elif kind == "rope":
            ax, ay, az = v[:3]
            d.ellipse([px(ax - 0.5, az + 0.5), px(ax + 0.5, az - 0.5)], fill=(250, 220, 40), outline=(0, 0, 0))
        elif kind == "spawn" and low < 0.5:
            x, _, z = v[:3]
            d.ellipse([px(x - 0.7, z + 0.7), px(x + 0.7, z - 0.7)], fill=(60, 132, 238) if n == 0 else (242, 122, 40))
        elif kind == "zone" and low < 4 < high:
            x, _, z, r = v[:4]
            d.ellipse([px(x - r, z + r), px(x + r, z - r)], outline=(255, 255, 255), width=3)
    d.rectangle([0, 0, w, 40], fill=(40, 44, 52))  # keeps pieces cut by the frame out of the title
    d.text((10, 10), title, fill=(255, 255, 255), font=font(20))
    return image


def main():
    rows = load(sys.argv[1])
    yard = plan(rows, -39, 39, -27, 27, 12, -0.5, 3.4, "Bananaworks: the yard and ground floor")
    floors = [plan(rows, -13, 13, -9, 9, 18, lo, hi, name)
              for lo, hi, name in [(-0.5, 3.4, "Packhouse: ground floor"), (3.6, 7.0, "upper floor (zone)"),
                                   (7.2, 10, "roof")]]
    width = max(yard.width, sum(f.width for f in floors))
    sheet = Image.new("RGB", (width, yard.height + floors[0].height), (40, 44, 52))
    sheet.paste(yard, ((width - yard.width) // 2, 0))
    x = 0
    for f in floors:
        sheet.paste(f, (x, yard.height))
        x += f.width
    legend = "red: doors   yellow: ropes   green: ramps, arrow uphill   numbers: heights in m   white ring: zone"
    ImageDraw.Draw(sheet).text((10, sheet.height - 22), legend, fill=(255, 255, 255), font=font(14))
    sheet.save(sys.argv[2])


if __name__ == "__main__":
    main()
