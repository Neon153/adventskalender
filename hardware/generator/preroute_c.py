# Vorverlegte Leitungen für Variante C (Mini).
#
# An zwei Stellen findet Freerouting allein keinen vollständigen Weg, weil die Pinfolge an Flash und
# Funkmodul nur mit einer bestimmten Führung kreuzungsfrei aufgeht:
#
#   QSPI (RP2350A -> W25Q32, Flash-Pins 1-4 zeigen zum Rand):
#     SD0/SCLK/SD3 laufen von unten an die Pins 5/6/7, SD2 läuft in die Gasse unter dem Gehäuse und
#     von innen an Pin 3, SS und SD1 laufen außen herum am oberen Rand an Pin 1/2 (wie im offiziellen
#     Minimal-Design, dort links vom Flash, hier wegen der Drehung oben).
#   RM2 (Funkmodul, Pins 9 CS, 10 nIRQ, 11 GND unten an der Oberkante des Moduls):
#     CS, D und ON kommen rechts neben C14 herunter. D kreuzt CS einmal über F.Cu und läuft links am
#     Modul zu Pin 5 (und über R15 zu Pin 6). R16 liegt über Pin 10. Pin 11 bekommt sein GND-Via vor
#     allen anderen, damit D darüber vorbeiführt.
#   Drehgeber ENC_B/ENC_SW kreuzen die Funkleitungen auf F.Cu (über dem GND-Via von C16 hinweg)
#   und landen direkt auf J5 (THT).
#   SDA kreuzt SCL über dem Display-Stecker (oben am Rand).
#   Lötbrücken JP1/JP2 vorne: 3V3 über eine Bahn am oberen Rand von J4 Pin 1, ohne Vias.
#
# Alle Maße in mm relativ zur linken oberen Platinenecke, Bahnen 0,15 mm (Signale) und 0,3 mm (3V3).
import pcbnew

import pcbgen as G

MM = pcbnew.FromMM
B, F = "B", "F"
W_SIG = 0.15
W_PWR = 0.3

