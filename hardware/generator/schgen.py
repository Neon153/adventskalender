# Erzeugt den Schaltplan (.kicad_sch, KiCad 7) aus parts.py.
# Jeder Pin bekommt einen kurzen Draht mit Netzlabel bzw. Versorgungssymbol;
# unbenutzte Pins ein "nicht verbunden"-Kreuz.
import math
import uuid
from sexp import Q, dumps, find, findall, load_lib_symbol
import parts as PM

SYMDIR = "/usr/share/kicad/symbols"
POWER_NETS = {"GND": "power:GND", "+3V3": "power:+3V3", "VBUS": "power:VBUS", "+1V1": "power:+1V1"}
STUB = 2.54


def U():
    return Q(str(uuid.uuid4()))


def eff(size=1.27, hide=False, justify=None, bold=False):
    f = ["font", ["size", size, size]]
    if bold:
        f.append("bold")
    e = ["effects", f]
    if justify:
        e.append(["justify"] + justify)
    if hide:
        e.append("hide")
    return e


class Sheet:
    def __init__(self, project, title, comments, libdir):
        self.project = project
        self.root = str(uuid.uuid4())
        self.libdir = libdir
        self.items = []
        self.libsyms = {}
        self.pwr = 0
        self.flg = 0
        self.title = title
        self.comments = comments

    # -- Bibliothekssymbole ------------------------------------------------
    def libsym(self, lib_id):
        if lib_id not in self.libsyms:
            lib, name = lib_id.split(":")
            path = (self.libdir + "/Adventskalender.kicad_sym") if lib == "Adventskalender" else f"{SYMDIR}/{lib}.kicad_sym"
            s = load_lib_symbol(path, name)
            s = list(s)
            s[1] = Q(lib_id)
            self.libsyms[lib_id] = s
        return self.libsyms[lib_id]

    def pins_of(self, lib_id):
        s = self.libsym(lib_id)
        out = {}
        for sub in findall(s, "symbol"):
            for pin in findall(sub, "pin"):
                at = find(pin, "at")
                num = find(pin, "number")[1]
                out.setdefault(str(num), []).append((float(at[1]), float(at[2]), int(float(at[3]))))
        return out

    # -- Geometrie -------------------------------------------------------------
    @staticmethod
    def xf(px, py, X, Y, rot):
        x, y = px, -py
        t = math.radians(rot)
        xr = x * math.cos(t) + y * math.sin(t)
        yr = -x * math.sin(t) + y * math.cos(t)
        return round(X + xr, 3), round(Y + yr, 3)

    @staticmethod
    def outward(ang, rot):
        a = math.radians(ang)
        x, y = -math.cos(a), math.sin(a)
        t = math.radians(rot)
        xr = x * math.cos(t) + y * math.sin(t)
        yr = -x * math.sin(t) + y * math.cos(t)
        return round(xr), round(yr)

    # -- Elemente --------------------------------------------------------------
    def wire(self, x1, y1, x2, y2):
        self.items.append(["wire", ["pts", ["xy", x1, y1], ["xy", x2, y2]],
                           ["stroke", ["width", 0], ["type", "default"]], ["uuid", U()]])

    def label(self, name, x, y, d):
        ang = {(1, 0): 0, (-1, 0): 180, (0, -1): 90, (0, 1): 270}[d]
        just = ["left", "bottom"] if ang in (0, 90) else ["right", "bottom"]
        self.items.append(["label", Q(name), ["at", x, y, ang], ["fields_autoplaced"],
                           eff(justify=just), ["uuid", U()]])

    def noconnect(self, x, y):
        self.items.append(["no_connect", ["at", x, y], ["uuid", U()]])

    def text(self, txt, x, y, size=1.6, bold=False):
        self.items.append(["text", Q(txt), ["at", x, y, 0], eff(size, justify=["left", "bottom"], bold=bold),
                           ["uuid", U()]])

    def symbol(self, lib_id, ref, value, x, y, rot=0, fp="", fields=None, in_bom=True, ref_at=None, val_at=None,
               hide_ref=False, hide_val=False):
        self.libsym(lib_id)
        pins = self.pins_of(lib_id)
        ra = ref_at or (x + 3.81, y - 1.27)
        va = val_at or (x + 3.81, y + 1.27)
        e = ["symbol", ["lib_id", Q(lib_id)], ["at", x, y, rot], ["unit", 1],
             ["in_bom", "yes" if in_bom else "no"], ["on_board", "yes"], ["dnp", "no"], ["uuid", Q(str(uuid.uuid4()))],
             ["property", Q("Reference"), Q(ref), ["at", ra[0], ra[1], 0], eff(hide=hide_ref, justify=["left"])],
             ["property", Q("Value"), Q(value), ["at", va[0], va[1], 0], eff(hide=hide_val, justify=["left"])],
             ["property", Q("Footprint"), Q(fp), ["at", x, y, 0], eff(hide=True)],
             ["property", Q("Datasheet"), Q("~"), ["at", x, y, 0], eff(hide=True)]]
        for k, v in (fields or {}).items():
            e.append(["property", Q(k), Q(v), ["at", x, y, 0], eff(hide=True)])
        for num in pins:
            e.append(["pin", Q(num), ["uuid", U()]])
        e.append(["instances", ["project", Q(self.project), ["path", Q("/" + self.root), ["reference", Q(ref)], ["unit", 1]]]])
        self.items.append(e)
        return e[7][1], pins

    def power(self, net, x, y, d):
        lib = POWER_NETS[net]
        self.pwr += 1
        if net == "GND":
            rot = {(0, 1): 0, (1, 0): 90, (0, -1): 180, (-1, 0): 270}[d]
        else:
            rot = {(0, -1): 0, (-1, 0): 90, (0, 1): 180, (1, 0): 270}[d]
        self.symbol(lib, "#PWR%03d" % self.pwr, net, x, y, rot, in_bom=False, hide_ref=True,
                    val_at=(x + 2.0 * d[0], y + (3.0 if d == (0, 1) else -3.0 if d == (0, -1) else 0.0)))

    def flag(self, net, x, y):
        """PWR_FLAG an einem Netz (für die elektrische Regelprüfung)."""
        self.flg += 1
        self.symbol("power:PWR_FLAG", "#FLG%02d" % self.flg, "PWR_FLAG", x, y, 0, in_bom=False, hide_ref=True,
                    val_at=(x - 2.0, y - 4.0))
        if net in POWER_NETS:
            if net == "GND":
                self.wire(x, y, x, y + 5.08)
                self.power(net, x, y + 5.08, (0, 1))
            else:
                self.wire(x, y, x + 5.08, y)
                self.power(net, x + 5.08, y, (0, -1))
        else:
            self.wire(x, y, x + 5.08, y)
            self.label(net, x + 5.08, y, (1, 0))

    def place_part(self, p):
        fields = {}
        if p["lcsc"]:
            fields["LCSC"] = p["lcsc"]
        if p["mpn"]:
            fields["MPN"] = p["mpn"]
        if p["desc"]:
            fields["Beschreibung"] = p["desc"]
        fields["Bestückung"] = p["assembly"]
        lib_id = p["sym"]
        x, y, rot = p["sx"], p["sy"], p["rot"]
        big = lib_id.startswith("Adventskalender") or "USB_C" in lib_id
        ra = va = None
        if big:
            ra, va = (x - 10.16, y - 31.0), (x - 10.16, y + 31.0)
            if "USB_C" in lib_id:
                ra, va = (x - 10.0, y - 26.0), (x - 10.0, y + 33.0)
        elif lib_id.startswith("Connector_Generic") or "Rotary" in lib_id:
            ra, va = (x - 2.54, y - 6.0), (x - 2.54, y + 9.0)
        elif rot in (90, 270):
            ra, va = (x - 2.54, y - 3.2), (x - 2.54, y + 4.4)
        elif rot == 180:
            ra, va = (x - 2.54, y - 4.4), (x - 2.54, y + 4.4)
        elif "Jumper" in lib_id:
            ra, va = (x - 5.0, y - 3.5), (x + 6.5, y - 3.5)
        if p.get("ref_at"):
            ra, va = p["ref_at"], p["val_at"]
        _, pins = self.symbol(lib_id, p["ref"], p["value"], x, y, rot, fp=p["fp"], fields=fields,
                              in_bom=p["bom"], ref_at=ra, val_at=va)
        done = set()
        for num, plist in pins.items():
            net = p["pins"].get(num, None)
            for (px, py, ang) in plist:
                ex, ey = self.xf(px, py, x, y, rot)
                if (ex, ey) in done:
                    continue                                   # gestapelte Pins (USB-C GND/VBUS)
                done.add((ex, ey))
                if net is None:
                    self.noconnect(ex, ey)
                    continue
                d = self.outward(ang, rot)
                sx, sy = ex + d[0] * STUB, ey + d[1] * STUB
                self.wire(ex, ey, sx, sy)
                # Versorgungssymbole nur senkrecht (GND nach unten, Plus nach oben),
                # sonst ein Label gleichen Namens: KiCad verbindet beides zum selben Netz.
                if (net == "GND" and d == (0, 1)) or (net in POWER_NETS and net != "GND" and d == (0, -1)):
                    self.power(net, sx, sy, d)
                else:
                    self.label(net, sx, sy, d)

    def write(self, path):
        tb = ["title_block", ["title", Q(self.title)], ["date", Q("2026-12-18")], ["rev", Q("1.0")],
              ["company", Q("Adventskalender – Raspberry Pi Pico 2 W")]]
        for i, c in enumerate(self.comments, 1):
            tb.append(["comment", i, Q(c)])
        doc = ["kicad_sch", ["version", 20230121], ["generator", "eeschema"], ["uuid", Q(self.root)],
               ["paper", Q("A3")], tb, ["lib_symbols"] + list(self.libsyms.values())]
        doc += self.items
        doc.append(["sheet_instances", ["path", Q("/"), ["page", Q("1")]]])
        open(path, "w", encoding="utf-8").write(dumps(doc) + "\n")
        return self.root


