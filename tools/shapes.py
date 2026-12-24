"""Our own drawings for Sentence, Traces and Ember: silhouettes on a 100 x 100 box,
the same silhouettes as one open line standing on a baseline, and two sets of digits."""
import math
from shapely.geometry import Polygon, Point, box
from shapely.ops import unary_union
from shapely import affinity as af
from svgelements import Path as SvgPath, Move, Close

def circ(x, y, r): return Point(x, y).buffer(r, quad_segs=9)
def cut(g, x0=0, x1=100): return g.intersection(box(x0, 0, x1, 100))
PERSON = unary_union([circ(50, 26, 24), cut(circ(50, 100, 44))])
def wedge(r): return Polygon([(50, 100), (50 - r, 100 - r), (50 - r, 0), (50 + r, 0), (50 + r, 100 - r)]).intersection(circ(50, 100, r))
FAN = unary_union([wedge(96).difference(circ(50, 100, 70)), wedge(56).difference(circ(50, 100, 31)), wedge(19)]); FAN = af.scale(FAN, .8, .8, origin=(50, 92))
PHONES = unary_union([circ(50, 52, 44).difference(circ(50, 52, 30)).intersection(box(0, 0, 100, 60)), box(6, 50, 20, 62), box(80, 50, 94, 62), box(4, 56, 28, 96).buffer(-3).buffer(3), box(72, 56, 96, 96).buffer(-3).buffer(3)])
SOLID = {  # one per icon, in the order of ICONS in gen_outlines.py, then the extra ones
 'air': FAN, 'bt': PHONES,
 'sweep': Polygon([(10, 100), (34, 8), (76, 8), (100, 100)]),
 'go': Polygon([(50, 0), (94, 96), (50, 66), (6, 96)]),
 'mesh': unary_union([circ(34, 30, 21), cut(circ(34, 100, 34)), circ(76, 48, 15), cut(circ(76, 100, 25), 0, 110)]),
 'sky': unary_union([circ(27, 60, 25), circ(79, 42, 33), circ(100, 72, 24), box(14, 58, 112, 96), circ(16, 78, 18), box(16, 60, 30, 96)]).intersection(box(-4, 0, 128, 96)),
 'ask': unary_union([box(6, 8, 94, 70), Polygon([(26, 60), (26, 100), (56, 66)])]),
 'level': circ(50, 56, 44),
 'torch': Polygon([(2, 6), (98, 6), (66, 66), (66, 100), (34, 100), (34, 66)]),
 'share': unary_union([box(8, 58, 92, 100), box(18, 8, 28, 60), box(72, 8, 82, 60)]),
 'update': Polygon([(34, 4), (66, 4), (66, 48), (96, 48), (50, 100), (4, 48), (34, 48)]),
 'setup': unary_union([circ(50, 100, 34)] + [af.rotate(box(40, 48, 60, 100), a, origin=(50, 100)) for a in (-90, -45, 0, 45, 90)]).intersection(box(-10, 0, 110, 100)),
 'power': unary_union([box(14, 16, 86, 100), box(36, 4, 64, 18)]),
 'sos': PERSON, 'person': PERSON,
 'truck': Polygon([(0, 86), (0, 30), (62, 30), (62, 44), (88, 44), (108, 64), (108, 86)]).union(circ(24, 86, 14)).union(circ(84, 86, 14)),
 'tent': Polygon([(4, 100), (50, 14), (96, 100)]), 'house': Polygon([(12, 100), (12, 50), (0, 50), (50, 6), (100, 50), (88, 50), (88, 100)]),
 'drop': unary_union([circ(50, 66, 34), Polygon([(50, 0), (82, 56), (18, 56)])]), 'card': Polygon([(16, 4), (64, 4), (86, 26), (86, 100), (16, 100)]).difference(unary_union([box(28, 16, 36, 34), box(42, 16, 50, 34), box(56, 16, 64, 34)])), 'sun': cut(circ(50, 100, 50)), 'moon': circ(46, 50, 46).difference(circ(74, 38, 40)),
}
LINE = dict(SOLID, air=unary_union([circ(12, 100, 14), circ(42, 100, 24), circ(92, 100, 44)]).intersection(box(-10, 0, 140, 100)),
 bt=unary_union([box(4, 20, 24, 100), box(36, 55, 52, 100), box(64, 55, 80, 100), box(92, 20, 112, 100)]), person=unary_union([circ(50, 30, 25), box(41, 40, 59, 70), cut(circ(50, 100, 42))]),
 mesh=unary_union([circ(34, 30, 21), box(27, 45, 41, 76), cut(circ(34, 100, 33)), circ(80, 50, 15), box(75, 60, 85, 86), cut(circ(80, 100, 24), 0, 120)]),
 sky=unary_union([circ(28, 72, 28), circ(54, 50, 34), circ(78, 74, 26), box(28, 60, 78, 100)]).intersection(box(0, 0, 110, 100)),
 go=Polygon([(50, 2), (88, 92), (50, 74), (12, 92)]),
 power=unary_union([box(14, 16, 86, 100), box(36, 4, 64, 18)]))
