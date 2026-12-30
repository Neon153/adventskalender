# Datenmodell der Schaltung: Bauteile, Footprints, Bestellnummern und Netze.
# Variante "A": Pico 2 W aufgelötet (castellated), EC11-Drehgeber direkt, Sensor an JST-PH.
# Variante "B": Plug & Play, Pico in Buchsenleisten, OLED gesteckt, KY-040 und Sensor per Steckkabel.

RES = "Resistor_SMD:R_1206_3216Metric_Pad1.30x1.75mm_HandSolder"
CAP = "Capacitor_SMD:C_1206_3216Metric_Pad1.33x1.80mm_HandSolder"

GND_PINS_PICO = [3, 8, 13, 18, 23, 28, 38]


def P(ref, sym, value, fp, pins, lcsc="", mpn="", desc="", bom=True, assembly="JLC", sx=0, sy=0, rot=0):
    return dict(ref=ref, sym=sym, value=value, fp=fp, pins=pins, lcsc=lcsc, mpn=mpn, desc=desc,
                bom=bom, assembly=assembly, sx=sx, sy=sy, rot=rot)


def parts(variant):
    if variant == "C":
        import parts_c
        return parts_c.parts()
    A = variant == "A"
    pico_pins = {1: "SDA", 2: "SCL", 4: "ENC_A", 30: "RUN", 31: "ENC_SW", 32: "ENC_B",
                 33: "GND", 36: "+3V3", 39: "VSYS"}
    for g in GND_PINS_PICO:
        pico_pins[g] = "GND"
    for n in range(1, 41):
        pico_pins.setdefault(n, None)                      # None = nicht angeschlossen

    L = []
    # ---- Stromversorgung --------------------------------------------------
    L.append(P("J1", "Connector:USB_C_Receptacle_USB2.0_16P", "USB-C (nur Strom)",
               "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
               {"A4": "VBUS", "A9": "VBUS", "B4": "VBUS", "B9": "VBUS",
                "A1": "GND", "A12": "GND", "B1": "GND", "B12": "GND", "S1": "GND",
                "A5": "CC1", "B5": "CC2", "A6": None, "A7": None, "B6": None, "B7": None, "A8": None, "B8": None},
               lcsc="C165948", mpn="HRO TYPE-C-31-M-12",
               desc="USB-C-Buchse; nur VBUS, GND und CC belegt", sx=45.72, sy=101.6))
    L.append(P("J2", "Connector_Generic:Conn_01x02", "5V-Eingang alternativ",
               "Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical",
               {"1": "VBUS", "2": "GND"}, desc="optional: vorhandenes USB-C-Breakout-Modul statt J1",
               assembly="optional", sx=45.72, sy=152.4))
    L.append(P("F1", "Device:Polyfuse", "500mA", "Fuse:Fuse_1206_3216Metric_Pad1.42x1.75mm_HandSolder",
               {"1": "VBUS", "2": "VBUS_F"}, lcsc="C70077", mpn="TECHFUSE nSMD050-33V",
               desc="rückstellende Sicherung 500 mA", sx=91.44, sy=88.9, rot=90))
    L.append(P("C1", "Device:C", "10µF", CAP, {"1": "VBUS_F", "2": "GND"}, lcsc="C13585",
               mpn="Samsung CL31A106KBHNNNE", desc="10 µF 50 V X5R", sx=106.68, sy=101.6))
    L.append(P("D1", "Device:D_Schottky", "SS34", "Diode_SMD:D_SMA_Handsoldering",
               {"1": "VSYS", "2": "VBUS_F"}, lcsc="C8678", mpn="MDD SS34",
               desc="Schottky 40 V 3 A, Rückstromschutz zur Micro-USB-Buchse", sx=121.92, sy=88.9, rot=180))
    L.append(P("R1", "Device:R", "5,1k", RES, {"1": "CC1", "2": "GND"}, lcsc="C26033",
               mpn="UNI-ROYAL 1206W4F5101T5E", desc="CC-Pulldown (USB-C liefert 5 V)", sx=76.2, sy=121.92))
    L.append(P("R2", "Device:R", "5,1k", RES, {"1": "CC2", "2": "GND"}, lcsc="C26033",
               mpn="UNI-ROYAL 1206W4F5101T5E", desc="CC-Pulldown", sx=88.9, sy=121.92))

    # ---- Pico ---------------------------------------------------------------
    L.append(P("U1", "Adventskalender:Pico_2_W", "Pico 2 W",
               "Adventskalender:Pico2W_SMD" if A else "Adventskalender:Pico2W_Socket",
               {str(k): v for k, v in pico_pins.items()},
               desc="Raspberry Pi Pico 2 W" + (" (aufgelötet)" if A else " mit Stiftleisten, gesteckt"),
               assembly="Hand", sx=200.66, sy=139.7))
    L.append(P("SW2", "Switch:SW_Push", "RESET", "Adventskalender:SW_SMD_5.1x5.1_TS-1187A",
               {"1": "RUN", "2": "GND"}, lcsc="C318884", mpn="XKB TS-1187A-B-A-B",
               desc="SMD-Taster 5,1 mm, Neustart (mit BOOTSEL: USB-Laufwerk)", sx=147.32, sy=200.66))

    # ---- I2C: Display und Sensor ------------------------------------------
    L.append(P("C2", "Device:C", "10µF", CAP, {"1": "+3V3", "2": "GND"}, lcsc="C13585",
               mpn="Samsung CL31A106KBHNNNE", desc="Puffer 3V3", sx=254.0, sy=63.5))
    L.append(P("C3", "Device:C", "100nF", CAP, {"1": "+3V3", "2": "GND"}, lcsc="C24497",
               mpn="Samsung CL31B104KBCNNNC", desc="Abblockung 3V3", sx=266.7, sy=63.5))
    L.append(P("R3", "Device:R", "4,7k", RES, {"1": "+3V3", "2": "SDA"}, lcsc="C17936",
               mpn="UNI-ROYAL 1206W4F4701T5E", desc="I2C-Pull-up SDA", sx=279.4, sy=63.5))
    L.append(P("R4", "Device:R", "4,7k", RES, {"1": "+3V3", "2": "SCL"}, lcsc="C17936",
               mpn="UNI-ROYAL 1206W4F4701T5E", desc="I2C-Pull-up SCL", sx=292.1, sy=63.5))
    L.append(P("J3", "Connector_Generic:Conn_01x04", "OLED 1,3\" SH1106 I2C",
               "Adventskalender:OLED_1.3in_I2C_Module",
               {"1": "OLED_P1", "2": "OLED_P2", "3": "SCL", "4": "SDA"},
               desc=("OLED-Modul direkt eingelötet" if A else "Buchsenleiste 1x4, OLED-Modul wird gesteckt"),
               assembly="Hand", sx=355.6, sy=93.98))
    L.append(P("JP1", "Jumper:SolderJumper_3_Open", "OLED Pin 1", "Jumper:SolderJumper-3_P1.3mm_Open_RoundedPad1.0x1.5mm",
               {"1": "+3V3", "2": "OLED_P1", "3": "GND"}, desc="1-2: VCC, 2-3: GND", bom=False,
               assembly="-", sx=314.96, sy=93.98))
    L.append(P("JP2", "Jumper:SolderJumper_3_Open", "OLED Pin 2", "Jumper:SolderJumper-3_P1.3mm_Open_RoundedPad1.0x1.5mm",
               {"1": "GND", "2": "OLED_P2", "3": "+3V3"}, desc="1-2: GND, 2-3: VCC", bom=False,
               assembly="-", sx=314.96, sy=116.84))
    if A:
        L.append(P("J4", "Connector_Generic:Conn_01x04", "Sensor BMP280/BME280",
                   "Connector_JST:JST_PH_B4B-PH-K_1x04_P2.00mm_Vertical",
                   {"1": "+3V3", "2": "GND", "3": "SCL", "4": "SDA"}, lcsc="C131334", mpn="JST B4B-PH-K-S(LF)(SN)",
                   desc="Sensor am Kabel (JST-PH, 2 mm)", assembly="Hand", sx=355.6, sy=152.4))
    else:
        L.append(P("J4", "Connector_Generic:Conn_01x04", "Sensor BMP280/BME280",
                   "Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",
                   {"1": "+3V3", "2": "GND", "3": "SCL", "4": "SDA"},
                   desc="Stiftleiste 1x4, Sensor-Modul per Steckkabel (Dupont)", assembly="Hand", sx=355.6, sy=152.4))

    # ---- Drehgeber -----------------------------------------------------------
    if A:
        L.append(P("SW1", "Device:RotaryEncoder_Switch", "EC11E15244G1",
                   "Rotary_Encoder:RotaryEncoder_Alps_EC11E-Switch_Vertical_H20mm",
                   {"A": "ENC_A", "B": "ENC_B", "C": "GND", "S1": "ENC_SW", "S2": "GND"},
                   lcsc="C370970", mpn="ALPS EC11E15244G1",
                   desc="Drehgeber 30 Rasten / 15 Impulse mit Taster: ENC_STEPS_PER_DETENT = 2",
                   assembly="Hand", sx=330.2, sy=208.28))
        for ref, net, x in (("R5", "ENC_A", 284.48), ("R6", "ENC_B", 297.18), ("R7", "ENC_SW", 309.88)):
            L.append(P(ref, "Device:R", "10k", RES, {"1": "+3V3", "2": net}, lcsc="C17902",
                       mpn="UNI-ROYAL 1206W4F1002T5E", desc="Pull-up Drehgeber", sx=x, sy=187.96))
    else:
        L.append(P("J5", "Connector_Generic:Conn_01x05", "Drehgeber KY-040",
                   "Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical",
                   {"1": "ENC_A", "2": "ENC_B", "3": "ENC_SW", "4": "+3V3", "5": "GND"},
                   desc="Stiftleiste 1x5 (CLK DT SW + GND), KY-040 per Steckkabel", assembly="Hand",
                   sx=355.6, sy=210.82))
    for ref, net, x in (("C4", "ENC_A", 271.78), ("C5", "ENC_B", 259.08)):
        L.append(P(ref, "Device:C", "10nF", CAP, {"1": net, "2": "GND"}, lcsc="C1846",
                   mpn="FH 1206B103K500NT", desc="Entprellung Drehgeber", sx=x, sy=226.06))
    return L


def nets(variant):
    """Netz -> [(ref, pin)]"""
    n = {}
    for p in parts(variant):
        for pin, net in p["pins"].items():
            if net:
                n.setdefault(net, []).append((p["ref"], pin))
    return n


if __name__ == "__main__":
    for v in "ABC":
        print(v, {k: len(x) for k, x in sorted(nets(v).items())})
