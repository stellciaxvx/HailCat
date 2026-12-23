#!/usr/bin/env python3
"""Convert a TrueType/OpenType font into Adafruit-GFX GFXfont tables for TFT_eSPI.

    python3 tools/ttf2gfxfont.py <font.ttf> --size <pt> --name <Prefix> [options]

Emits three C symbols in the style of the Adafruit GFX fonts that ship with TFT_eSPI:

    const uint8_t  <Prefix>Bitmaps[] PROGMEM = { ... };   // 1bpp, MSB first
    const GFXglyph <Prefix>Glyphs[]  PROGMEM = { ... };   // one per char 0x20..0x7E
    const GFXfont  <Prefix>          PROGMEM = { ... };

Conventions, all matched against the reference fonts in
.pio/libdeps/*/TFT_eSPI/Fonts/GFXFF/ (FreeSans9pt7b, 12pt7b, 18pt7b) which were produced
by Adafruit's fontconvert:

  * The em is rendered at 2 * size pixels.  FreeSans has upem 1000; at --size 9 its '!'
    is 2x13 px with yOffset -12 and its space advances 5 px, which only works out if the
    em is 18 px.  Same factor for 12 and 18 pt.
  * Glyph bitmap rows are packed continuously (no per-row padding), MSB first, and each
    glyph starts on a byte boundary.  In FreeSans9pt7b the offsets advance by exactly
    ceil(width * height / 8).
  * yOffset is the offset from the baseline up to the glyph's top row, so it is negative
    for every glyph that sits above the baseline.
  * The glyph box is the outline's control box rounded outward to whole pixels
    (floor the top-left, ceil the bottom-right), which is what FreeType hands the
    renderer.
  * yAdvance is (hhea ascender - descender + lineGap) scaled to pixels.
  * Rasterisation is a scanline fill with 8x vertical supersampling and fractional
    horizontal coverage, filled by the non-zero winding rule (FreeType's rule), then
    thresholded at THRESHOLD coverage.  Requires fontTools only.

Run it with an interpreter that has fontTools installed (on this machine that is
/usr/bin/python3; the PlatformIO venv does not carry it).
"""

import argparse
import math
import os
import re
import sys

try:
    from fontTools.ttLib import TTFont
except ImportError:  # pragma: no cover - environment guard
    sys.exit("fontTools is required: run this with an interpreter that has it "
             "(e.g. /usr/bin/python3 -m pip show fonttools)")

from fontTools.pens.basePen import BasePen
from fontTools.pens.transformPen import TransformPen

FIRST_CHAR = 0x20
LAST_CHAR = 0x7E
SUPERSAMPLE = 8
# Coverage a pixel needs before it is set. Adafruit's fontconvert uses 50%, which is right
# for an ordinary text face but erases a hairline display font: NeueZierSchrift (the
# calibration face, since removed from assets/fonts) has strokes about 1px wide at a 90px
# em, so at 50% whole characters round to nothing (9pt: 18 of 95 glyphs empty, including
# '.' ',' '-' '/' ':' '<' '>' and the brackets, so "BUILDING..." lost its dots). 25%
# recovered 11pt and 16pt but still left ',' '.' ':' empty at 9pt; 15% is the lowest value
# at which every character the font contains renders at all three sizes, for about 1.3 KB
# of bitmap data over the 50% tables.
THRESHOLD = 0.15


# ── outline collection ─────────────────────────────────────────────────────

class ContourPen(BasePen):
    """Flattens a glyph outline into device-space polygons."""

    def __init__(self, glyphSet, transform, curve_steps=8):
        super().__init__(glyphSet)
        self.contours = []
        self._cur = None
        self._t = transform
        self._steps = curve_steps

    def _dev(self, pt):
        x, y = self._t.transformPoint(pt)
        return (x, y)

    def _moveTo(self, pt):
        self._cur = [self._dev(pt)]
        self.contours.append(self._cur)

    def _lineTo(self, pt):
        self._cur.append(self._dev(pt))

    def _qCurveToOne(self, p1, p2):
        p0 = self._cur[-1]
        c1 = self._dev(p1)
        p2 = self._dev(p2)
        for i in range(1, self._steps + 1):
            t = i / self._steps
            mt = 1 - t
            x = mt * mt * p0[0] + 2 * mt * t * c1[0] + t * t * p2[0]
            y = mt * mt * p0[1] + 2 * mt * t * c1[1] + t * t * p2[1]
            self._cur.append((x, y))

    def _curveToOne(self, p1, p2, p3):
        p0 = self._cur[-1]
        c1 = self._dev(p1)
        c2 = self._dev(p2)
        p3 = self._dev(p3)
        for i in range(1, self._steps + 1):
            t = i / self._steps
            mt = 1 - t
            x = (mt ** 3 * p0[0] + 3 * mt * mt * t * c1[0]
                 + 3 * mt * t * t * c2[0] + t ** 3 * p3[0])
            y = (mt ** 3 * p0[1] + 3 * mt * mt * t * c1[1]
                 + 3 * mt * t * t * c2[1] + t ** 3 * p3[1])
            self._cur.append((x, y))

    def _closePath(self):
        self._cur = None

    def _endPath(self):
        self._cur = None


