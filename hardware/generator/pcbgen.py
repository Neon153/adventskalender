# Erzeugt eine Leiterplatte (.kicad_pcb, KiCad 7) aus der Netzliste des Schaltplans und layouts.py,
# routet sie mit Freerouting, füllt die GND-Flächen und schreibt den DRC-Bericht.
#
#   python3 pcbgen.py <projektordner> <projektname> <front|kompakt> <A|B> [--no-route]
#
# Erwartet <projektordner>/<projektname>.kicad_sch und lib/ (wird von build.py angelegt).
import json
import math
import os
import re
import subprocess
import sys

import pcbnew
from sexp import parse, find, findall
import layouts

MM = pcbnew.FromMM
OX, OY = 100.0, 100.0                       # Platinenecke auf dem Zeichenblatt
FPROOT = "/usr/share/kicad/footprints"
FREEROUTING = os.environ.get("FREEROUTING_JAR",
                             os.path.join(os.path.dirname(os.path.abspath(__file__)), "freerouting.jar"))

POWER_NETS = ("VBUS", "/VBUS_F", "/VSYS", "GND", "+3V3")


def V(x, y):
    return pcbnew.VECTOR2I(MM(OX + x), MM(OY + y))


# --------------------------------------------------------------------------- Netzliste
def read_netlist(path):
    doc = parse(open(path, encoding="utf-8").read())
    comps = {}
    for c in findall(find(doc, "components"), "comp"):
        ref = str(find(c, "ref")[1])
        fields = {}
        fl = find(c, "fields")
        if fl:
            for f in findall(fl, "field"):
                fields[str(find(f, "name")[1])] = str(f[2]) if len(f) > 2 else ""
        props = {str(find(p, "name")[1]): (str(find(p, "value")[1]) if find(p, "value") else "")
                 for p in findall(c, "property")}
        comps[ref] = dict(value=str(find(c, "value")[1]), fp=str(find(c, "footprint")[1]),
                          uuid=str(find(c, "tstamps")[1]), fields=fields, props=props)
    nets = {}
    for n in findall(find(doc, "nets"), "net"):
        name = str(find(n, "name")[1])
        nets[name] = [(str(find(x, "ref")[1]), str(find(x, "pin")[1])) for x in findall(n, "node")]
    return comps, nets


# --------------------------------------------------------------------------- Projektdatei
def netclass(name, track, clearance, via_d, via_drill):
    return {"bus_width": 12, "clearance": clearance, "diff_pair_gap": 0.25, "diff_pair_via_gap": 0.25,
            "diff_pair_width": 0.2, "line_style": 0, "microvia_diameter": 0.3, "microvia_drill": 0.1,
            "name": name, "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)",
            "track_width": track, "via_diameter": via_d, "via_drill": via_drill, "wire_width": 6}


def write_project(path, name):
    severities = {"courtyards_overlap": "error", "silk_over_copper": "warning", "silk_overlap": "warning",
                  "silk_edge_clearance": "warning", "lib_footprint_issues": "ignore",
                  "lib_footprint_mismatch": "ignore", "text_height": "warning", "text_thickness": "warning",
                  "solder_mask_bridge": "error", "starved_thermal": "warning", "footprint_type_mismatch": "ignore",
                  "missing_courtyard": "ignore", "npth_inside_courtyard": "ignore",
                  "pth_inside_courtyard": "ignore", "padstack": "warning",
                  # KiCad 7.0 meldet an den GND-Flächen pauschal 0,106 mm, ohne Ort; thin_copper() prüft
                  # die Kupfergeometrie stattdessen selbst (nichts unter 0,15 mm)
                  "connection_width": "ignore"}
    pro = {
        "board": {
            "3dviewports": [],
            "design_settings": {
                "defaults": {"board_outline_line_width": 0.1, "copper_line_width": 0.2, "copper_text_size_h": 1.5,
                             "copper_text_size_v": 1.5, "copper_text_thickness": 0.3, "other_line_width": 0.1,
                             "silk_line_width": 0.12, "silk_text_size_h": 1.0, "silk_text_size_v": 1.0,
                             "silk_text_thickness": 0.15, "pads": {"drill": 0.8, "height": 1.6, "width": 1.6},
                             "zones": {"min_clearance": 0.3}},
                "diff_pair_dimensions": [],
                "drc_exclusions": [],
                "meta": {"version": 2},
                "rule_severities": severities,
                "rules": {"allow_blind_buried_vias": False, "allow_microvias": False,
                          "max_error": 0.005, "min_clearance": 0.2, "min_connection": 0.15,
                          "min_copper_edge_clearance": 0.3, "min_hole_clearance": 0.25,
                          "min_hole_to_hole": 0.25, "min_microvia_diameter": 0.2, "min_microvia_drill": 0.1,
                          "min_resolved_spokes": 1, "min_silk_clearance": 0.0, "min_text_height": 0.8,
                          "min_text_thickness": 0.08, "min_through_hole_diameter": 0.3,
                          "min_track_width": 0.2, "min_via_annular_width": 0.13, "min_via_diameter": 0.5,
                          "solder_mask_clearance": 0.0, "solder_mask_min_width": 0.0,
                          "solder_mask_to_copper_clearance": 0.0, "use_height_for_length_calcs": True},
                "teardrop_options": [], "teardrop_parameters": [],
                "track_widths": [0.0, 0.25, 0.4, 0.6, 0.8],
                "via_dimensions": [{"diameter": 0.0, "drill": 0.0}, {"diameter": 0.6, "drill": 0.3},
                                   {"diameter": 0.8, "drill": 0.4}],
                "zones_allow_external_fillets": False,
            },
            "layer_presets": [], "viewports": [],
        },
        "boards": [],
        "cvpcb": {"equivalence_files": []},
        "libraries": {"pinned_footprint_libs": [], "pinned_symbol_libs": []},
        "meta": {"filename": name + ".kicad_pro", "version": 1},
        "net_settings": {
            "classes": [netclass("Default", 0.25, 0.2, 0.6, 0.3), netclass("Power", 0.4, 0.2, 0.8, 0.4)],
            "meta": {"version": 3},
            "net_colors": None, "netclass_assignments": None,
            "netclass_patterns": [{"netclass": "Power", "pattern": p} for p in POWER_NETS],
        },
        "pcbnew": {"last_paths": {"gencad": "", "idf": "", "netlist": "", "specctra_dsn": "", "step": "",
                                  "vrml": ""}, "page_layout_descr_file": ""},
        "schematic": {"legacy_lib_dir": "", "legacy_lib_list": []},
        "sheets": [], "text_variables": {},
    }
    json.dump(pro, open(path, "w"), indent=2)


