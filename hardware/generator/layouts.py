# Platzierung der vier Platinen. Alle Maße in mm, Ursprung = linke obere Platinenecke,
# y nach unten, Blick von vorne (Bestückungsseite F). Bauteile auf der Rückseite ("B")
# stehen ebenfalls in Vorderansicht-Koordinaten; rot ist die Drehung, wie KiCad sie anzeigt.
#
# Formen:
#   front   – Frontplatte hochkant 51 x 85: vorne nur Display und Drehknopf, alles andere hinten.
#             Pico liegt hinten quer unten; Micro-USB links und Antenne rechts enden an der Kante.
#   kompakt – 72 x 51: alles Steckbare/Große oben, SMD-Teile unten. Pico rechts senkrecht,
#             Micro-USB an der Oberkante, Antenne an der Unterkante.
# Die Aussparung für die Laschen der Micro-USB-Buchse braucht nur Variante A (Pico liegt flach auf).

R_CORNER = 2.0


def front(v):
    A = v == "A"
    W, H = 51.0, 85.0
    pico = (25.5, 66.5)                      # Mitte; USB-Ende bei x = 0, Antenne bei x = 51
    L = dict(W=W, H=H, form="front", smd_side="B")
    L["notches"] = [("right", pico[1] - 7.0, pico[1] + 7.0, 9.0)]       # Antenne 14 x 9 mm
    if A:                                                                # Laschen der Micro-USB-Buchse
        L["notches"].append(("left", pico[1] - 4.5, pico[1] + 4.5, 5.0))
    L["holes"] = [(3.5, 3.5), (47.5, 3.5), (3.5, 81.5), (47.5, 81.5)]
    L["keepout"] = [(40.0, pico[1] - 7.5, 51.0, pico[1] + 7.5)]         # kein Kupfer um die Antenne
    P = {
        "J3": (25.5, 4.5, 0, "F"),
        "U1": (pico[0], pico[1], -90, "B"),
        "J1": (3.1, 44.0, 90, "B"),
        "R2": (10.0, 40.0, 90, "B"),
        "R1": (10.0, 47.0, 90, "B"),
        "F1": (13.8, 40.0, 90, "B"),
        "C1": (13.8, 46.5, 90, "B"),
        "D1": (11.5, 53.0, 0, "B"),
        "JP1": (21.69, 9.0, 90, "B"),
        "JP2": (24.8, 9.0, 90, "B"),
        "R3": (31.0, 12.0, 0, "B"),
        "R4": (31.0, 15.5, 0, "B"),
        "C2": (31.0, 19.0, 0, "B"),
        "C3": (31.0, 22.5, 0, "B"),
        "SW2": (41.0, 47.5, 0, "B"),
        "J2": (5.0, 30.0, 0, "B"),
    }
    if A:
        P.update({
            "SW1": (18.0, 42.5, 0, "F"),     # Welle bei (25,5 | 45)
            "J4": (37.5, 39.5, 0, "B"),
            "R5": (21.8, 43.0, 90, "B"),
            "C4": (21.8, 48.5, 90, "B"),
            "R6": (29.2, 43.0, 90, "B"),
            "C5": (29.2, 48.5, 90, "B"),
            "R7": (35.2, 52.8, 0, "B"),
        })
        L["extra"] = []
    else:
        P.update({
            "J4": (37.5, 39.5, -90, "B"),
            "J5": (40.0, 26.0, 0, "B"),
            "C4": (36.2, 17.0, 90, "B"),
            "C5": (36.2, 22.0, 90, "B"),
        })
        L["extra"] = [("H5", "Adventskalender:KY040_Bohrung_7.2mm", 25.5, 45.0)]
    L["place"] = P
    return L


