# Bibliotheksteile für Variante C (RP2350A direkt auf der Platine, Funkmodul RM2):
#   Symbole RP2350A (aus dem offiziellen Minimal-Design von Raspberry Pi) und RM2,
#   Footprints QFN-60, L_pol_2016 und C_0402_small_pads (offiziell, Vias auf 0,3 mm Bohrung),
#   RM2 (21 Halblöcher, Pads für Handlötung verlängert) und Taster TS-1088 (3,9 x 3,0 mm).
import os
import re
from sexp import Q, parse, find, findall, dumps

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, "ref", "rp2350a_minimal")      # Kopie aus Minimal-KiCAD.zip (Raspberry Pi)

# ------------------------------------------------------------------ Symbole
RM2_PINS = [  # Nummer, Name, Typ, Seite, Platz
    (16, "VIN", "power_in", "L", 0), (14, "VDDIO", "power_in", "L", 1),
    (12, "WL_ON", "input", "L", 3), (13, "BT_ON", "input", "L", 4),
    (9, "CS", "input", "L", 6), (3, "SCLK", "input", "L", 7),
    (5, "DATA_IN", "bidirectional", "L", 8), (6, "DATA_OUT", "bidirectional", "L", 9),
    (10, "nIRQ", "output", "L", 10),
    (8, "GPIO0", "bidirectional", "R", 3), (18, "GPIO1", "bidirectional", "R", 4),
    (17, "GPIO2", "bidirectional", "R", 5), (2, "NC", "no_connect", "R", 7),
    (19, "NC", "no_connect", "R", 8), (20, "NC", "no_connect", "R", 9),
    (1, "GND", "power_in", "B", 0), (4, "GND", "power_in", "B", 1), (7, "GND", "power_in", "B", 2),
    (11, "GND", "power_in", "B", 3), (15, "GND", "power_in", "B", 4), (21, "GND", "power_in", "B", 5),
]


def _font(size=1.27):
    return ["effects", ["font", ["size", size, size]]]


def _prop(name, value, x, y, idx, hide=False):
    e = ["property", Q(name), Q(value), ["id", idx], ["at", x, y, 0], _font()]
    if hide:
        e[-1].append("hide")
    return e


def rm2_symbol():
    W, top = 12.7, 15.24
    body = ["symbol", Q("RM2_0_1"),
            ["rectangle", ["start", -W, top], ["end", W, -12.7],
             ["stroke", ["width", 0.254], ["type", "default"]], ["fill", ["type", "background"]]],
            ["text", Q("Raspberry Pi"), ["at", 0, 2.54, 0], _font()],
            ["text", Q("Radio Module 2"), ["at", 0, 0, 0], _font()],
            ["text", Q("(CYW43439)"), ["at", 0, -2.54, 0], _font(1.0)]]
    pins = ["symbol", Q("RM2_1_1")]
    for n, name, et, side, k in RM2_PINS:
        if side == "L":
            x, y, a = -W - 2.54, top - 2.54 - k * 2.54, 0
        elif side == "R":
            x, y, a = W + 2.54, top - 2.54 - k * 2.54, 180
        else:
            x, y, a = -6.35 + k * 2.54, -12.7 - 2.54, 90
        pins.append(["pin", et, "line", ["at", x, y, a], ["length", 2.54],
                     ["name", Q(name), _font(1.0)], ["number", Q(str(n)), _font(1.0)]])
    return ["symbol", Q("RM2"), ["pin_names", ["offset", 0.762]], ["in_bom", "yes"], ["on_board", "yes"],
            _prop("Reference", "U", -W, top + 2.0, 0),
            _prop("Value", "RM2", -W, -12.7 - 6.0, 1),
            _prop("Footprint", "Adventskalender:RM2_Castellated", 0, -22.0, 2, hide=True),
            _prop("Datasheet", "https://datasheets.raspberrypi.com/rm2/rm2-datasheet.pdf", 0, -24.0, 3, hide=True),
            _prop("ki_description", "Raspberry Pi Radio Module 2 (RMC20452T), WLAN 802.11n + Bluetooth 5.2, 21 Halblöcher",
                  0, 0, 4, hide=True),
            body, pins]