def glyph_contours(font, glyph_set, glyph_name, scale):
    """Device-space contours for one glyph (y down, baseline at y=0)."""
    pen = ContourPen(glyph_set, _FlipScale(scale))
    glyph_set[glyph_name].draw(pen)
    return [c for c in pen.contours if len(c) > 1]


class _FlipScale:
    """Uniform scale with y flipped so the baseline sits at y = 0, y down."""

    def __init__(self, scale):
        self.scale = scale

    def transformPoint(self, pt):
        return (pt[0] * self.scale, -pt[1] * self.scale)


# ── rasterisation ──────────────────────────────────────────────────────────

def rasterise(contours, x0, y0, width, height):
    """Coverage per pixel of the box [x0, x0+width) x [y0, y0+height), row-major.

    Scanline fill, non-zero winding, SUPERSAMPLE sub-scanlines per row and fractional
    horizontal coverage, so a pixel is on when the outline covers at least half of it.
    """
    cov = [0.0] * (width * height)
    edges = []
    for contour in contours:
        for (ax, ay), (bx, by) in zip(contour, contour[1:] + contour[:1]):
            if ay != by:
                edges.append((ax, ay, bx, by))

    for row in range(height):
        for sub in range(SUPERSAMPLE):
            y = y0 + row + (sub + 0.5) / SUPERSAMPLE
            crossings = []
            for (ax, ay, bx, by) in edges:
                if (ay <= y < by) or (by <= y < ay):
                    t = (y - ay) / (by - ay)
                    crossings.append((ax + t * (bx - ax), 1 if by > ay else -1))
            if not crossings:
                continue
            crossings.sort()
            wind = 0
            weight = 1.0 / SUPERSAMPLE
            for i in range(len(crossings) - 1):
                wind += crossings[i][1]
                if wind:
                    _add_span(cov, row * width, width, x0,
                              crossings[i][0], crossings[i + 1][0], weight)
    return cov


def _add_span(cov, base, width, x0, xa, xb, weight):
    """Add `weight` coverage to the pixels of row `base` between xa and xb (device x)."""
    a = xa - x0
    b = xb - x0
    if b <= 0 or a >= width:
        return
    a = max(a, 0.0)
    b = min(b, float(width))
    ia = int(a)
    ib = int(b)
    if ia == ib:
        cov[base + ia] += (b - a) * weight
        return
    cov[base + ia] += (ia + 1 - a) * weight
    for i in range(ia + 1, ib):
        cov[base + i] += weight
    if ib < width:
        cov[base + ib] += (b - ib) * weight


# ── font conversion ────────────────────────────────────────────────────────

def _fix_loca(font, path):
    """Truncate an over-long `loca` index before anything touches `glyf`.

    Some older fonts declare more `loca` entries than `maxp.numGlyphs` (a 2009-vintage
    display face declared 81 entries for 79 glyphs). fontTools slices `glyf` using `loca`,
    so the surplus entries walk past the end of the table and decompilation fails with
    "not enough 'glyf' table data". The outlines are intact, only the index is
    over-long, so truncating it to the declared glyph count is enough. CFF fonts have no
    `loca` table and are left alone.
    """
    if "loca" not in font or "maxp" not in font:
        return
    num_glyphs = font["maxp"].numGlyphs
    loca = font["loca"].locations
    if len(loca) != num_glyphs + 1:
        font["loca"].locations = loca[: num_glyphs + 1]
        print(f'[ttf2gfxfont] WARNING: {os.path.basename(path)} declares {len(loca)} '
              f'loca entries for {num_glyphs} glyphs; truncated to {num_glyphs + 1}')


