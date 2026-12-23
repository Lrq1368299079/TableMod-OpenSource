"""Check text alignment and clarity in the 96-DPI UiSmoke snapshots (Pillow required).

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


def luminance(color):
    def linear(channel):
        channel /= 255
        return channel / 12.92 if channel <= 0.04045 else ((channel + 0.055) / 1.055) ** 2.4

    return sum(linear(channel) * weight for channel, weight in zip(color, (0.2126, 0.7152, 0.0722)))


def contrast(a, b):
    low, high = sorted((luminance(a), luminance(b)))
    return (high + 0.05) / (low + 0.05)


def check_window_outline(name, minimum):
    im = image(name)
    x, y = im.width // 2, im.height // 2
    sides = (((x, 0), (0, 1)), ((0, y), (1, 0)),
             ((im.width - 1, y), (-1, 0)), ((x, im.height - 1), (0, -1)))
    ratios = []
    one_pixel = True
    for (xx, yy), (dx, dy) in sides:
        edge = im.getpixel((xx, yy))
        interior = im.getpixel((xx + dx, yy + dy))
        ratios.append(contrast(edge, interior))
        one_pixel &= interior == im.getpixel((xx + 2 * dx, yy + 2 * dy))
    weakest = min(ratios)
    ok = one_pixel and weakest >= minimum
    checks.append(ok)
    print(f"{'PASS' if ok else 'FAIL'} {name} outline: {weakest:.2f}:1, one pixel={one_pixel}")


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
    offset = f"dx={dx:+.1f}px dy={dy:+.1f}px" if horizontal else f"dy={dy:+.1f}px"
    print(f"{'PASS' if ok else 'FAIL'} {label}: {offset}")


def pill(name, label, region, bg, predicate):
    b = bounds(image(name), region, lambda c: c == bg)
    if b:
        x, y, right, bottom = b
        check(name, label, (x, y, right - x, bottom - y), predicate)
    else:
        print(f"FAIL {label}: missing pill")
        checks.append(False)


def manager_toggle(name, label, track_x):
    track = bounds(image(name), (track_x, 609, 32, 26), lambda c: c in ((204, 90, 52), (205, 195, 181)))
    if not track:
        print(f"FAIL {label}: missing toggle")
        checks.append(False)
        return
    text_x = track_x + 36
    check(name, label, (text_x, track[1], 65, track[3] - track[1]), dark,
          region=(text_x, 605, 65, 34), horizontal=False, tolerance=0.5)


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
check_window_outline("02_widget_items.png", 1.7)
check_window_outline("16_widget_compact_empty.png", 3.0)
check_window_outline("06_popup.png", 1.7)

# Management page: tabs, header/row/foot controls, every visible full countdown and meta pill.
for name, done in [("03_manager_active.png", False), ("09_manager_completed.png", True)]:
    check(name, f"manager {'done' if done else 'active'} new icon+label", (746, 24, 126, 40), light)
    check(name, f"manager {'done' if done else 'active'} selected tab", (174 if done else 28, 101, 122 if done else 138, 34), light)
    check(name, f"manager {'done' if done else 'active'} appearance icon+label", (244, 605, 100, 34), dark)
    for i in range(2 if done else 4):
        y = 149 + 100 * i
        pill(name, f"manager {'done' if done else 'active'} badge {i+1}", (710, y+10, 148, 30), (226, 240, 235) if done else (250,232,222), dark if done else accent)
        check(name, f"manager row {i+1} {'restore' if done else 'edit'}", (760, y+50, 46, 26), dark, tolerance=1.0)
        check(name, f"manager row {i+1} delete", (810, y+50, 46, 26), dark, tolerance=1.0)
        pill(name, f"manager row {i+1} lead", (256, y+33, 160, 24), (239,234,225), dark)
        if not done and i in (0, 1, 3):
            pill(name, f"manager row {i+1} repeat", (256, y+33, 160, 24), (226,240,235), dark)

for name in ("03_manager_active.png", "09_manager_completed.png", "24_font_manager.png", "27_manager_undated.png"):
    manager_toggle(name, f"{name} startup label vs toggle", 30)
    manager_toggle(name, f"{name} sound label vs toggle", 144)

# Editor: selected short options and action buttons; exclude arrows from glyph measurement.
def editor_box(name, box):
    x, y, w, h = box
    return (x, y + (80 if image(name).height == 692 else 0), w, h)

for name in ("04_editor_new.png", "05_editor_edit.png"):
    check(name, f"{name} repeat", editor_box(name,(30, 275, 283, 42)), dark, region=editor_box(name,(65, 288, 213, 16)))
    check(name, f"{name} lead", editor_box(name,(327, 275, 283, 42)), dark, region=editor_box(name,(362, 288, 213, 16)))
    check(name, f"{name} cancel", editor_box(name,(370, 540, 92, 42)), dark)
    check(name, f"{name} save", editor_box(name,(474, 540, 136, 42)), light)
    check(name, f"{name} date value", editor_box(name,(30, 194, 246, 42)), dark, region=editor_box(name,(36, 206, 205, 18)), tolerance=3)
    check(name, f"{name} time value", editor_box(name,(292, 194, 142, 42)), dark, region=editor_box(name,(298, 206, 110, 18)), tolerance=3)

for name in ("04_editor_new.png", "05_editor_edit.png", "25_editor_undated.png"):
    label = bounds(image(name), editor_box(name,(30, 167, 100, 22)), dark)
    if label:
        check(name, f"{name} undated option vs date heading", (165, label[1], 60, label[3] - label[1]), dark,
              region=editor_box(name,(163, 167, 70, 22)), horizontal=False, tolerance=1.0)
    else:
        print(f"FAIL {name}: missing date heading")
        checks.append(False)

hint = image("04_editor_new.png").crop((460, 33, 610, 53))
hint_contrast = contrast(min(hint.getdata(), key=luminance), hint.getpixel((0, 0)))
hint_readable = hint_contrast >= 4.0
checks.append(hint_readable)
print(f"{'PASS' if hint_readable else 'FAIL'} editor keyboard hint contrast: {hint_contrast:.2f}:1")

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

# English localization: inspect the same control geometry in both modes.
# A two-pixel visual tolerance accounts for Latin ascenders/descenders,
# antialiasing and fractional metrics without accepting visibly shifted labels.
def en(name, label, box, predicate=dark, **kwargs):
    check(name, "English " + label, box, predicate, tolerance=kwargs.pop("tolerance", 2.0), **kwargs)


if (args.snapshots / "30_en_appearance.png").exists():
    for name, width in [("31_en_widget.png", 400), ("37_en_widget_compact.png", 320)]:
        nw = 78 if width == 400 else 68
        nx = width - 18 - nw
        sw = 64 if width == 400 else 40
        en(name, f"widget {width} New", (nx, 15, nw, 30), light)
        en(name, f"widget {width} Pin", (nx-58, 15, 50, 30), accent)
        en(name, f"widget {width} Style", (nx-64-sw, 15, sw, 30))
        en(name, f"widget {width} Manage", (12, 435, 104, 27))
        for i in range(4):
            pill(name, f"English widget {width} countdown {i+1}", (width-145, 136+i*76, 125, 24), (250,232,222), accent)
    en("16_widget_compact_empty.png", "compact Add a reminder", (86, 187, 148, 34), light)

    for name, done in [("32_en_manager.png", False), ("41_en_manager_completed.png", True)]:
        en(name, "manager New reminder", (746, 24, 126, 40), light, region=(748, 34, 122, 20))
        en(name, "manager Pending tab", (28, 101, 138, 34), dark if done else light)
        en(name, "manager Done tab", (174, 101, 122, 34), light if done else dark)
        en(name, "manager Appearance", (244, 605, 100, 34), region=(245, 611, 98, 22))
        en(name, "manager Startup toggle label", (70,605,60,34), region=(70,608,60,26), horizontal=False)
        en(name, "manager Sound toggle label", (184,605,56,34), region=(184,608,56,26), horizontal=False)
        for i in range(1 if done else 4):
            y = 149+100*i
            pill(name, f"English manager badge {i+1}", (710,y+10,148,30), (226,240,235) if done else (250,232,222), dark if done else accent)
            en(name, f"manager row {i+1} {'Restore' if done else 'Edit'}", (760,y+50,46,26), region=(760,y+54,46,18))
            en(name, f"manager row {i+1} Delete", (810,y+50,46,26), region=(810,y+54,46,18))
            if not done:
                pill(name, f"English manager row {i+1} lead", (220,y+33,200,24), (239,234,225), dark)
                if i in (0,1,3):
                    pill(name, f"English manager row {i+1} repeat", (220,y+33,200,24), (226,240,235), dark)

    for name in ("33_en_editor.png", "35_en_editor_undated.png"):
        en(name, f"{name} Cancel", editor_box(name,(370,540,92,42)))
        en(name, f"{name} Save reminder", editor_box(name,(474,540,136,42)), light)
        en(name, f"{name} repeat", editor_box(name,(30,275,283,42)), region=editor_box(name,(65,285,213,22)))
        en(name, f"{name} lead", editor_box(name,(327,275,283,42)), region=editor_box(name,(362,285,213,22)))
        en(name, f"{name} date", editor_box(name,(30,194,246,42)), region=editor_box(name,(36,204,205,22)))
        en(name, f"{name} time", editor_box(name,(292,194,142,42)), region=editor_box(name,(298,204,110,22)))

    if (args.snapshots / "42_en_quick_weekly.png").exists():
        for name in ("42_en_quick_weekly.png", "43_zh_quick_tomorrow.png", "44_zh_quick_invalid.png", "45_zh_quick_weekly.png"):
            check(name, f"{name} quick entry action", (508,100,102,42), accent)
        en("42_en_quick_weekly.png", "weekly repeat label", (30,355,283,42), region=(65,365,213,22))
        en("42_en_quick_weekly.png", "on-time lead", (327,355,283,42), region=(362,365,213,22))
        # No secondary example before a parse, but retain the status area
        # for successful and unsuccessful recognition in both languages.
        for name in ("04_editor_new.png", "33_en_editor.png"):
            ok = bounds(image(name), (30,144,580,22), lambda c: dark(c) or accent(c)) is None
            checks.append(ok)
            print(f"{'PASS' if ok else 'FAIL'} {name} quick entry status blank before parsing")
        for name in ("42_en_quick_weekly.png", "43_zh_quick_tomorrow.png", "44_zh_quick_invalid.png"):
            ok = bounds(image(name), (30,144,580,22), lambda c: dark(c) or accent(c)) is not None
            checks.append(ok)
            print(f"{'PASS' if ok else 'FAIL'} {name} quick entry feedback visible after parsing")

    name = "30_en_appearance.png"
    en(name, "appearance radius+unit", (260,148,76,36), region=(265,155,66,22), tolerance=3)
    for i, channel in enumerate("RGB"):
        en(name, f"appearance {channel}", (260,266+i*48,76,36))
    en(name, "appearance font", (124,414,212,38), region=(155,421,150,24))
    en(name, "appearance language", (124,458,212,34), region=(155,463,150,24))
    en(name, "appearance Reset", (24,514,90,40))
    en(name, "appearance Cancel", (472,514,96,40))
    en(name, "appearance Save", (580,514,120,40), light)

    name = "34_en_calendar.png"
    for label, box in [("previous year",(6,7,32,29)), ("previous month",(40,7,27,29)),
                       ("month heading",(69,7,108,29)), ("next month",(179,7,27,29)),
                       ("next year",(208,7,32,29)), ("Today",(8,211,110,27)), ("Cancel",(128,211,110,27))]:
        en(name, f"calendar {label}", box)
    for i, weekday in enumerate(("Sun","Mon","Tue","Wed","Thu","Fri","Sat")):
        en(name, f"calendar {weekday}", (6+34*i,38,30,23), region=(7+34*i,39,28,21))
    for i in range(42):
        x,y = 6+34*(i%7),62+24*(i//7)
        region = (x+4,y+3,22,17)
        selected = bounds(image(name), region, lambda c: c == (204,90,52)) is not None
        visible = selected or bounds(image(name), region, lambda c: c == (255,253,249)) is not None
        if visible:
            # Narrow glyphs such as 1 have antialiased stems; include faint ink.
            en(name, f"calendar day cell {i+1}{' selected' if selected else ''}", (x,y,30,23), light if selected else lambda c: max(c) < 220, region=region)

    name = "36_en_popup.png"
    by = image(name).height - 60
    en(name, "popup Dismiss", (20,by,94,40))
    en(name, "popup Snooze", (122,by,134,40), accent)
    en(name, "popup Done", (264,by,100,40), light)
    en("40_en_confirm.png", "confirmation Yes", (265,144,104,46))
    en("40_en_confirm.png", "confirmation No", (385,144,104,46))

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
