# Leiterplatte Variante C (RP2350A direkt auf der Platine, Funkmodul RM2, Display/Sensor/Drehgeber steckbar).
#
#   python3 pcbgen_c.py <projektordner> <projektname> [--no-route]
#
# Ablauf: Bauteile setzen (layouts.mini), Kern aus dem offiziellen RP2350A-Minimal-Design übernehmen
# (transplant.py: Lage, Leiterbahnen, Kleinflächen), 4 Lagen: In1 = 3V3-Fläche, In2 = GND-Fläche
# (direkt unter der Bestückungsseite B). Jedes GND- und 3V3-Pad bekommt ein Via zu seiner Innenlage,
# Freerouting verlegt nur die Signale auf F und B. Danach GND-Füllung außen, DRC und eigene Prüfungen.
import json
import os
import re
import subprocess
import sys

import pcbnew

import copperconn
import layouts
import pcbgen as G
import preroute_c
import transplant
from sexp import parse, find, findall

MM = pcbnew.FromMM
TO = pcbnew.ToMM
OX, OY = G.OX, G.OY


# --------------------------------------------------------------------------- Projekt und Regeln
def write_project(path, name):
    G.write_project(path, name)
    js = json.load(open(path))
    ds = js["board"]["design_settings"]
    ds["rules"].update({"min_clearance": 0.125, "min_track_width": 0.15, "min_hole_clearance": 0.2,
                        "min_copper_edge_clearance": 0.3, "min_via_diameter": 0.5,
                        "min_through_hole_diameter": 0.3, "min_hole_to_hole": 0.25,
                        "min_connection": 0.12, "min_text_height": 0.6})
    ds["track_widths"] = [0.0, 0.15, 0.2, 0.3, 0.4, 0.6]
    ds["via_dimensions"] = [{"diameter": 0.0, "drill": 0.0}, {"diameter": 0.6, "drill": 0.3}]
    ds["defaults"]["zones"]["min_clearance"] = 0.2
    ns = js["net_settings"]
    # 0,125 mm Mindestabstand: so eng ist das Minimal-Design an einer Stelle (+1V1 an C6: 0,1265 mm).
    # JLCPCB fertigt 4 Lagen ab 0,09 mm. Freerouting arbeitet mit 0,15 mm (siehe route()).
    ns["classes"] = [G.netclass("Default", 0.2, 0.125, 0.6, 0.3), G.netclass("Power", 0.3, 0.125, 0.6, 0.3)]
    ns["netclass_patterns"] = [{"netclass": "Power", "pattern": p} for p in ("VBUS", "/VBUS", "+3V3", "GND", "+1V1")]
    json.dump(js, open(path, "w"), indent=2)


# --------------------------------------------------------------------------- Aufbau
def build_board(projdir, name):
    L = layouts.mini()
    libdir = os.path.join(projdir, "lib")
    comps, nets = G.read_netlist(os.path.join(projdir, name + ".net"))
    pcbpath = os.path.join(projdir, name + ".kicad_pcb")
    T = transplant.Transplant(None, (OX + L["core"][0], OY + L["core"][1]), None)   # lädt das Minimal-Design
    write_project(os.path.join(projdir, name + ".kicad_pro"), name)
    board = pcbnew.NewBoard(pcbpath)
    T.b = board
    board.SetCopperLayerCount(4)
    board.SetLayerType(pcbnew.In1_Cu, pcbnew.LT_POWER)
    board.SetLayerType(pcbnew.In2_Cu, pcbnew.LT_POWER)
    board.SetLayerName(pcbnew.In1_Cu, "In1.Cu")
    board.SetLayerName(pcbnew.In2_Cu, "In2.Cu")
    netinfo = {}
    for n in sorted(nets):
        ni = pcbnew.NETINFO_ITEM(board, n)
        board.Add(ni)
        netinfo[n] = ni
    pin_net = {(r, p): n for n, nodes in nets.items() for r, p in nodes}
    missing = [r for r in comps if r not in L["place"] and r not in transplant.CORE]
    if missing:
        raise SystemExit("Keine Position für: " + ", ".join(missing))
    sheetfile = name + ".kicad_sch"
    for ref, c in sorted(comps.items()):
        fp = G.load_fp(c["fp"], libdir)
        board.Add(fp)
        fp.SetReference(ref)
        fp.SetValue(c["value"])
        fp.SetPath(pcbnew.KIID_PATH("/" + c["uuid"]))
        fp.SetProperty("Sheetfile", sheetfile)
        fp.SetProperty("Sheetname", "")
        for k in ("LCSC", "MPN", "Beschreibung", "Bestückung"):
            if k in c["fields"]:
                fp.SetProperty(k, c["fields"][k])
        if ref in L["place"]:
            x, y, rot, side = L["place"][ref]
            G.place(fp, x, y, rot, side)
        attrs = fp.GetAttributes()
        if c["fields"].get("Bestückung") == "-":
            attrs |= pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_EXCLUDE_FROM_POS_FILES
        fp.SetAttributes(attrs)
        for pad in fp.Pads():
            n = pin_net.get((ref, pad.GetNumber()))
            if n and pad.GetNumber():
                pad.SetNet(netinfo[n])
    dev = T.place_parts()
    if dev > 0.01:
        raise SystemExit("Kern: Pads weichen um %.3f mm vom Minimal-Design ab" % dev)
    ntr, nvia, nz = T.copy_copper()
    npr = T.prune()
    print("Kern übernommen: %d Bahnen, %d Vias, %d Flächen (%d abgeschnittene Stücke entfernt)"
          % (ntr - npr, nvia, nz, npr))
    G.outline(board, L["W"], L["H"], [], r=L["radius"])
    silk(board, L)
    G.clip_silk(board)
    j1 = board.FindFootprintByReference("J1")
    j1.SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
    G.place_refs(board, {"U1": (0, 0), "U4": (0, -2.0)})
    for ref in ("JP1", "JP2"):                 # eigene Beschriftung unter den Lötbrücken
        board.FindFootprintByReference(ref).Reference().SetVisible(False)
    tx = G.text(board, "JP2 JP1", 2.6, 7.65, pcbnew.F_SilkS, 0.6)
    tx.SetTextThickness(MM(0.15))
    for (x0, y0, x1, y1) in L.get("keepout", []):
        z = G.rect_zone(board, x0, y0, x1, y1, [pcbnew.F_Cu, pcbnew.B_Cu])
        z.SetIsRuleArea(True)
        z.SetDoNotAllowCopperPour(True)
        z.SetDoNotAllowTracks(True)
        z.SetDoNotAllowVias(True)
        z.SetDoNotAllowPads(False)
        z.SetDoNotAllowFootprints(False)
        z.SetZoneName("Antenne")
    pcbnew.SaveBoard(pcbpath, board)
    write_project(os.path.join(projdir, name + ".kicad_pro"), name)     # SaveBoard überschreibt die Regeln
    return pcbpath, L, T


