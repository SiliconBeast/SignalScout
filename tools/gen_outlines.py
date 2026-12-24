#!/usr/bin/env python3
"""Outlines for the SignalOS renderer: the typefaces of the four faces (all OFL) and
our own digits, icons and silhouettes. Everything is drawn from these at any size,
so there are no bitmap fonts or images in the firmware.

  pip install fonttools uharfbuzz skia-pathops svgelements shapely
  python3 tools/gen_outlines.py        writes firmware/lib/ss_gfx/outlines_gen.{h,cpp}
"""
import io, math, os
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools.pens.recordingPen import DecomposingRecordingPen
import uharfbuzz as hb
import shapes
from svgelements import Path as SvgPath, Close, Move

ROOT = os.path.join(os.path.dirname(__file__), '..')
OUT = os.path.join(ROOT, 'firmware/lib/ss_gfx/outlines_gen')
CHARS = [c for c in range(0x20, 0x7F)] + [c for c in range(0xA1, 0x100) if c != 0xAD] + [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026]

# Digits on a 40 x 64 box, icons on 100 x 100. Second element of each icon part: which ink it takes.
DIGITS = {'0':'M0 0H30L40 10V64H10L0 54Z M14 14V50H26V14Z','1':'M4 0H26V64H12V14H4Z','2':'M0 0H30L40 10V34L16 50H40V64H0V44L26 26V14H0Z','3':'M0 0H30L40 10V26L34 32L40 38V54L30 64H0V50H26V39H10V25H26V14H0Z','4':'M0 0H14V26H26V0H40V64H26V40H0Z','5':'M0 0H40V14H14V24H30L40 34V54L30 64H0V50H26V38H0Z','6':'M10 0H40V14H14V24H30L40 34V64H10L0 54V10Z M14 38V50H26V38Z','7':'M0 0H40V18L22 64H6L24 18V14H0Z','8':'M10 0H30L40 10V26L34 32L40 38V54L30 64H10L0 54V38L6 32L0 26V10Z M14 13V25H26V13Z M14 38V51H26V38Z','9':'M10 0H40V54L30 64H0V50H26V40H10L0 30V10Z M14 14V26H26V14Z',':':'M0 14H14V28H0Z M0 40H14V54H0Z','-':'M0 26H26V40H0Z','.':'M0 50H14V64H0Z','\u00b0':'M0 0H24V24H0Z M8 8V16H16V8Z','%':'M0 0H16V16H0Z M24 48H40V64H24Z M28 0H40L12 64H0Z'}
ICONS = [
 ('air', ['M12 88V66H32V88Z M40 88V44H60V88Z M68 88V12H88V88Z']),
 ('bt', ['M0 0H50V100H0Z', 'M20 22H80V38H20Z M20 62H80V78H20Z']),
 ('sweep', ['M0 80H28L50 14L72 80H100V100H0Z']),
 ('go', ['M84 16L58 88L46 54L12 42Z']),
 ('mesh', ['M20 30L27 18L84 50L37 86L29 75L63 50Z', 'M6 6H40V40H6Z M60 33H94V67H60Z M14 60H48V94H14Z']),
 ('sky', ['M0 62H100V100H0Z', 'M22 62A28 28 0 0 1 78 62Z']),
 ('ask', ['M18 18H82V66H54L34 86V66H18Z', 'M34 36H66V48H34Z']),
 ('level', ['M0 50H100V100H0Z', 'M50 32A18 18 0 1 1 49.9 32Z']),
 ('torch', ['M38 78L4 12H96L62 78Z', 'M38 78H62V100H38Z']),
 ('share', ['M10 10H90V90H10Z M24 24V76H76V24Z', 'M38 38H62V62H38Z']),
 ('update', ['M50 82L14 40H36V10H64V40H86Z']),
 ('setup', ['M0 24H100V34H0Z M0 66H100V76H0Z', 'M58 8H80V50H58Z M20 50H42V92H20Z']),
 ('power', ['M0 36H100V100H0Z']),
 ('sos', ['M0 0H50V50H0Z M50 50H100V100H50Z']),
]

def area(c): return sum(c[i][0] * c[(i + 1) % len(c)][1] - c[(i + 1) % len(c)][0] * c[i][1] for i in range(len(c))) / 2
def inside(p, c):
    r = False
    for i in range(len(c)):
        (x0, y0), (x1, y1) = c[i], c[(i + 1) % len(c)]
        if (y0 > p[1]) != (y1 > p[1]) and p[0] < (x1 - x0) * (p[1] - y0) / (y1 - y0) + x0: r = not r
    return r
def orient(cs):  # holes run the other way round, which is what the area rasteriser expects
    out = []
    for i, c in enumerate(cs):
        (ax, ay), (bx, by) = c[0], c[1]; m = ((ax + bx) / 2, (ay + by) / 2)
        depth = sum(inside(m, d) for j, d in enumerate(cs) if j != i)
        if (area(c) > 0) != (depth % 2 == 0): c = c[::-1]
        out.append(c)
    return out
