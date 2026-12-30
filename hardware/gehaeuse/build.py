# Baut alle Gehäuse: Daten aus layouts.py, STL in Einbaulage (für die Prüfung) und in Druckrichtung,
# Prüfung gegen die Bauteilhüllen, Ansichten.
#   python3 build.py <ausgabeordner> [variante ...] [--ohne-bilder]
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
VARIANTEN = ["front_a", "front_b", "kompakt_a", "kompakt_b"]
TEILE = ["gehaeuse", "deckel", "knopf"]


def scad(variante, teil, out):
    r = subprocess.run(["openscad", "-o", out, "-D", 'teil="%s"' % teil, os.path.join(HERE, "gehaeuse_%s.scad" % variante)],
                       capture_output=True, text=True)
    msg = [l for l in (r.stdout + r.stderr).splitlines() if "WARNING" in l or "ERROR" in l]
    if r.returncode or msg:
        print(variante, teil, "\n".join(msg) or r.stderr[-1000:])
    return out


def bild(variante, teil, out, kamera):
    subprocess.run(["xvfb-run", "-a", "-s", "-screen 0 1600x1200x24", "openscad", "-o", out, "--imgsize=1400,1050",
                    "--viewall", "--autocenter", "--camera=" + kamera, "--colorscheme=Tomorrow",
                    "-D", 'teil="%s"' % teil, os.path.join(HERE, "gehaeuse_%s.scad" % variante)],
                   capture_output=True, text=True)
    return out


def main():
    out = sys.argv[1]
    sel = [a for a in sys.argv[2:] if not a.startswith("--")] or VARIANTEN
    subprocess.run([sys.executable, os.path.join(HERE, "daten.py"), os.path.join(HERE, "daten")], check=True)
    pruef = os.path.join(out, "pruefung")
    os.makedirs(pruef, exist_ok=True)
    jobs = []
    for v in sel:
        os.makedirs(os.path.join(out, v), exist_ok=True)
        for t in TEILE:
            jobs.append((v, t, os.path.join(pruef, "%s_%s.stl" % (v, t))))
            jobs.append((v, "druck_" + t, os.path.join(out, v, "%s_%s.stl" % (v, t))))
    with ThreadPoolExecutor(2) as ex:
        list(ex.map(lambda j: scad(*j), jobs))
    # Druckteile auch neben die Prüfdateien legen (pruefen.py erwartet *_druck_*.stl)
    import shutil
    for v in sel:
        for t in TEILE:
            shutil.copy(os.path.join(out, v, "%s_%s.stl" % (v, t)), os.path.join(pruef, "%s_druck_%s.stl" % (v, t)))
    fehler = 0
    for v in sel:
        fehler += subprocess.run([sys.executable, os.path.join(HERE, "pruefen.py"), v, pruef]).returncode
    if "--ohne-bilder" not in sys.argv:
        bj = []
        for v in sel:
            bj += [(v, "montage", os.path.join(out, v, "%s_vorne.png" % v), "0,0,0,62,0,28,0"),
                   (v, "montage", os.path.join(out, v, "%s_hinten.png" % v), "0,0,0,62,0,208,0"),
                   (v, "explosion", os.path.join(out, v, "%s_explosion.png" % v), "0,0,0,70,0,235,0"),
                   (v, "schnitt", os.path.join(out, v, "%s_schnitt.png" % v), "0,0,0,90,0,90,0")]
        with ThreadPoolExecutor(2) as ex:
            list(ex.map(lambda j: bild(*j), bj))
    print("Fertig, Probleme:", fehler)


if __name__ == "__main__":
    main()
