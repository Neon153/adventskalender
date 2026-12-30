# Datenmodell Variante C: RP2350A direkt auf der Platine (wie im Pico 2 W), Funkmodul RM2,
# Display, Drehgeber und Sensor steckbar. Referenzen und Werte des Kerns (U1, C3-C19, L1, R2, R4-R8,
# SW1, SW2, U2, U3, Y1) entsprechen dem offiziellen RP2350A-Minimal-Design von Raspberry Pi, damit
# pcbgen_c.py dessen Lage und Leiterbahnen übernehmen kann.
#
# GPIO-Belegung wie beim Pico 2 W: Funk an GPIO23 (WL_ON), 24 (Daten), 25 (CS), 29 (Takt);
# Sketch-Pins GPIO0 SDA, GPIO1 SCL, GPIO2 CLK, GPIO27 DT, GPIO26 SW. 4 MB Flash, 12-MHz-Quarz.
# Damit läuft adventskalender.ino unverändert mit der Board-Einstellung "Raspberry Pi Pico 2 W".

R0402 = "Resistor_SMD:R_0402_1005Metric"
C0402 = "Capacitor_SMD:C_0402_1005Metric"
C0402S = "Adventskalender:C_0402_1005Metric_small_pads"
C0603 = "Capacitor_SMD:C_0603_1608Metric"

# Bestellnummern (JLCPCB/LCSC, geprüft im Dezember 2026)
CAP100N = dict(value="100nF", lcsc="C1525", mpn="Samsung CL05B104KO5NNNC", desc="100 nF 16 V X7R 0402")
CAP4U7 = dict(value="4,7µF", lcsc="C23733", mpn="Samsung CL05A475MP5NRNC", desc="4,7 µF 10 V X5R 0402")
CAP10U = dict(value="10µF", lcsc="C19702", mpn="Samsung CL10A106KP8NNNC", desc="10 µF 10 V X5R 0603")
CAP15P = dict(value="15pF", lcsc="C1548", mpn="FH 0402CG150J500NT", desc="15 pF 50 V C0G 0402 (Quarz-Lastkondensator)")
CAP10N = dict(value="10nF", lcsc="C15195", mpn="Samsung CL05B103KB5NNNC", desc="10 nF 50 V X7R 0402 (Entprellung)")
RES = {
    "27": ("C25100", "UNI-ROYAL 0402WGF270JTCE"), "33": ("C25105", "UNI-ROYAL 0402WGF330JTCE"),
    "470": ("C25117", "UNI-ROYAL 0402WGF4700TCE"), "1k": ("C11702", "UNI-ROYAL 0402WGF1001TCE"),
    "4,7k": ("C25900", "UNI-ROYAL 0402WGF4701TCE"), "5,1k": ("C25905", "UNI-ROYAL 0402WGF5101TCE"),
    "10k": ("C25744", "UNI-ROYAL 0402WGF1002TCE"),
}

GPIO_PIN = {0: 2, 1: 3, 2: 4, 3: 5, 4: 7, 5: 8, 6: 9, 7: 10, 8: 12, 9: 13, 10: 14, 11: 15, 12: 16, 13: 17,
            14: 18, 15: 19, 16: 27, 17: 28, 18: 29, 19: 31, 20: 32, 21: 33, 22: 34, 23: 35, 24: 36, 25: 37,
            26: 40, 27: 41, 28: 42, 29: 43}
GPIO_NET = {0: "SDA", 1: "SCL", 2: "ENC_A", 23: "WL_ON", 24: "WL_D", 25: "WL_CS", 26: "ENC_SW", 27: "ENC_B",
            29: "WL_CLK"}


def _P(ref, sym, value, fp, pins, lcsc="", mpn="", desc="", bom=True, assembly="JLC", sx=0, sy=0, rot=0, **kw):
    d = dict(ref=ref, sym=sym, value=value, fp=fp, pins=pins, lcsc=lcsc, mpn=mpn, desc=desc,
             bom=bom, assembly=assembly, sx=sx, sy=sy, rot=rot)
    d.update(kw)
    return d


def _C(ref, spec, n1, n2, x, y, fp=C0402, rot=0, desc=None):
    return _P(ref, "Device:C", spec["value"], fp, {"1": n1, "2": n2}, lcsc=spec["lcsc"], mpn=spec["mpn"],
              desc=desc or spec["desc"], sx=x, sy=y, rot=rot)


def _R(ref, val, n1, n2, x, y, desc, rot=0):
    lcsc, mpn = RES[val]
    return _P(ref, "Device:R", val, R0402, {"1": n1, "2": n2}, lcsc=lcsc, mpn=mpn,
              desc=desc + " (0402)", sx=x, sy=y, rot=rot)