LINE['sos'] = LINE['person']; LINE['card'] = Polygon([(16, 4), (64, 4), (86, 26), (86, 100), (16, 100)])
def arc(x, r, back=False): p = [(x - r * math.cos(i * math.pi / 14), 100 - r * math.sin(i * math.pi / 14)) for i in range(15)]; return p[::-1] if back else p
DRAWN = {'air': arc(62, 62) + arc(62, 38, True) + arc(62, 14),  # out, back and out again along the ground
 'truck': [(0, 100), (0, 24), (62, 24), (62, 40), (90, 40), (112, 64), (112, 100)] + arc(88, 13, True) + arc(26, 13, True)}

def geoms(g): return list(getattr(g, 'geoms', [g]))
def solid(k, r=2.2):  # softened corners; contours in tenths
    g = SOLID[k]; g = g.buffer(-r).buffer(2 * r, quad_segs=5).buffer(-r, quad_segs=5).simplify(.25); out = []
    for p in geoms(g):
        for ring in [p.exterior] + list(p.interiors): out.append([(round(x * 10), round(y * 10)) for x, y in list(ring.coords)[:-1]])
    return out
def _over(g):  # the outline above the baseline, left to right
    c = list(g.exterior.coords)[:-1]; y = max(p[1] for p in c)
    if not g.exterior.is_ccw: c = c[::-1]
    lo = [i for i, p in enumerate(c) if abs(p[1] - y) < .6]
    if len(lo) < 2: i = max(range(len(c)), key=lambda i: c[i][1]); return c[i:] + c[:i + 1], y
    a = min(lo, key=lambda i: c[i][0]); b = max(lo, key=lambda i: c[i][0])
    p = c[a:] + c[:b + 1] if b < a else c[a:b + 1]; q = (c[b:] + c[:a + 1] if a < b else c[b:a + 1])[::-1]
    return (p if min(v[1] for v in p) <= min(v[1] for v in q) else q), y
def over(k):  # one line, up = negative, 0 = baseline
    if k in DRAWN: return [(round(x * 10), round((y - 100) * 10)) for x, y in DRAWN[k]]
    o = []
    for p in sorted(geoms(LINE[k].simplify(.45)), key=lambda p: p.bounds[0]):
        l, y = _over(p); o += [(round(a * 10), round((b - y) * 10)) for a, b in l]
    m = min(p[0] for p in o); return [(x - m, y) for x, y in o]

