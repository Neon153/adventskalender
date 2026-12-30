# Erzeugt die projekteigene KiCad-Bibliothek: Symbol für den Pico 2 W und
# Footprints für Pico (SMD/castellated und Sockel) sowie das 1,3"-OLED-Modul.
import os
import uuid
from sexp import Q, dumps

PICO_PINS = [
    (1, "GP0", "bidirectional"), (2, "GP1", "bidirectional"), (3, "GND", "power_in"),
    (4, "GP2", "bidirectional"), (5, "GP3", "bidirectional"), (6, "GP4", "bidirectional"),
    (7, "GP5", "bidirectional"), (8, "GND", "power_in"), (9, "GP6", "bidirectional"),
    (10, "GP7", "bidirectional"), (11, "GP8", "bidirectional"), (12, "GP9", "bidirectional"),
    (13, "GND", "power_in"), (14, "GP10", "bidirectional"), (15, "GP11", "bidirectional"),
    (16, "GP12", "bidirectional"), (17, "GP13", "bidirectional"), (18, "GND", "power_in"),
    (19, "GP14", "bidirectional"), (20, "GP15", "bidirectional"), (21, "GP16", "bidirectional"),
    (22, "GP17", "bidirectional"), (23, "GND", "power_in"), (24, "GP18", "bidirectional"),
    (25, "GP19", "bidirectional"), (26, "GP20", "bidirectional"), (27, "GP21", "bidirectional"),
    (28, "GND", "power_in"), (29, "GP22", "bidirectional"), (30, "RUN", "input"),
    (31, "GP26_A0", "bidirectional"), (32, "GP27_A1", "bidirectional"), (33, "AGND", "power_in"),
    (34, "GP28_A2", "bidirectional"), (35, "ADC_VREF", "passive"), (36, "3V3_OUT", "power_out"),
    (37, "3V3_EN", "input"), (38, "GND", "power_in"), (39, "VSYS", "power_in"),
    (40, "VBUS", "passive"),
]

PITCH = 2.54
ROW_X = 8.89           # halber Reihenabstand 17,78 mm


def pico_pin_xy(n):
    """Pinposition im Footprint (Draufsicht, USB oben = -y)."""
    if n <= 20:
        return (-ROW_X, -24.13 + (n - 1) * PITCH)
    return (ROW_X, 24.13 - (n - 21) * PITCH)


def U():
    return Q(str(uuid.uuid4()))


def font(size=1.27, bold=False):
    f = ["font", ["size", size, size]]
    if bold:
        f.append("bold")
    return ["effects", f]


def prop(name, value, x=0.0, y=0.0, hide=False, idx=None):
    e = ["property", Q(name), Q(value)]
    if idx is not None:
        e += [["id", idx]]
    e += [["at", x, y, 0], font()]
    if hide:
        e[-1].append("hide")
    return e


def pico_symbol():
    body = ["symbol", Q("Pico_2_W_0_1"),
            ["rectangle", ["start", -12.7, 26.67], ["end", 12.7, -26.67],
             ["stroke", ["width", 0.254], ["type", "default"]], ["fill", ["type", "background"]]],
            ["text", Q("Raspberry Pi"), ["at", 0, 3.81, 0], font(1.27)],
            ["text", Q("Pico 2 W"), ["at", 0, 1.27, 0], font(1.27)],
            ["text", Q("(RP2350 + CYW43439)"), ["at", 0, -1.27, 0], font(1.0)]]
    pins = ["symbol", Q("Pico_2_W_1_1")]
    for n, name, etype in PICO_PINS:
        if n <= 20:
            x, y, ang = -15.24, 24.13 - (n - 1) * PITCH, 0
        else:
            x, y, ang = 15.24, -24.13 + (n - 21) * PITCH, 180
        pins.append(["pin", etype, "line", ["at", x, y, ang], ["length", 2.54],
                     ["name", Q(name), font()], ["number", Q(str(n)), font()]])
    return ["symbol", Q("Pico_2_W"), ["pin_names", ["offset", 1.016]], ["in_bom", "yes"], ["on_board", "yes"],
            prop("Reference", "U", 0, 29.21, idx=0),
            prop("Value", "Pico_2_W", 0, -29.21, idx=1),
            prop("Footprint", "Adventskalender:Pico2W_SMD", 0, -31.75, hide=True, idx=2),
            prop("Datasheet", "https://datasheets.raspberrypi.com/picow/pico-2-w-datasheet.pdf", 0, -34.29, hide=True, idx=3),
            prop("ki_description", "Raspberry Pi Pico 2 W, 40 Anschlüsse (castellated oder Stiftleisten)", 0, 0, hide=True, idx=4),
            body, pins]


