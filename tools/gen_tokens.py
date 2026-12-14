#!/usr/bin/env python3
"""Turns design/tokens.json (W3C DTCG format 2025.10) into src/ui/harc_tokens.h.

It also checks the tokens: every value must be valid for its type, every
alias must resolve, and every pair of colours that VibeType puts text or
controls on must meet its WCAG 2.2 contrast minimum. Colours that carry
meaning on their own (the finger colours, the key heatmap) must also stay
apart for people with protanopia, deuteranopia or tritanopia (STD-CIE).

    python3 tools/gen_tokens.py           write the header
    python3 tools/gen_tokens.py --check   fail if the header is out of date
                                          or a check fails (CI)
"""
import itertools
import json
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "design", "tokens.json")
OUT = os.path.join(ROOT, "src", "ui", "harc_tokens.h")

# (foreground, background, minimum, why). A background may be a list: the
# colours are composited from the first (opaque) to the last.
CONTRAST = [
    ("color.label", ["color.bg"], 4.5, "body text (WCAG 1.4.3)"),
    ("color.label", ["color.surface-2"], 4.5, "body text on raised content"),
    ("color.label-2", ["color.bg"], 4.5, "secondary text"),
    ("color.label-2", ["color.surface-2"], 4.5, "secondary text on raised content"),
    ("color.label-3", ["color.bg"], 4.5, "captions and placeholders"),
    ("color.label-3", ["color.surface-2"], 4.5, "placeholders in fields"),
    ("color.on-tint", ["color.tint"], 4.5, "text on the filled button"),
    ("color.label", ["color.red-fill"], 4.5, "text on the destructive button"),
    ("color.red", ["color.surface"], 4.5, "error text"),
    ("color.green", ["color.surface"], 4.5, "success text"),
    ("color.orange", ["color.surface"], 4.5, "warning text"),
    ("color.blue", ["color.surface"], 4.5, "information text"),
    ("color.label", ["color.surface", "material.lens.tint", "material.lens.fill"], 4.5,
     "text on a lens"),
    ("color.focus", ["color.bg"], 3.0, "focus ring (WCAG 1.4.11, 2.4.13)"),
    ("color.focus", ["color.surface"], 3.0, "focus ring on a card"),
    ("color.label", ["color.surface", "material.lens.fill-strong"], 3.0,
     "switch thumb on the off track (WCAG 1.4.11)"),
    ("color.tint", ["color.surface"], 3.0, "switch on track against its card"),
    ("finger.pinky", ["color.surface-2"], 3.0, "finger colour on a key"),
    ("finger.ring", ["color.surface-2"], 3.0, "finger colour on a key"),
    ("finger.middle", ["color.surface-2"], 3.0, "finger colour on a key"),
    ("finger.index", ["color.surface-2"], 3.0, "finger colour on a key"),
    ("finger.thumb", ["color.surface-2"], 3.0, "finger colour on a key"),
    ("color.on-tint", ["finger.pinky"], 4.5, "key label on a finger colour"),
    ("color.on-tint", ["finger.ring"], 4.5, "key label on a finger colour"),
    ("color.on-tint", ["finger.middle"], 4.5, "key label on a finger colour"),
    ("color.on-tint", ["finger.index"], 4.5, "key label on a finger colour"),
    ("color.on-tint", ["finger.thumb"], 4.5, "key label on a finger colour"),
]

TYPES = {"color", "dimension", "duration", "cubicBezier", "fontFamily", "fontWeight",
         "number", "shadow", "typography"}


class TokenError(Exception):
    pass


def walk(node, path, inherited, out):
    """Collects every token as (path, type, value, description)."""
    if not isinstance(node, dict):
        raise TokenError(f"{'.'.join(path)}: a group or token must be an object")
    t = node.get("$type", inherited)
    if "$value" in node:
        if t is None:
            raise TokenError(f"{'.'.join(path)}: no $type here or in a parent group")
        if t not in TYPES:
            raise TokenError(f"{'.'.join(path)}: unknown $type {t}")
        out.append((".".join(path), t, node["$value"], node.get("$description", "")))
        return
    for k, v in node.items():
        if k.startswith("$"):
            continue
        if not re.fullmatch(r"[a-z0-9][a-z0-9-]*", k):
            raise TokenError(f"{'.'.join(path + [k])}: names are lower case, digits and hyphens")
        walk(v, path + [k], t, out)