# --------------------------------------------------------------------------- Zeichenhilfen
def seg(board, a, b, layer=pcbnew.Edge_Cuts, w=0.1):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(V(*a))
    s.SetEnd(V(*b))
    s.SetLayer(layer)
    s.SetWidth(MM(w))
    board.Add(s)


def arc(board, start, mid, end, layer=pcbnew.Edge_Cuts, w=0.1):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_ARC)
    s.SetArcGeometry(V(*start), V(*mid), V(*end))
    s.SetLayer(layer)
    s.SetWidth(MM(w))
    board.Add(s)


def outline(board, W, H, notches, r=layouts.R_CORNER):
    """Umriss im Uhrzeigersinn, runde Außenecken, rechteckige Aussparungen an den Kanten."""
    nt = {}
    for side, a0, a1, d in notches:
        nt.setdefault(side, []).append((a0, a1, d))
    c = r * (1 - math.sqrt(0.5))
    pts = []                                          # Polylinie, Bögen separat

    def run(points):
        for i in range(len(points) - 1):
            seg(board, points[i], points[i + 1])

    # oben: links -> rechts
    p = [(r, 0.0)]
    for a0, a1, d in sorted(nt.get("top", [])):
        p += [(a0, 0.0), (a0, d), (a1, d), (a1, 0.0)]
    p.append((W - r, 0.0))
    run(p)
    arc(board, (W - r, 0.0), (W - c, c), (W, r))
    p = [(W, r)]
    for a0, a1, d in sorted(nt.get("right", [])):
        p += [(W, a0), (W - d, a0), (W - d, a1), (W, a1)]
    p.append((W, H - r))
    run(p)
    arc(board, (W, H - r), (W - c, H - c), (W - r, H))
    p = [(W - r, H)]
    for a0, a1, d in sorted(nt.get("bottom", []), reverse=True):
        p += [(a1, H), (a1, H - d), (a0, H - d), (a0, H)]
    p.append((r, H))
    run(p)
    arc(board, (r, H), (c, H - c), (0.0, H - r))
    p = [(0.0, H - r)]
    for a0, a1, d in sorted(nt.get("left", []), reverse=True):
        p += [(0.0, a1), (d, a1), (d, a0), (0.0, a0)]
    p.append((0.0, r))
    run(p)
    arc(board, (0.0, r), (c, c), (r, 0.0))


def text(board, s, x, y, layer, size=1.0, bold=False, angle=0, just=None):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(V(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(MM(size), MM(size)))
    t.SetTextThickness(MM(size * (0.2 if bold else 0.15)))
    if angle:
        t.SetTextAngleDegrees(angle)
    if layer in (pcbnew.B_SilkS, pcbnew.B_Fab, pcbnew.B_Cu):
        t.SetMirrored(True)
    if just == "left":
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
    elif just == "right":
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_RIGHT)
    board.Add(t)
    return t


def rect_zone(board, x0, y0, x1, y1, layers):
    z = pcbnew.ZONE(board)
    ls = pcbnew.LSET()
    for l in layers:
        ls.AddLayer(l)
    z.SetLayerSet(ls)
    ol = z.Outline()
    ol.NewOutline()
    for (x, y) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
        ol.Append(MM(OX + x), MM(OY + y))
    board.Add(z)
    return z


# --------------------------------------------------------------------------- Bauteile
def load_fp(libid, libdir):
    lib, name = libid.split(":")
    path = os.path.join(libdir, "Adventskalender.pretty") if lib == "Adventskalender" else f"{FPROOT}/{lib}.pretty"
    fp = pcbnew.FootprintLoad(path, name)
    if fp is None:
        raise SystemExit("Footprint fehlt: " + libid)
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    return fp


def place(fp, x, y, rot, side):
    fp.SetPosition(V(x, y))
    if side == "B":
        fp.Flip(fp.GetPosition(), True)
    fp.SetOrientationDegrees(rot)