def rp2350_symbol():
    """Offizielles Symbol RP2350_60QFN, umbenannt in RP2350A."""
    lib = parse(open(os.path.join(REF, "MCU_RaspberryPi_RP2350.kicad_sym"), encoding="utf-8").read())
    s = [x for x in findall(lib, "symbol") if x[1] == "RP2350_60QFN"][0]
    txt = dumps(s).replace('"RP2350_60QFN', '"RP2350A')
    s = parse(txt)
    for p in findall(s, "property"):
        if p[1] == "Footprint":
            p[2] = Q("Adventskalender:RP2350-QFN-60-1EP_7x7_P0.4mm_EP3.4x3.4mm_ThermalVias")
        if p[1] == "Value":
            p[2] = Q("RP2350A")
    return s


# ------------------------------------------------------------------ Footprints
def _drill_03(txt):
    """Durchkontaktierungen im Footprint auf 0,3 mm Bohrung / 0,6 mm Kupfer (JLC-Standard, 2 Lagen)."""
    return re.sub(r"\(size 0\.6 0\.6\) \(drill 0\.25\)", "(size 0.6 0.6) (drill 0.3)", txt)


def official_footprints():
    out = {}
    d = os.path.join(REF, "RP2350_60QFN_minimal.pretty")
    for name in ("RP2350-QFN-60-1EP_7x7_P0.4mm_EP3.4x3.4mm_ThermalVias", "L_pol_2016",
                 "C_0402_1005Metric_small_pads"):
        out[name] = _drill_03(open(os.path.join(d, name + ".kicad_mod"), encoding="utf-8").read())
    return out


def rm2_footprint():
    """RM2 von oben: Antenne oben (y < -3,3), Pads 1-7 links von oben nach unten, 8-14 unten von links
    nach rechts, 15-21 rechts von unten nach oben. Raster 1,5 mm. Lage der Pads wie im RM2_Tight-Footprint
    von SparkFun (IoT RedBoard RP2350), Pads für Handlötung 0,6 mm über die Modulkante verlängert."""
    import uuid

    def U():
        return Q(str(uuid.uuid4()))

    def ln(x1, y1, x2, y2, layer, w=0.12):
        return ["fp_line", ["start", x1, y1], ["end", x2, y2], ["stroke", ["width", w], ["type", "solid"]],
                ["layer", Q(layer)], ["tstamp", U()]]

    def rc(x1, y1, x2, y2, layer, w=0.1):
        return ["fp_rect", ["start", x1, y1], ["end", x2, y2], ["stroke", ["width", w], ["type", "solid"]],
                ["fill", "none"], ["layer", Q(layer)], ["tstamp", U()]]

    def tx(kind, t, x, y, layer, size=0.8, hide=False):
        e = ["fp_text", kind, Q(t), ["at", x, y], ["layer", Q(layer)]]
        if hide:
            e.append("hide")
        e += [["effects", ["font", ["size", size, size], ["thickness", round(size * 0.15, 3)]]], ["tstamp", U()]]
        return e

    E, H = 7.25, 8.25                       # halbe Modulmaße 14,5 x 16,5
    L_IN, L_OUT = 5.75, E + 0.6             # Pad von 5,75 bis 7,85 (Modulkante 7,25)
    pl = L_OUT - L_IN
    pc = (L_OUT + L_IN) / 2
    items = [tx("reference", "REF**", 0, -H - 1.2, "F.SilkS", 1.0), tx("value", "RM2", 0, 0, "F.Fab", 1.0),
             rc(-E, -H, E, H, "F.Fab"),
             rc(-E, -H, E, -3.4, "Dwgs.User"),
             tx("user", "Antenne", 0, -5.8, "F.Fab", 0.8), tx("user", "${REFERENCE}", 0, 2.0, "F.Fab", 0.8),
             rc(-L_OUT - 0.25, -H - 0.25, L_OUT + 0.25, 7.5 + pl / 2 + 0.25 + 0.4, "F.CrtYd", 0.05)]
    # Bestückungsdruck: Modulecken unten, Pin-1-Punkt
    items += [ln(-E - 0.15, -3.6, -E - 0.15, -H - 0.15, "F.SilkS"), ln(-E - 0.15, -H - 0.15, E + 0.15, -H - 0.15, "F.SilkS"),
              ln(E + 0.15, -H - 0.15, E + 0.15, -3.6, "F.SilkS"),
              ["fp_circle", ["center", -L_OUT - 0.55, -2.55], ["end", -L_OUT - 0.35, -2.55],
               ["stroke", ["width", 0.15], ["type", "solid"]], ["fill", "solid"], ["layer", Q("F.SilkS")], ["tstamp", U()]]]
    pads = []
    for i in range(7):                       # links 1..7, rechts 21..15
        y = -2.55 + i * 1.5
        pads.append((str(1 + i), -pc, y, pl, 1.0))
        pads.append((str(21 - i), pc, y, pl, 1.0))
    for i in range(7):                       # unten 8..14
        x = -4.5 + i * 1.5
        pads.append((str(8 + i), x, 7.5 + 0.3, 1.0, pl))
    for num, x, y, w, h in pads:
        items.append(["pad", Q(num), "smd", "roundrect", ["at", x, y], ["size", w, h],
                      ["layers", Q("F.Cu"), Q("F.Mask")], ["roundrect_rratio", 0.2], ["tstamp", U()]])
    fp = ["footprint", Q("RM2_Castellated"), ["version", 20221018], ["generator", "pcbnew"], ["layer", Q("F.Cu")],
          ["descr", Q("Raspberry Pi Radio Module 2 (RMC20452T), 14,5 x 16,5 mm, 21 Halblöcher Raster 1,5 mm. "
                      "Antenne (oberste 4,85 mm) ragt über die Platinenkante hinaus. Ohne Lotpaste: wird von Hand gelötet.")],
          ["tags", Q("RM2 CYW43439 WLAN Bluetooth castellated")], ["attr", "smd"]] + items
    return dumps(fp)