def resolve(value, tokens, seen=()):
    if isinstance(value, str) and re.fullmatch(r"\{[a-z0-9.-]+\}", value):
        ref = value[1:-1]
        if ref in seen:
            raise TokenError(f"alias loop at {ref}")
        if ref not in tokens:
            raise TokenError(f"alias {value} does not exist")
        return resolve(tokens[ref][1], tokens, seen + (ref,))
    if isinstance(value, dict):
        return {k: resolve(v, tokens, seen) for k, v in value.items()}
    if isinstance(value, list):
        return [resolve(v, tokens, seen) for v in value]
    return value


def check_color(p, v):
    if not isinstance(v, dict) or v.get("colorSpace") != "srgb":
        raise TokenError(f"{p}: colours must be srgb objects")
    c = v.get("components")
    if not (isinstance(c, list) and len(c) == 3 and all(0 <= x <= 1 for x in c)):
        raise TokenError(f"{p}: three components from 0 to 1")
    a = v.get("alpha", 1)
    if not 0 <= a <= 1:
        raise TokenError(f"{p}: alpha from 0 to 1")
    if "hex" in v:
        h = v["hex"]
        rgb = tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))
        if any(abs(rgb[i] - round(c[i] * 255)) > 1 for i in range(3)):
            raise TokenError(f"{p}: hex {h} does not match the components")


def check_dim(p, v):
    if not (isinstance(v, dict) and isinstance(v.get("value"), (int, float)) and
            v.get("unit") in ("px", "rem")):
        raise TokenError(f"{p}: a dimension is {{value, unit: px or rem}}")


def check(p, t, v):
    if t == "color":
        check_color(p, v)
    elif t == "dimension":
        check_dim(p, v)
    elif t == "duration":
        if not (isinstance(v, dict) and v.get("unit") in ("ms", "s") and v.get("value", -1) >= 0):
            raise TokenError(f"{p}: a duration is {{value, unit: ms or s}}")
    elif t == "cubicBezier":
        if not (isinstance(v, list) and len(v) == 4 and 0 <= v[0] <= 1 and 0 <= v[2] <= 1):
            raise TokenError(f"{p}: four numbers, x values from 0 to 1")
    elif t == "fontFamily":
        if not (isinstance(v, str) or (isinstance(v, list) and all(isinstance(x, str) for x in v))):
            raise TokenError(f"{p}: a name or a list of names")
    elif t == "fontWeight":
        if not (isinstance(v, (int, float)) and 1 <= v <= 1000):
            raise TokenError(f"{p}: a weight from 1 to 1000")
    elif t == "number":
        if not isinstance(v, (int, float)):
            raise TokenError(f"{p}: a number")
    elif t == "shadow":
        for layer in v if isinstance(v, list) else [v]:
            for k in ("color", "offsetX", "offsetY", "blur", "spread"):
                if k not in layer:
                    raise TokenError(f"{p}: a shadow needs {k}")
            check_color(p, layer["color"])
            for k in ("offsetX", "offsetY", "blur", "spread"):
                check_dim(p, layer[k])
    elif t == "typography":
        for k in ("fontFamily", "fontSize", "fontWeight", "letterSpacing", "lineHeight"):
            if k not in v:
                raise TokenError(f"{p}: typography needs {k}")
        check_dim(p, v["fontSize"])
        check_dim(p, v["letterSpacing"])


def rgba(v):
    return [round(x * 255) for x in v["components"]] + [round(v.get("alpha", 1) * 255)]


def over(fg, bg):
    a = fg[3] / 255
    return [round(fg[i] * a + bg[i] * (1 - a)) for i in range(3)] + [255]


def luminance(c):
    def ch(x):
        x /= 255
        return x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4
    return 0.2126 * ch(c[0]) + 0.7152 * ch(c[1]) + 0.0722 * ch(c[2])


