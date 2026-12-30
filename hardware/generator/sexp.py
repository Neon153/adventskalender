# Minimaler S-Ausdruck-Leser/-Schreiber für KiCad-Dateien.
# Ein Ausdruck ist eine Liste; Atome sind str (Symbole/Zahlen) oder Q (Zeichenketten in "").
import re


class Q(str):
    """Zeichenkette, die mit Anführungszeichen geschrieben wird."""


_tok = re.compile(r'\s*(?:(\()|(\))|"((?:[^"\\]|\\.)*)"|([^\s()"]+))', re.S)


def parse(text):
    pos = 0
    stack = [[]]
    n = len(text)
    while pos < n:
        m = _tok.match(text, pos)
        if not m:
            if text[pos:].strip() == "":
                break
            raise ValueError("Parsefehler bei %d: %r" % (pos, text[pos:pos + 40]))
        pos = m.end()
        if m.group(1):
            stack.append([])
        elif m.group(2):
            e = stack.pop()
            stack[-1].append(e)
        elif m.group(3) is not None:
            s = m.group(3).replace('\\"', '"').replace("\\\\", "\\").replace("\\n", "\n")
            stack[-1].append(Q(s))
        else:
            stack[-1].append(m.group(4))
    return stack[0][0] if len(stack[0]) == 1 else stack[0]


def _atom(a):
    if isinstance(a, Q):
        return '"' + a.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'
    if isinstance(a, float):
        s = ("%.4f" % a).rstrip("0").rstrip(".")
        return "0" if s in ("-0", "") else s
    return str(a)


def dumps(e, indent=0):
    """Reihenfolge bleibt erhalten (KiCad liest z. B. "(effects (font ...) hide)" nur so)."""
    if not isinstance(e, list):
        return _atom(e)
    if not any(isinstance(x, list) for x in e):
        return "(" + " ".join(_atom(x) for x in e) + ")"
    out = "("
    first = True
    for x in e:
        if isinstance(x, list):
            s = dumps(x, indent + 1)
            if "\n" not in s and len(s) < 70 and not any(isinstance(y, list) and any(isinstance(z, list) for z in y) for y in x):
                out += ("" if first else " ") + s
            else:
                out += "\n" + "  " * (indent + 1) + s
        else:
            out += ("" if first else " ") + _atom(x)
        first = False
    return out + ")"


def find(e, key):
    """Erste Unterliste mit Kopf key."""
    for x in e:
        if isinstance(x, list) and x and x[0] == key:
            return x
    return None


def findall(e, key):
    return [x for x in e if isinstance(x, list) and x and x[0] == key]


def load_lib_symbol(libfile, name):
    """Symbol aus einer .kicad_sym holen (mit aufgelöstem extends)."""
    lib = parse(open(libfile, encoding="utf-8").read())
    syms = {s[1]: s for s in findall(lib, "symbol")}
    s = syms[name]
    ext = find(s, "extends")
    if ext:
        base = load_lib_symbol(libfile, ext[1])
        # Basis kopieren, Name und Eigenschaften überschreiben
        import copy
        b = copy.deepcopy(base)
        b[1] = Q(name)
        props = {p[1]: p for p in findall(s, "property")}
        for i, x in enumerate(b):
            if isinstance(x, list) and x and x[0] == "property" and x[1] in props:
                b[i] = props[x[1]]
        for x in b:
            if isinstance(x, list) and x and x[0] == "symbol":
                x[1] = Q(x[1].replace(ext[1], name, 1))
        return b
    return s