def svg(d, k=10):
    cs = []; cur = []
    for s in SvgPath(d):
        if isinstance(s, Move): cur = [(s.end.x, s.end.y)]; continue
        if isinstance(s, Close):
            cs.append(cur); continue
        if type(s).__name__ == 'Arc':
            for i in range(1, 21): p = s.point(i / 20); cur.append((p.x, p.y))
        else: cur.append((s.end.x, s.end.y))
    r = []
    for c in cs:
        q = []
        for p in c:
            v = (round(p[0] * k), round(p[1] * k))
            if not q or q[-1] != v: q.append(v)
        if q[0] == q[-1]: q.pop()
        r.append(q)
    return orient(r)
def quad(p0, p1, p2, tol=1.1):
    d = math.hypot(p0[0] - 2 * p1[0] + p2[0], p0[1] - 2 * p1[1] + p2[1]) / 4
    n = max(1, math.ceil(math.sqrt(d / tol))); return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0], (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1]) for t in (i / n for i in range(1, n + 1))]
def glyph(gs, name):
    pen = DecomposingRecordingPen(gs); gs[name].draw(pen); cs = []; cur = []
    for op, a in pen.value:
        if op == 'moveTo': cur = [a[0]]
        elif op == 'lineTo': cur.append(a[0])
        elif op == 'qCurveTo':
            pts = list(a)
            if pts[-1] is None: # contour without on-curve points
                pts = pts[:-1]; s = ((pts[-1][0] + pts[0][0]) / 2, (pts[-1][1] + pts[0][1]) / 2); cur = [s]; pts.append(s)
            for i in range(len(pts) - 1):
                e = pts[-1] if i == len(pts) - 2 else ((pts[i][0] + pts[i + 1][0]) / 2, (pts[i][1] + pts[i + 1][1]) / 2)
                cur += quad(cur[-1], pts[i], e)
        elif op in ('closePath', 'endPath'):
            q = []
            for p in cur:
                v = (round(p[0]), round(-p[1]))
                if not q or q[-1] != v: q.append(v)
            if len(q) > 1 and q[0] == q[-1]: q.pop()
            if len(q) > 2: cs.append(q)
    return cs

pts = []  # flat int16 list for our own drawings; a path = (offset, contours)
def emit(cs, to=None):
    to = pts if to is None else to; off = len(to)
    for c in cs:
        to.append(len(c))
        for x, y in c: to.extend((x, y))
    return off, len(cs)
# file, axes, extra space between letters, what uses it
FACES = [('Archivo', {'wght': 600, 'wdth': 100}, 0, 'F_TEXT'), ('Archivo', {'wght': 800, 'wdth': 100}, 0, 'F_BOLD'), ('Bricolage', {'wght': 700, 'wdth': 100, 'opsz': 40}, -22, 'F_SAY'),
         ('MartianMono', {'wght': 700, 'wdth': 75}, 0, 'F_MONO'), ('Outfit', {'wght': 600}, 0, 'F_ROUND'), ('Outfit', {'wght': 800}, 0, 'F_ROUNDB')]
fonts = []
for name, axes, track, _ in FACES:
    f = instancer.instantiateVariableFont(TTFont(os.path.join(ROOT, f'assets/fonts/{name}-VF.ttf')), axes, overlap=instancer.OverlapMode.REMOVE)
    gs, cm, hm = f.getGlyphSet(), f.getBestCmap(), f['hmtx']; g = []; own = []
    for c in CHARS:
        n = cm.get(c, '.notdef'); o, k = emit(orient(glyph(gs, n)) if c != 0x20 and c != 0xA0 else [], own); g.append((c, o, k, hm[n][0] + track))
    b = io.BytesIO(); f.save(b); hf = hb.Font(hb.Face(b.getvalue())); kern = []
    def adv(s):
        u = hb.Buffer(); u.add_str(s); u.guess_segment_properties(); hb.shape(hf, u, {'liga': False, 'kern': True}); return sum(p.x_advance for p in u.glyph_positions)
    single = {c: adv(chr(c)) for c in range(0x20, 0x7F)}
    for a in range(0x21, 0x7F):
        for z in range(0x21, 0x7F):
            k = adv(chr(a) + chr(z)) - single[a] - single[z]
            if abs(k) >= 12: kern.append((a << 8 | z, max(-127, min(127, k))))
    assert len(own) < 65536 and f['head'].unitsPerEm == 1000
    fonts.append((g, kern, f['hhea'].ascent, -f['hhea'].descent, own))
digits = [(c, *emit(svg(d))) for c, d in DIGITS.items()]
icons = [(n, [emit(svg(d)) for d in ds]) for n, ds in ICONS]
arrow = emit(svg('M0 -46L34 34L0 16L-34 34Z'))
sil = list(shapes.SOLID); assert sil[:len(ICONS)] == [n for n, _ in ICONS]
solid = [emit(orient(shapes.solid(k))) for k in sil]; over = [emit([shapes.over(k)]) for k in sil]
STROKED = '0123456789:-.\u00b0'
cutd = [(*emit(q[0]), q[1]) for q in map(shapes.cut_digit, STROKED)]; pend = [(*emit(q[0]), q[1]) for q in map(shapes.pen_digit, STROKED)]; assert len(pts) < 65536