def build_board(projdir, name, form, variant):
    L = layouts.FORMS[form](variant)
    libdir = os.path.join(projdir, "lib")
    comps, nets = read_netlist(os.path.join(projdir, name + ".net"))
    pcbpath = os.path.join(projdir, name + ".kicad_pcb")
    write_project(os.path.join(projdir, name + ".kicad_pro"), name)
    board = pcbnew.NewBoard(pcbpath)
    ds = board.GetDesignSettings()
    board.SetCopperLayerCount(2)

    # Netze
    netinfo = {}
    for n in sorted(nets):
        ni = pcbnew.NETINFO_ITEM(board, n)
        board.Add(ni)
        netinfo[n] = ni
    pin_net = {}
    for n, nodes in nets.items():
        for ref, pin in nodes:
            pin_net[(ref, pin)] = n

    # Bauteile
    missing = [r for r in comps if r not in L["place"]]
    if missing:
        raise SystemExit("Keine Position für: " + ", ".join(missing))
    sheetfile = name + ".kicad_sch"
    for ref, c in sorted(comps.items()):
        fp = load_fp(c["fp"], libdir)
        board.Add(fp)
        fp.SetReference(ref)
        fp.SetValue(c["value"])
        fp.SetPath(pcbnew.KIID_PATH("/" + c["uuid"]))
        fp.SetProperty("Sheetfile", sheetfile)
        fp.SetProperty("Sheetname", "")
        for k in ("LCSC", "MPN", "Beschreibung", "Bestückung"):
            if k in c["fields"]:
                fp.SetProperty(k, c["fields"][k])
        x, y, rot, side = L["place"][ref]
        place(fp, x, y, rot, side)
        attrs = fp.GetAttributes()
        if c["fields"].get("Bestückung") in ("-",):
            attrs |= pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_EXCLUDE_FROM_POS_FILES
        fp.SetAttributes(attrs)
        for pad in fp.Pads():
            num = pad.GetNumber()
            if not num:
                continue
            n = pin_net.get((ref, num))
            if n:
                pad.SetNet(netinfo[n])
    # Befestigungslöcher und Zusatzteile (nur Platine)
    extra = [("H%d" % (i + 1), "MountingHole:MountingHole_3.2mm_M3", x, y) for i, (x, y) in enumerate(L["holes"])]
    extra += L.get("extra", [])
    for ref, libid, x, y in extra:
        fp = load_fp(libid, libdir)
        board.Add(fp)
        fp.SetReference(ref)
        fp.SetValue(libid.split(":")[1])
        fp.Reference().SetVisible(False)
        fp.Value().SetVisible(False)
        place(fp, x, y, 0, "F")
        fp.SetAttributes(fp.GetAttributes() | pcbnew.FP_BOARD_ONLY | pcbnew.FP_EXCLUDE_FROM_BOM
                         | pcbnew.FP_EXCLUDE_FROM_POS_FILES)

    outline(board, L["W"], L["H"], L["notches"])
    # Sperrflächen (Antenne): kein Kupfer, keine Leiterbahnen, keine Vias
    for (x0, y0, x1, y1) in L["keepout"]:
        z = rect_zone(board, x0, y0, x1, y1, [pcbnew.F_Cu, pcbnew.B_Cu])
        z.SetIsRuleArea(True)
        z.SetDoNotAllowCopperPour(True)
        z.SetDoNotAllowTracks(True)
        z.SetDoNotAllowVias(True)
        z.SetDoNotAllowPads(False)
        z.SetDoNotAllowFootprints(False)
        z.SetZoneName("Antenne")
    silk(board, L, variant)
    clip_silk(board)
    j1 = board.FindFootprintByReference("J1")
    if j1:
        j1.SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)   # Schirmlaschen voll an GND, keine dünnen Stege
    j4 = board.FindFootprintByReference("J4")
    if j4:
        j4.SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)   # Steckverbinder: GND-Pin voll angebunden
    place_refs(board, {"JP1": (0, 3.9), "JP2": (0, 3.9), "U1": (0, 0)})
    pcbnew.SaveBoard(pcbpath, board)
    return pcbpath, L