# --------------------------------------------------------------------------- Bestückungsdruck
def silk(board, L):
    F, B = pcbnew.F_SilkS, pcbnew.B_SilkS
    t = G.text
    # Rückseite (alle Bauteile): Textblock im freien Feld unten links
    t(board, "Adventskalender", 5.4, 24.0, B, 0.8, bold=True)
    t(board, "Mini · Rev 1.0", 5.4, 25.2, B, 0.8)
    t(board, "RP2350A + RM2", 5.4, 26.4, B, 0.8)
    t(board, "J5 = KY-040", 5.6, 28.0, B, 0.8)
    t(board, "CLK DT SW + GND", 5.6, 29.4, B, 0.7)
    t(board, "BOOT", 1.9, 7.6, B, 0.8)
    t(board, "RESET", 31.9, 13.3, B, 0.7)
    for ref, lab in (("TP1", "CLK"), ("TP2", "DIO"), ("TP3", "GND")):
        fp = board.FindFootprintByReference(ref)
        p = fp.GetPosition()
        t(board, lab, TO(p.x) - OX, TO(p.y) - OY + 1.3, B, 0.6)
    G.pin_labels(board, "J4", {"1": "3V3", "2": "GND", "3": "SCL", "4": "SDA"}, "below", B, 0.6, gap=0.2)
    # Vorderseite (unter dem OLED): Lötbrücken JP2 (links) und JP1 (rechts) oben links
    t(board, "3V3", 2.6, 1.0, F, 0.6)
    t(board, "GND", 2.6, 6.45, F, 0.6)
    t(board, "Display-Pinfolge (JP2 | JP1 oben links):", 19.0, 13.5, F, 0.8)
    t(board, "VCC GND SCL SDA: JP1 oben, JP2 unten", 19.0, 14.7, F, 0.8)
    t(board, "GND VCC SCL SDA: JP1 unten, JP2 oben", 19.0, 15.9, F, 0.8)
    t(board, "Adventskalender Mini", 17.7, 17.6, F, 1.0, bold=True)
    t(board, "Vorderseite: OLED hier aufstecken", 17.7, 19.0, F, 0.8)
    t(board, "RM2-Antenne ragt unten über den Rand", 17.7, 30.6, F, 0.8)
    # kleine Beschriftungen (unter 0,8 mm) mit 0,15 mm Strich, damit JLCPCB sie druckt
    for d in board.GetDrawings():
        if d.GetClass() == "PCB_TEXT" and d.GetLayer() in (F, B) and d.GetTextHeight() < MM(0.8):
            d.SetTextThickness(MM(0.15))


# --------------------------------------------------------------------------- Hilfen Geometrie
def board_shape(board, inset=0.0):
    from shapely.geometry import Polygon
    ps = pcbnew.SHAPE_POLY_SET()
    board.GetBoardPolygonOutlines(ps)
    o = ps.Outline(0)
    return Polygon([(TO(o.CPoint(k).x), TO(o.CPoint(k).y)) for k in range(o.PointCount())]).buffer(-inset)


def copper_obstacles(board, layer, exclude_net=None, grow=0.0):
    """Kupfer (Pads, Bahnen, Vias, Flächenumrisse fremder Netze) auf einer Lage als shapely-Geometrie."""
    from shapely.geometry import LineString, Point
    from shapely.ops import unary_union
    items = []
    for fp in board.GetFootprints():
        for p in fp.Pads():
            if exclude_net is not None and p.GetNetCode() == exclude_net:
                continue
            if p.IsOnLayer(layer) or p.GetDrillSize().x > 0:
                ps = pcbnew.SHAPE_POLY_SET()
                p.TransformShapeToPolygon(ps, layer, 0, MM(0.005))
                items += copperconn._polys(ps)
                if p.GetDrillSize().x > 0:
                    items.append(Point(TO(p.GetPosition().x), TO(p.GetPosition().y)).buffer(TO(p.GetDrillSize().x) / 2 + 0.05))
    for t in board.GetTracks():
        if exclude_net is not None and t.GetNetCode() == exclude_net:
            continue
        if t.GetClass() == "PCB_VIA":
            items.append(Point(TO(t.GetPosition().x), TO(t.GetPosition().y)).buffer(TO(t.GetWidth()) / 2))
        elif t.GetLayer() == layer:
            items.append(LineString([(TO(t.GetStart().x), TO(t.GetStart().y)),
                                     (TO(t.GetEnd().x), TO(t.GetEnd().y))]).buffer(TO(t.GetWidth()) / 2))
    for z in board.Zones():
        if z.GetIsRuleArea() or not z.IsOnLayer(layer):
            continue
        if exclude_net is not None and z.GetNetCode() == exclude_net:
            continue
        if z.GetAssignedPriority() == 0:
            continue                         # große Füllflächen weichen ohnehin aus
        o = z.Outline()
        items += copperconn._polys(o)
    u = unary_union(items)
    return u.buffer(grow) if grow else u