def parts():
    L = []
    # ---- USB-C und 3,3 V ---------------------------------------------------------
    L.append(_P("J1", "Connector:USB_C_Receptacle_USB2.0_16P", "USB-C (5 V + USB-Daten)",
                "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
                {"A4": "VBUS", "A9": "VBUS", "B4": "VBUS", "B9": "VBUS",
                 "A1": "GND", "A12": "GND", "B1": "GND", "B12": "GND", "S1": "GND",
                 "A5": "CC1", "B5": "CC2", "A6": "USB_DP", "B6": "USB_DP", "A7": "USB_DM", "B7": "USB_DM",
                 "A8": None, "B8": None},
                lcsc="C165948", mpn="HRO TYPE-C-31-M-12",
                desc="USB-C-Buchse: 5 V und USB 2.0 (Programmieren per USB, Laufwerk RP2350)", sx=45.72, sy=78.74))
    L.append(_R("R11", "5,1k", "CC1", "GND", 76.2, 106.68, "CC-Pulldown: USB-C liefert 5 V"))
    L.append(_R("R12", "5,1k", "CC2", "GND", 86.36, 106.68, "CC-Pulldown"))
    L.append(_C("C1", CAP10U, "VBUS", "GND", 99.06, 63.5, fp=C0603, desc="10 µF am Reglereingang (0603)"))
    L.append(_P("U2", "Regulator_Linear:AP2112K-3.3", "AP2112K-3.3", "Package_TO_SOT_SMD:SOT-23-5",
                {"1": "VBUS", "2": "GND", "3": "VBUS", "4": None, "5": "+3V3"},
                lcsc="C51118", mpn="Diodes AP2112K-3.3TRG1",
                desc="LDO 3,3 V 600 mA (RP2350 ~30 mA + RM2 bis 271 mA + OLED ~20 mA)", sx=119.38, sy=60.96))
    L.append(_C("C5", CAP10U, "+3V3", "GND", 139.7, 63.5, fp=C0603, desc="10 µF am Reglerausgang (0603)"))
    L.append(_C("C19", CAP10U, "+3V3", "GND", 149.86, 63.5, fp=C0603, desc="10 µF Puffer 3V3 am RP2350 (0603)"))

    # ---- RP2350A --------------------------------------------------------------------
    u1 = {}
    for p in (1, 11, 20, 30, 38, 45, 44, 49, 53, 54):
        u1[str(p)] = "+3V3"                      # IOVDD, ADC_AVDD, VREG_VIN, USB_OTP_VDD, QSPI_IOVDD
    for p in (6, 23, 39, 50):
        u1[str(p)] = "+1V1"                      # DVDD, VREG_FB
    u1.update({"46": "VREG_AVDD", "48": "VREG_LX", "47": "GND", "61": "GND", "21": "XIN", "22": "XOUT",
               "51": "USB_DM_U", "52": "USB_DP_U", "60": "QSPI_SS", "56": "QSPI_SCLK", "57": "QSPI_SD0",
               "59": "QSPI_SD1", "58": "QSPI_SD2", "55": "QSPI_SD3", "26": "RUN", "24": "SWCLK", "25": "SWDIO"})
    for g, pin in GPIO_PIN.items():
        u1[str(pin)] = GPIO_NET.get(g)
    L.append(_P("U1", "Adventskalender:RP2350A", "RP2350A",
                "Adventskalender:RP2350-QFN-60-1EP_7x7_P0.4mm_EP3.4x3.4mm_ThermalVias", u1,
                lcsc="C42411118", mpn="Raspberry Pi RP2350A",
                desc="Mikrocontroller RP2350A, QFN-60 7x7 mm (wie im Pico 2 W)", sx=213.36, sy=157.48,
                ref_at=(184.15, 104.14), val_at=(222.25, 104.14)))
    # Kernspannungsregler (intern, Schaltregler mit externer Spule)
    L.append(_R("R5", "33", "+3V3", "VREG_AVDD", 106.68, 101.6, "Filter VREG_AVDD"))
    L.append(_C("C9", CAP4U7, "VREG_AVDD", "GND", 106.68, 124.46, desc="4,7 µF an VREG_AVDD (0402)"))
    L.append(_C("C6", CAP4U7, "+3V3", "GND", 96.52, 124.46, fp=C0402S, desc="4,7 µF an VREG_VIN (0402, kleine Pads)"))
    L.append(_P("L1", "Device:L", "3,3µH", "Adventskalender:L_pol_2016", {"1": "+1V1", "2": "VREG_LX"},
                lcsc="C42411119", mpn="Abracon AOTA-B201610S3R3-101-T",
                desc="3,3 µH 2016, gepolt (Punkt = Pad 1 = +1V1), von Raspberry Pi für RP2350 freigegeben",
                sx=127.0, sy=101.6))
    L.append(_C("C7", CAP4U7, "+1V1", "GND", 116.84, 124.46, fp=C0402S, desc="4,7 µF an VREG_FB/DVDD (0402, kleine Pads)"))
    L.append(_C("C10", CAP4U7, "+1V1", "GND", 127.0, 124.46, desc="4,7 µF DVDD (0402)"))
    L.append(_C("C8", CAP100N, "+1V1", "GND", 137.16, 124.46))
    L.append(_C("C11", CAP100N, "+1V1", "GND", 147.32, 124.46))
    # Abblockung 3V3: IOVDD x6, ADC_AVDD, USB_OTP_VDD, QSPI_IOVDD, Flash
    for i, ref in enumerate(("C12", "C13", "C14", "C15", "C16", "C17", "C18")):
        L.append(_C(ref, CAP100N, "+3V3", "GND", 177.8 + i * 10.16, 63.5))
    # Quarz 12 MHz
    L.append(_P("Y1", "Device:Crystal_GND24", "12MHz", "Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm",
                {"1": "XIN", "2": "GND", "3": "XO_C", "4": "GND"}, lcsc="C20625731", mpn="Abracon ABM8-272-T3",
                desc="Quarz 12 MHz, CL 10 pF, 3225 (wie im Minimal-Design)", sx=124.46, sy=195.58, rot=90))
    L.append(_C("C3", CAP15P, "XIN", "GND", 109.22, 208.28))
    L.append(_C("C4", CAP15P, "XO_C", "GND", 139.7, 208.28))
    L.append(_R("R2", "1k", "XOUT", "XO_C", 149.86, 190.5, "Serienwiderstand XOUT (Treiberleistung Quarz)"))
    # USB
    L.append(_R("R7", "27", "USB_DP", "USB_DP_U", 264.16, 101.6, "USB D+ Serienwiderstand"))
    L.append(_R("R8", "27", "USB_DM", "USB_DM_U", 274.32, 101.6, "USB D- Serienwiderstand"))
    # Flash 4 MB
    L.append(_P("U3", "Memory_Flash:W25Q32JVSS", "W25Q32JVSNIQ", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm",
                {"1": "QSPI_SS", "2": "QSPI_SD1", "3": "QSPI_SD2", "4": "GND", "5": "QSPI_SD0",
                 "6": "QSPI_SCLK", "7": "QSPI_SD3", "8": "+3V3"},
                lcsc="C5355146", mpn="Winbond W25Q32JVSNIQ",
                desc="QSPI-Flash 4 MB, SOIC-8 150 mil (Sketch nutzt 4 MB: 2 MB Programm + 2 MB LittleFS)",
                sx=88.9, sy=160.02))
    L.append(_C("C2", CAP100N, "+3V3", "GND", 106.68, 147.32, desc="100 nF am Flash (0402)"))
    # BOOTSEL und RESET
    L.append(_R("R6", "1k", "QSPI_SS", "BOOT_SW", 63.5, 147.32, "BOOTSEL: QSPI_SS über 1 k nach GND"))
    L.append(_P("SW1", "Switch:SW_Push", "BOOTSEL", "Adventskalender:SW_SMD_3.9x3.0_TS-1088",
                {"1": "GND", "2": "BOOT_SW"}, lcsc="C720477", mpn="XUNPU TS-1088-AR02016",
                desc="Taster BOOTSEL: gedrückt halten beim Einstecken/RESET = USB-Laufwerk", sx=63.5, sy=172.72, rot=90))
    L.append(_R("R4", "1k", "RUN_SW", "GND", 149.86, 236.22, "Strombegrenzung RESET"))
    L.append(_P("SW2", "Switch:SW_Push", "RESET", "Adventskalender:SW_SMD_3.9x3.0_TS-1088",
                {"1": "RUN_SW", "2": "RUN"}, lcsc="C720477", mpn="XUNPU TS-1088-AR02016",
                desc="Taster RESET (RUN)", sx=137.16, sy=223.52))
    for i, (ref, net, lab) in enumerate((("TP1", "SWCLK", "SWCLK"), ("TP2", "SWDIO", "SWDIO"), ("TP3", "GND", "GND"))):
        L.append(_P(ref, "Connector:TestPoint", lab, "TestPoint:TestPoint_Pad_D1.0mm", {"1": net},
                    desc="Testpunkt SWD (Debugger, z. B. Raspberry Pi Debug Probe)", bom=False, assembly="-",
                    sx=162.56 + i * 10.16, sy=254.0))

    # ---- Funkmodul RM2 (Pinbelegung laut Datenblatt, Tabelle 2) ------------------------------
    L.append(_P("U4", "Adventskalender:RM2", "RM2", "Adventskalender:RM2_Castellated",
                {"3": "WL_CLK", "5": "WL_D", "6": "WL_DOUT", "9": "WL_CS", "10": "WL_IRQ", "12": "WL_ON",
                 "13": "WL_ON", "14": "+3V3", "16": "+3V3", "1": "GND", "4": "GND", "7": "GND", "11": "GND",
                 "15": "GND", "21": "GND", "2": None, "8": None, "17": None, "18": None, "19": None, "20": None},
                mpn="Raspberry Pi RMC20452T (SC1169)",
                desc="Funkmodul RM2 (WLAN/Bluetooth), von Hand löten; Antenne ragt über die Kante",
                assembly="Hand", sx=320.04, sy=213.36, ref_at=(307.34, 195.58), val_at=(307.34, 233.68)))
    L.append(_R("R15", "470", "WL_D", "WL_DOUT", 287.02, 223.52, "RM2 Data Out an GPIO24"))
    L.append(_R("R16", "10k", "WL_D", "WL_IRQ", 271.78, 223.52, "RM2 nIRQ an GPIO24"))
    L.append(_C("C22", CAP10U, "+3V3", "GND", 289.56, 182.88, fp=C0603, desc="10 µF an RM2 VIN (Sendespitzen 271 mA, 0603)"))
    L.append(_C("C23", CAP100N, "+3V3", "GND", 299.72, 182.88, desc="100 nF an RM2 VDDIO (0402)"))

    # ---- Display, Sensor, Drehgeber (steckbar) ------------------------------------------------
    L.append(_P("J3", "Connector_Generic:Conn_01x04", "OLED 1,3\" SH1106 I2C", "Adventskalender:OLED_1.3in_I2C_Module",
                {"1": "OLED_P1", "2": "OLED_P2", "3": "SCL", "4": "SDA"},
                desc="Buchsenleiste 1x4 vorne, OLED-Modul wird direkt aufgesteckt", assembly="Hand",
                sx=391.16, sy=88.9))
    L.append(_P("JP1", "Jumper:SolderJumper_3_Open", "OLED Pin 1", "Jumper:SolderJumper-3_P1.3mm_Open_RoundedPad1.0x1.5mm",
                {"1": "+3V3", "2": "OLED_P1", "3": "GND"}, desc="1-2 (oben): VCC, 2-3 (unten): GND", bom=False,
                assembly="-", sx=358.14, sy=88.9))
    L.append(_P("JP2", "Jumper:SolderJumper_3_Open", "OLED Pin 2", "Jumper:SolderJumper-3_P1.3mm_Open_RoundedPad1.0x1.5mm",
                {"1": "GND", "2": "OLED_P2", "3": "+3V3"}, desc="3-2 (oben): VCC, 1-2 (unten): GND", bom=False,
                assembly="-", sx=358.14, sy=111.76))
    L.append(_R("R13", "4,7k", "+3V3", "SDA", 325.12, 66.04, "I2C-Pull-up SDA"))
    L.append(_R("R14", "4,7k", "+3V3", "SCL", 335.28, 66.04, "I2C-Pull-up SCL"))
    L.append(_P("J4", "Connector_Generic:Conn_01x04", "Sensor BMP280/BME280",
                "Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",
                {"1": "+3V3", "2": "GND", "3": "SCL", "4": "SDA"},
                desc="Stiftleiste 1x4 hinten, Sensor per Steckkabel (Dupont)", assembly="Hand", sx=391.16, sy=147.32))
    L.append(_P("J5", "Connector_Generic:Conn_01x05", "Drehgeber KY-040",
                "Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical",
                {"1": "ENC_A", "2": "ENC_B", "3": "ENC_SW", "4": "+3V3", "5": "GND"},
                desc="Stiftleiste 1x5 hinten (CLK DT SW + GND), KY-040 per Steckkabel", assembly="Hand",
                sx=391.16, sy=198.12))
    L.append(_C("C20", CAP10N, "ENC_A", "GND", 355.6, 210.82))
    L.append(_C("C21", CAP10N, "ENC_B", "GND", 365.76, 210.82))
    return L
