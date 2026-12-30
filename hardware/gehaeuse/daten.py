# Erzeugt je Platine eine OpenSCAD-Datei mit allem, was das Gehäuse über die Platine wissen muss.
# Quelle sind die Platzierungen in ../generator/layouts.py (dieselben wie in den KiCad-Projekten).
#
# Koordinaten wie in layouts.py: x nach rechts, y nach unten, Blick von vorne, Ursprung = linke obere
# Platinenecke. z zeigt nach vorne: Vorderseite der Platine bei z = 0, Rückseite bei z = -1,6.
#
#   python3 daten.py <ausgabeordner>
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for cand in (os.path.join(HERE, "..", "generator"), os.path.join(HERE, "..", "gen")):
    if os.path.exists(os.path.join(cand, "layouts.py")):
        sys.path.insert(0, cand)
        break
import layouts

PCB = 1.6
# Höhen der Module (mm über der jeweiligen Platinenseite), gemessen oder aus Datenblättern geschätzt
OLED_VERLOETET = (2.5, 6.0)      # Abstandshalter der Stiftleiste, Vorderkante Glas
OLED_GESTECKT = (11.0, 14.4)     # 8,5 mm Buchsenleiste + 2,5 mm Stiftleiste, Vorderkante Glas
PICO_FLACH = 4.0                 # Pico-Platine 1 mm + höchstes Bauteil
PICO_GESTECKT = (11.0, 15.5)     # Unterkante Pico-Platine, höchstes Bauteil
EC11_KOERPER = 7.5               # max. laut ALPS
EC11_WELLE = 20.0                # Wellenende über der Platine (H20mm)
KY_KOERPER = 7.0                 # Drehgeberkörper auf dem KY-040
DUPONT = 20.0                    # Stiftleiste + gesteckte Dupont-Buchse + Kabelbogen
JST = 15.0                       # JST-PH-Buchse + Stecker + Kabelbogen


def box(x0, y0, z0, x1, y1, z1, name):
    return [round(min(x0, x1), 3), round(min(y0, y1), 3), round(min(z0, z1), 3),
            round(max(x0, x1), 3), round(max(y0, y1), 3), round(max(z0, z1), 3), name]


def back(h):
    """z-Bereich für ein Bauteil der Höhe h auf der Rückseite."""
    return -PCB - h, -PCB