def stitch_vias(board, L, pitch=4.0, keep_out=()):
    """GND-Durchkontaktierungen im Raster überall dort, wo beide GND-Flächen sicher Platz haben."""
    from shapely.geometry import Polygon, Point
    from shapely.ops import unary_union
    gnd = board.FindNet("GND")

    def fill(layer):
        out = []
        for z in board.Zones():
            if z.GetIsRuleArea() or z.GetNetCode() != gnd.GetNetCode() or not z.IsOnLayer(layer):
                continue
            ps = z.GetFilledPolysList(layer)
            for i in range(ps.OutlineCount()):
                o = ps.Outline(i)
                poly = Polygon([(pcbnew.ToMM(o.CPoint(k).x) - OX, pcbnew.ToMM(o.CPoint(k).y) - OY)
                                for k in range(o.PointCount())],
                               [[(pcbnew.ToMM(h.CPoint(k).x) - OX, pcbnew.ToMM(h.CPoint(k).y) - OY)
                                 for k in range(h.PointCount())] for h in (ps.Hole(i, j) for j in range(ps.HoleCount(i)))])
                out.append(poly.buffer(0))
        return unary_union(out) if out else Polygon()

    both = fill(pcbnew.F_Cu).intersection(fill(pcbnew.B_Cu)).buffer(-0.55)
    holes = [((pcbnew.ToMM(p.GetPosition().x) - OX, pcbnew.ToMM(p.GetPosition().y) - OY), pcbnew.ToMM(p.GetDrillSize().x))
             for fp in board.GetFootprints() for p in fp.Pads() if p.GetDrillSize().x > 0]
    holes += [((pcbnew.ToMM(t.GetPosition().x) - OX, pcbnew.ToMM(t.GetPosition().y) - OY), pcbnew.ToMM(t.GetDrillValue()))
              for t in board.GetTracks() if t.GetClass() == "PCB_VIA"]
    n = 0
    y = pitch / 2
    while y < L["H"]:
        x = pitch / 2
        while x < L["W"]:
            if both.contains(Point(x, y)) and not any(x0 <= x <= x1 and y0 <= y <= y1 for x0, y0, x1, y1 in keep_out) \
                    and all((x - hx) ** 2 + (y - hy) ** 2 > (d / 2 + 0.15 + 0.6) ** 2 for (hx, hy), d in holes):
                v = pcbnew.PCB_VIA(board)
                v.SetPosition(V(x, y))
                v.SetWidth(MM(0.6))
                v.SetDrill(MM(0.3))
                v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
                v.SetNet(gnd)
                board.Add(v)
                holes.append(((x, y), 0.3))
                n += 1
            x += pitch
        y += pitch
    return n


def gnd_fill_parts(board, layer):
    from shapely.geometry import Polygon
    gnd = board.FindNet("GND")
    out = []
    for z in board.Zones():
        if z.GetIsRuleArea() or z.GetNetCode() != gnd.GetNetCode() or not z.IsOnLayer(layer):
            continue
        ps = z.GetFilledPolysList(layer)
        for i in range(ps.OutlineCount()):
            o = ps.Outline(i)
            out.append(Polygon([(pcbnew.ToMM(o.CPoint(k).x) - OX, pcbnew.ToMM(o.CPoint(k).y) - OY)
                                for k in range(o.PointCount())],
                               [[(pcbnew.ToMM(h.CPoint(k).x) - OX, pcbnew.ToMM(h.CPoint(k).y) - OY)
                                 for k in range(h.PointCount())] for h in (ps.Hole(i, j) for j in range(ps.HoleCount(i)))]).buffer(0))
    return out


def rescue_islands(board, keep_out=()):
    """Flächenstücke ohne GND-Anschluss bekommen eine Durchkontaktierung zur anderen Lage."""
    from shapely.geometry import Point, LineString
    from shapely.ops import unary_union
    gnd = board.FindNet("GND")
    anchors = {pcbnew.F_Cu: [], pcbnew.B_Cu: []}
    for fp in board.GetFootprints():
        for p in fp.Pads():
            if p.GetNetCode() == gnd.GetNetCode():
                for L in anchors:
                    if p.IsOnLayer(L):
                        anchors[L].append(Point(pcbnew.ToMM(p.GetPosition().x) - OX, pcbnew.ToMM(p.GetPosition().y) - OY))
    for t in board.GetTracks():
        if t.GetNetCode() != gnd.GetNetCode():
            continue
        if t.GetClass() == "PCB_VIA":
            for L in anchors:
                anchors[L].append(Point(pcbnew.ToMM(t.GetPosition().x) - OX, pcbnew.ToMM(t.GetPosition().y) - OY))
        else:
            a, b = t.GetStart(), t.GetEnd()
            anchors[t.GetLayer()].append(LineString([(pcbnew.ToMM(a.x) - OX, pcbnew.ToMM(a.y) - OY),
                                                     (pcbnew.ToMM(b.x) - OX, pcbnew.ToMM(b.y) - OY)]))
    holes = [((pcbnew.ToMM(p.GetPosition().x) - OX, pcbnew.ToMM(p.GetPosition().y) - OY), pcbnew.ToMM(p.GetDrillSize().x))
             for fp in board.GetFootprints() for p in fp.Pads() if p.GetDrillSize().x > 0]
    holes += [((pcbnew.ToMM(t.GetPosition().x) - OX, pcbnew.ToMM(t.GetPosition().y) - OY), pcbnew.ToMM(t.GetDrillValue()))
              for t in board.GetTracks() if t.GetClass() == "PCB_VIA"]
    n = 0
    for L, other in ((pcbnew.F_Cu, pcbnew.B_Cu), (pcbnew.B_Cu, pcbnew.F_Cu)):
        oth = unary_union(gnd_fill_parts(board, other)).buffer(-0.55)
        for part in gnd_fill_parts(board, L):
            if any(part.intersects(a) for a in anchors[L]):
                continue
            area = part.buffer(-0.55).intersection(oth)
            for (x0, y0, x1, y1) in keep_out:
                from shapely.geometry import box
                area = area.difference(box(x0, y0, x1, y1))
            if area.is_empty:
                continue
            for c in (area.representative_point(),):
                if all((c.x - hx) ** 2 + (c.y - hy) ** 2 > (d / 2 + 0.75) ** 2 for (hx, hy), d in holes):
                    v = pcbnew.PCB_VIA(board)
                    v.SetPosition(V(c.x, c.y))
                    v.SetWidth(MM(0.6))
                    v.SetDrill(MM(0.3))
                    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
                    v.SetNet(gnd)
                    board.Add(v)
                    holes.append(((c.x, c.y), 0.3))
                    n += 1
    return n