def ratio(a, b):
    la, lb = sorted((luminance(a), luminance(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


# Colour vision. Each deficiency is simulated with the severity 1.0 matrix of
# Machado, Oliveira and Fernandes (2009), applied in linear sRGB, and colours
# are compared in OKLab (Ottosson, 2020), where a distance of about 0.02 is
# just noticeable. Colours told apart by colour alone must stay CVD_MIN_DE
# apart under every simulation.
CVD = {
    "protanopia": [[0.152286, 1.052583, -0.204868], [0.114503, 0.786281, 0.099216],
                   [-0.003882, -0.048116, 1.051998]],
    "deuteranopia": [[0.367322, 0.860646, -0.227968], [0.280085, 0.672501, 0.047413],
                     [-0.011820, 0.042940, 0.968881]],
    "tritanopia": [[1.255528, -0.076749, -0.178779], [-0.078411, 0.930809, 0.147602],
                   [0.004733, 0.691367, 0.303900]],
}
CVD_MIN_DE = 0.05
# Told apart by colour: the finger colours on the practice keyboard.
CVD_SETS = [("finger colours", ["finger.pinky", "finger.ring", "finger.middle", "finger.index",
                                "finger.thumb"])]
# Read as "more" or "less": the key heatmap, a mix from the key colour to the
# tint (ui.c, ui_keyboard_heat). It must get steadily lighter or darker.
CVD_RAMPS = [("key heatmap", "color.surface-2", "color.tint")]


def to_linear(x):
    return x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4


def oklab(lin):
    r, g, b = lin
    lms = (0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b,
           0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b,
           0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b)
    l, m, s = (math.copysign(abs(x) ** (1 / 3), x) for x in lms)
    return (0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
            1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s)


def seen(c255, matrix):
    """OKLab of an sRGB colour (0-255) as seen with a deficiency (None: normal)."""
    lin = [to_linear(x / 255) for x in c255[:3]]
    if matrix:
        lin = [min(1.0, max(0.0, sum(matrix[i][j] * lin[j] for j in range(3)))) for i in range(3)]
    return oklab(lin)


def check_colour_vision(resolved):
    failed = 0
    print(f"Colour vision (Machado et al. 2009, OKLab distance, needs {CVD_MIN_DE}):")
    for name, paths in CVD_SETS:
        cols = {p: rgba(resolved[p][1]) for p in paths}
        for vision, matrix in [("normal", None)] + list(CVD.items()):
            pts = {p: seen(c, matrix) for p, c in cols.items()}
            de, a, b = min((math.dist(pts[a], pts[b]), a, b)
                           for a, b in itertools.combinations(paths, 2))
            ok = de >= CVD_MIN_DE
            failed += not ok
            print(f"  {'ok  ' if ok else 'FAIL'} {de:.3f} {name}, {vision}: closest {a} and {b}")
    for name, lo, hi in CVD_RAMPS:
        a, b = rgba(resolved[lo][1]), rgba(resolved[hi][1])
        steps = [[round(a[i] + (b[i] - a[i]) * t / 20) for i in range(3)] for t in range(21)]
        for vision, matrix in [("normal", None)] + list(CVD.items()):
            light = [seen(c, matrix)[0] for c in steps]
            d = [y - x for x, y in zip(light, light[1:])]
            monotonic = all(x >= 0 for x in d) or all(x <= 0 for x in d)
            span = abs(light[-1] - light[0])
            ok = monotonic and span >= CVD_MIN_DE
            failed += not ok
            print(f"  {'ok  ' if ok else 'FAIL'} {span:.3f} {name}, {vision}: lightness "
                  f"{'changes steadily' if monotonic else 'turns back'} from {lo} to {hi}")
    return failed


def c_name(path):
    return "HARC_" + re.sub(r"[.-]", "_", path).upper()


def fnum(x):
    s = repr(float(x)) + "f"
    return f"({s})" if x < 0 else s  # a negative value is bracketed, so x-N cannot become x--N


def header(tokens):
    lines = [
        "/* Generated by tools/gen_tokens.py from design/tokens.json: do not edit.",
        " * Harc Design tokens (https://harc-design.vercel.app/) for VibeType.",
        " * Colours are packed as VT_RGBA does (red in the low byte); sizes are in",
        " * logical pixels; durations in seconds. */",
        "#ifndef VT_UI_HARC_TOKENS_H",
        "#define VT_UI_HARC_TOKENS_H",
        "",
        "#define HARC_RGBA(r, g, b, a) \\",
        "  ((unsigned)(r) | ((unsigned)(g) << 8) | ((unsigned)(b) << 16) | ((unsigned)(a) << 24))",
        "",
    ]
    for path, (t, v, desc) in tokens.items():
        name = c_name(path)
        doc = f" /* {desc} */" if desc and len(desc) < 70 else ""
        if t == "color":
            r, g, b, a = rgba(v)
            lines.append(f"#define {name} HARC_RGBA(0x{r:02X}, 0x{g:02X}, 0x{b:02X}, 0x{a:02X}){doc}")
        elif t == "dimension":
            lines.append(f"#define {name} {fnum(v['value'])}{doc}")
        elif t == "duration":
            s = v["value"] / 1000 if v["unit"] == "ms" else v["value"]
            lines.append(f"#define {name}_S {fnum(s)}{doc}")
        elif t == "number":
            lines.append(f"#define {name} {fnum(v)}{doc}")
        elif t == "fontWeight":
            lines.append(f"#define {name} {int(v)}")
        elif t == "cubicBezier":
            for i, k in enumerate(("X1", "Y1", "X2", "Y2")):
                lines.append(f"#define {name}_{k} {fnum(v[i])}")
        elif t == "typography":
            lines.append(f"#define {name}_SIZE {fnum(v['fontSize']['value'])}")
            lines.append(f"#define {name}_LINE {fnum(round(v['fontSize']['value'] * v['lineHeight']))}")
            lines.append(f"#define {name}_WEIGHT {int(v['fontWeight'])}")
            lines.append(f"#define {name}_TRACKING {fnum(v['letterSpacing']['value'])}")
        elif t == "shadow":
            for i, layer in enumerate(v if isinstance(v, list) else [v]):
                r, g, b, a = rgba(layer["color"])
                lines.append(f"#define {name}_{i}_COLOR HARC_RGBA(0x{r:02X}, 0x{g:02X}, 0x{b:02X}, 0x{a:02X})")
                for k in ("offsetX", "offsetY", "blur", "spread"):
                    lines.append(f"#define {name}_{i}_{k.upper()} {fnum(layer[k]['value'])}")
        # fontFamily: the window embeds Inter (sans) and uses the system's monospace font
    lines += ["", "#endif", ""]
    return "\n".join(lines)


def main():
    check_only = "--check" in sys.argv[1:]
    with open(SRC, encoding="utf-8") as f:
        doc = json.load(f)
    raw = []
    walk(doc, [], None, raw)
    by_path = {p: (t, v, d) for p, t, v, d in raw}
    if len(by_path) != len(raw):
        raise TokenError("two tokens have the same path")
    resolved = {}
    for p, (t, v, d) in by_path.items():
        rv = resolve(v, by_path)
        check(p, t, rv)
        resolved[p] = (t, rv, d)

    failed = 0
    print(f"{len(resolved)} tokens. Contrast (WCAG 2.2):")
    for fg, bgs, need, why in CONTRAST:
        for name in [fg] + bgs:
            if name not in resolved or resolved[name][0] != "color":
                raise TokenError(f"contrast check names {name}, which is not a colour token")
        bg = rgba(resolved[bgs[0]][1])
        if bg[3] != 255:
            raise TokenError(f"{bgs[0]}: the first background must be opaque")
        for layer in bgs[1:]:
            bg = over(rgba(resolved[layer][1]), bg)
        r = ratio(over(rgba(resolved[fg][1]), bg), bg)
        ok = r >= need
        failed += not ok
        print(f"  {'ok  ' if ok else 'FAIL'} {r:5.2f}:1 (needs {need}) {fg} on {' + '.join(bgs)}: {why}")

    failed += check_colour_vision(resolved)

    text = header(resolved)
    if check_only:
        try:
            with open(OUT, encoding="utf-8") as f:
                current = f.read()
        except FileNotFoundError:
            current = ""
        if current != text:
            print(f"{os.path.relpath(OUT, ROOT)} is out of date: run python3 tools/gen_tokens.py")
            failed += 1
    else:
        with open(OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"wrote {os.path.relpath(OUT, ROOT)}")
    return 1 if failed else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except TokenError as e:
        print(f"design/tokens.json: {e}")
        sys.exit(1)
