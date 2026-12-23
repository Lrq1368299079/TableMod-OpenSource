"""Check visible text centering in the 96-DPI UiSmoke snapshots (Pillow required).

Run: python tools/check_alignment.py build/candidate-v1.2.0-resize/snapshots
The test compares visible glyph bounds to the center of each control's content
area, including icons where they form a button label. Segmented date/time pickers are checked in their centered value area; menu text
and long text fields intentionally keep reading-order alignment.
"""
import argparse
from pathlib import Path
from PIL import Image, ImageChops

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("snapshots", type=Path)
args = parser.parse_args()
images = {}
checks = []


def image(name):
    if name not in images:
        images[name] = Image.open(args.snapshots / name).convert("RGB")
    return images[name]


def bounds(im, rect, predicate):
    x, y, w, h = rect
    points = [(xx, yy) for yy in range(y, y + h) for xx in range(x, x + w)
              if predicate(im.getpixel((xx, yy)))]
    if not points:
        return None
    return (min(p[0] for p in points), min(p[1] for p in points),
            max(p[0] for p in points) + 1, max(p[1] for p in points) + 1)


def dark(c):
    return max(c) < 180


def light(c):
    return min(c) > 205 and max(c) - min(c) < 35


def accent(c):
    return c[0] > c[1] + 25 and c[0] > c[2] + 30 and c[1] < 135


def check(name, label, box, predicate, *, region=None, horizontal=True, tolerance=2.5):
    im = image(name)
    x, y, w, h = box
    # Inspect a central band clear of rounded edges and control borders.
    if region is None:
        inset_x = 7 if w >= 60 else 4
        inset_y = max(3, (h - 16) // 2)
        region = (x + inset_x, y + inset_y, w - 2 * inset_x, h - 2 * inset_y)
    ink = bounds(im, region, predicate)
    if ink is None:
        print(f"FAIL {label}: no visible text")
        checks.append(False)
        return
    dx = (ink[0] + ink[2]) / 2 - (x + w / 2)
    dy = (ink[1] + ink[3]) / 2 - (y + h / 2)
    ok = (not horizontal or abs(dx) <= tolerance) and abs(dy) <= tolerance
    checks.append(ok)
    print(f"{'PASS' if ok else 'FAIL'} {label}: dx={dx:+.1f}px dy={dy:+.1f}px")


def pill(name, label, region, bg, predicate):
    b = bounds(image(name), region, lambda c: c == bg)
    if b:
        x, y, right, bottom = b
        check(name, label, (x, y, right - x, bottom - y), predicate)
    else:
        print(f"FAIL {label}: missing pill")
        checks.append(False)


# Default and compact widget controls.
for name, width in [("02_widget_items.png", 400), ("16_widget_compact_empty.png", 320)]:
    if image(name).width != width:
        raise SystemExit("This visual probe expects the 96-DPI reference screenshots.")
    nw = 78 if width == 400 else 68
    new_x = width - 18 - nw
    check(name, f"widget {width} new icon+label", (new_x, 15, nw, 30), light)
    check(name, f"widget {width} pin", (new_x - 58, 15, 50, 30), accent)
    if width == 400:
        check(name, "widget appearance icon+label", (176, 15, 64, 30), dark)
        check(name, "widget manage icon+label", (12, 435, 104, 27), dark)
        for i in range(4):
            pill(name, f"widget countdown {i+1}", (230, 136 + i * 76, 142, 24), (250, 232, 222), accent)
    else:
        check(name, "compact empty widget first reminder", (86, 187, 148, 34), light)
check("01_widget_empty.png", "default empty widget first reminder", (126, 240, 148, 34), light)

# Management page: tabs, header/row/foot controls, every visible full countdown and meta pill.
for name, done in [("03_manager_active.png", False), ("09_manager_completed.png", True)]:
    check(name, f"manager {'done' if done else 'active'} new icon+label", (746, 24, 126, 40), light)
    check(name, f"manager {'done' if done else 'active'} selected tab", (174 if done else 28, 101, 122 if done else 138, 34), light)
    check(name, f"manager {'done' if done else 'active'} appearance icon+label", (244, 605, 100, 34), dark)
    for i in range(2 if done else 4):
        y = 149 + 100 * i
        pill(name, f"manager {'done' if done else 'active'} badge {i+1}", (710, y+10, 148, 30), (226, 240, 235) if done else (250,232,222), dark if done else accent)
        check(name, f"manager row {i+1} {'restore' if done else 'edit'}", (760, y+50, 46, 26), dark)
        check(name, f"manager row {i+1} delete", (810, y+50, 46, 26), dark)
        pill(name, f"manager row {i+1} lead", (256, y+33, 160, 24), (239,234,225), dark)
        if not done and i in (0, 1, 3):
            pill(name, f"manager row {i+1} repeat", (256, y+33, 160, 24), (226,240,235), dark)

# Editor: selected short options and action buttons; exclude arrows from glyph measurement.
for name in ("04_editor_new.png", "05_editor_edit.png"):
    check(name, f"{name} repeat", (30, 275, 283, 42), dark, region=(65, 288, 213, 16))
    check(name, f"{name} lead", (327, 275, 283, 42), dark, region=(362, 288, 213, 16))
    check(name, f"{name} cancel", (370, 540, 92, 42), dark)
    check(name, f"{name} save", (474, 540, 136, 42), light)
    check(name, f"{name} date value", (30, 194, 246, 42), dark, region=(36, 206, 205, 18), tolerance=3)
    check(name, f"{name} time value", (292, 194, 142, 42), dark, region=(298, 206, 110, 18), tolerance=3)

# Appearance: number slots are centered; the radius value and unit form one group.
for name in ("12_appearance_default.png", "13_appearance_custom.png"):
    check(name, f"{name} radius value+unit", (260, 148, 76, 36), dark, region=(265, 158, 66, 17), tolerance=3)
    for i, channel in enumerate("RGB"):
        check(name, f"{name} {channel}", (260, 266+i*48, 76, 36), dark)
    check(name, f"{name} font selection", (124, 414, 212, 38), dark, region=(147, 422, 158, 22))
    check(name, f"{name} cancel", (472, 514, 96, 40), dark)
    check(name, f"{name} save", (580, 514, 120, 40), light)
    check(name, f"{name} reset", (24, 514, 90, 40), dark)

# Popup buttons and native confirmation buttons.
name = "06_popup.png"
by = image(name).height - 60
check(name, "popup dismiss", (20, by, 94, 40), dark)
check(name, "popup snooze", (122, by, 134, 40), accent)
check(name, "popup complete", (264, by, 100, 40), light)
check("17_confirm.png", "confirmation yes", (265, 144, 104, 46), dark)
check("17_confirm.png", "confirmation no", (385, 144, 104, 46), dark)

# The application brand is exempt from the theme font in the widget.
before = image("20_font_before.png")
after = image("23_font_widget.png")
for label, region, expected_same in [("widget brand logo and wordmark", (18, 16, 145, 44), True),
                                     ("widget reminder labels change with font", (18, 105, 220, 180), False)]:
    same = ImageChops.difference(before.crop(region), after.crop(region)).getbbox() is None
    ok = same == expected_same
    checks.append(ok)
    print(f"{'PASS' if ok else 'FAIL'} {label}: {'identical' if same else 'different'}")

failed = len(checks) - sum(checks)
print(f"Alignment: {sum(checks)} passed, {failed} failed ({len(checks)} checks)")
raise SystemExit(bool(failed))