def add_gnd_zones(board, L):
    gnd = board.FindNet("GND")
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = rect_zone(board, -1, -1, L["W"] + 1, L["H"] + 1, [layer])
        z.SetNetCode(gnd.GetNetCode())
        z.SetLocalClearance(MM(0.3))
        z.SetMinThickness(MM(0.25))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)   # SMD voll angebunden, THT mit Stegen
        z.SetThermalReliefGap(MM(0.4))
        z.SetThermalReliefSpokeWidth(MM(0.4))
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_NEVER)    # erst nach dem Setzen der Vias aufräumen
        z.SetZoneName("GND")
        z.SetAssignedPriority(0)
    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(board.Zones())


# --------------------------------------------------------------------------- Bestückungsdruck
def silk(board, L, variant):
    F, B = pcbnew.F_SilkS, pcbnew.B_SilkS
    tag = "A: Pico aufgelötet" if variant == "A" else "B: Plug & Play"
    sens = {"1": "3V3", "2": "GND", "3": "SCL", "4": "SDA"}
    ky = {"1": "CLK", "2": "DT", "3": "SW", "4": "+", "5": "GND"}
    if L["form"] == "front":
        text(board, "Adventskalender", 25.5, 62.0, F, 1.6, bold=True)
        text(board, "Raspberry Pi Pico 2 W", 25.5, 65.5, F, 1.0)
        text(board, "Rev 1.0 · Variante " + tag, 25.5, 68.5, F, 0.9)
        text(board, "Adventskalender – Rückseite", 25.5, 79.3, B, 1.0)
        text(board, "Variante " + tag, 25.5, 81.4, B, 0.9)
        text(board, "5 V USB-C", 9.0, 36.6, B, 0.9)
        text(board, "RESET", 41.0, 51.6, B, 0.9)
        text(board, "Sensor", 40.5, 32.2, B, 0.9)
        pin_labels(board, "J4", sens, "above", B, 0.8, angle=90)
        if variant == "B":
            pin_labels(board, "J5", ky, "right", B, 0.8)
            text(board, "KY-040", 40.0, 13.4, B, 0.9)
            text(board, "KY-040 hinten anschrauben (M7)", 27.0, 50.0, B, 0.8)
            text(board, "Stiftleiste nach oben", 27.0, 51.3, B, 0.8)
        jp = (28.0, 26.6)
    else:
        text(board, "Sensor", 37.5, 36.4, F, 0.9)
        pin_labels(board, "J4", sens, "right", F, 0.8, gap=0.15)
        if variant == "B":
            pin_labels(board, "J5", ky, "below", F, 0.8, angle=90)
            text(board, "KY-040", 24.5, 40.8, F, 0.9)
        text(board, "Adventskalender · Pico 2 W", 25.0, 29.0, B, 1.2, bold=True)
        text(board, "Rev 1.0 · Variante " + tag, 25.0, 31.5, B, 0.9)
        text(board, "5 V USB-C", 8.5, 21.2, B, 0.9)
        text(board, "RESET", L["place"]["SW2"][0], 26.0, B, 0.9)
        jp = (27.0, 15.0)
    # Lötbrücken: Pad 1 und 3 kennzeichnen, Legende (beide gleich setzen)
    for r in ("JP1", "JP2"):
        fp = board.FindFootprintByReference(r)
        c = fp.GetPosition()
        for pad in fp.Pads():
            if pad.GetNumber() in ("1", "3"):
                p = pad.GetPosition()
                dx, dy = pcbnew.ToMM(p.x - c.x), pcbnew.ToMM(p.y - c.y)
                n = math.hypot(dx, dy)
                k = (n + 1.6) / n
                text(board, pad.GetNumber(), pcbnew.ToMM(c.x) - OX + dx * k, pcbnew.ToMM(c.y) - OY + dy * k, B, 0.8)
    text(board, "OLED-Pins: JP1 + JP2 gleich", jp[0], jp[1], B, 0.8)
    text(board, "1-2: VCC GND SCL SDA", jp[0], jp[1] + 1.3, B, 0.8)
    text(board, "2-3: GND VCC SCL SDA", jp[0], jp[1] + 2.6, B, 0.8)


# --------------------------------------------------------------------------- Referenzen platzieren
def _bb(b, grow=0.0):
    g = MM(grow)
    return (b.GetLeft() - g, b.GetTop() - g, b.GetRight() + g, b.GetBottom() + g)