NOTES = {
    "common": [
        ("Stromversorgung", 22.86, 63.5,
         "USB-C (nur Strom, 5,1 k an CC1/CC2: USB-C-Netzteile liefern 5 V)\n"
         "-> Polyfuse 500 mA -> Schottky SS34 -> VSYS (Pin 39).\n"
         "Die Diode trennt VSYS von der Micro-USB-Buchse des Pico\n"
         "(Datenblatt Pico 2 W, Kap. 3.5). J2 ist ein alternativer 5-V-Eingang\n"
         "für ein USB-C-Breakout-Modul."),
        ("Pico 2 W", 172.72, 63.5,
         "Belegung wie im Sketch: GP0 SDA, GP1 SCL (I2C0),\n"
         "GP2 CLK, GP27 DT, GP26 SW (Drehgeber).\n"
         "Alle Module an 3V3(OUT), nie an 5 V.\n"
         "GP23/24/25/29 sind intern belegt (WLAN)."),
        ("Display und Sensor (I2C)", 251.46, 40.64,
         "Beide am selben Bus (OLED 0x3C/0x3D, Sensor 0x76/0x77).\n"
         "4,7 k Pull-ups auf der Platine; die Module haben meist eigene.\n"
         "OLED-Module gibt es mit VCC-GND-SCL-SDA und GND-VCC-SCL-SDA:\n"
         "JP1 und JP2 BEIDE auf 1-2 = VCC zuerst, BEIDE auf 2-3 = GND zuerst."),
    ],
    "A": [("Drehgeber EC11", 251.46, 170.18,
           "EC11E15244G1: 30 Rasten, 15 Impulse -> im Sketch\n"
           "ENC_STEPS_PER_DETENT = 2 setzen (KY-040: 4).\n"
           "10 k Pull-ups und 10 nF entprellen CLK/DT (Tau 0,1 ms).")],
    "B": [("Drehgeber KY-040", 251.46, 170.18,
           "KY-040 per 5-poligem Steckkabel an J5 (CLK DT SW + GND),\n"
           "das Modul hat eigene 10-k-Pull-ups auf CLK/DT.\n"
           "10 nF entprellen CLK/DT. ENC_STEPS_PER_DETENT bleibt 4.")],
}