def ts1088_footprint():
    """XUNPU TS-1088-AR02016 (LCSC C720477): 3,9 x 3,0 mm, zwei Lötfahnen an den Stirnseiten."""
    import uuid

    def U():
        return Q(str(uuid.uuid4()))
    st = lambda w: ["stroke", ["width", w], ["type", "solid"]]
    items = [["fp_text", "reference", Q("REF**"), ["at", 0, -2.5], ["layer", Q("F.SilkS")],
              ["effects", ["font", ["size", 0.8, 0.8], ["thickness", 0.12]]], ["tstamp", U()]],
             ["fp_text", "value", Q("TS-1088"), ["at", 0, 2.5], ["layer", Q("F.Fab")],
              ["effects", ["font", ["size", 0.8, 0.8], ["thickness", 0.12]]], ["tstamp", U()]],
             ["fp_rect", ["start", -1.95, -1.5], ["end", 1.95, 1.5], st(0.1), ["fill", "none"], ["layer", Q("F.Fab")], ["tstamp", U()]],
             ["fp_circle", ["center", 0, 0], ["end", 0.8, 0], st(0.1), ["fill", "none"], ["layer", Q("F.Fab")], ["tstamp", U()]],
             ["fp_line", ["start", -1.2, -1.6], ["end", 1.2, -1.6], st(0.12), ["layer", Q("F.SilkS")], ["tstamp", U()]],
             ["fp_line", ["start", -1.2, 1.6], ["end", 1.2, 1.6], st(0.12), ["layer", Q("F.SilkS")], ["tstamp", U()]],
             ["fp_rect", ["start", -3.1, -1.85], ["end", 3.1, 1.85], st(0.05), ["fill", "none"], ["layer", Q("F.CrtYd")], ["tstamp", U()]]]
    for num, x in (("1", -2.15), ("2", 2.15)):
        items.append(["pad", Q(num), "smd", "roundrect", ["at", x, 0], ["size", 1.4, 1.4],
                      ["layers", Q("F.Cu"), Q("F.Paste"), Q("F.Mask")], ["roundrect_rratio", 0.15], ["tstamp", U()]])
    fp = ["footprint", Q("SW_SMD_3.9x3.0_TS-1088"), ["version", 20221018], ["generator", "pcbnew"], ["layer", Q("F.Cu")],
          ["descr", Q("SMD-Taster 3,9 x 3,0 mm (XUNPU TS-1088-AR02016, LCSC C720477)")],
          ["tags", Q("tact switch")], ["attr", "smd"]] + items
    return dumps(fp)


def write(symbols_list, pretty_dir):
    """Ergänzt die Symbolliste und schreibt die Footprints in pretty_dir."""
    symbols_list += [rp2350_symbol(), rm2_symbol()]
    if pretty_dir is None:
        return
    for name, txt in official_footprints().items():
        open(os.path.join(pretty_dir, name + ".kicad_mod"), "w", encoding="utf-8").write(txt)
    open(os.path.join(pretty_dir, "RM2_Castellated.kicad_mod"), "w", encoding="utf-8").write(rm2_footprint() + "\n")
    open(os.path.join(pretty_dir, "SW_SMD_3.9x3.0_TS-1088.kicad_mod"), "w", encoding="utf-8").write(ts1088_footprint() + "\n")