def _hit(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def place_refs(board, prefer=None):
    """Setzt jede Referenz waagerecht neben ihr Bauteil, ohne Pads, Druck oder Platinenrand zu berühren."""
    from shapely.geometry import Polygon, box as sbox
    prefer = prefer or {}
    ps = pcbnew.SHAPE_POLY_SET()
    board.GetBoardPolygonOutlines(ps)
    o = ps.Outline(0)
    shape = Polygon([(o.CPoint(k).x, o.CPoint(k).y) for k in range(o.PointCount())]).buffer(-MM(0.5))
    for i in range(ps.HoleCount(0)):
        h = ps.Hole(0, i)
        shape = shape.difference(Polygon([(h.CPoint(k).x, h.CPoint(k).y) for k in range(h.PointCount())]).buffer(MM(0.5)))
    obst = {pcbnew.F_SilkS: [], pcbnew.B_SilkS: []}
    cu = {pcbnew.F_SilkS: pcbnew.F_Cu, pcbnew.B_SilkS: pcbnew.B_Cu}
    for fp in board.GetFootprints():
        for pad in fp.Pads():
            for L in obst:
                if pad.IsOnLayer(cu[L]) or pad.GetDrillSize().x > 0:
                    obst[L].append(_bb(pad.GetBoundingBox(), 0.2))
        for g in fp.GraphicalItems():
            if g.GetLayer() in obst and g.GetClass() != "FP_TEXT":
                obst[g.GetLayer()].append(_bb(g.GetBoundingBox(), 0.15))
    for d in board.GetDrawings():
        if d.GetLayer() in obst:
            obst[d.GetLayer()].append(_bb(d.GetBoundingBox(), 0.15))
    fps = sorted(board.GetFootprints(), key=lambda f: -f.GetBoundingBox(False, False).GetArea())
    for fp in fps:
        t = fp.Reference()
        L = t.GetLayer()
        if not t.IsVisible() or L not in obst:
            continue
        t.SetTextAngleDegrees(-fp.GetOrientationDegrees())
        cy = None
        for g in fp.GraphicalItems():
            if g.GetLayer() in (pcbnew.F_CrtYd, pcbnew.B_CrtYd):
                b = _bb(g.GetBoundingBox())
                cy = b if cy is None else (min(cy[0], b[0]), min(cy[1], b[1]), max(cy[2], b[2]), max(cy[3], b[3]))
        if cy is None:
            cy = _bb(fp.GetBoundingBox(False, False))
        tb = t.GetBoundingBox()
        w, h = tb.GetWidth(), tb.GetHeight()
        cx, cyy = (cy[0] + cy[2]) // 2, (cy[1] + cy[3]) // 2
        gap = MM(0.25)
        cands = []
        if fp.GetReference() in prefer:
            dx, dy = prefer[fp.GetReference()]
            p = fp.GetPosition()
            cands.append((p.x + MM(dx), p.y + MM(dy)))
        cands += [(cx, cy[1] - h // 2 - gap), (cx, cy[3] + h // 2 + gap),
                  (cy[0] - w // 2 - gap, cyy), (cy[2] + w // 2 + gap, cyy),
                  (cy[0] + w // 2, cy[1] - h // 2 - gap), (cy[2] - w // 2, cy[1] - h // 2 - gap),
                  (cy[0] + w // 2, cy[3] + h // 2 + gap), (cy[2] - w // 2, cy[3] + h // 2 + gap)]
        # zusätzlich senkrecht links/rechts neben dem Bauteil
        rot = [(cy[0] - h // 2 - gap, cyy), (cy[2] + h // 2 + gap, cyy)]
        cands = [(x, y, 0) for x, y in cands] + [(x, y, 90) for x, y in rot]
        best = None
        for (x, y, a) in cands:
            t.SetTextAngleDegrees(a - fp.GetOrientationDegrees())
            t.SetPosition(pcbnew.VECTOR2I(int(x), int(y)))
            b = _bb(t.GetBoundingBox(), 0.1)
            if not shape.contains(sbox(*b)):
                continue
            if any(_hit(b, q) for q in obst[L]):
                continue
            best = (x, y)
            break
        if best is None:                    # lieber weglassen als über Pads oder andere Texte drucken
            t.SetTextAngleDegrees(-fp.GetOrientationDegrees())
            t.SetPosition(pcbnew.VECTOR2I(int(cands[0][0]), int(cands[0][1])))
            t.SetVisible(False)
            print("Referenz ausgeblendet (kein Platz):", fp.GetReference())
            continue
        obst[L].append(_bb(t.GetBoundingBox(), 0.1))


def fp_box(fp):
    cy = None
    for g in fp.GraphicalItems():
        if g.GetLayer() in (pcbnew.F_CrtYd, pcbnew.B_CrtYd):
            b = _bb(g.GetBoundingBox())
            cy = b if cy is None else (min(cy[0], b[0]), min(cy[1], b[1]), max(cy[2], b[2]), max(cy[3], b[3]))
    return cy if cy is not None else _bb(fp.GetBoundingBox(False, False))


def clip_silk(board):
    """Druck von Bauteilen entfernen, der über den Platinenrand hinausragt (z. B. Seitenlinien der USB-C-Buchse)."""
    from shapely.geometry import Polygon, LineString
    ps = pcbnew.SHAPE_POLY_SET()
    board.GetBoardPolygonOutlines(ps)
    o = ps.Outline(0)
    inner = Polygon([(o.CPoint(k).x, o.CPoint(k).y) for k in range(o.PointCount())]).buffer(-MM(0.2))
    for fp in board.GetFootprints():
        for g in list(fp.GraphicalItems()):
            if g.GetLayer() not in (pcbnew.F_SilkS, pcbnew.B_SilkS) or g.GetClass() == "FP_TEXT":
                continue
            if g.GetShape() != pcbnew.SHAPE_T_SEGMENT:
                continue
            a, b = g.GetStart(), g.GetEnd()
            if not inner.contains(LineString([(a.x, a.y), (b.x, b.y)])):
                fp.Remove(g)


def pin_labels(board, ref, labels, side, layer, size=0.8, angle=0, gap=0.3):
    """Beschriftung je Pin, außerhalb des Bauteils auf der Seite side (above/below/left/right)."""
    fp = board.FindFootprintByReference(ref)
    if fp is None:
        return
    cy = fp_box(fp)
    pads = {p.GetNumber(): p for p in fp.Pads()}
    g = MM(gap)
    for num, lab in labels.items():
        p = pads[num].GetPosition()
        t = text(board, lab, 0, 0, layer, size, angle=angle)
        t.SetPosition(p)
        tb = t.GetBoundingBox()
        w, h = tb.GetWidth(), tb.GetHeight()
        if side == "above":
            t.SetPosition(pcbnew.VECTOR2I(p.x, cy[1] - g - h // 2))
        elif side == "below":
            t.SetPosition(pcbnew.VECTOR2I(p.x, cy[3] + g + h // 2))
        elif side == "left":
            t.SetPosition(pcbnew.VECTOR2I(cy[0] - g - w // 2, p.y))
        else:
            t.SetPosition(pcbnew.VECTOR2I(cy[2] + g + w // 2, p.y))


# --------------------------------------------------------------------------- Routing
def freeroute(board, base, passes, keep_nets=None, drop_nets=()):
    """DSN schreiben, Netze filtern, Freerouting laufen lassen, SES-Pfad zurückgeben."""
    dsn, ses = base + ".dsn", base + ".ses"
    if not pcbnew.ExportSpecctraDSN(board, dsn):
        raise SystemExit("DSN-Export fehlgeschlagen")
    d = open(dsn, encoding="utf-8").read()

    def keep(m):
        name = m.group(1).strip('"')
        if name in drop_nets or (keep_nets is not None and name not in keep_nets):
            return ""
        return m.group(0)
    d = re.sub(r'\(net ("[^"]*"|[^\s()]+)\s*\(pins[^)]*\)\s*\)', keep, d)

    open(dsn, "w", encoding="utf-8").write(d)
    if os.path.exists(ses):
        os.remove(ses)
    # Freerouting liest seine Einstellungen aus dem Temp-Ordner: keine Statistik senden, nicht auf Dialoge warten
    import tempfile
    cfg = os.path.join(tempfile.gettempdir(), "freerouting.json")
    try:
        js = json.load(open(cfg))
    except Exception:
        js = {}
    js.update({"disable_analytics": True, "dialog_confirmation_timeout": 1, "num_threads": 1})
    json.dump(js, open(cfg, "w"), indent=2)
    cmd = ["xvfb-run", "-a", "java", "-jar", FREEROUTING, "-de", dsn, "-do", ses, "-mp", str(passes)]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=400)
    open(base + ".freerouting.log", "a").write(r.stdout + r.stderr)
    if not os.path.exists(ses):
        print((r.stdout + r.stderr)[-3000:])
        raise SystemExit("Freerouting hat keine SES-Datei geschrieben")
    return ses, dsn


def route(pcbpath, passes=80):
    """Zwei Durchgänge: erst Signale und Versorgung ohne GND, dann GND bei festgehaltenen Leiterbahnen."""
    board = pcbnew.LoadBoard(pcbpath)
    base = pcbpath.replace(".kicad_pcb", "")
    if os.path.exists(base + ".freerouting.log"):
        os.remove(base + ".freerouting.log")
    ses, dsn = freeroute(board, base, passes, drop_nets=("GND",))
    import_ses(board, ses, dsn, clear=True)
    for t in board.GetTracks():
        t.SetLocked(True)
    ses, dsn = freeroute(board, base + "-gnd", 40)          # andere Netze sind fertig und gesperrt
    import_ses(board, ses, dsn, clear=False, only=("GND",))
    for t in board.GetTracks():
        t.SetLocked(False)
    for f in (base + "-gnd.dsn", base + "-gnd.ses"):
        if os.path.exists(f):
            os.remove(f)
    if os.path.exists(base + "-gnd.freerouting.log"):
        open(base + ".freerouting.log", "a").write(open(base + "-gnd.freerouting.log").read())
        os.remove(base + "-gnd.freerouting.log")
    return board


def import_ses(board, ses, dsn, clear=True, only=None):
    doc = parse(open(ses, encoding="utf-8").read())
    routes = find(doc, "routes")
    res = find(routes, "resolution")
    unit, per = str(res[1]), float(res[2])
    scale_nm = {"um": 1000.0, "mm": 1e6, "mil": 25400.0, "inch": 2.54e7}[unit] / per

    def xy(x, y):
        return pcbnew.VECTOR2I(int(round(float(x) * scale_nm)), int(round(-float(y) * scale_nm)))

    if clear:                                       # alte Leiterbahnen entfernen
        for t in list(board.GetTracks()):
            board.Remove(t)
    layers = {"F.Cu": pcbnew.F_Cu, "B.Cu": pcbnew.B_Cu}
    vias = {}
    lib = find(routes, "library_out")
    if lib:
        for ps in findall(lib, "padstack"):
            nm = str(ps[1])
            m = re.search(r"_(\d+):(\d+)_um", nm)
            if m:
                vias[nm] = (int(m.group(1)) * 1000, int(m.group(2)) * 1000)
    nseg = nvia = 0
    for net in findall(find(routes, "network_out"), "net"):
        if only is not None and str(net[1]) not in only:
            continue
        ni = board.FindNet(str(net[1]))
        if ni is None:
            raise SystemExit("Netz aus SES unbekannt: " + str(net[1]))
        for w in findall(net, "wire"):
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


def drc(board, pcbpath):
    rpt = pcbpath.replace(".kicad_pcb", "-drc.rpt")
    pcbnew.WriteDRCReport(board, rpt, pcbnew.EDA_UNITS_MILLIMETRES, True)
    txt = open(rpt, encoding="utf-8").read()
    counts = {k: int(v) for v, k in re.findall(r"\*\* Found (\d+) (DRC violations|unconnected pads|Footprint errors)", txt)}
    return counts, txt


def thin_copper(board, min_w=0.15):
    """Zählt Stellen, an denen Kupfer eines Netzes (Fläche + Pads + Bahnen) schmaler als min_w ist."""
    from shapely.geometry import Polygon, LineString, Point
    from shapely.ops import unary_union
    M = pcbnew.ToMM

    def sp(ps):
        out = []
        for i in range(ps.OutlineCount()):
            o = ps.Outline(i)
            holes = [[(M(h.CPoint(k).x), M(h.CPoint(k).y)) for k in range(h.PointCount())]
                     for h in (ps.Hole(i, j) for j in range(ps.HoleCount(i)))]
            out.append(Polygon([(M(o.CPoint(k).x), M(o.CPoint(k).y)) for k in range(o.PointCount())], holes).buffer(0))
        return out
    n = 0
    for L in (pcbnew.F_Cu, pcbnew.B_Cu):
        for net in {t.GetNetname() for t in board.GetTracks()} | {"GND"}:
            items = []
            for z in board.Zones():
                if not z.GetIsRuleArea() and z.IsOnLayer(L) and z.GetNetname() == net:
                    items += sp(z.GetFilledPolysList(L))
            for fp in board.GetFootprints():
                for p in fp.Pads():
                    if p.GetNetname() == net and p.IsOnLayer(L):
                        ps = pcbnew.SHAPE_POLY_SET()
                        p.TransformShapeToPolygon(ps, L, 0, MM(0.002))
                        items += sp(ps)
            for t in board.GetTracks():
                if t.GetNetname() != net:
                    continue
                if t.GetClass() == "PCB_VIA":
                    items.append(Point(M(t.GetPosition().x), M(t.GetPosition().y)).buffer(M(t.GetWidth()) / 2))
                elif t.IsOnLayer(L):
                    items.append(LineString([(M(t.GetStart().x), M(t.GetStart().y)),
                                             (M(t.GetEnd().x), M(t.GetEnd().y))]).buffer(M(t.GetWidth()) / 2))
            if not items:
                continue
            U = unary_union(items)
            r = min_w / 2 - 0.001
            diff = U.difference(U.buffer(-r, join_style=2).buffer(r, join_style=2))
            n += len([g for g in getattr(diff, "geoms", [diff]) if g.area > 0.0005])
    return n


def finish(board, pcbpath, L, variant):
    add_gnd_zones(board, L)
    ko = []
    if variant == "A":                      # keine Vias unter dem aufgelöteten Pico (Testpunkte auf seiner Unterseite)
        fp = board.FindFootprintByReference("U1")
        ko.append(tuple(pcbnew.ToMM(v) - o for v, o in zip(_bb(fp.GetBoundingBox(False, False)), (OX, OY, OX, OY))))
    nv = stitch_vias(board, L, 5.0, ko)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    nv += rescue_islands(board, ko)
    for z in board.Zones():
        if not z.GetIsRuleArea():
            z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(pcbpath, board)
    board = pcbnew.LoadBoard(pcbpath)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    counts, txt = drc(board, pcbpath)
    pcbnew.SaveBoard(pcbpath, board)
    counts["GND-Vias"] = nv
    counts["Kupfer < 0,15 mm"] = thin_copper(board)
    return counts


def main():
    projdir, name, form, variant = sys.argv[1:5]
    if "--no-route" in sys.argv:
        pcbpath, L = build_board(projdir, name, form, variant)
        print(name, finish(pcbnew.LoadBoard(pcbpath), pcbpath, L, variant))
        return
    best = None
    for attempt, passes in enumerate((80, 120, 60, 150, 100)):
        pcbpath, L = build_board(projdir, name, form, variant)
        board = route(pcbpath, passes)
        counts = finish(board, pcbpath, L, variant)
        un = counts.get("unconnected pads", 99)
        print("Versuch %d (%d Durchgänge): %s" % (attempt + 1, passes, counts), flush=True)
        if best is None or un < best[0]:
            best = (un, counts)
            for ext in (".kicad_pcb", "-drc.rpt"):
                f = pcbpath.replace(".kicad_pcb", ext)
                subprocess.run(["cp", f, f + ".best"])
        if un == 0:
            break
    for ext in (".kicad_pcb", "-drc.rpt"):
        f = pcbpath.replace(".kicad_pcb", ext)
        os.replace(f + ".best", f)
    print(name, best[1])


if __name__ == "__main__":
    main()