NOTES_C = [
    ("USB-C und 3,3 V", 22.86, 40.64,
     "USB-C mit Daten: Strom und Programmieren (USB-Laufwerk RP2350).\n"
     "5,1 k an CC1/CC2: USB-C-Netzteile liefern 5 V.\n"
     "LDO AP2112K-3.3 (600 mA) versorgt RP2350, RM2 und alle Module."),
    ("RP2350A wie im Pico 2 W", 162.56, 25.4,
     "Kern nach dem offiziellen Minimal-Design (Raspberry Pi, RP2350A QFN-60):\n"
     "interner Schaltregler mit L1 3,3 µH (gepolt, Punkt an +1V1), 4,7 µF an VREG_VIN,\n"
     "VREG_AVDD über 33 Ohm, 12-MHz-Quarz ABM8-272-T3 mit 15 pF und 1 k an XOUT,\n"
     "27 Ohm in D+/D-, 4 MB QSPI-Flash. Lage und Leiterbahnen des Kerns aus dem Minimal-Design."),
    ("Funkmodul RM2", 279.4, 157.48,
     "Wie beim Pico 2 W: WL_ON GPIO23, Daten GPIO24 (Data Out über 470 Ohm,\n"
     "nIRQ über 10 k), CS GPIO25, Takt GPIO29. VIN und VDDIO an 3,3 V.\n"
     "Firmware unverändert: Board \"Raspberry Pi Pico 2 W\", Flash 4 MB."),
    ("Steckbar: Display, Sensor, Drehgeber", 320.04, 30.48,
     "OLED direkt auf J3 (vorne). JP1+JP2 BEIDE 1-2 = VCC zuerst, BEIDE 2-3 = GND zuerst.\n"
     "Sensor (I2C 0x76/0x77) an J4, KY-040 an J5 (eigene 10-k-Pull-ups),\n"
     "10 nF entprellen CLK/DT. ENC_STEPS_PER_DETENT bleibt 4."),
    ("Bedienung", 22.86, 254.0,
     "BOOTSEL halten + RESET drücken = USB-Laufwerk RP2350 (Firmware als .uf2).\n"
     "Neue Platine mit leerem Flash meldet sich sofort als Laufwerk.\n"
     "TP1-TP3: SWD für einen Debugger (optional)."),
]