def write_symbol_lib(path):
    import libgen_c
    syms = [pico_symbol()]
    libgen_c.write(syms, None)                               # RP2350A und RM2 (Variante C)
    lib = ["kicad_symbol_lib", ["version", 20220914], ["generator", "adventskalender_gen"]] + syms
    open(path, "w", encoding="utf-8").write(dumps(lib) + "\n")


# ---------------------------------------------------------------- Footprints
def stroke(w):
    return ["stroke", ["width", w], ["type", "solid"]]


def line(x1, y1, x2, y2, layer, w=0.12):
    return ["fp_line", ["start", x1, y1], ["end", x2, y2], stroke(w), ["layer", Q(layer)], ["tstamp", U()]]


def rect(x1, y1, x2, y2, layer, w=0.1):
    return ["fp_rect", ["start", x1, y1], ["end", x2, y2], stroke(w), ["fill", "none"], ["layer", Q(layer)], ["tstamp", U()]]


def circle(cx, cy, r, layer, w=0.12, fill=False):
    return ["fp_circle", ["center", cx, cy], ["end", cx + r, cy], stroke(w), ["fill", "solid" if fill else "none"],
            ["layer", Q(layer)], ["tstamp", U()]]


def text(kind, txt, x, y, layer, size=1.0, hide=False):
    e = ["fp_text", kind, Q(txt), ["at", x, y], ["layer", Q(layer)]]
    if hide:
        e.append("hide")
    e.append(["effects", ["font", ["size", size, size], ["thickness", round(size * 0.15, 3)]]])
    e.append(["tstamp", U()])
    return e


def footprint(name, descr, attr, items, smd_layer="F.Cu"):
    return ["footprint", Q(name), ["version", 20221018], ["generator", "pcbnew"], ["layer", Q(smd_layer)],
            ["descr", Q(descr)], ["tags", Q("Raspberry Pi Pico 2 W Adventskalender")],
            ["attr"] + attr] + items


def pico_outline_fab():
    it = [rect(-10.5, -25.5, 10.5, 25.5, "F.Fab", 0.1),
          rect(-4.0, -26.8, 4.0, -21.8, "F.Fab", 0.1),                    # Micro-USB
          rect(-7.0, 16.5, 7.0, 25.5, "F.Fab", 0.1),                      # Antenne
          text("user", "Antenne", 0, 21.0, "F.Fab", 0.8),
          text("user", "USB", 0, -20.0, "F.Fab", 0.8),
          text("user", "${REFERENCE}", 0, 0, "F.Fab", 1.0)]
    return it