def kompakt(v):
    A = v == "A"
    W, H = 72.0, 51.0
    pico = (53.5, 25.5)                      # Micro-USB oben (y = 0), Antenne unten (y = 51)
    L = dict(W=W, H=H, form="kompakt", smd_side="B")
    L["notches"] = [("bottom", pico[0] - 7.0, pico[0] + 7.0, 9.0)]
    if A:
        L["notches"].append(("top", pico[0] - 4.5, pico[0] + 4.5, 5.0))
    L["holes"] = [(3.5, 3.5), (3.5, 47.5), (68.5, 3.5), (68.5, 47.5)]
    L["keepout"] = [(pico[0] - 7.5, 40.0, pico[0] + 7.5, 51.0)]
    P = {
        "J3": (24.5, 3.8, 0, "F"),
        "U1": (pico[0], pico[1], 0, "F"),
        "J1": (3.1, 14.0, 90, "B"),
        "R2": (10.0, 10.0, 90, "B"),
        "R1": (10.0, 17.5, 90, "B"),
        "F1": (13.5, 10.5, 90, "B"),
        "C1": (13.5, 17.0, 90, "B"),
        "D1": (17.5, 22.5, 0, "B"),
        "JP1": (20.69, 8.3, 90, "B"),
        "JP2": (23.8, 8.3, 90, "B"),
        "R3": (35.0, 8.0, 0, "B"),
        "R4": (35.0, 11.5, 0, "B"),
        "C2": (pico[0], 12.0, 0, "B"),
        "C3": (pico[0], 15.5, 0, "B"),
        "SW2": (pico[0], 30.0, 0, "B"),
        "J2": (5.0, 28.0, 0, "B"),
    }
    if A:
        P.update({
            "SW1": (17.0, 40.8, 0, "F"),     # Welle bei (24,5 | 43,3)
            "J4": (37.5, 39.5, -90, "F"),
            "R5": (20.5, 40.5, 90, "B"),
            "C4": (20.5, 46.5, 90, "B"),
            "R6": (28.0, 40.5, 90, "B"),
            "C5": (28.0, 46.5, 90, "B"),
            "R7": (34.5, 42.5, 90, "B"),
        })
    else:
        P.update({
            "J4": (37.5, 39.5, 0, "F"),
            "J5": (19.42, 43.3, 90, "F"),
            "C4": (20.5, 47.8, 0, "B"),
            "C5": (28.5, 47.8, 0, "B"),
        })
    L["extra"] = []
    L["place"] = P
    return L


FORMS = {"front": front, "kompakt": kompakt}


def mini(v="C"):
    """Variante C: RP2350A direkt auf der Platine, Platine so groß wie das 1,3"-OLED-Modul (35,4 x 33,5 mm).
    Das OLED steckt vorne auf J3 und deckt die Platine ab; alle Bauteile sitzen hinten (B).
    Der Kern (RP2350A mit Abblockung, Regler, Quarz, USB-Widerständen) kommt aus dem offiziellen
    Minimal-Design (transplant.py), U1 liegt bei CORE. Das Funkmodul RM2 sitzt unten, seine Antenne
    ragt 4,85 mm über die Unterkante hinaus."""
    W, H = 35.4, 33.5
    L = dict(W=W, H=H, form="mini", smd_side="B", radius=1.0, holes=[], notches=[], extra=[])
    L["core"] = (20.6, 11.0)
    rm2 = (21.0, H - 3.4)                    # Modulmitte; Antennengrenze genau auf der Unterkante
    L["rm2"] = rm2
    P = {
        "J3": (17.7, 1.9, 0, "F"),           # OLED-Buchsenleiste vorne, Modul deckt die Platine ab
        "JP1": (3.95, 3.6, -90, "F"),         # Lötbrücken vorne in der Ecke oben links, 3V3-Pads oben
        "JP2": (1.25, 3.6, 90, "F"),
        "U3": (7.88, 4.4, -90, "B"),           # x wie im Minimal-Design, Pins 5-8 zum Kern; oben Platz für SS/SD1
        "C2": (4.47, 6.6, 90, "B"),
        "J1": (3.1, 13.6, 90, "B"),
        "R12": (9.7, 15.3, 90, "B"),
        "R11": (9.7, 17.2, 90, "B"),
        "C1": (2.0, 21.2, 90, "B"),
        "U2": (5.2, 21.2, 90, "B"),
        "C5": (8.3, 21.2, 90, "B"),
        "C19": (10.0, 21.2, 90, "B"),
        "R6": (4.3, 2.5, -90, "B"),            # BOOTSEL direkt am Flash-Pin 1
        "SW1": (1.9, 4.0, 90, "B"),            # BOOT-Taster oben links (hinten, unter den Lötbrücken)
        "U4": (rm2[0], rm2[1], 0, "B"),
        "R15": (11.96, 25.15, 0, "B"),         # links neben RM2-Pin 6/5
        "R16": (20.01, 20.25, 180, "B"),       # über RM2-Pin 10 (nIRQ)
        "C23": (26.0, 19.9, 90, "B"),
        "C22": (30.6, 21.2, 0, "B"),
        "C20": (31.1, 24.2, 90, "B"),
        "C21": (31.1, 26.8, 90, "B"),
        "J5": (33.9, 21.6, 180, "B"),
        "TP2": (30.6, 18.4, 0, "B"),
        "TP1": (28.6, 18.4, 0, "B"),
        "TP3": (32.6, 18.4, 0, "B"),
        "SW2": (31.9, 15.4, 0, "B"),
        "R4": (26.3, 18.0, 90, "B"),
        "J4": (25.0, 1.75, -90, "B"),
        "R13": (24.0, 5.7, 90, "B"),
        "R14": (25.2, 5.7, 90, "B"),
    }
    L["place"] = P
    # hier keine GND-Vias: Gasse zwischen OLED-Buchse und den Kondensatoren über dem RP2350 (I2C zum Display)
    L["no_via"] = [(12.0, 2.7, 24.0, 3.75)]
    return L


FORMS["mini"] = mini