def build(variant, project, path, libdir):
    if variant == "C":
        return build_c(project, path, libdir)
    title = ("Adventskalender – Pico 2 W aufgelötet (Variante A)" if variant == "A"
             else "Adventskalender – Plug & Play (Variante B)")
    comments = ["Schaltung für Frontplatine und kompakte Platine",
                "Firmware: adventskalender.ino (Pins siehe docs/hardware.md)"]
    sh = Sheet(project, title, comments, libdir)
    for p in PM.parts(variant):
        sh.place_part(p)
    for (h, x, y, t) in NOTES["common"] + NOTES[variant]:
        sh.text(h, x, y - 2.0, 2.0, bold=True)
        sh.text(t, x, y + 1.5 + 2.54 * t.count("\n"), 1.4)
    # PWR_FLAGs: Netze ohne treibenden Anschluss
    sh.flag("VBUS", 60.96, 142.24)
    sh.flag("GND", 76.96, 142.24)
    sh.flag("VSYS", 129.54, 109.22)
    return sh.write(path), sh


def build_c(project, path, libdir):
    sh = Sheet(project, "Adventskalender – RP2350A direkt auf der Platine (Variante C)",
               ["Mini-Platine in Displaygröße, Funk über Raspberry Pi Radio Module 2",
                "Firmware: adventskalender.ino unverändert (Board Pico 2 W)"], libdir)
    for p in PM.parts("C"):
        sh.place_part(p)
    for (h, x, y, t) in NOTES_C:
        sh.text(h, x, y - 2.0, 2.0, bold=True)
        sh.text(t, x, y + 1.5 + 2.54 * t.count("\n"), 1.4)
    sh.flag("VBUS", 60.96, 129.54)
    sh.flag("GND", 76.96, 129.54)
    sh.flag("+1V1", 99.06, 236.22)
    return sh.write(path), sh


if __name__ == "__main__":
    import sys
    build(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4])