def convert(path, size, prefix):
    font = TTFont(path, fontNumber=0)
    _fix_loca(font, path)
    upem = font['head'].unitsPerEm
    cmap = font.getBestCmap()
    glyph_set = font.getGlyphSet()
    hmtx = font['hmtx']
    scale = 2.0 * size / upem          # see the module docstring

    glyphs = []
    bitmap = bytearray()

    for code in range(FIRST_CHAR, LAST_CHAR + 1):
        name = cmap.get(code)
        if name is None:
            # Unmapped code point. FreeType's FT_Get_Char_Index returns glyph 0, and
            # fontconvert renders that, so a missing character still advances by the
            # .notdef advance instead of silently closing up.
            name = font.getGlyphOrder()[0]

        advance = hmtx[name][0]
        contours = glyph_contours(font, glyph_set, name, scale)

        if code == 0x20 or not contours:
            # Adafruit emits a 1x1 placeholder for the space glyph so the entry is not
            # empty; it carries the real advance.
            w = h = 1
            bits = [0]
            x_off = 0
            y_off = 0
        else:
            xs = [p[0] for c in contours for p in c]
            ys = [p[1] for c in contours for p in c]
            x0, x1 = math.floor(min(xs)), math.ceil(max(xs))
            y0, y1 = math.floor(min(ys)), math.ceil(max(ys))
            w, h = x1 - x0, y1 - y0
            cov = rasterise(contours, x0, y0, w, h)
            bits = [1 if c >= THRESHOLD else 0 for c in cov]
            # Trim to the pixels the threshold actually sets: the drawn result is
            # identical (those rows and columns were blank) and the tables are smaller.
            bits, x_off, y_off, w, h = _trim(bits, w, h, x0, y0)

        glyphs.append({'off': len(bitmap), 'w': w, 'h': h,
                       'xa': int(round(advance * scale)), 'xo': x_off, 'yo': y_off})
        bitmap.extend(_pack(bits))

    hhea = font['hhea']
    y_advance = int(round((hhea.ascender - hhea.descender + hhea.lineGap) * scale))
    return glyphs, bitmap, y_advance


def _trim(bits, w, h, x0, y0):
    """Drop blank rows and columns; returns bits, xOffset, yOffset, width, height."""
    rows = [r for r in range(h) if any(bits[r * w:(r + 1) * w])]
    if not rows:
        return [0], x0, y0, 1, 1          # nothing drawn: keep a 1x1 placeholder
    cols = [c for c in range(w) if any(bits[r * w + c] for r in rows)]
    r0, r1, c0, c1 = rows[0], rows[-1], cols[0], cols[-1]
    out = [bits[r * w + c] for r in range(r0, r1 + 1) for c in range(c0, c1 + 1)]
    return out, x0 + c0, y0 + r0, c1 - c0 + 1, r1 - r0 + 1


def _pack(bits):
    """Pack one glyph's bits MSB first, rows continuously, padded to a whole byte."""
    out = bytearray()
    acc = 0
    n = 0
    for bit in bits:
        acc = (acc << 1) | bit
        n += 1
        if n == 8:
            out.append(acc)
            acc = 0
            n = 0
    if n:
        out.append(acc << (8 - n))
    return out


# ── C output ───────────────────────────────────────────────────────────────

CPP_HEAD = """// ═══════════════════════════════════════════════════════════════════════════
// HailCat {title} font tables — generated by tools/ttf2gfxfont.py
// Source: {src}
// Do not edit by hand: re-run the converter instead.
// ═══════════════════════════════════════════════════════════════════════════
"""

H_HEAD = """#ifndef {guard}
#define {guard}

// ═══════════════════════════════════════════════════════════════════════════
// HailCat {title} font — Adafruit-GFX tables for tft.setFreeFont()
// Generated by tools/ttf2gfxfont.py from {src}
// ═══════════════════════════════════════════════════════════════════════════

#include <TFT_eSPI.h>
"""


def emit_bitmaps(name, bitmap):
    lines = [f'const uint8_t {name}Bitmaps[] PROGMEM = {{']
    for i in range(0, len(bitmap), 12):
        chunk = ', '.join(f'0x{b:02X}' for b in bitmap[i:i + 12])
        lines.append('  ' + chunk + (',' if i + 12 < len(bitmap) else ''))
    lines.append('};')
    return '\n'.join(lines)


def emit_glyphs(name, glyphs):
    lines = [f'const GFXglyph {name}Glyphs[] PROGMEM = {{']
    for i, g in enumerate(glyphs):
        ch = chr(FIRST_CHAR + i)
        label = ch if ch not in ('\\', "'") else {'\\': 'backslash', "'": 'quote'}[ch]
        sep = ',' if i < len(glyphs) - 1 else ' '
        lines.append(f"  {{ {g['off']:5d}, {g['w']:3d}, {g['h']:3d}, {g['xa']:3d},"
                     f" {g['xo']:4d}, {g['yo']:4d} }}{sep} // 0x{FIRST_CHAR + i:02X} '{label}'")
    lines.append('};')
    return '\n'.join(lines)


