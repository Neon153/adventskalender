# Rendert eine Leiterplatte als Bild (grüner Lötstopplack, HASL-Pads, weißer Bestückungsdruck).
#   python3 render.py <board.kicad_pcb> <out.png> <F|B> [px_pro_mm] [--fab]
# Kupfer, Lack und Druck kommen als SVG aus kicad-cli (gleiche Koordinaten wie das Zeichenblatt),
# Umriss, Bohrungen und Modulumrisse (--fab) zeichnet das Skript selbst.
import io
import os
import subprocess
import sys
import tempfile

import cairocffi as cairo
import cairosvg
import numpy as np
import pcbnew
from PIL import Image

MASK = (22, 92, 55)
COPPER = (40, 128, 74)
PAD = (205, 205, 198)
SILK = (246, 246, 240)
HOLE = (35, 35, 35)
FAB = (240, 140, 30)


def svg_mask(pcb, layer, ppm, box, drill):
    with tempfile.TemporaryDirectory() as td:
        svg = os.path.join(td, "l.svg")
        subprocess.run(["kicad-cli", "pcb", "export", "svg", "-o", svg, "-l", layer, "--black-and-white",
                        "--page-size-mode", "1", "--exclude-drawing-sheet", "--drill-shape-opt", str(drill), pcb],
                       capture_output=True, check=True)
        png = cairosvg.svg2png(url=svg, scale=ppm / (96 / 25.4), background_color="white")
    im = Image.open(io.BytesIO(png)).convert("L")
    x0, y0, x1, y1 = [int(round(v * ppm)) for v in box]
    return np.array(im.crop((x0, y0, x1, y1))) < 128


class Canvas:
    """Cairo-Fläche im selben Ausschnitt wie die SVG-Masken (Koordinaten in mm auf dem Blatt)."""

    def __init__(self, box, ppm):
        self.box, self.ppm = box, ppm
        self.w = int(round(box[2] * ppm)) - int(round(box[0] * ppm))
        self.h = int(round(box[3] * ppm)) - int(round(box[1] * ppm))
        self.s = cairo.ImageSurface(cairo.FORMAT_ARGB32, self.w, self.h)
        self.c = cairo.Context(self.s)
        self.c.translate(-int(round(box[0] * ppm)), -int(round(box[1] * ppm)))
        self.c.scale(ppm, ppm)

    def array(self):
        buf = np.frombuffer(self.s.get_data(), np.uint8).reshape(self.h, self.s.get_stride() // 4, 4)
        return buf[:, :self.w]


def mm(v):
    return pcbnew.ToMM(v)


def board_fill(board, cv):
    ps = pcbnew.SHAPE_POLY_SET()
    board.GetBoardPolygonOutlines(ps)
    c = cv.c
    c.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    for i in range(ps.OutlineCount()):
        rings = [ps.Outline(i)] + [ps.Hole(i, h) for h in range(ps.HoleCount(i))]
        for r in rings:
            for k in range(r.PointCount()):
                p = r.CPoint(k)
                (c.move_to if k == 0 else c.line_to)(mm(p.x), mm(p.y))
            c.close_path()
    c.set_source_rgba(1, 1, 1, 1)
    c.fill()


def holes(board, cv):
    c = cv.c
    c.set_source_rgba(1, 1, 1, 1)
    for fp in board.GetFootprints():
        for pad in fp.Pads():
            d = pad.GetDrillSize()
            if d.x <= 0:
                continue
            if d.x == d.y:
                p = pad.GetPosition()
                c.arc(mm(p.x), mm(p.y), mm(d.x) / 2, 0, 6.2832)
                c.fill()
            else:
                ps = pcbnew.SHAPE_POLY_SET()
                pad.TransformHoleToPolygon(ps, 0, pcbnew.FromMM(0.005))
                for i in range(ps.OutlineCount()):
                    o = ps.Outline(i)
                    for k in range(o.PointCount()):
                        q = o.CPoint(k)
                        (c.move_to if k == 0 else c.line_to)(mm(q.x), mm(q.y))
                    c.close_path()
                    c.fill()
    for t in board.GetTracks():
        if t.GetClass() == "PCB_VIA":
            p = t.GetPosition()
            c.arc(mm(p.x), mm(p.y), mm(t.GetDrillValue()) / 2, 0, 6.2832)
            c.fill()


def fab_outlines(board, cv, refs=("U1", "J3", "SW1")):
    c = cv.c
    c.set_source_rgba(1, 1, 1, 1)
    c.set_line_width(0.25)
    for fp in board.GetFootprints():
        if fp.GetReference() not in refs:
            continue
        for g in fp.GraphicalItems():
            if g.GetLayer() not in (pcbnew.F_Fab, pcbnew.B_Fab) or g.GetClass() == "FP_TEXT":
                continue
            st = g.GetShape()
            if st == pcbnew.SHAPE_T_SEGMENT:
                a, b = g.GetStart(), g.GetEnd()
                c.move_to(mm(a.x), mm(a.y))
                c.line_to(mm(b.x), mm(b.y))
            elif st == pcbnew.SHAPE_T_RECT:
                pts = g.GetRectCorners()
                for k, p in enumerate(pts):
                    (c.move_to if k == 0 else c.line_to)(mm(p.x), mm(p.y))
                c.close_path()
            elif st == pcbnew.SHAPE_T_CIRCLE:
                p = g.GetCenter()
                c.new_sub_path()
                c.arc(mm(p.x), mm(p.y), mm(g.GetRadius()), 0, 6.2832)
            c.stroke()


def render(pcb, out, side="F", ppm=20, fab=False, refs=("U1", "J3", "SW1"), extra_bottom=0.0):
    """extra_bottom: zusätzlicher Rand unten in mm (Variante C: Antenne des Funkmoduls ragt über die Kante)."""
    board = pcbnew.LoadBoard(pcb)
    bb = board.GetBoardEdgesBoundingBox()
    m = 2.0
    box = (mm(bb.GetLeft()) - m, mm(bb.GetTop()) - m, mm(bb.GetRight()) + m, mm(bb.GetBottom()) + m + extra_bottom)
    S = side
    cu = svg_mask(pcb, S + ".Cu", ppm, box, 2)
    op = svg_mask(pcb, S + ".Mask", ppm, box, 0)
    sk = svg_mask(pcb, S + ".SilkS", ppm, box, 0)
    cv = Canvas(box, ppm)
    board_fill(board, cv)
    brd = cv.array()[..., 3] > 127
    cv = Canvas(box, ppm)
    holes(board, cv)
    hl = cv.array()[..., 3] > 127
    h, w = brd.shape
    cu, op, sk = cu[:h, :w], op[:h, :w], sk[:h, :w]
    img = np.full((h, w, 3), 255, np.uint8)
    img[brd] = MASK
    img[brd & cu & ~op] = COPPER
    img[brd & op] = PAD
    img[brd & op & ~cu] = (190, 185, 160)         # offene Stellen ohne Kupfer (selten)
    img[brd & sk & ~op] = SILK
    img[hl] = HOLE
    if fab:
        cv = Canvas(box, ppm)
        fab_outlines(board, cv, refs)
        fa = cv.array()[..., 3] > 127
        img[fa] = (0.35 * img[fa] + 0.65 * np.array(FAB)).astype(np.uint8)
    im = Image.fromarray(img)
    if S == "B":
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    im.save(out)


if __name__ == "__main__":
    a = sys.argv
    render(a[1], a[2], a[3] if len(a) > 3 else "F", int(a[4]) if len(a) > 4 and a[4].isdigit() else 20,
           "--fab" in a)
