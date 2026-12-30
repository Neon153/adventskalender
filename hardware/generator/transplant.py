# Übernimmt den Kern des offiziellen RP2350A-Minimal-Designs (Raspberry Pi) in eine Platine:
# RP2350A, Abblockkondensatoren, Spule und Kondensatoren des Kernreglers, Quarz und USB-Widerstände,
# samt Leiterbahnen, Vias und den kleinen Kupferflächen (Ringe unter dem Chip, VREG_LX, Quarz-GND).
#
# Abbildung: an der Diagonalen gespiegelt (x <-> y relativ zu U1). Das entspricht Spiegeln auf die
# Rückseite (Bestückung B) und 90° Drehung gegen den Uhrzeigersinn in der Vorderansicht:
#   oben (Regler, USB, QSPI) -> links, rechts (GPIO16-29, Funk) -> unten,
#   unten (Quarz) -> rechts, links (GPIO0-15, I2C) -> oben.
import os

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
OFFICIAL = os.path.join(HERE, "ref", "rp2350a_minimal", "RP2350_60QFN_minimal.kicad_pcb")
CENTER = (100.0, 100.0)                     # U1 im offiziellen Design

CORE = ["U1", "C3", "C4", "C6", "C7", "C8", "C9", "C10", "C11", "C12", "C13", "C14", "C15", "C16", "C17",
        "C18", "L1", "R2", "R5", "R7", "R8", "Y1"]
CORE_NETS = {"+1V1", "+3V3", "GND", "/VREG_AVDD", "/VREG_LX", "/XIN", "/XOUT", "Net-(C4-Pad1)",
             "Net-(U1-USB_DM)", "Net-(U1-USB_DP)"}
BOX = (92.8, 91.2, 108.2, 114.2)            # Bereich, aus dem +3V3/GND-Kupfer übernommen wird
# Ausfächerung der benutzten GPIOs, des QSPI-Busses und von RUN/SWD: kurze Stücke vom Pin nach außen,
# die der Autorouter fortsetzt (offene Enden bleiben stehen)
ESCAPE_NETS = {"/GPIO0", "/GPIO1", "/GPIO2", "/GPIO23", "/GPIO24", "/GPIO25", "/GPIO26_ADC0", "/GPIO27_ADC1",
               "/GPIO29_ADC3", "/RUN", "/SWCLK", "/SWD", "/QSPI_SS", "/QSPI_SCLK", "/QSPI_SD0", "/QSPI_SD1",
               "/QSPI_SD2", "/QSPI_SD3"}
ESCAPE_BOX = (92.8, 91.2, 108.2, 107.9)
# Keine Änderung an der Geometrie des Minimal-Designs (eine Stelle dort hat 0,1265 mm Abstand: +1V1 an C6)
NUDGE = {}
MM = pcbnew.FromMM
TO = pcbnew.ToMM


def _inside(p, box=BOX):
    x, y = TO(p.x), TO(p.y)
    return box[0] <= x <= box[2] and box[1] <= y <= box[3]