TRACKS = [
    # --- QSPI zum Flash U3 (Mitte 7,88/4,4; Pins 1-4 oben y 1,925, Pins 5-8 unten y 6,875)
    ("QSPI_SS", B, W_SIG, [(15.6, 6.9), (15.6, 3.2), (11.7, 3.2), (11.7, 0.4), (5.975, 0.4), (5.975, 1.6)]),
    ("QSPI_SS", B, W_SIG, [(4.3, 1.99), (5.975, 1.99)]),                           # R6 (BOOTSEL) an Pin 1
    ("QSPI_SD1", B, W_SIG, [(15.2, 3.85), (15.2, 3.6), (11.3, 3.6), (11.3, 0.7), (7.245, 0.7), (7.245, 1.6)]),
    ("QSPI_SD2", B, W_SIG, [(16.7, 9.0), (12.1, 4.4), (9.215, 4.4), (8.515, 3.7), (8.515, 2.4)]),
    ("QSPI_SD0", B, W_SIG, [(14.2, 7.0), (9.785, 7.0)]),
    ("QSPI_SCLK", B, W_SIG, [(11.8, 7.4), (11.1, 8.1), (8.515, 8.1), (8.515, 7.3)]),
    ("QSPI_SD3", B, W_SIG, [(12.1, 7.8), (11.45, 8.45), (7.245, 8.45), (7.245, 7.3)]),
    ("+3V3", B, W_PWR, [(4.47, 7.08), (5.975, 7.08)]),                              # C2 an Flash-Pin 8
    ("BOOT_SW", B, 0.2, [(4.3, 3.01), (3.2, 3.01), (2.3, 2.11)]),                    # R6 -> SW1
    # --- Funkmodul RM2 (Pins 9/10/11/12/13 bei x 18,0/19,5/21,0/22,5/24,0, y 22,3; links Pins 3/5/6)
    ("WL_CS", B, W_SIG, [(21.6, 16.6), (22.4, 17.4), (22.4, 19.6), (18.0, 19.6), (18.0, 21.6)]),
    ("WL_D", B, W_SIG, [(22.0, 16.4), (22.95, 17.35), (22.95, 20.25), (20.52, 20.25)]),
    ("WL_D", F, W_SIG, [(22.95, 20.25), (11.45, 20.25)]),
    ("WL_D", B, W_SIG, [(11.45, 20.25), (11.45, 25.15), (11.45, 26.65), (13.6, 26.65)]),
    ("WL_DOUT", B, W_SIG, [(12.47, 25.15), (13.6, 25.15)]),
    ("WL_IRQ", B, W_SIG, [(19.5, 20.25), (19.5, 21.6)]),
    ("WL_ON", B, W_SIG, [(22.4, 16.2), (23.6, 17.4), (23.6, 21.0), (24.0, 21.4)]),
    ("WL_ON", B, W_SIG, [(22.5, 22.3), (24.0, 22.3)]),
    ("WL_CLK", B, W_SIG, [(18.2, 18.422), (18.2, 19.2), (11.25, 19.2), (10.85, 19.6), (10.85, 29.65), (13.6, 29.65)]),
    ("GND", B, W_PWR, [(21.0, 22.3), (21.15, 20.85)]),                              # RM2 Pin 11
    ("GND", B, W_PWR, [(20.0, 18.565), (21.0, 18.565), (21.75, 18.6)]),             # C11/C14 GND gemeinsam
    # --- Drehgeber: unter den Funkleitungen auf F.Cu zu J5
    ("ENC_B", B, W_SIG, [(19.0, 16.6), (18.85, 16.75), (18.85, 17.45)]),
    ("ENC_B", F, W_SIG, [(18.85, 17.45), (23.4, 17.45), (23.9, 16.95), (25.3, 16.95), (25.8, 17.45), (26.9, 17.45), (32.0, 22.55), (33.59, 24.14), (33.9, 24.14)]),
    ("ENC_SW", B, W_SIG, [(19.4, 16.8), (19.45, 16.85), (19.45, 17.9), (18.95, 18.4), (18.95, 18.45)]),
    ("ENC_SW", F, W_SIG, [(18.95, 18.45), (19.45, 17.95), (23.5, 17.95), (24.1, 17.35), (25.1, 17.35), (25.7, 17.95), (26.5, 17.95), (31.4, 22.85), (31.4, 25.0),
                          (33.08, 26.68), (33.9, 26.68)]),
    # --- I2C: SDA liegt am RP2350 links von SCL, an J3 aber rechts davon. SDA läuft deshalb zwischen
    #     J3 Pin 2 und 3 nach oben und über den Pins am Rand entlang zu J3 Pin 4.
    ("SDA", B, W_SIG, [(17.8, 6.6), (17.8, 0.6), (21.51, 0.6), (21.51, 1.9)]),
    # --- Lötbrücken vorne
    ("+3V3", F, W_PWR, [(1.25, 2.3), (1.25, 0.45), (25.0, 0.45), (25.0, 1.75)]),
    ("+3V3", F, W_PWR, [(3.95, 0.45), (3.95, 2.3)]),
    ("OLED_P1", F, 0.2, [(3.95, 3.6), (12.8, 3.6), (13.89, 2.51), (13.89, 1.9)]),
    ("OLED_P2", F, 0.2, [(1.25, 3.6), (2.6, 3.6), (2.6, 5.95), (14.4, 5.95), (15.0, 5.35), (15.0, 2.6),
                         (15.73, 1.9), (16.43, 1.9)]),
]

VIAS = [
    ("WL_D", 22.95, 20.25),
    ("WL_D", 11.45, 20.25),
    ("GND", 21.15, 20.85),
    ("GND", 21.75, 18.6),
    ("ENC_B", 18.85, 17.45),
    ("ENC_SW", 18.95, 18.45),
]


def _net(board, name):
    for n in (name, "/" + name):
        ni = board.FindNet(n)
        if ni is not None and ni.GetNetCode() > 0:
            return ni
    raise SystemExit("Vorverlegung: Netz %s fehlt" % name)


def apply(board):
    n_tr = n_via = 0
    for net, side, w, pts in TRACKS:
        ni = _net(board, net)
        layer = pcbnew.B_Cu if side == B else pcbnew.F_Cu
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            t = pcbnew.PCB_TRACK(board)
            t.SetStart(G.V(x0, y0))
            t.SetEnd(G.V(x1, y1))
            t.SetWidth(MM(w))
            t.SetLayer(layer)
            t.SetNet(ni)
            t.SetLocked(True)
            board.Add(t)
            n_tr += 1
    for net, x, y in VIAS:
        v = pcbnew.PCB_VIA(board)
        v.SetPosition(G.V(x, y))
        v.SetWidth(MM(0.6))
        v.SetDrill(MM(0.3))
        v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
        v.SetNet(_net(board, net))
        v.SetLocked(True)
        board.Add(v)
        n_via += 1
    return n_tr, n_via