def emit_font(name, y_advance):
    return (f'const GFXfont {name} PROGMEM = {{\n'
            f'  (uint8_t  *){name}Bitmaps,\n'
            f'  (GFXglyph *){name}Glyphs,\n'
            f'  0x{FIRST_CHAR:02X}, 0x{LAST_CHAR:02X}, {y_advance} }};')


def cpp_block(prefix, glyphs, bitmap, y_advance):
    return '\n'.join((emit_bitmaps(prefix, bitmap),
                      '',
                      emit_glyphs(prefix, glyphs),
                      '',
                      emit_font(prefix, y_advance)))


# ── debug rendering ────────────────────────────────────────────────────────

def ascii_art(glyphs, bitmap, chars):
    out = []
    for ch in chars:
        i = ord(ch) - FIRST_CHAR
        if i < 0 or i >= len(glyphs):
            continue
        g = glyphs[i]
        out.append(f"'{ch}'  w={g['w']} h={g['h']} xAdvance={g['xa']}"
                   f" xOffset={g['xo']} yOffset={g['yo']}")
        bits = []
        for n in range(g['w'] * g['h']):
            byte = bitmap[g['off'] + (n >> 3)]
            bits.append((byte >> (7 - (n & 7))) & 1)
        for row in range(g['h']):
            line = ''.join('#' if bits[row * g['w'] + col] else '.'
                           for col in range(g['w']))
            out.append('   |' + line + '|')
        out.append('')
    return '\n'.join(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('font', help='TrueType/OpenType file')
    ap.add_argument('--size', type=float, required=True,
                    help='nominal point size; the em is rendered at 2x this many pixels')
    ap.add_argument('--name', required=True, help='C symbol prefix, e.g. Foo_Regular10pt7b')
    ap.add_argument('--out', default='src', help='output directory (default: src)')
    ap.add_argument('--file', default=None,
                    help='output basename without extension (default: --name lowercased '
                         'with the size suffix and its separator stripped, so '
                         'Foo_Regular9pt7b -> foo)')
    ap.add_argument('--append', action='store_true',
                    help='append to an existing file instead of rewriting it')
    ap.add_argument('--debug', action='store_true', help='render sample glyphs as ASCII art')
    ap.add_argument('--debug-chars', default='Ag!MWx')
    args = ap.parse_args()

    glyphs, bitmap, y_advance = convert(args.font, args.size, args.name)

    base = args.file or re.sub(r'_?Regular[\d.]+pt7b_?$', '', args.name).strip('_').lower()
    os.makedirs(args.out, exist_ok=True)
    cpp_path = os.path.join(args.out, base + '.cpp')
    h_path = os.path.join(args.out, base + '.h')
    guard = re.sub(r'\W', '_', base.upper()) + '_H'
    src_name = os.path.basename(args.font)

    if args.append and os.path.exists(cpp_path):
        with open(cpp_path) as fh:
            body = fh.read()
        with open(cpp_path, 'w') as fh:
            fh.write(body.rstrip('\n') + '\n\n'
                     + cpp_block(args.name, glyphs, bitmap, y_advance) + '\n')
    else:
        with open(cpp_path, 'w') as fh:
            fh.write(f'#include "{base}.h"\n\n')
            fh.write(CPP_HEAD.format(title=args.name, src=src_name))
            fh.write('\n' + cpp_block(args.name, glyphs, bitmap, y_advance) + '\n')

    if args.append and os.path.exists(h_path):
        with open(h_path) as fh:
            hdr = fh.read()
        block = (f'\n// ── {args.size:g}pt {src_name} ({args.name}) ──\n'
                 f'extern const uint8_t {args.name}Bitmaps[];\n'
                 f'extern const GFXglyph {args.name}Glyphs[];\n'
                 f'extern const GFXfont {args.name};\n')
        hdr = hdr.replace('\n#endif', block + '\n#endif')
        with open(h_path, 'w') as fh:
            fh.write(hdr)
    else:
        with open(h_path, 'w') as fh:
            fh.write(H_HEAD.format(guard=guard, title=args.name, src=src_name))
            fh.write(f'\n// ── {args.size:g}pt {src_name} ({args.name}) ──\n'
                     f'extern const uint8_t {args.name}Bitmaps[];\n'
                     f'extern const GFXglyph {args.name}Glyphs[];\n'
                     f'extern const GFXfont {args.name};\n\n#endif // {guard}\n')

    print(f'{args.name}: {len(glyphs)} glyphs, {len(bitmap)} bitmap bytes, '
          f'yAdvance {y_advance}, scale {2.0 * args.size:.1f}px em')
    print(f'  wrote {cpp_path}, {h_path}')
    if args.debug:
        print(ascii_art(glyphs, bitmap, args.debug_chars))


if __name__ == '__main__':
    main()