def pico_smd():
    items = [text("reference", "REF**", 0, -28.2, "F.SilkS"),
             text("value", "Pico2W_SMD", 0, 28.2, "F.Fab")]
    items += pico_outline_fab()
    # Bestückungsdruck: Stirnseiten und Pin-1-Markierung, Abstand zu den Pads
    items += [line(-6.6, -25.75, 6.6, -25.75, "F.SilkS"), line(-6.6, 25.75, -1.0, 25.75, "F.SilkS"),
              line(1.0, 25.75, 6.6, 25.75, "F.SilkS"),
              circle(-12.0, -24.13, 0.35, "F.SilkS", 0.12, fill=True),
              text("user", "USB", 0, -24.6, "F.SilkS", 0.8)]
    items += [rect(-11.2, -27.3, 11.2, 26.0, "F.CrtYd", 0.05)]
    for n, _, _ in PICO_PINS:
        x, y = pico_pin_xy(n)
        px = x + (0.41 if x > 0 else -0.41)              # Pad 7,7 ... 10,9 mm: deckt Bohrung und Halbloch
        # ohne Lotpaste: der Pico wird von Hand aufgelötet, Paste aus der Schablone gäbe Lotbuckel
        items.append(["pad", Q(str(n)), "smd", "rect", ["at", px, y], ["size", 3.2, 1.6],
                      ["layers", Q("F.Cu"), Q("F.Mask")], ["tstamp", U()]])
    return footprint("Pico2W_SMD",
                     "Raspberry Pi Pico 2 W, aufgelötet über die Halblöcher (castellated). "
                     "Platine braucht Aussparung 14x9 mm unter der Antenne und Freiraum für die USB-Laschen.",
                     ["smd"], items)


def pico_socket():
    items = [text("reference", "REF**", 0, -28.2, "F.SilkS"),
             text("value", "Pico2W_Socket", 0, 28.2, "F.Fab")]
    items += pico_outline_fab()
    for sx in (-ROW_X, ROW_X):
        items += [rect(sx - 1.33, -25.2, sx + 1.33, 25.2, "F.SilkS", 0.12)]
    items += [circle(-12.0, -24.13, 0.35, "F.SilkS", 0.12, fill=True),
              text("user", "USB", 0, -24.6, "F.SilkS", 0.8),
              rect(-11.0, -27.3, 11.0, 25.9, "F.CrtYd", 0.05)]
    for n, _, _ in PICO_PINS:
        x, y = pico_pin_xy(n)
        items.append(["pad", Q(str(n)), "thru_hole", "rect" if n == 1 else "oval", ["at", x, y], ["size", 1.7, 1.7],
                      ["drill", 1.02], ["layers", Q("*.Cu"), Q("*.Mask")], ["tstamp", U()]])
    return footprint("Pico2W_Socket",
                     "Raspberry Pi Pico 2 W gesteckt: zwei Buchsenleisten 1x20, Raster 2,54 mm, Reihenabstand 17,78 mm",
                     ["through_hole"], items)


def oled_module():
    # Ursprung = Mitte der 4-poligen Stiftleiste. Modulmaße typisch 35,4 x 33,5 mm.
    items = [text("reference", "REF**", 0, -3.2, "F.SilkS"),
             text("value", "OLED_1.3in_I2C", 0, 33.0, "F.Fab")]
    items += [rect(-17.7, -1.9, 17.7, 31.6, "F.Fab", 0.1),
              rect(-17.25, 4.6, 17.25, 27.6, "F.Fab", 0.1),               # Glas
              rect(-14.71, 8.6, 14.71, 23.3, "F.Fab", 0.1),               # aktive Fläche 29,4 x 14,7
              text("user", "OLED 1,3\" (Modulumriss)", 0, 16.0, "F.Fab", 1.0),
              rect(-17.7, -1.9, 17.7, 31.6, "Dwgs.User", 0.1)]
    # Ecken des Moduls im Bestückungsdruck
    for (x, y, dx, dy) in ((-17.7, -1.9, 1, 1), (17.7, -1.9, -1, 1), (-17.7, 31.6, 1, -1), (17.7, 31.6, -1, -1)):
        items += [line(x, y, x + 2.0 * dx, y, "F.SilkS"), line(x, y, x, y + 2.0 * dy, "F.SilkS")]
    items += [rect(-5.2, -1.6, 5.2, 1.6, "F.CrtYd", 0.05)]
    for i in range(4):
        x = -3.81 + i * PITCH
        items.append(["pad", Q(str(i + 1)), "thru_hole", "rect" if i == 0 else "oval", ["at", x, 0], ["size", 1.7, 1.7],
                      ["drill", 1.0], ["layers", Q("*.Cu"), Q("*.Mask")], ["tstamp", U()]])
    return footprint("OLED_1.3in_I2C_Module",
                     "1,3-Zoll-OLED-Modul (SH1106, I2C), 4-polige Stiftleiste. Modulumriss auf F.Fab/Dwgs.User, "
                     "Maße je nach Hersteller am eigenen Modul prüfen",
                     ["through_hole"], items)


