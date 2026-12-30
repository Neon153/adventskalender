# Arbeitsvorschau einer Platine (Draufsicht von vorne): Kupfer F rot, B blau, Flächen hell,
# Pads, Vias, Bestückungsrahmen (Courtyard) und Referenzen.  python3 preview.py board.kicad_pcb out.png [ppm]
import math
import sys

import cairocffi as cairo
import pcbnew

OX = OY = 100.0
COL = {pcbnew.F_Cu: (0.85, 0.15, 0.15), pcbnew.B_Cu: (0.15, 0.35, 0.9)}


def mm(v):
    return pcbnew.ToMM(v)


def poly_path(c, ps):
    for i in range(ps.OutlineCount()):
        for ring in [ps.Outline(i)] + [ps.Hole(i, j) for j in range(ps.HoleCount(i))]:
            for k in range(ring.PointCount()):
                p = ring.CPoint(k)
                (c.move_to if k == 0 else c.line_to)(mm(p.x), mm(p.y))
            c.close_path()


def render(pcb, out, ppm=30, box=None, fill_zones=True):
    b = pcbnew.LoadBoard(pcb) if isinstance(pcb, str) else pcb
    if fill_zones:
        pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    if box is None:
        bb = b.GetBoardEdgesBoundingBox()
        if bb.GetWidth() == 0:
            bb = b.ComputeBoundingBox(False)
        box = (mm(bb.GetLeft()) - 3, mm(bb.GetTop()) - 3, mm(bb.GetRight()) + 3, mm(bb.GetBottom()) + 3)
    W, H = int((box[2] - box[0]) * ppm), int((box[3] - box[1]) * ppm)
    s = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)
    c = cairo.Context(s)
    c.set_source_rgb(1, 1, 1)
    c.paint()
    c.scale(ppm, ppm)
    c.translate(-box[0], -box[1])
    # Platinenfläche
    ps = pcbnew.SHAPE_POLY_SET()
    if b.GetBoardPolygonOutlines(ps):
        poly_path(c, ps)
        c.set_source_rgb(0.93, 0.95, 0.9)
        c.fill()
    # Flächen
    for z in b.Zones():
        for L in (pcbnew.B_Cu, pcbnew.F_Cu):
            if not z.IsOnLayer(L):
                continue
            r, g, bl = COL[L]
            if z.GetIsRuleArea():
                o = z.Outline()
                poly_path(c, o)
                c.set_source_rgba(0.6, 0.0, 0.6, 0.15)
                c.fill()
                continue
            poly_path(c, z.GetFilledPolysList(L))
            c.set_source_rgba(r, g, bl, 0.18)
            c.fill()
    # Bahnen
    c.set_line_cap(cairo.LINE_CAP_ROUND)
    for L in (pcbnew.F_Cu, pcbnew.B_Cu):
        for t in b.GetTracks():
            if t.GetClass() == "PCB_VIA" or t.GetLayer() != L:
                continue
            r, g, bl = COL[L]
            c.set_source_rgba(r, g, bl, 0.75)
            c.set_line_width(mm(t.GetWidth()))
            c.move_to(mm(t.GetStart().x), mm(t.GetStart().y))
            c.line_to(mm(t.GetEnd().x), mm(t.GetEnd().y))
            c.stroke()
    # Pads
    for fp in b.GetFootprints():
        for p in fp.Pads():
            pp = pcbnew.SHAPE_POLY_SET()
            L = pcbnew.F_Cu if p.IsOnLayer(pcbnew.F_Cu) and not p.IsOnLayer(pcbnew.B_Cu) else pcbnew.B_Cu
            if p.GetDrillSize().x > 0:
                L = pcbnew.B_Cu
            p.TransformShapeToPolygon(pp, L, 0, pcbnew.FromMM(0.005))
            poly_path(c, pp)
            if p.GetDrillSize().x > 0:
                c.set_source_rgb(0.7, 0.55, 0.1)
            elif L == pcbnew.F_Cu:
                c.set_source_rgb(0.95, 0.5, 0.5)
            else:
                c.set_source_rgb(0.55, 0.7, 1.0)
            c.fill()
            if p.GetDrillSize().x > 0:
                c.arc(mm(p.GetPosition().x), mm(p.GetPosition().y), mm(p.GetDrillSize().x) / 2, 0, 2 * math.pi)
                c.set_source_rgb(1, 1, 1)
                c.fill()
    for t in b.GetTracks():
        if t.GetClass() == "PCB_VIA":
            x, y = mm(t.GetPosition().x), mm(t.GetPosition().y)
            c.arc(x, y, mm(t.GetWidth()) / 2, 0, 2 * math.pi)
            c.set_source_rgb(0.35, 0.35, 0.35)
            c.fill()
            c.arc(x, y, mm(t.GetDrillValue()) / 2, 0, 2 * math.pi)
            c.set_source_rgb(1, 1, 1)
            c.fill()
    # Umriss, Courtyards, Referenzen
    c.set_line_width(0.06)
    for d in b.GetDrawings():
        if d.GetLayer() == pcbnew.Edge_Cuts:
            c.set_source_rgb(0.9, 0.7, 0.0)
            if d.GetShape() == pcbnew.SHAPE_T_SEGMENT:
                c.move_to(mm(d.GetStart().x), mm(d.GetStart().y))
                c.line_to(mm(d.GetEnd().x), mm(d.GetEnd().y))
                c.stroke()
            elif d.GetShape() == pcbnew.SHAPE_T_ARC:
                cc = d.GetCenter()
                rr = mm(d.GetRadius())
                a0 = math.radians(d.GetArcAngleStart().AsDegrees())
                a1 = a0 + math.radians(d.GetArcAngle().AsDegrees())
                c.new_sub_path()
                c.arc(mm(cc.x), mm(cc.y), rr, min(a0, a1), max(a0, a1))
                c.stroke()
            elif d.GetShape() == pcbnew.SHAPE_T_RECT:
                x0, y0 = mm(d.GetStart().x), mm(d.GetStart().y)
                c.rectangle(x0, y0, mm(d.GetEnd().x) - x0, mm(d.GetEnd().y) - y0)
                c.stroke()
    c.set_font_size(0.7)
    for fp in b.GetFootprints():
        for g in fp.GraphicalItems():
            if g.GetLayer() in (pcbnew.F_CrtYd, pcbnew.B_CrtYd) and g.GetClass() != "FP_TEXT":
                bb = g.GetBoundingBox()
                c.set_source_rgba(0.2, 0.6, 0.2, 0.7) if g.GetLayer() == pcbnew.F_CrtYd else c.set_source_rgba(0.6, 0.2, 0.7, 0.7)
                c.set_line_width(0.04)
                if g.GetShape() == pcbnew.SHAPE_T_SEGMENT:
                    c.move_to(mm(g.GetStart().x), mm(g.GetStart().y))
                    c.line_to(mm(g.GetEnd().x), mm(g.GetEnd().y))
                else:
                    c.rectangle(mm(bb.GetLeft()), mm(bb.GetTop()), mm(bb.GetWidth()), mm(bb.GetHeight()))
                c.stroke()
        p = fp.GetPosition()
        c.set_source_rgb(0, 0, 0)
        ext = c.text_extents(fp.GetReference())
        c.move_to(mm(p.x) - ext[2] / 2, mm(p.y) + ext[3] / 2)
        c.show_text(fp.GetReference())
    s.write_to_png(out)
    return box


if __name__ == "__main__":
    render(sys.argv[1], sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 30)