# --------------------------------------------------------------------------- GND-Anbindung
def _group_has_via(board, group, nc):
    """Enthält die Kupfergruppe (Pads aus copperconn.clusters) ein Via? Prüft Vias, die ein Pad der Gruppe
    oder eine Bahn berühren, die ein Pad der Gruppe berührt (eine Stufe genügt für Fanouts und Kernbahnen)."""
    from shapely.geometry import LineString, Point
    shapes = []
    for r, num, idx in group:
        fp = board.FindFootprintByReference(r)
        q = list(fp.Pads())[idx]
        ps = pcbnew.SHAPE_POLY_SET()
        q.TransformShapeToPolygon(ps, pcbnew.B_Cu if q.IsOnLayer(pcbnew.B_Cu) else pcbnew.F_Cu, 0, MM(0.005))
        shapes += copperconn._polys(ps)
    tracks = [t for t in board.GetTracks() if t.GetNetCode() == nc and t.GetClass() != "PCB_VIA"]
    vias = [t for t in board.GetTracks() if t.GetNetCode() == nc and t.GetClass() == "PCB_VIA"]
    # Bahnen, die mit der Gruppe zusammenhängen (transitiv)
    geo = list(shapes)
    segs = [LineString([(TO(t.GetStart().x), TO(t.GetStart().y)), (TO(t.GetEnd().x), TO(t.GetEnd().y))]).buffer(TO(t.GetWidth()) / 2)
            for t in tracks]
    used = [False] * len(segs)
    changed = True
    while changed:
        changed = False
        for i, sg in enumerate(segs):
            if not used[i] and any(sg.intersects(g) for g in geo):
                used[i] = True
                geo.append(sg)
                changed = True
    for v in vias:
        vp = Point(TO(v.GetPosition().x), TO(v.GetPosition().y)).buffer(TO(v.GetWidth()) / 2)
        if any(vp.intersects(g) for g in geo):
            return True
    # über gefüllte Kernflächen verbundene Vias
    for z in board.Zones():
        if z.GetIsRuleArea() or z.GetNetCode() != nc or z.GetAssignedPriority() == 0:
            continue
        for L in (pcbnew.F_Cu, pcbnew.B_Cu):
            if not z.IsOnLayer(L):
                continue
            for zp in copperconn._polys(z.GetFilledPolysList(L)):
                if any(zp.intersects(g) for g in geo):
                    for v in vias:
                        if zp.intersects(Point(TO(v.GetPosition().x), TO(v.GetPosition().y))):
                            return True
    return False


