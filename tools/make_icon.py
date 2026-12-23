"""Generate the multi-resolution app icon for 桌畔提醒 (TableMod)."""
from PIL import Image, ImageDraw
import os
import sys

SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
SS = 8


def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def make_icon(size: int) -> Image.Image:
    s = size * SS
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    margin = s * 0.045
    rect = [margin, margin, s - margin, s - margin]
    radius = s * 0.225

    # Warm terracotta backdrop with a gentle top-left highlight.
    grad = Image.new("RGBA", (s, s))
    gp = grad.load()
    top_left = (224, 115, 74)
    bottom_right = (175, 69, 40)
    for y in range(s):
        for x in range(s):
            t = min(1.0, max(0.0, (x + y) / (2.0 * s)))
            gp[x, y] = (*lerp(top_left, bottom_right, t), 255)
    mask = Image.new("L", (s, s), 0)
    ImageDraw.Draw(mask).rounded_rectangle(rect, radius=radius, fill=255)
    img.paste(grad, (0, 0), mask)

    # Soft top highlight arc
    overlay = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    inset = margin + s * 0.028
    od.rounded_rectangle([inset, inset, s - inset, s - inset], radius=radius - s * 0.025,
                         outline=(255, 235, 220, 72), width=max(1, round(s * 0.014)))
    img = Image.alpha_composite(img, overlay)
    draw = ImageDraw.Draw(img)

    # Cream clock: ring + two bold hands
    cream = (255, 248, 237, 255)
    cx, cy = s * 0.5, s * 0.5
    r = s * 0.285
    ring_w = max(2, round(s * 0.064))
    draw.ellipse([cx - r, cy - r, cx + r, cy + r], outline=cream, width=ring_w)

    hand_w = max(2, round(s * 0.068))
    # vertical hand (12 o'clock)
    draw.line([(cx, cy), (cx, cy - s * 0.168)], fill=cream, width=hand_w)
    draw.ellipse([cx - hand_w / 2, cy - s * 0.168 - hand_w / 2,
                  cx + hand_w / 2, cy - s * 0.168 + hand_w / 2], fill=cream)
    # diagonal hand (~4 o'clock)
    hx, hy = cx + s * 0.142, cy + s * 0.058
    draw.line([(cx, cy), (hx, hy)], fill=cream, width=hand_w)
    draw.ellipse([hx - hand_w / 2, hy - hand_w / 2, hx + hand_w / 2, hy + hand_w / 2], fill=cream)
    # hub
    hub = s * 0.044
    draw.ellipse([cx - hub, cy - hub, cx + hub, cy + hub], fill=cream)

    return img.resize((size, size), Image.Resampling.LANCZOS)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "src", "app.ico")
    icons = [make_icon(sz) for sz in SIZES]
    icons[-1].save(out, format="ICO", sizes=[(sz, sz) for sz in SIZES], append_images=icons[:-1])
    print("wrote", os.path.abspath(out))


if __name__ == "__main__":
    main()