# Digits as centre lines, one unit high. Traces: cut corners, y up.
CUT = {'0':[[(.15,0),(0,.15),(0,.85),(.15,1),(.45,1),(.6,.85),(.6,.15),(.45,0),(.15,0)]],'1':[[(.34,0),(.34,1),(.08,.78)]],'2':[[(0,.8),(0,.88),(.13,1),(.47,1),(.6,.86),(.6,.62),(0,0),(.6,0)]],'3':[[(0,1),(.6,1),(.27,.61),(.45,.61),(.6,.46),(.6,.15),(.45,0),(.13,0),(0,.12)]],'4':[[(.45,0),(.45,1),(0,.3),(.62,.3)]],'5':[[(.56,1),(.05,1),(.05,.59),(.45,.59),(.6,.44),(.6,.15),(.45,0),(.13,0),(0,.12)]],'6':[[(.56,.9),(.46,1),(.15,1),(0,.85),(0,.15),(.15,0),(.45,0),(.6,.15),(.6,.44),(.45,.59),(0,.59)]],'7':[[(0,1),(.6,1),(.2,0)]],'8':[[(.13,.55),(0,.68),(0,.87),(.13,1),(.47,1),(.6,.87),(.6,.68),(.47,.55),(.13,.55),(0,.42),(0,.13),(.13,0),(.47,0),(.6,.13),(.6,.42),(.47,.55)]],'9':[[(.04,.1),(.14,0),(.45,0),(.6,.15),(.6,.85),(.45,1),(.15,1),(0,.85),(0,.56),(.15,.41),(.6,.41)]],':':[[(.06,.28),(.06,.31)],[(.06,.68),(.06,.71)]],'-':[[(.04,.48),(.44,.48)]],'.':[[(.04,0),(.04,.03)]],'\u00b0':[[(0,.78),(0,1),(.22,1),(.22,.78),(0,.78)]]}
CUT_ADV = {'1':.58,'-':.68,':':.34,'.':.28,'\u00b0':.42}  # the rest: .84
# Ember: round pens, y down. (width, path)
PEN = {'0':(.66,'M0 .3A.33 .3 0 0 1 .66 .3V.7A.33 .3 0 0 1 0 .7Z'),'1':(.33,'M0 .23L.33 0V1'),'2':(.68,'M0 .26A.32 .27 0 0 1 .64 .28Q.64 .43 .5 .57L.04 1H.68'),'3':(.74,'M.02 0H.68L.33 .4H.44A.3 .3 0 0 1 .44 1H.26Q.08 1 0 .87'),'4':(.84,'M.26 0L0 .67H.84M.6 .34V1'),'5':(.67,'M.62 0H.1L.04 .43H.38A.285 .285 0 0 1 .38 1H.24Q.08 1 0 .88'),'6':(.68,'M.46 0L.09 .5M0 .69A.34 .31 0 1 1 .68 .69A.34 .31 0 1 1 0 .69Z'),'7':(.64,'M0 0H.64L.2 1'),'8':(.68,'M.08 .235A.26 .235 0 1 1 .6 .235A.26 .235 0 1 1 .08 .235ZM0 .73A.34 .27 0 1 1 .68 .73A.34 .27 0 1 1 0 .73Z'),'9':(.68,'M.22 1L.59 .5M0 .31A.34 .31 0 1 1 .68 .31A.34 .31 0 1 1 0 .31Z'),':':(0,'M0 .3V.301M0 .74V.741'),'-':(.3,'M0 .52H.3'),'.':(0,'M0 1V1.001'),'\u00b0':(.18,'M0 .09A.09 .09 0 1 1 .18 .09A.09 .09 0 1 1 0 .09Z')}
def cut_digit(c): return [[(round(x * 1000), round(-y * 1000)) for x, y in s] for s in CUT[c]], round(CUT_ADV.get(c, .84) * 1000)
def pen_digit(c):
    w, d = PEN[c]; out = []; cur = []
    for s in SvgPath(d):
        if isinstance(s, Move):
            if cur: out.append(cur)
            cur = [(s.end.x, s.end.y)]
        elif type(s).__name__ in ('Arc', 'QuadraticBezier'):
            n = 6 if type(s).__name__ == 'QuadraticBezier' else 13
            cur += [(s.point(i / n).x, s.point(i / n).y) for i in range(1, n + 1)]
        else: cur.append((s.end.x, s.end.y))
    out.append(cur); return [[(round(x * 1000), round((y - 1) * 1000)) for x, y in s] for s in out], round(w * 1000)
