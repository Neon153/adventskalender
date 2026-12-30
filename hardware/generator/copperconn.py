# Kupferzusammenhang eines Netzes ermitteln (Pads, Bahnen, Vias, gefüllte Flächen), unabhängig von KiCads
# Ratsnest: liefert Gruppen von Pads, die bereits leitend verbunden sind.
import pcbnew
from shapely.geometry import LineString, Point, Polygon
from shapely.strtree import STRtree

TO = pcbnew.ToMM


def _polys(ps):
    out = []
    for i in range(ps.OutlineCount()):
        o = ps.Outline(i)
        holes = [[(TO(h.CPoint(k).x), TO(h.CPoint(k).y)) for k in range(h.PointCount())]
                 for h in (ps.Hole(i, j) for j in range(ps.HoleCount(i)))]
        out.append(Polygon([(TO(o.CPoint(k).x), TO(o.CPoint(k).y)) for k in range(o.PointCount())], holes).buffer(0))
    return out


def clusters(board, netname, layers=(pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu)):
    """Liste von Gruppen; jede Gruppe = Menge von (ref, pad, index) der Pads, die verbunden sind."""
    net = board.FindNet(netname)
    if net is None:
        return []
    nc = net.GetNetCode()
    geoms, owners = [], []          # owners: ("pad", key) | ("cu", None); geoms als (layer-set, geom)
    for fp in board.GetFootprints():
        for idx, p in enumerate(fp.Pads()):
            if p.GetNetCode() != nc:
                continue
            key = (fp.GetReference(), p.GetNumber(), idx)
            for L in layers:
                if p.IsOnLayer(L):
                    ps = pcbnew.SHAPE_POLY_SET()
                    p.TransformShapeToPolygon(ps, L, 0, pcbnew.FromMM(0.005))
                    for g in _polys(ps):
                        geoms.append((L, g))
                        owners.append(key)
    for t in board.GetTracks():
        if t.GetNetCode() != nc:
            continue
        if t.GetClass() == "PCB_VIA":
            g = Point(TO(t.GetPosition().x), TO(t.GetPosition().y)).buffer(TO(t.GetWidth()) / 2)
            for L in layers:
                geoms.append((L, g))
                owners.append(("via", id(t), 0))
            # beide Lagen des Vias sind verbunden: über einen gemeinsamen Schlüssel
        else:
            g = LineString([(TO(t.GetStart().x), TO(t.GetStart().y)), (TO(t.GetEnd().x), TO(t.GetEnd().y))]) \
                .buffer(TO(t.GetWidth()) / 2)
            geoms.append((t.GetLayer(), g))
            owners.append(("trk", id(t), 0))
    for z in board.Zones():
        if z.GetIsRuleArea() or z.GetNetCode() != nc:
            continue
        for L in layers:
            if z.IsOnLayer(L):
                for k, g in enumerate(_polys(z.GetFilledPolysList(L))):
                    geoms.append((L, g))
                    owners.append(("zone", id(z), (L, k)))
    # Union-Find über Schlüssel (Pads mit mehreren Lagen und Vias verbinden ihre Lagen automatisch)
    parent = {}

    def f(a):
        parent.setdefault(a, a)
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    def u(a, b):
        ra, rb = f(a), f(b)
        if ra != rb:
            parent[ra] = rb

    for k in owners:
        f(k)
    for L in layers:
        idx = [i for i, (l, _) in enumerate(geoms) if l == L]
        if not idx:
            continue
        tree = STRtree([geoms[i][1] for i in idx])
        for a, i in enumerate(idx):
            for b in tree.query(geoms[i][1]):
                j = idx[int(b)]
                if j <= i:
                    continue
                if geoms[i][1].intersects(geoms[j][1]):
                    u(owners[i], owners[j])
    groups = {}
    for k in owners:
        if isinstance(k[0], str) and k[0] in ("via", "trk", "zone"):
            continue
        groups.setdefault(f(k), set()).add(k)
    return list(groups.values())