def tact_smd():
    # XKB TS-1187A-B-A-B (LCSC C318884): 5,1 x 5,1 mm, 4 Anschlüsse, Raster 3,7 mm, Spannweite 6,5 mm.
    # Nur die diagonalen Pads sind beschaltet: Diagonal gegenüberliegende Anschlüsse gehören bei
    # Taktschaltern immer zu verschiedenen Kontaktpaaren, egal ob die Paare längs oder quer liegen.
    # So schaltet der Taster in jeder Einbaulage und kann RUN nie dauerhaft auf GND ziehen.
    items = [text("reference", "REF**", 0, -3.6, "F.SilkS"),
             text("value", "TS-1187A", 0, 3.6, "F.Fab"),
             rect(-2.55, -2.55, 2.55, 2.55, "F.Fab", 0.1),
             circle(0, 0, 1.6, "F.Fab", 0.1),
             line(-1.6, -2.65, 1.6, -2.65, "F.SilkS"), line(-1.6, 2.65, 1.6, 2.65, "F.SilkS"),
             line(-2.65, -1.0, -2.65, 1.0, "F.SilkS"), line(2.65, -1.0, 2.65, 1.0, "F.SilkS"),
             circle(0, 0, 1.6, "F.SilkS", 0.12),
             rect(-4.0, -2.9, 4.0, 2.9, "F.CrtYd", 0.05)]
    for num, x, y in (("1", -3.0, -1.85), ("2", 3.0, 1.85), ("", 3.0, -1.85), ("", -3.0, 1.85)):
        items.append(["pad", Q(num), "smd", "rect", ["at", x, y], ["size", 1.5, 1.0],
                      ["layers", Q("F.Cu"), Q("F.Paste"), Q("F.Mask")], ["tstamp", U()]])
    return footprint("SW_SMD_5.1x5.1_TS-1187A",
                     "SMD-Taster 5,1 x 5,1 mm (XKB TS-1187A-B-A-B, LCSC C318884), diagonal beschaltet",
                     ["smd"], items)


def ky040_hole():
    # Bohrung 7,2 mm für das M7-Gewinde eines KY-040, das von hinten angeschraubt wird.
    items = [text("reference", "REF**", 0, -5.2, "F.Fab"),
             text("value", "KY040_Bohrung", 0, 5.2, "F.Fab"),
             circle(0, 0, 3.6, "Edge.Cuts", 0.1),
             circle(0, 0, 4.2, "F.SilkS", 0.15), circle(0, 0, 4.2, "B.SilkS", 0.15),
             ["fp_circle", ["center", 0, 0], ["end", 4.6, 0], ["stroke", ["width", 0.05], ["type", "solid"]],
              ["fill", "none"], ["layer", Q("F.CrtYd")], ["tstamp", U()]]]
    return footprint("KY040_Bohrung_7.2mm", "Wellendurchführung für KY-040 (Gewinde M7x0,75), Modul hinter der Platine",
                     ["board_only", "exclude_from_pos_files", "exclude_from_bom"], items)


def write_footprints(dirpath):
    os.makedirs(dirpath, exist_ok=True)
    for fp in (pico_smd(), pico_socket(), oled_module(), tact_smd(), ky040_hole()):
        open(os.path.join(dirpath, fp[1] + ".kicad_mod"), "w", encoding="utf-8").write(dumps(fp) + "\n")
    import libgen_c
    libgen_c.write([], dirpath)                              # Footprints für Variante C


if __name__ == "__main__":
    import sys
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    write_symbol_lib(os.path.join(out, "Adventskalender.kicad_sym"))
    write_footprints(os.path.join(out, "Adventskalender.pretty"))
    print("Bibliothek geschrieben:", out)