def daten(form, v):
    L = layouts.FORMS[form](v)
    P = L["place"]
    A = v == "A"
    d = dict(VARIANTE=f"{form}_{v.lower()}", FORM=form, PICO="smd" if A else "sockel",
             BW=L["W"], BH=L["H"], LOECHER=[list(h) for h in L["holes"]],
             KERBEN=[[s, a0, a1, dd] for s, a0, a1, dd in L["notches"]])
    T = []                                            # Bauteilhüllen [x0,y0,z0,x1,y1,z1,name]
    # ---------------- Display
    hx, hy = P["J3"][0], P["J3"][1]
    d["FENSTER"] = [hx, hy + 15.95, 29.42, 14.7]     # aktive Fläche: Mitte und Größe
    if A:
        T.append(box(hx - 5.1, hy - 1.25, 0, hx + 5.1, hy + 1.25, OLED_VERLOETET[0], "OLED-Stiftleiste"))
        T.append(box(hx - 17.75, hy - 1.95, OLED_VERLOETET[0], hx + 17.75, hy + 31.65, OLED_VERLOETET[1], "OLED"))
        oled_front = OLED_VERLOETET[1]
    else:
        T.append(box(hx - 5.1, hy - 1.25, 0, hx + 5.1, hy + 1.25, OLED_GESTECKT[0], "OLED-Buchse"))
        T.append(box(hx - 17.75, hy - 1.95, OLED_GESTECKT[0], hx + 17.75, hy + 31.65, OLED_GESTECKT[1], "OLED"))
        oled_front = OLED_GESTECKT[1]
    # ---------------- Pico
    px, py = P["U1"][0], P["U1"][1]
    if form == "front":                               # hinten, quer, USB links
        pb = (px - 25.5, py - 10.5, px + 25.5, py + 10.5)
        usb = (-1.35, py - 4.0, 4.0, py + 4.0)
        d["MICRO_USB"] = ["links", py]
        side = -1
    else:                                             # vorne, senkrecht, USB oben
        pb = (px - 10.5, py - 25.5, px + 10.5, py + 25.5)
        usb = (px - 4.0, -1.35, px + 4.0, 4.0)
        d["MICRO_USB"] = ["oben", px]
        side = 1

    def zr(a, b):                                     # Höhenbereich auf der Pico-Seite
        return (a, b) if side > 0 else (-PCB - b, -PCB - a)
    if A:
        T.append(box(pb[0], pb[1], *zr(0, PICO_FLACH)[:1], pb[2], pb[3], zr(0, PICO_FLACH)[1], "Pico"))
        uz = zr(1.0, 3.6)
    else:
        if form == "front":
            rows = [(pb[0], py - 8.89 - 1.27, pb[2], py - 8.89 + 1.27), (pb[0], py + 8.89 - 1.27, pb[2], py + 8.89 + 1.27)]
        else:
            rows = [(px - 8.89 - 1.27, pb[1], px - 8.89 + 1.27, pb[3]), (px + 8.89 - 1.27, pb[1], px + 8.89 + 1.27, pb[3])]
        for r in rows:
            a, b = zr(0, PICO_GESTECKT[0])
            T.append(box(r[0], r[1], a, r[2], r[3], b, "Buchsenleiste Pico"))
        a, b = zr(*PICO_GESTECKT)
        T.append(box(pb[0], pb[1], a, pb[2], pb[3], b, "Pico"))
        uz = zr(PICO_GESTECKT[0] + 1.0, PICO_GESTECKT[0] + 3.6)
    T.append(box(usb[0], usb[1], uz[0], usb[2], usb[3], uz[1], "Micro-USB"))
    d["MICRO_USB"].append(round((uz[0] + uz[1]) / 2, 3))
    # ---------------- USB-C (immer hinten, linke Kante)
    jx, jy = P["J1"][0], P["J1"][1]
    T.append(box(-0.55, jy - 4.47, *back(3.3)[:1], 6.75, jy + 4.47, back(3.3)[1], "USB-C"))
    d["USB_C"] = [jy, round(-PCB - 1.65, 3)]
    # ---------------- Drehknopf
    if A:
        kx, ky = P["SW1"][0] + 7.5, P["SW1"][1] + 2.5
        T.append(box(kx - 6.2, ky - 6.2, 0, kx + 6.2, ky + 6.2, EC11_KOERPER, "EC11"))
        d["KNOPF"] = [kx, ky]
        d["KNOPF_ART"] = "ec11"
        d["WELLE"] = [EC11_KOERPER, EC11_WELLE]       # Welle von ... bis (z)
    elif form == "front":                             # KY-040 hinter der Platine, Mutter vorne
        kx, ky = 25.5, 45.0
        d["KNOPF"] = [kx, ky]
        d["KNOPF_ART"] = "ky_hinten"
        T.append(box(kx - 5.2, ky - 5.2, 0, kx + 5.2, ky + 5.2, 2.2, "Mutter M7"))
        T.append(box(kx - 6.2, ky - 6.2, *back(KY_KOERPER)[:1], kx + 6.2, ky + 6.2, back(KY_KOERPER)[1], "KY-040 Drehgeber"))
        T.append(box(kx - 9.5, ky - 16.9, -PCB - KY_KOERPER - 3.5, kx + 9.5, ky + 9.5, -PCB - KY_KOERPER, "KY-040 Platine"))
        T.append(box(kx - 6.5, ky - 16.9 - DUPONT, -PCB - 13.0, kx + 6.5, ky - 16.9, -PCB - 3.0, "KY-040 Stecker"))
        d["WELLE"] = [2.2, -PCB - KY_KOERPER + 27.3 - 1.6]   # KY-040: Wellenende ca. 27 mm über seiner Platine
    else:                                             # Kompakt B: KY-040 an der Frontplatte
        kx, ky = 24.5, 43.3
        d["KNOPF"] = [kx, ky]
        d["KNOPF_ART"] = "ky_platte"
    d["KY_LOCH"] = [kx, ky] if (form == "front" and not A) else []
    # ---------------- Sensoranschluss, KY-040-Anschluss
    j4 = P["J4"]
    if form == "front":
        if A:
            T.append(box(j4[0] - 1.95, j4[1] - 2.8, -PCB - JST, j4[0] + 7.95, j4[1] + 2.8, -PCB, "J4 Sensor"))
        else:
            T.append(box(j4[0] - 1.3, j4[1] - 1.3, -PCB - DUPONT, j4[0] + 3 * 2.54 + 1.3, j4[1] + 1.3, -PCB, "J4 Sensor"))
            j5 = P["J5"]
            T.append(box(j5[0] - 1.3, j5[1] - 4 * 2.54 - 1.3, -PCB - DUPONT, j5[0] + 1.3, j5[1] + 1.3, -PCB, "J5 KY-040"))
        d["SENSOR_X"] = j4[0] + 3.0
    else:                                             # Kompakt: J4 (und J5) im Gehäuse von hinten bestücken
        if A:
            T.append(box(j4[0] - 1.7, j4[1] - 1.95, -PCB - JST, j4[0] + 3.33, j4[1] + 7.95, -PCB, "J4 Sensor (von hinten)"))
        else:
            T.append(box(j4[0] - 1.3, j4[1] - 1.3, -PCB - DUPONT, j4[0] + 1.3, j4[1] + 3 * 2.54 + 1.3, -PCB, "J4 Sensor (von hinten)"))
            j5 = P["J5"]
            T.append(box(j5[0] - 1.3, j5[1] - 1.3, -PCB - DUPONT, j5[0] + 4 * 2.54 + 1.3, j5[1] + 1.3, -PCB, "J5 KY-040 (von hinten)"))
        d["SENSOR_X"] = j4[0]
    # ---------------- weitere Teile hinten
    sw = P["SW2"]
    d["RESET"] = [sw[0], sw[1]]
    T.append(box(sw[0] - 3.0, sw[1] - 3.0, *back(1.6)[:1], sw[0] + 3.0, sw[1] + 3.0, back(1.6)[1], "Reset-Taster"))
    d1 = P["D1"]
    T.append(box(d1[0] - 4.5, d1[1] - 1.8, *back(2.4)[:1], d1[0] + 4.5, d1[1] + 1.8, back(2.4)[1], "D1"))
    j2 = P["J2"]
    T.append(box(j2[0] - 1.3, j2[1] - 2.54 - 1.3, *back(8.5)[:1], j2[0] + 1.3, j2[1] + 1.3, back(8.5)[1], "J2 (optional)"))
    # ---------------- Abstände im Gehäuse
    if form == "front":
        d.update(RAND_L=0.8, RAND_R=0.8, RAND_O=1.0, RAND_U=2.0, STANDOFF_D=6.0)
        d["SPALT_VORNE"] = 8.0 if A else 15.0
        d["SPALT_HINTEN"] = 16.0 if A else 22.0
    else:
        d.update(RAND_L=3.5, RAND_R=0.8, RAND_O=1.0, RAND_U=3.0, STANDOFF_D=5.5)
        d["SPALT_VORNE"] = 8.0 if A else 17.5
        d["SPALT_HINTEN"] = 16.0 if A else 21.0
    if form != "front" and not A:                     # KY-040 hinter der Frontplatte
        gf = d["SPALT_VORNE"]
        T.append(box(kx - 6.2, ky - 6.2, gf - KY_KOERPER, kx + 6.2, ky + 6.2, gf, "KY-040 Drehgeber"))
        T.append(box(kx - 9.5, ky - 16.9, gf - KY_KOERPER - 3.6, kx + 9.5, ky + 9.5, gf - KY_KOERPER, "KY-040 Platine"))
        T.append(box(kx - 6.5, ky - 16.9 - DUPONT, gf - KY_KOERPER - 5.0, kx + 6.5, ky - 16.9, gf - KY_KOERPER + 0.5, "KY-040 Stecker"))
        d["WELLE"] = [gf + 2.0, gf - KY_KOERPER + 27.3 - 1.6]
    assert oled_front < d["SPALT_VORNE"], "Display stößt an die Frontplatte"
    d["TEILE"] = T
    return d


def scad(v):
    if isinstance(v, str):
        return '"%s"' % v
    if isinstance(v, (list, tuple)):
        return "[" + ", ".join(scad(x) for x in v) + "]"
    if isinstance(v, float):
        return ("%.3f" % v).rstrip("0").rstrip(".")
    return str(v)


def main(out):
    os.makedirs(out, exist_ok=True)
    for form in ("front", "kompakt"):
        for v in "AB":
            d = daten(form, v)
            p = os.path.join(out, "platine_%s.scad" % d["VARIANTE"])
            with open(p, "w", encoding="utf-8") as f:
                f.write("// Erzeugt von daten.py aus layouts.py – nicht von Hand ändern.\n")
                f.write("// Koordinaten: x rechts, y unten, z nach vorne; Platinenvorderseite bei z = 0.\n")
                for k, val in d.items():
                    if k == "TEILE":
                        f.write("TEILE = [\n" + ",\n".join("  " + scad(t) for t in val) + "\n];\n")
                    else:
                        f.write("%s = %s;\n" % (k, scad(val)))
            print(p, len(d["TEILE"]), "Bauteilhüllen")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "daten"))
