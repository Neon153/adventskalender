# RP2350A Minimal-Design (Raspberry Pi Ltd)

Unveränderte Auszüge aus `Minimal-KiCAD.zip` (RP-006440-DD-2, RP2350A QFN-60, KiCad 7), dem
Referenzdesign zu „Hardware design with RP2350“ von Raspberry Pi Ltd.
Quelle: https://datasheets.raspberrypi.com/rp2350/Minimal-KiCAD.zip
(entpackte Kopie: https://github.com/arturo182/rp2350_minimal_kicad)

Verwendet von `libgen_c.py` (Symbol RP2350A, Footprints QFN-60, L_pol_2016, C_0402_small_pads)
und `pcbgen_c.py` (Lage von RP2350A, Abblockkondensatoren, Spannungsregler-Spule und Quarz samt
Leiterbahnen werden aus `RP2350_60QFN_minimal.kicad_pcb` übernommen, gespiegelt und gedreht).
Alle Rechte an diesen Dateien liegen bei Raspberry Pi Ltd.

**Die Dateien selbst liegen nicht in diesem Repository.** Nur wer die Platine C mit dem Generator neu
erzeugen will, braucht sie: `Minimal-KiCAD.zip` herunterladen und daraus
`RP2350_60QFN_minimal.kicad_pcb`, `MCU_RaspberryPi_RP2350.kicad_sym` und den Ordner
`RP2350_60QFN_minimal.pretty` hierher kopieren. Das fertige KiCad-Projekt unter
`hardware/kicad/Adventskalender_Mini_C` lässt sich ohne sie öffnen.