def plane_fanout(board, skip_refs, no_via=(), nets=("GND", "+3V3"), only=None, skip_u1=False):
    """Jedes SMD-Pad der Netze GND und 3V3 bekommt ein eigenes Via zur Innenlage (In2 GND, In1 3V3),
    außer es sitzt schon ein Via desselben Netzes direkt daneben (z. B. aus dem Minimal-Design)."""
    import math
    from shapely.geometry import LineString, Point
    shape = board_shape(board, 0.3 + 0.3)
    rule_areas = []
    for z in board.Zones():
        if z.GetIsRuleArea() and z.GetDoNotAllowVias():
            rule_areas += copperconn._polys(z.Outline())
    n = 0
    missing = []
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    for netname in nets:
        net = board.FindNet(netname)
        nc = net.GetNetCode()
        # Pads, deren Kupfergruppe schon ein Via oder ein THT-Pad desselben Netzes enthält, hängen an der Innenlage
        linked = set()
        vias_xy = [(TO(t.GetPosition().x), TO(t.GetPosition().y)) for t in board.GetTracks()
                   if t.GetClass() == "PCB_VIA" and t.GetNetCode() == nc]
        for g in copperconn.clusters(board, netname, layers=(pcbnew.F_Cu, pcbnew.B_Cu)):
            refs = {(r, num) for r, num, _ in g}
            tht = any(board.FindFootprintByReference(r).FindPadByNumber(num).GetDrillSize().x > 0 for r, num in refs)
            pads_xy = []
            for r, num in refs:
                for q in board.FindFootprintByReference(r).Pads():
                    if q.GetNumber() == num:
                        pads_xy.append(q)
            has_via = False
            for q in pads_xy:
                for (vx, vy) in vias_xy:
                    pass
            # Via in der Gruppe? über Geometrie: ein Via, das ein Pad oder eine Bahn der Gruppe berührt
            if tht or _group_has_via(board, g, nc):
                linked |= refs
        for fp in board.GetFootprints():
            if fp.GetReference() in skip_refs or (only is not None and fp.GetReference() not in only):
                continue
            c = fp.GetPosition()
            for p in fp.Pads():
                if p.GetNetCode() != nc or p.GetDrillSize().x > 0:
                    continue
                if (fp.GetReference(), p.GetNumber()) in linked:
                    continue
                L = pcbnew.B_Cu if p.IsOnLayer(pcbnew.B_Cu) else pcbnew.F_Cu
                px, py = TO(p.GetPosition().x), TO(p.GetPosition().y)
                obst = copper_obstacles(board, L, exclude_net=nc)
                other = copper_obstacles(board, pcbnew.F_Cu if L == pcbnew.B_Cu else pcbnew.B_Cu, exclude_net=nc)
                vias = [Point(TO(t.GetPosition().x), TO(t.GetPosition().y)) for t in board.GetTracks() if t.GetClass() == "PCB_VIA"]
                sx, sy = TO(p.GetSize().x), TO(p.GetSize().y)
                if abs(p.GetOrientation().AsDegrees()) % 180 == 90:
                    sx, sy = sy, sx
                dx0, dy0 = px - TO(c.x), py - TO(c.y)
                pps = pcbnew.SHAPE_POLY_SET()
                p.TransformShapeToPolygon(pps, L, 0, MM(0.005))
                from shapely.ops import unary_union
                padpoly = unary_union(copperconn._polys(pps)).buffer(-0.02)
                tw = min(0.3, sx, sy)                      # an QFN-Pins (0,2 mm) nicht breiter als das Pad
                cands = []
                for k in range(16):
                    a = math.radians(k * 22.5)
                    ux, uy = math.cos(a), math.sin(a)
                    for d in (0.0, 0.2, 0.4, 0.7, 1.0):
                        dist = abs(ux) * sx / 2 + abs(uy) * sy / 2 + 0.3 + 0.2 + d
                        score = d * 2 - (ux * dx0 + uy * dy0) / (math.hypot(dx0, dy0) + 1e-6)
                        cands.append((score, px + ux * dist, py + uy * dist))
                cands.sort()
                dbg = os.environ.get("DBG_PAD") == "%s.%s" % (fp.GetReference(), p.GetNumber())
                for score, vx, vy in cands:
                    v = Point(vx, vy)
                    why = None
                    if not shape.contains(v.buffer(0.3)):
                        why = "Rand"
                    elif any(ra.intersects(v.buffer(0.3)) for ra in rule_areas):
                        why = "Sperrfläche"
                    elif any(x0 <= vx - OX <= x1 and y0 <= vy - OY <= y1 for (x0, y0, x1, y1) in no_via):
                        why = "Gasse"
                    elif obst.distance(v) < 0.3 + 0.16 or other.distance(v) < 0.3 + 0.16:
                        why = "Kupfer %.2f/%.2f" % (obst.distance(v), other.distance(v))
                    elif any(vv.distance(v) < 0.6 + 0.25 for vv in vias):
                        why = "Via"
                    elif obst.distance(LineString([(px, py), (vx, vy)]).difference(padpoly)) < tw / 2 + 0.16:
                        why = "Bahn"
                    if dbg:
                        print("  %.2f %.2f %s" % (vx - OX, vy - OY, why))
                    if why:
                        continue
                    via = pcbnew.PCB_VIA(board)
                    via.SetPosition(pcbnew.VECTOR2I(MM(vx), MM(vy)))
                    via.SetWidth(MM(0.6))
                    via.SetDrill(MM(0.3))
                    via.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
                    via.SetNet(net)
                    board.Add(via)
                    t = pcbnew.PCB_TRACK(board)
                    t.SetStart(p.GetPosition())
                    t.SetEnd(via.GetPosition())
                    t.SetWidth(MM(tw))
                    t.SetLayer(L)
                    t.SetNet(net)
                    board.Add(t)
                    n += 1
                    break
                else:
                    missing.append("%s.%s" % (fp.GetReference(), p.GetNumber()))
    if missing:
        print("Kein Platz für Via an:", ", ".join(missing))
    return n


# --------------------------------------------------------------------------- Routing
def _rule_area(board, pts_mm, layers, tracks=True, vias=True, name="Router"):
    z = pcbnew.ZONE(board)
    ls = pcbnew.LSET()
    for l in layers:
        ls.AddLayer(l)
    z.SetLayerSet(ls)
    ol = z.Outline()
    ol.NewOutline()
    for (x, y) in pts_mm:
        ol.Append(MM(x), MM(y))
    z.SetIsRuleArea(True)
    z.SetDoNotAllowCopperPour(False)
    z.SetDoNotAllowTracks(tracks)
    z.SetDoNotAllowVias(vias)
    z.SetDoNotAllowPads(False)
    z.SetDoNotAllowFootprints(False)
    z.SetZoneName(name)
    board.Add(z)
    return z


RULES = """(rules PCB board
  (autoroute_settings
    (fanout off)
    (autoroute on)
    (postroute on)
    (vias on)
    (via_costs 40)
    (plane_via_costs 5)
    (start_ripup_costs 100)
    (start_pass_no 1)
    (layer_rule F.Cu
      (active on)
      (preferred_direction horizontal)
      (preferred_direction_trace_costs 3.0)
      (against_preferred_direction_trace_costs 3.5)
    )
    (layer_rule B.Cu
      (active on)
      (preferred_direction vertical)
      (preferred_direction_trace_costs 1.0)
      (against_preferred_direction_trace_costs 1.3)
    )
  )
)
"""