class Transplant:
    def __init__(self, board, target, load_fp):
        """target: Lage von U1 in absoluten Platinenkoordinaten (mm). load_fp(ref) -> FOOTPRINT."""
        self.ob = pcbnew.LoadBoard(OFFICIAL)
        self.b = board
        self.t = target
        self.load_fp = load_fp
        self.dx = MM(target[0] - CENTER[0])
        self.dy = MM(target[1] - CENTER[1])
        self.c = pcbnew.VECTOR2I(MM(target[0]), MM(target[1]))
        self.netmap = {}
        self.items = []
        self.ids = set()
        self.escape = set()

    def _xf(self, item):
        item.Move(pcbnew.VECTOR2I(self.dx, self.dy))
        item.Flip(self.c, True)
        item.Rotate(self.c, pcbnew.EDA_ANGLE(90.0, pcbnew.DEGREES_T))

    def point(self, x, y):
        """Offizielle Koordinate (mm) -> Platinenkoordinate (mm)."""
        rx, ry = x - CENTER[0], y - CENTER[1]
        return self.t[0] + ry, self.t[1] + rx

    # ------------------------------------------------------------------ Bauteile
    def place_parts(self):
        """Legt die Kernbauteile (bereits mit Netzen) an die übernommene Stelle; prüft die Padlagen."""
        worst = 0.0
        for ref in CORE:
            of = self.ob.FindFootprintByReference(ref)
            fp = self.b.FindFootprintByReference(ref)
            if fp is None:
                raise SystemExit("Kernbauteil fehlt in der Netzliste: " + ref)
            if fp.IsFlipped():
                fp.Flip(fp.GetPosition(), True)
            fp.SetPosition(of.GetPosition())
            fp.SetOrientation(of.GetOrientation())
            self._xf(fp)
            # Netzzuordnung offiziell -> eigen über gleiche Pads
            for p in fp.Pads():
                if not p.GetNumber():
                    continue
                px, py = TO(p.GetPosition().x), TO(p.GetPosition().y)
                best = None
                for op in of.Pads():                    # gleiches Pad (Nummer, nächstgelegen)
                    if op.GetNumber() != p.GetNumber():
                        continue
                    ox, oy = self.point(TO(op.GetPosition().x), TO(op.GetPosition().y))
                    d = max(abs(ox - px), abs(oy - py))
                    if best is None or d < best[0]:
                        best = (d, op)
                if best is None:
                    continue
                worst = max(worst, best[0])
                on, nn = best[1].GetNetname(), p.GetNetname()
                if on in CORE_NETS or (on in ESCAPE_NETS and nn):
                    if self.netmap.setdefault(on, nn) != nn:
                        raise SystemExit("Netz %s doppelt zugeordnet: %s / %s" % (on, self.netmap[on], nn))
        return worst

    # ------------------------------------------------------------------ Kupfer
    def copy_copper(self):
        nets = {n: self.b.FindNet(m) for n, m in self.netmap.items()}
        ntr = nvia = 0
        for t in self.ob.GetTracks():
            on = t.GetNetname()
            if on not in nets:
                continue
            if t.GetClass() == "PCB_VIA":
                if not _inside(t.GetPosition()):
                    continue
                v = pcbnew.PCB_VIA(self.b)
                v.SetPosition(t.GetPosition())
                v.SetWidth(MM(0.6))
                v.SetDrill(MM(0.3))                         # JLC-Standard statt 0,25 mm
                v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
                v.SetNet(nets[on])
                self.b.Add(v)
                self._xf(v)
                self.items.append(v)
                self.ids.add(v.m_Uuid.AsString())
                nvia += 1
            else:
                box = ESCAPE_BOX if on in ESCAPE_NETS else BOX
                if not (_inside(t.GetStart(), box) and _inside(t.GetEnd(), box)):
                    continue
                n = pcbnew.PCB_TRACK(self.b)

                def nudge(p):
                    k = (round(TO(p.x), 4), round(TO(p.y), 4))
                    if k in NUDGE:
                        return pcbnew.VECTOR2I(MM(NUDGE[k][0]), MM(NUDGE[k][1]))
                    return p
                n.SetStart(nudge(t.GetStart()))
                n.SetEnd(nudge(t.GetEnd()))
                n.SetWidth(t.GetWidth())
                n.SetLayer(t.GetLayer())
                n.SetNet(nets[on])
                self.b.Add(n)
                self._xf(n)
                self.items.append(n)
                self.ids.add(n.m_Uuid.AsString())
                if on in ESCAPE_NETS:
                    self.escape.add(n.m_Uuid.AsString())
                ntr += 1
        nz = 0
        for z in self.ob.Zones():
            if z.GetIsRuleArea() or z.GetAssignedPriority() == 0 or z.GetNetname() not in nets:
                continue
            bb = z.GetBoundingBox()
            if not (_inside(bb.GetOrigin()) and _inside(bb.GetEnd())):
                continue
            nzn = pcbnew.ZONE(self.b)
            nzn.SetLayerSet(z.GetLayerSet())
            ol = nzn.Outline()
            src = z.Outline()
            for i in range(src.OutlineCount()):
                ol.NewOutline()
                o = src.Outline(i)
                for k in range(o.PointCount()):
                    ol.Append(o.CPoint(k).x, o.CPoint(k).y)
            nzn.SetNet(nets[z.GetNetname()])
            nzn.SetAssignedPriority(z.GetAssignedPriority())
            nzn.SetLocalClearance(z.GetLocalClearance())
            nzn.SetMinThickness(z.GetMinThickness())
            nzn.SetPadConnection(z.GetPadConnection())
            nzn.SetThermalReliefGap(z.GetThermalReliefGap())
            nzn.SetThermalReliefSpokeWidth(z.GetThermalReliefSpokeWidth())
            nzn.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_NEVER)
            nzn.SetZoneName("Kern " + z.GetNetname())
            self.b.Add(nzn)
            self._xf(nzn)
            self.items.append(nzn)
            nz += 1
        return ntr, nvia, nz

    def prune(self):
        """Entfernt übernommene Leiterbahnstücke, deren Ende ins Leere geht (abgeschnittene Bahnen)."""
        from shapely.geometry import Point, Polygon
        removed = 0
        while True:
            anchors = []
            for fp in self.b.GetFootprints():
                for p in fp.Pads():
                    ps = pcbnew.SHAPE_POLY_SET()
                    for L in (pcbnew.F_Cu, pcbnew.B_Cu):
                        if p.IsOnLayer(L):
                            p.TransformShapeToPolygon(ps, L, 0, MM(0.005))
                            anchors.append((p.GetNetCode(), L, ps))
            zones = []
            for z in self.b.Zones():
                if z.GetIsRuleArea():
                    continue
                o = z.Outline().Outline(0)
                poly = Polygon([(o.CPoint(k).x, o.CPoint(k).y) for k in range(o.PointCount())]).buffer(0)
                for L in (pcbnew.F_Cu, pcbnew.B_Cu):
                    if z.IsOnLayer(L):
                        zones.append((z.GetNetCode(), L, poly))
            tracks = [t for t in self.b.GetTracks()]
            dead = []
            for t in tracks:
                if t.m_Uuid.AsString() not in self.ids or t.m_Uuid.AsString() in self.escape:
                    continue
                ends = [t.GetPosition()] if t.GetClass() == "PCB_VIA" else [t.GetStart(), t.GetEnd()]
                for end in ends:
                    ok = False
                    for o in tracks:
                        if o.m_Uuid.AsString() == t.m_Uuid.AsString() or o.GetNetCode() != t.GetNetCode():
                            continue
                        if o.GetClass() == "PCB_VIA":
                            if (o.GetPosition() - end).EuclideanNorm() <= o.GetWidth() // 2:
                                ok = True
                                break
                        elif t.GetClass() == "PCB_VIA":
                            if o.GetStart() == end or o.GetEnd() == end or o.HitTest(end, 0):
                                ok = True
                                break
                        elif o.GetLayer() == t.GetLayer() and (o.GetStart() == end or o.GetEnd() == end
                                                                  or o.HitTest(end, 0)):
                            ok = True
                            break
                    layers = (pcbnew.F_Cu, pcbnew.B_Cu) if t.GetClass() == "PCB_VIA" else (t.GetLayer(),)
                    if not ok:
                        for nc, L, ps in anchors:
                            if nc == t.GetNetCode() and L in layers and ps.Contains(end):
                                ok = True
                                break
                    if not ok:
                        for nc, L, poly in zones:
                            if nc == t.GetNetCode() and L in layers and poly.contains(Point(end.x, end.y)):
                                ok = True
                                break
                    if not ok:
                        dead.append(t)
                        break
            if not dead:
                return removed
            for t in dead:
                self.ids.discard(t.m_Uuid.AsString())
                self.b.Remove(t)
                removed += 1
            self.items = [i for i in self.items if isinstance(i, pcbnew.ZONE) or i.m_Uuid.AsString() in self.ids]

    def keepout_outlines(self):
        """Umrisse der übernommenen Kleinflächen (für Sperrflächen beim Autorouten)."""
        out = []
        for z in self.items:
            if isinstance(z, pcbnew.ZONE):
                o = z.Outline().Outline(0)
                out.append(([(o.CPoint(k).x, o.CPoint(k).y) for k in range(o.PointCount())],
                            [l for l in (pcbnew.F_Cu, pcbnew.B_Cu) if z.IsOnLayer(l)]))
        return out

    def extent(self):
        """Umgebendes Rechteck der Kernbauteile (Hof) in Platinenkoordinaten (mm, absolut)."""
        xs, ys = [], []
        for ref in CORE:
            fp = self.b.FindFootprintByReference(ref)
            bb = fp.GetBoundingBox(False, False)
            xs += [TO(bb.GetLeft()), TO(bb.GetRight())]
            ys += [TO(bb.GetTop()), TO(bb.GetBottom())]
        return min(xs), min(ys), max(xs), max(ys)