HEAD = '// Generated by tools/gen_outlines.py. Letters: Archivo, Bricolage Grotesque, Martian Mono, Outfit (SIL Open Font License, assets/fonts). Digits, icons and shapes: Signal Scout.\n'
with open(OUT + '.h', 'w') as h:
    h.write(HEAD + '#pragma once\n#include <stdint.h>\nnamespace ss { namespace gfx {\n'
            'struct Path { uint16_t off; uint8_t contours; };\nstruct Glyph { uint16_t code, off, adv; uint8_t contours; };\nstruct Kern { uint16_t pair; int8_t k; };\n'
            'struct Font { const Glyph* g; const Kern* k; const int16_t* pts; uint16_t n, nk; int16_t asc, desc; }; // 1000 units per em\n'
            'struct Stroke { Path p; uint16_t adv; }; // centre lines, 1000 units high, standing on 0\n'
            'enum FontId : uint8_t { ' + ', '.join(f[3] for f in FACES) + ', F_COUNT }; // Hoist and shared: TEXT, BOLD. Sentence: SAY. Traces: MONO. Ember: ROUND, ROUNDB\n'
            'extern const int16_t POINTS[];\nextern const Font FONTS[F_COUNT];\n'
            'extern const Path DIGIT_PATHS[]; extern const char* const DIGIT_CHARS;\nextern const Path ICON_PATHS[][2]; extern const Path ARROW;\n'
            'extern const char* const STROKE_CHARS; extern const Stroke CUT_DIGITS[], PEN_DIGITS[]; // Traces, Ember\n'
            'enum Icon : uint8_t { ' + ', '.join('IC_' + n.upper() for n, _ in icons) + ', IC_COUNT, IC_NONE = 255 };\n'
            '// silhouettes: the first ones match the icons\nenum Sil : uint8_t { ' + ', '.join('SIL_' + k.upper() + (' = IC_COUNT' if i == len(icons) else '') for i, k in enumerate(sil) if i >= len(icons)) + ', SIL_COUNT };\n'
            'extern const Path SOLIDS[SIL_COUNT], OVER[SIL_COUNT]; // filled on a 100 x 100 box; one line standing on 0\n}}\n')
with open(OUT + '.cpp', 'w') as o:
    o.write(HEAD + '#include "outlines_gen.h"\nnamespace ss { namespace gfx {\n')
    def table(name, v):
        o.write(f'{name}[] = {{\n')
        for i in range(0, len(v), 32): o.write(','.join(map(str, v[i:i + 32])) + ',\n')
        o.write('};\n')
    table('const int16_t POINTS', pts)
    for i, (g, k, _, _, own) in enumerate(fonts):
        table(f'static const int16_t P{i}', own)
        o.write(f'static const Glyph G{i}[] = {{' + ','.join('{%d,%d,%d,%d}' % (c, off, a, n) for c, off, n, a in g) + '};\n')
        o.write(f'static const Kern K{i}[] = {{' + ','.join('{%d,%d}' % p for p in k or [(0, 0)]) + '};\n')
    o.write('const Font FONTS[F_COUNT] = {' + ', '.join(f'{{G{i}, K{i}, P{i}, {len(g)}, {len(k)}, {a}, {d}}}' for i, (g, k, a, d, _) in enumerate(fonts)) + '};\n')
    esc = lambda s: s.replace('\u00b0', 'o')  # 'o' stands for the degree sign
    pl = lambda v: ','.join(f'{{{a},{b}}}' for a, b in v); st = lambda v: ','.join(f'{{{{{a},{b}}},{w}}}' for a, b, w in v)
    o.write(f'const char* const DIGIT_CHARS = "{esc("".join(d[0] for d in digits))}";\nconst Path DIGIT_PATHS[] = {{' + pl(d[1:] for d in digits) + '};\n')
    o.write(f'const char* const STROKE_CHARS = "{esc(STROKED)}";\nconst Stroke CUT_DIGITS[] = {{{st(cutd)}}};\nconst Stroke PEN_DIGITS[] = {{{st(pend)}}};\n')
    o.write('const Path ICON_PATHS[][2] = {' + ','.join('{' + pl((ps + [(0, 0)])[:2]) + '}' for _, ps in icons) + f'}};\nconst Path ARROW = {{{arrow[0]},{arrow[1]}}};\n')
    o.write(f'const Path SOLIDS[SIL_COUNT] = {{{pl(solid)}}};\nconst Path OVER[SIL_COUNT] = {{{pl(over)}}};\n}}}}\n')
print('own points', len(pts)); [print(n, x, len(f[4]), 'kern', len(f[1]), 'KB', round((len(f[4]) * 2 + len(f[0]) * 8 + len(f[1]) * 4) / 1024)) for (n, x, *_), f in zip(FACES, fonts)]