def route(board, pcbpath, T, L, passes=100):
    base = pcbpath.replace(".kicad_pcb", "")
    core = set(transplant.CORE)
    # 1) Übernommenes Kupfer sperren, Kleinflächen füllen und für den Router als Sperrfläche markieren
    for t in board.GetTracks():
        t.SetLocked(True)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    temp = []
    for pts, layers in T.keepout_outlines():
        temp.append(_rule_area(board, [(TO(x), TO(y)) for x, y in pts], layers, name="Router Kern"))
    # Vorderseite unter dem Kern bleibt GND-Fläche: keine Bahnen (Vias erlaubt)
    fpu = board.FindFootprintByReference("U1")
    c = fpu.GetPosition()
    ux0, uy0, ux1, uy1 = TO(c.x) - 3.2, TO(c.y) - 3.2, TO(c.x) + 3.2, TO(c.y) + 3.2     # innerhalb des Padrings
    temp.append(_rule_area(board, [(ux0, uy0), (ux1, uy0), (ux1, uy1), (ux0, uy1)], [pcbnew.F_Cu],
                           tracks=True, vias=False, name="Router GND vorne"))
    # Randabstand 0,3 mm auch für den Router (er hält sonst nur den Leiterabstand ein)
    W, H = L["W"], L["H"]
    for (a, b, c, d_) in ((0, 0, W, 0.5), (0, H - 0.5, W, H), (0, 0, 0.5, H), (W - 0.5, 0, W, H)):
        temp.append(_rule_area(board, [(OX + a, OY + b), (OX + c, OY + b), (OX + c, OY + d_), (OX + a, OY + d_)],
                               [pcbnew.F_Cu, pcbnew.B_Cu], name="Router Rand"))
    # unter dem Funkmodul keine Bahnen und Vias (Modulunterseite liegt auf)
    cx, cy = L["rm2"]
    ax0, ay0, ax1, ay1 = OX + cx - 5.6, OY + cy - 6.6, OX + cx + 5.6, OY + L["H"] - 0.2
    temp.append(_rule_area(board, [(ax0, ay0), (ax1, ay0), (ax1, ay1), (ax0, ay1)], [pcbnew.F_Cu, pcbnew.B_Cu],
                           name="Router RM2"))
    # 2) Welche Netze braucht der Router? (Gruppen schon verbundener Pads)
    keep_pins = {}
    drop = {"GND", "+1V1", "+3V3"}             # GND und 3V3 über Vias an die Innenlagen
    for net in {p.GetNetname() for fp in board.GetFootprints() for p in fp.Pads() if p.GetNetname()}:
        if net in drop:
            continue
        groups = copperconn.clusters(board, net)
        if len(groups) <= 1:
            # fertige Netze (z. B. vorverlegt) bleiben in der Netzliste: ihre Bahnen und Vias stehen
            # in der DSN, und Freerouting hängt sich auf, wenn ein Via auf ein unbekanntes Netz zeigt
            continue
        # je Gruppe genügt ein Vertreter (übernommene Bahnen sind feste Leiter desselben Netzes);
        # Pads, die nur über eine Kernfläche verbunden sind, bekommen so keine zusätzlichen Bahnen
        if not os.environ.get("REP_PINS"):
            continue
        sel = set()
        for g in groups:
            if len(g) == 1:
                sel |= {(r, p) for r, p, _ in g}
                continue
            other = sorted((r, p) for r, p, _ in g if r != "U1")
            sel.add(other[0] if other else sorted((r, p) for r, p, _ in g)[0])
        keep_pins[net] = sel
    # 3) DSN schreiben, Netze filtern, Lagenkosten setzen
    dsn, ses = base + ".dsn", base + ".ses"
    if not pcbnew.ExportSpecctraDSN(board, dsn):
        raise SystemExit("DSN-Export fehlgeschlagen")
    d = open(dsn, encoding="utf-8").read()

    def netfilter(m):
        name = m.group(1).strip('"')
        if name in drop:
            return ""
        if name in keep_pins:
            pins = m.group(2).split()
            ok = []
            for tok in pins:
                ref, _, pad = tok.strip('"').rpartition("-")
                pad = pad.split("@")[0]
                if (ref, pad) in keep_pins[name]:
                    ok.append(tok)
            return '(net %s (pins %s))' % (m.group(1), " ".join(ok))
        return m.group(0)
    d = re.sub(r'\(net ("[^"]*"|[^\s()]+)\s*\(pins([^)]*)\)\s*\)', netfilter, d)
    # Kernflächen nicht als Leiterflächen ("plane") weitergeben: an ihrer Stelle stehen Sperrflächen
    if os.environ.get("DROP_PLANES"):           # Freerouting hängt sich dann beim Laden auf
        d = re.sub(r'\n\s*\(plane [^\n]*(?:\n(?!\s*\((?:plane|keepout|via|rule|layer|boundary|control|autoroute)\b)[^\n]*)*', '', d)
    # neue Bahnen mit mindestens 0,15 mm Abstand verlegen
    d = re.sub(r"\(clearance (\d+(?:\.\d+)?)", lambda m: "(clearance %s" % (m.group(1) if float(m.group(1)) >= 150 else "150"), d)
    open(dsn, "w", encoding="utf-8").write(d)
    # Lagenkosten: Vorderseite (GND-Fläche) dreimal so teuer wie die Bestückungsseite
    rules = base + ".rules"
    open(rules, "w").write(RULES)
    if os.environ.get("DSN_ONLY"):
        raise SystemExit("DSN geschrieben: " + dsn)
    if os.path.exists(ses):
        os.remove(ses)
    import tempfile
    cfg = os.path.join(tempfile.gettempdir(), "freerouting.json")
    try:
        js = json.load(open(cfg))
    except Exception:
        js = {}
    js.update({"disable_analytics": True, "dialog_confirmation_timeout": 1, "num_threads": 1})
    json.dump(js, open(cfg, "w"), indent=2)
    cmd = ["xvfb-run", "-a", "java", "-jar", G.FREEROUTING, "-de", dsn, "-dr", rules, "-do", ses, "-mp", str(passes)]
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, start_new_session=True)
    try:
        out, _ = proc.communicate(timeout=int(os.environ.get("ROUTE_TIMEOUT", "1500")))
    except subprocess.TimeoutExpired:
        import signal
        os.killpg(proc.pid, signal.SIGKILL)          # auch Java unter xvfb-run beenden
        out, _ = proc.communicate()
    r = subprocess.CompletedProcess(cmd, proc.returncode, out, "")
    open(base + ".freerouting.log", "w").write(r.stdout + r.stderr)
    if not os.path.exists(ses):
        print((r.stdout + r.stderr)[-3000:])
        raise SystemExit("Freerouting hat keine SES-Datei geschrieben")
    nseg, nvia = import_ses(board, ses)
    for z in temp:
        board.Remove(z)
    for t in board.GetTracks():
        t.SetLocked(False)
    return nseg, nvia


