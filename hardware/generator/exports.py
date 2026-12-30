# Fertigungsdaten für ein Projekt: Gerber + Bohrdaten (ZIP), JLCPCB-Stückliste und Bestückungsliste,
# vollständige Stückliste, Schaltplan-PDF und Ansichten.
#   python3 exports.py <projektordner> <projektname> <ausgabeordner>
import csv
import io
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile

import pcbnew
import render

LAYERS = "F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts"


def run(args):
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(" ".join(args) + "\n" + r.stdout + r.stderr)
    return r.stdout


def gerbers(pcb, name, out):
    layers = LAYERS
    if pcbnew.LoadBoard(pcb).GetCopperLayerCount() == 4:
        layers = "F.Cu,In1.Cu,In2.Cu," + LAYERS[len("F.Cu,"):]
    with tempfile.TemporaryDirectory() as td:
        g = os.path.join(td, "gerber")
        os.makedirs(g)
        run(["kicad-cli", "pcb", "export", "gerbers", "-o", g + "/", "-l", layers, "--subtract-soldermask", pcb])
        run(["kicad-cli", "pcb", "export", "drill", "-o", g + "/", "--format", "excellon", "--excellon-units", "mm",
             "--excellon-separate-th", "--generate-map", "--map-format", "gerberx2", pcb])
        files = sorted(os.listdir(g))
        zp = os.path.join(out, name + "_Gerber.zip")
        with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
            for f in files:
                z.write(os.path.join(g, f), f)
    return zp, files


def parts_from_board(board):
    rows = []
    for fp in board.GetFootprints():
        if fp.GetAttributes() & pcbnew.FP_BOARD_ONLY:
            continue
        props = fp.GetProperties()
        rows.append(dict(ref=fp.GetReference(), value=fp.GetValue(),
                         footprint=str(fp.GetFPID().GetLibItemName()),
                         lcsc=props.get("LCSC", ""), mpn=props.get("MPN", ""),
                         desc=props.get("Beschreibung", ""), assembly=props.get("Bestückung", ""),
                         side="Bottom" if fp.IsFlipped() else "Top"))
    return rows


def natkey(ref):
    import re
    m = re.match(r"([A-Z]+)(\d+)", ref)
    return (m.group(1), int(m.group(2))) if m else (ref, 0)


def group(rows, keys):
    g = {}
    for r in rows:
        g.setdefault(tuple(r[k] for k in keys), []).append(r["ref"])
    return [(k, sorted(v, key=natkey)) for k, v in sorted(g.items(), key=lambda kv: natkey(sorted(kv[1], key=natkey)[0]))]


def jlc_files(pcb, board, name, out):
    rows = parts_from_board(board)
    jlc = [r for r in rows if r["assembly"] == "JLC" and r["lcsc"]]
    # BOM
    bom = os.path.join(out, name + "_JLCPCB_BOM.csv")
    with open(bom, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "JLCPCB Part #"])
        for (val, fpn, lcsc), refs in group(jlc, ("value", "footprint", "lcsc")):
            w.writerow([val, ",".join(refs), fpn, lcsc])
    # CPL aus der KiCad-Positionsdatei
    with tempfile.TemporaryDirectory() as td:
        pos = os.path.join(td, "pos.csv")
        run(["kicad-cli", "pcb", "export", "pos", "-o", pos, "--format", "csv", "--units", "mm", "--side", "both", pcb])
        posrows = list(csv.DictReader(open(pos, encoding="utf-8")))
    want = {r["ref"] for r in jlc}
    cpl = os.path.join(out, name + "_JLCPCB_CPL.csv")
    with open(cpl, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for p in sorted(posrows, key=lambda p: natkey(p["Ref"])):
            if p["Ref"] in want:
                w.writerow([p["Ref"], "%.3fmm" % float(p["PosX"]), "%.3fmm" % float(p["PosY"]),
                            "Top" if p["Side"] == "top" else "Bottom", "%g" % (float(p["Rot"]) % 360)])
    missing = want - {p["Ref"] for p in posrows}
    if missing:
        raise SystemExit("Nicht in der Positionsdatei: " + ", ".join(sorted(missing)))
    # vollständige Stückliste
    full = os.path.join(out, name + "_Stueckliste.csv")
    order = {"JLC": 0, "Hand": 1, "optional": 2, "-": 3}
    with open(full, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f, delimiter=";")
        w.writerow(["Anzahl", "Referenzen", "Wert", "Bauform", "Bestückung", "Seite", "LCSC", "Hersteller-Nr.",
                    "Beschreibung"])
        groups = group(rows, ("value", "footprint", "lcsc", "mpn", "desc", "assembly", "side"))
        groups.sort(key=lambda kv: (order.get(kv[0][5], 9), natkey(kv[1][0])))
        for (val, fpn, lcsc, mpn, desc, asm, side), refs in groups:
            w.writerow([len(refs), " ".join(refs), val, fpn, {"-": "Lötbrücke"}.get(asm, asm),
                        {"Top": "oben", "Bottom": "unten"}[side], lcsc, mpn, desc])
    return bom, cpl, full, len(jlc)


def export(projdir, name, out):
    os.makedirs(out, exist_ok=True)
    pcb = os.path.join(projdir, name + ".kicad_pcb")
    sch = os.path.join(projdir, name + ".kicad_sch")
    board = pcbnew.LoadBoard(pcb)
    zp, files = gerbers(pcb, name, out)
    bom, cpl, full, njlc = jlc_files(pcb, board, name, out)
    run(["kicad-cli", "sch", "export", "pdf", "-o", os.path.join(out, name + "_Schaltplan.pdf"), sch])
    for side, tag in (("F", "vorne"), ("B", "hinten")):
        render.render(pcb, os.path.join(out, "%s_%s.png" % (name, tag)), side, 20, fab=True)
    print(name, "Gerber:", len(files), "Dateien,", "JLC-Teile:", njlc)


if __name__ == "__main__":
    export(*sys.argv[1:4])
