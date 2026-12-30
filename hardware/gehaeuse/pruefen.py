# Prüft ein Gehäuse gegen die Bauteilhüllen der Platine.
#   python3 pruefen.py <variante> <stl-ordner>
# Erwartet <variante>_gehaeuse.stl, _deckel.stl, _knopf.stl in Einbaulage und
# <variante>_druck_*.stl in Druckrichtung.
import ast
import os
import re
import sys

import numpy as np
import trimesh

HERE = os.path.dirname(os.path.abspath(__file__))


def lade_daten(variante):
    txt = open(os.path.join(HERE, "daten", "platine_%s.scad" % variante), encoding="utf-8").read()
    d = {}
    for m in re.finditer(r"^(\w+) = (.*?);\s*$", txt, re.M | re.S):
        val = m.group(2).replace("\n", " ")
        try:
            d[m.group(1)] = ast.literal_eval(val)
        except Exception:
            d[m.group(1)] = val
    return d


def kasten(x0, y0, z0, x1, y1, z1):
    """Quader in Platinenkoordinaten (y nach unten) -> Mesh in OpenSCAD-Koordinaten (Y = -y)."""
    b = trimesh.creation.box(extents=[x1 - x0, y1 - y0, z1 - z0])
    b.apply_translation([(x0 + x1) / 2, -(y0 + y1) / 2, (z0 + z1) / 2])
    return b


def zylinder(x, y, z0, z1, d, achse="z"):
    c = trimesh.creation.cylinder(radius=d / 2, height=abs(z1 - z0), sections=48)
    if achse == "z":
        c.apply_translation([x, -y, (z0 + z1) / 2])
    return c


def schnitt(a, b):
    try:
        r = trimesh.boolean.intersection([a, b], engine="manifold")
        return 0.0 if r.is_empty else abs(r.volume)
    except Exception as e:
        return float("nan")


def pruefe(variante, ordner):
    d = lade_daten(variante)
    G = trimesh.load(os.path.join(ordner, variante + "_gehaeuse.stl"))
    D = trimesh.load(os.path.join(ordner, variante + "_deckel.stl"))
    K = trimesh.load(os.path.join(ordner, variante + "_knopf.stl"))
    fehler = 0
    print("== %s" % variante)
    for name, m in (("Gehäuse", G), ("Deckel", D), ("Knopf", K)):
        teile = m.split(only_watertight=False)
        print("  %-8s dicht=%s Körper=%d Volumen=%.1f cm³" % (name, m.is_watertight, len(teile), m.volume / 1000))
        if not m.is_watertight or len(teile) != 1:
            fehler += 1
    # Bauteilhüllen gegen Gehäuse, Deckel, Knopf
    for t in d["TEILE"]:
        k = kasten(*t[:6])
        for name, m in (("Gehäuse", G), ("Deckel", D), ("Knopf", K)):
            v = schnitt(k, m)
            if v > 0.05:
                print("  KOLLISION %-22s mit %-8s %.2f mm³" % (t[6], name, v))
                fehler += 1
    # Platine gegen Gehäuse: Platte ohne Löcher, minus Auflageflächen der Säulen
    pl = kasten(0, 0, -1.6, d["BW"], d["BH"], 0)
    for name, m in (("Gehäuse", G), ("Deckel", D)):
        v = schnitt(pl, m)
        if v > 0.05:
            print("  KOLLISION Platine mit %s %.2f mm³" % (name, v))
            fehler += 1
    # Teile untereinander
    for (na, a), (nb, b) in ((("Gehäuse", G), ("Deckel", D)), (("Gehäuse", G), ("Knopf", K)), (("Deckel", D), ("Knopf", K))):
        v = schnitt(a, b)
        if v > 0.05:
            print("  KOLLISION %s mit %s %.2f mm³" % (na, nb, v))
            fehler += 1
    # Stecker: USB-C (Umspritzung 12,4 x 6,5 mm) und Micro-USB (10,6 x 7,0 mm), 25 mm lang
    uy, uz = d["USB_C"]
    stecker = [("USB-C-Stecker", kasten(-0.6 - 25, uy - 6.2, uz - 3.25, -0.6, uy + 6.2, uz + 3.25))]
    ed, c, z = d["MICRO_USB"]
    if ed == "links":
        stecker.append(("Micro-USB-Stecker", kasten(-1.4 - 25, c - 5.3, z - 3.5, -1.4, c + 5.3, z + 3.5)))
    else:
        stecker.append(("Micro-USB-Stecker", kasten(c - 5.3, -1.4 - 25, z - 3.5, c + 5.3, -1.4, z + 3.5)))
    for name, k in stecker:
        v = schnitt(k, G)
        print("  %-18s passt%s" % (name, "" if v < 0.05 else " NICHT (%.1f mm³ Überschneidung)" % v))
        if v >= 0.05:
            fehler += 1
    # Welle im Knopf: dünner Kern der Welle darf den Knopf nicht schneiden
    kx, ky = d["KNOPF"]
    w0, w1 = d.get("WELLE", [0, 0]) if isinstance(d.get("WELLE"), list) else (0, 0)
    if w1 > w0:
        # D-Welle: Ø 6 mit Abflachung auf 4,5 mm
        welle = trimesh.boolean.intersection([zylinder(kx, ky, w0, w1, 6.0),
                                              kasten(kx - 3.1, ky - 1.5, w0 - 1, kx + 3.1, ky + 3.1, w1 + 1)], engine="manifold")
        v = schnitt(welle, K)
        print("  Welle im Knopf %s" % ("frei" if v < 0.05 else "STÖSST AN (%.2f mm³)" % v))
        if v >= 0.05:
            fehler += 1
    # Druck: Überhänge > 50° außerhalb des Druckbetts
    for teil in ("gehaeuse", "deckel", "knopf"):
        p = os.path.join(ordner, "%s_druck_%s.stl" % (variante, teil))
        if not os.path.exists(p):
            continue
        m = trimesh.load(p)
        zmin = m.bounds[0][2]
        n = m.face_normals
        cz = m.triangles_center[:, 2]
        unten = (n[:, 2] < -np.cos(np.radians(50))) & (cz > zmin + 0.3)
        flach = unten & (n[:, 2] < -0.99)
        print("  Druck %-8s Bauhöhe %.1f mm, Grundfläche %.0f x %.0f mm, Überhang > 50°: %.0f mm² (davon waagrecht %.0f mm²)"
              % (teil, m.extents[2], m.extents[0], m.extents[1], m.area_faces[unten].sum(), m.area_faces[flach].sum()))
    print("  Ergebnis: %s" % ("OK" if fehler == 0 else "%d Probleme" % fehler))
    return fehler


if __name__ == "__main__":
    sys.exit(1 if pruefe(sys.argv[1], sys.argv[2]) else 0)
