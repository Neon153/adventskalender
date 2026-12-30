# Legt die fünf KiCad-Projekte an: Bibliothek, Bibliothekstabellen, Schaltplan, Netzliste, Platine.
#   python3 build.py <ausgabeordner> [front|kompakt|mini|<Projektname>]... [--no-route]
# Variante C (mini) baut pcbgen_c.py: RP2350A-Kern aus ref/rp2350a_minimal (transplant.py),
# vorverlegte Leitungen (preroute_c.py), 4 Lagen, mehrere Freerouting-Durchläufe (PASSES).
# Danach je Projekt: python3 exports.py <ausgabeordner>/<Projekt> <Projekt> <fertigungsordner>
#
# Braucht: KiCad 7 (Python-Modul pcbnew und kicad-cli), Java mit Freerouting 1.9
# (freerouting.jar neben diesem Skript oder Pfad in FREEROUTING_JAR), xvfb-run,
# Python-Pakete shapely, cairocffi, cairosvg, numpy, Pillow.
import os
import shutil
import subprocess
import sys

import schgen
import netcheck

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = os.path.join(HERE, "lib")              # wird von libgen.py erzeugt

PROJECTS = [("front", "A"), ("front", "B"), ("kompakt", "A"), ("kompakt", "B"), ("mini", "C")]


def pname(form, v):
    return "Adventskalender_%s_%s" % (form.capitalize(), v)


def make_project(out, form, v, route=True):
    name = pname(form, v)
    d = os.path.join(out, name)
    os.makedirs(d, exist_ok=True)
    if os.path.exists(os.path.join(d, "lib")):
        shutil.rmtree(os.path.join(d, "lib"))
    shutil.copytree(LIB, os.path.join(d, "lib"))
    open(os.path.join(d, "sym-lib-table"), "w").write(
        '(sym_lib_table\n  (version 7)\n  (lib (name "Adventskalender")(type "KiCad")'
        '(uri "${KIPRJMOD}/lib/Adventskalender.kicad_sym")(options "")(descr "Pico 2 W"))\n)\n')
    open(os.path.join(d, "fp-lib-table"), "w").write(
        '(fp_lib_table\n  (version 7)\n  (lib (name "Adventskalender")(type "KiCad")'
        '(uri "${KIPRJMOD}/lib/Adventskalender.pretty")(options "")(descr "Pico 2 W, OLED, Taster"))\n)\n')
    sch = os.path.join(d, name + ".kicad_sch")
    schgen.build(v, name, sch, os.path.join(d, "lib"))
    net = os.path.join(d, name + ".net")
    r = subprocess.run(["kicad-cli", "sch", "export", "netlist", "-o", net, sch], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stdout + r.stderr)
    if not netcheck.check(v, net):
        raise SystemExit("Netzliste falsch: " + name)
    if v == "C":
        args = ["python3", os.path.join(HERE, "pcbgen_c.py"), d, name]
    else:
        args = ["python3", os.path.join(HERE, "pcbgen.py"), d, name, form, v]
    args += [] if route else ["--no-route"]
    r = subprocess.run(args, capture_output=True, text=True, cwd=HERE)
    print(r.stdout.strip().splitlines()[-1] if r.stdout.strip() else "", r.stderr.strip()[-2000:])
    return d


if __name__ == "__main__":
    import libgen
    os.makedirs(LIB, exist_ok=True)
    libgen.write_symbol_lib(os.path.join(LIB, "Adventskalender.kicad_sym"))
    libgen.write_footprints(os.path.join(LIB, "Adventskalender.pretty"))
    out = sys.argv[1]
    forms = [a for a in sys.argv[2:] if not a.startswith("--")]
    route = "--no-route" not in sys.argv
    for form, v in PROJECTS:
        if forms and form not in forms and pname(form, v) not in forms:
            continue
        make_project(out, form, v, route)