def import_ses(board, ses):
    """Nur neue Leiterbahnen übernehmen (geschützte/feste aus der DSN überspringen)."""
    doc = parse(open(ses, encoding="utf-8").read())
    routes = find(doc, "routes")
    res = find(routes, "resolution")
    unit, per = str(res[1]), float(res[2])
    scale_nm = {"um": 1000.0, "mm": 1e6, "mil": 25400.0, "inch": 2.54e7}[unit] / per

    def xy(x, y):
        return pcbnew.VECTOR2I(int(round(float(x) * scale_nm)), int(round(-float(y) * scale_nm)))

    layers = {"F.Cu": pcbnew.F_Cu, "B.Cu": pcbnew.B_Cu}
    vias = {}
    lib = find(routes, "library_out")
    if lib:
        for ps in findall(lib, "padstack"):
            m = re.search(r"_(\d+):(\d+)_um", str(ps[1]))
            if m:
                vias[str(ps[1])] = (int(m.group(1)) * 1000, int(m.group(2)) * 1000)
    nseg = nvia = 0
    for net in findall(find(routes, "network_out"), "net"):
        ni = board.FindNet(str(net[1]))
        if ni is None:
            raise SystemExit("Netz aus SES unbekannt: " + str(net[1]))
        for w in findall(net, "wire"):
            ty = find(w, "type")
            if ty and str(ty[1]) in ("protect", "fix"):
                continue
            path = find(w, "path")
            layer = layers[str(path[1])]
            width = int(round(float(path[2]) * scale_nm))
            co = path[3:]
            pts = [xy(co[i], co[i + 1]) for i in range(0, len(co) - 1, 2)]
            for a, b in zip(pts, pts[1:]):
                if a == b:
                    continue
                t = pcbnew.PCB_TRACK(board)
                t.SetStart(a)
                t.SetEnd(b)
                t.SetWidth(width)
                t.SetLayer(layer)
                t.SetNet(ni)
                board.Add(t)
                nseg += 1
        for v in findall(net, "via"):
            ty = find(v, "type")
            if ty and str(ty[1]) in ("protect", "fix"):
                continue
            d, drill = vias.get(str(v[1]), (600000, 300000))
            via = pcbnew.PCB_VIA(board)
            via.SetPosition(xy(v[2], v[3]))
            via.SetWidth(d)
            via.SetDrill(drill)
            via.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
            via.SetNet(ni)
            board.Add(via)
            nvia += 1
    return nseg, nvia


# --------------------------------------------------------------------------- Flächen und Abschluss
def add_zones(board, L):
    gnd, v33 = board.FindNet("GND"), board.FindNet("+3V3")
    W, H = L["W"], L["H"]
    for layer, net, name, conn in ((pcbnew.In1_Cu, v33, "3V3 innen", pcbnew.ZONE_CONNECTION_THT_THERMAL),
                                   (pcbnew.In2_Cu, gnd, "GND innen", pcbnew.ZONE_CONNECTION_THT_THERMAL),
                                   (pcbnew.F_Cu, gnd, "GND vorne", pcbnew.ZONE_CONNECTION_THT_THERMAL),
                                   (pcbnew.B_Cu, gnd, "GND hinten", pcbnew.ZONE_CONNECTION_THT_THERMAL)):
        z = G.rect_zone(board, -1, -1, W + 1, H + 1, [layer])
        z.SetNetCode(net.GetNetCode())
        z.SetLocalClearance(MM(0.2))
        z.SetMinThickness(MM(0.2))
        z.SetPadConnection(conn)
        z.SetThermalReliefGap(MM(0.3))
        z.SetThermalReliefSpokeWidth(MM(0.3))
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_NEVER)
        z.SetZoneName(name)
        z.SetAssignedPriority(0)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())


def stitch(board, L, pitch=2.5):
    """GND-Vias im Raster überall dort, wo vorne und hinten GND-Fläche ist (verbindet sie mit In2)."""
    from shapely.geometry import Point
    from shapely.ops import unary_union
    gnd = board.FindNet("GND")

    def fill(layer):
        parts = []
        for z in board.Zones():
            if not z.GetIsRuleArea() and z.GetNetCode() == gnd.GetNetCode() and z.IsOnLayer(layer):
                parts += copperconn._polys(z.GetFilledPolysList(layer))
        return unary_union(parts) if parts else None
    f, b = fill(pcbnew.F_Cu), fill(pcbnew.B_Cu)
    if f is None or b is None:
        return 0
    area = f.intersection(b).buffer(-0.36)
    vias = [Point(TO(t.GetPosition().x), TO(t.GetPosition().y)) for t in board.GetTracks() if t.GetClass() == "PCB_VIA"]
    holes = [Point(TO(p.GetPosition().x), TO(p.GetPosition().y)).buffer(TO(p.GetDrillSize().x) / 2)
             for fp in board.GetFootprints() for p in fp.Pads() if p.GetDrillSize().x > 0]
    n = 0
    y = pitch / 2
    while y < L["H"]:
        x = pitch / 2
        while x < L["W"]:
            p = Point(OX + x, OY + y)
            if area.contains(p) and all(p.distance(v) > 0.9 for v in vias) and all(h.distance(p) > 0.6 for h in holes):
                v = pcbnew.PCB_VIA(board)
                v.SetPosition(pcbnew.VECTOR2I(MM(OX + x), MM(OY + y)))
                v.SetWidth(MM(0.6))
                v.SetDrill(MM(0.3))
                v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
                v.SetNet(gnd)
                board.Add(v)
                vias.append(p)
                n += 1
            x += pitch
        y += pitch
    return n


