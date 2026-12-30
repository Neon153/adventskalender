# Vergleicht die von KiCad exportierte Netzliste mit dem Datenmodell.
import sys
from sexp import parse, findall, find
import parts as PM


def kicad_nets(netfile):
    doc = parse(open(netfile, encoding="utf-8").read())
    nets = find(doc, "nets")
    out = {}
    for n in findall(nets, "net"):
        name = str(find(n, "name")[1]).lstrip("/")
        nodes = set()
        for node in findall(n, "node"):
            nodes.add((str(find(node, "ref")[1]), str(find(node, "pin")[1])))
        out[name] = nodes
    return out


def check(variant, netfile):
    want = {k: set(v) for k, v in PM.nets(variant).items()}
    got = kicad_nets(netfile)
    ok = True
    for name, nodes in want.items():
        g = got.get(name)
        if g is None:
            print("FEHLT im Schaltplan:", name)
            ok = False
            continue
        if g != nodes:
            print("ABWEICHUNG", name, "fehlt:", sorted(nodes - g), "zuviel:", sorted(g - nodes))
            ok = False
    for name, nodes in got.items():
        if name in want:
            continue
        real = {(r, p) for (r, p) in nodes if not r.startswith("#")}
        if name.startswith("unconnected-") and len(real) <= 1:
            continue
        if len(real) > 1 or (real and not name.startswith("unconnected-")):
            print("UNERWARTETES NETZ", name, sorted(nodes))
            ok = False
    # unbenutzte Pins: genau die mit None im Modell
    for p in PM.parts(variant):
        for pin, net in p["pins"].items():
            if net is None:
                hit = [n for n, nodes in got.items() if (p["ref"], pin) in nodes and not n.startswith("unconnected-")]
                if hit:
                    print("Pin sollte frei sein:", p["ref"], pin, hit)
                    ok = False
    print("Netzliste Variante %s: %s (%d Netze geprüft)" % (variant, "OK" if ok else "FEHLER", len(want)))
    return ok


if __name__ == "__main__":
    sys.exit(0 if check(sys.argv[1], sys.argv[2]) else 1)