_GRAVEYARD = []      # entfernte Bahnen nie freigeben: sonst verliert SWIG danach die Typen (KiCad 7)


def trim_dangling(board):
    """Offene Enden von Signalbahnen aufräumen: Reste der übernommenen Ansätze hinter der Stelle, an der
    Freerouting angeschlossen hat, Kleinststücke und Stücke, die ganz auf einer anderen Bahn liegen.
    Ein offenes Ende wird bis zur nächsten Abzweigung zurückgenommen, ohne Abzweigung fällt das Stück
    weg. Entschieden wird auf einer Kopie der Geometrie; jede Änderung, die eine Verbindung trennen
    würde, wird verworfen. Erst am Ende wird die Platine geändert."""
    import math
    from shapely.geometry import LineString, Point
    power = {"GND", "+3V3", "+1V1", "VBUS"}
    lay = (pcbnew.F_Cu, pcbnew.B_Cu)
    T, V, P = {}, {}, {}           # Bahnen (uuid -> Daten), Vias und Pads je Netz
    objs = {}
    for t in board.GetTracks():
        net = t.GetNetname()
        if t.GetClass() == "PCB_VIA":
            V.setdefault(net, []).append((TO(t.GetX()), TO(t.GetY()), TO(t.GetWidth()) / 2))
        elif t.GetClass() == "PCB_TRACK" and t.GetLayer() in lay:
            u = t.m_Uuid.AsString()
            objs[u] = t
            T[u] = dict(net=net, L=t.GetLayer(), a=(TO(t.GetX()), TO(t.GetY())),
                        b=(TO(t.GetEndX()), TO(t.GetEndY())), w=TO(t.GetWidth()), gone=False, moved=False)
    for fp in board.GetFootprints():
        for idx, p in enumerate(fp.Pads()):
            for L in lay:
                if p.IsOnLayer(L):
                    ps = pcbnew.SHAPE_POLY_SET()
                    p.TransformShapeToPolygon(ps, L, 0, MM(0.005))
                    for g in copperconn._polys(ps):
                        P.setdefault(p.GetNetname(), []).append(((fp.GetReference(), idx), L, g))
    Z = {}
    for z in board.Zones():
        if not z.GetIsRuleArea():
            for L in lay:
                if z.IsOnLayer(L):
                    Z.setdefault(z.GetNetname(), []).extend((L, g) for g in copperconn._polys(z.GetFilledPolysList(L)))

    def seg(d):
        return LineString([d["a"], d["b"]]).buffer(d["w"] / 2)

    def groups(net):
        items = []                 # (Schlüssel, Lage oder None für beide, Geometrie)
        for key, L, g in P.get(net, []):
            items.append((("pad",) + key, L, g))
        for k, (x, y, r) in enumerate(V.get(net, [])):
            items.append((("via", k), None, Point(x, y).buffer(r)))
        for u, d in T.items():
            if d["net"] == net and not d["gone"]:
                items.append((("trk", u), d["L"], seg(d)))
        for k, (L, g) in enumerate(Z.get(net, [])):
            items.append((("zone", k), L, g))
        par = {}

        def f(x):
            par.setdefault(x, x)
            while par[x] != x:
                par[x] = par[par[x]]
                x = par[x]
            return x
        for i, (ki, Li, gi) in enumerate(items):
            f(ki)
            for kj, Lj, gj in items[:i]:
                if (Li is None or Lj is None or Li == Lj) and gi.intersects(gj):
                    par[f(ki)] = f(kj)
        return len({f(k) for k, _, _ in items if k[0] == "pad"})

    def touches(u, pt):
        d = T[u]
        net, L, w = d["net"], d["L"], d["w"]
        P0 = Point(pt)
        for v, o in T.items():
            if v != u and not o["gone"] and o["net"] == net and o["L"] == L and \
                    LineString([o["a"], o["b"]]).distance(P0) <= (o["w"] + w) / 2:
                return True
        for x, y, r in V.get(net, []):
            if math.hypot(x - pt[0], y - pt[1]) <= r + w / 2:
                return True
        for _, PL, g in P.get(net, []):
            if PL == L and g.distance(P0) <= w / 2:
                return True
        return False

    n = 0
    skip = set()
    changed = True
    while changed:
        changed = False
        for u, d in T.items():
            if d["gone"] or u in skip:
                continue
            net = d["net"]
            length = math.dist(d["a"], d["b"])
            if net in power and length > 0.5:
                continue
            before = None
            covered = any(v != u and not o["gone"] and o["net"] == net and o["L"] == d["L"] and o["w"] >= d["w"]
                          and LineString([o["a"], o["b"]]).distance(Point(d["a"])) <= o["w"] / 2
                          and LineString([o["a"], o["b"]]).distance(Point(d["b"])) <= o["w"] / 2
                          for v, o in T.items())
            if length < 0.01 or covered:
                before = groups(net)
                d["gone"] = True
                if groups(net) > before:
                    d["gone"] = False
                    skip.add(u)
                    continue
                n += 1
                changed = True
                continue
            for end in ("a", "b"):
                other = "b" if end == "a" else "a"
                pa, pb = d[end], d[other]
                if touches(u, pa):
                    continue
                # Abzweigungen auf diesem Stück: Enden anderer Bahnen und Vias desselben Netzes
                L2 = (pb[0] - pa[0]) ** 2 + (pb[1] - pa[1]) ** 2
                best = None
                cands = [o[k] for v, o in T.items() if v != u and not o["gone"] and o["net"] == net
                         and o["L"] == d["L"] for k in ("a", "b")] + [(x, y) for x, y, _ in V.get(net, [])]
                for q in cands:
                    t_ = ((q[0] - pa[0]) * (pb[0] - pa[0]) + (q[1] - pa[1]) * (pb[1] - pa[1])) / L2
                    if 0 < t_ < 1 and math.hypot(pa[0] + t_ * (pb[0] - pa[0]) - q[0],
                                                 pa[1] + t_ * (pb[1] - pa[1]) - q[1]) < 0.01:
                        if best is None or t_ < best[0]:
                            best = (t_, q)
                before = groups(net)
                old = dict(d)
                if best is None:
                    d["gone"] = True
                else:
                    d[end] = best[1]
                    d["moved"] = True
                if groups(net) > before:
                    d.update(old)
                    skip.add(u)
                    break
                if os.environ.get("TRIM_DEBUG"):
                    print("  aufgeräumt", net, end, pa, "weg" if best is None else "gekürzt")
                n += 1
                changed = True
                break
    # erst jetzt die Platine ändern
    for u, d in T.items():
        t = objs[u]
        if d["gone"]:
            board.Remove(t)
            _GRAVEYARD.append(t)
        elif d["moved"]:
            t.SetStart(G.V(d["a"][0] - OX, d["a"][1] - OY))
            t.SetEnd(G.V(d["b"][0] - OX, d["b"][1] - OY))
    return n


def finish(board, pcbpath, L):
    if os.environ.get("TRIM_DEBUG"):
        pcbnew.SaveBoard(pcbpath.replace(".kicad_pcb", "-vor-aufraeumen.kicad_pcb"), board)
    nt = trim_dangling(board)
    print("Offene Bahnenden aufgeräumt:", nt, flush=True)
    add_zones(board, L)
    nv = stitch(board, L)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    for z in board.Zones():
        if not z.GetIsRuleArea():
            z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(pcbpath, board)
    pro = pcbpath.replace(".kicad_pcb", ".kicad_pro")
    write_project(pro, os.path.basename(pcbpath)[:-10])
    board = pcbnew.LoadBoard(pcbpath)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    counts, txt = G.drc(board, pcbpath)
    pcbnew.SaveBoard(pcbpath, board)
    write_project(pro, os.path.basename(pcbpath)[:-10])
    counts["GND-Vias Raster"] = nv
    counts["Kupfer < 0,15 mm"] = G.thin_copper(board)
    return board, counts


def attempt(projdir, name, passes, route_it=True):
    pcbpath, L, T = build_board(projdir, name)
    board = pcbnew.LoadBoard(pcbpath)          # liest die Regeln aus der .kicad_pro
    # Transplantat-Objekte nach dem Neuladen wiederfinden (über die gespeicherten UUIDs)
    T.b = board
    T.items = [t for t in board.GetTracks() if t.m_Uuid.AsString() in T.ids] + \
              [z for z in board.Zones() if z.GetZoneName().startswith("Kern ")]
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    ntr, nvia = preroute_c.apply(board)
    print("Vorverlegt: %d Bahnen, %d Vias" % (ntr, nvia), flush=True)
    n = plane_fanout(board, {"U1"}, L.get("no_via", ()), skip_u1=True)
    n += plane_fanout(board, set(), L.get("no_via", ()), nets=("+3V3",), only={"U1"})
    print("Vias an GND-/3V3-Pads:", n, flush=True)
    open_nets = []
    if route_it:
        nseg, nvia = route(board, pcbpath, T, L, passes)
        print("Freerouting (%d Durchgänge): %d Segmente, %d Vias" % (passes, nseg, nvia), flush=True)
        open_nets = sorted(n for n in {p.GetNetname() for fp in board.GetFootprints() for p in fp.Pads() if p.GetNetname()}
                           if n not in ("GND", "+1V1", "+3V3") and len(copperconn.clusters(board, n)) > 1)
        print("offen:", open_nets, flush=True)
    board, counts = finish(board, pcbpath, L)
    return pcbpath, counts, open_nets


def main():
    projdir, name = sys.argv[1:3]
    if "--no-route" in sys.argv:
        print(name, attempt(projdir, name, 0, False)[1])
        return
    plan = [int(x) for x in os.environ.get("PASSES", "100,150,120,180").split(",")]
    best = None
    for i, passes in enumerate(plan):
        pcbpath, counts, open_nets = attempt(projdir, name, passes)
        un = counts.get("unconnected pads", 99)
        print("Versuch %d: %s" % (i + 1, counts), flush=True)
        if best is None or un < best[0]:
            best = (un, counts)
            for ext in (".kicad_pcb", "-drc.rpt", ".kicad_pro"):
                f = pcbpath.replace(".kicad_pcb", ext)
                subprocess.run(["cp", f, f + ".best"])
        if un == 0:
            break
    for ext in (".kicad_pcb", "-drc.rpt", ".kicad_pro"):
        f = pcbpath.replace(".kicad_pcb", ext)
        os.replace(f + ".best", f)
    print(name, best[1])


if __name__ == "__main__":
    main()
