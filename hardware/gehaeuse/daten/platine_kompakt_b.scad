// Erzeugt von daten.py aus layouts.py – nicht von Hand ändern.
// Koordinaten: x rechts, y unten, z nach vorne; Platinenvorderseite bei z = 0.
VARIANTE = "kompakt_b";
FORM = "kompakt";
PICO = "sockel";
BW = 72;
BH = 51;
LOECHER = [[3.5, 3.5], [3.5, 47.5], [68.5, 3.5], [68.5, 47.5]];
KERBEN = [["bottom", 46.5, 60.5, 9]];
FENSTER = [24.5, 19.75, 29.42, 14.7];
MICRO_USB = ["oben", 53.5, 13.3];
USB_C = [14, -3.25];
KNOPF = [24.5, 43.3];
KNOPF_ART = "ky_platte";
KY_LOCH = [];
SENSOR_X = 37.5;
RESET = [53.5, 30];
RAND_L = 3.5;
RAND_R = 0.8;
RAND_O = 1;
RAND_U = 3;
STANDOFF_D = 5.5;
SPALT_VORNE = 17.5;
SPALT_HINTEN = 21;
WELLE = [19.5, 36.2];
TEILE = [
  [19.4, 2.55, 0, 29.6, 5.05, 11, "OLED-Buchse"],
  [6.75, 1.85, 11, 42.25, 35.45, 14.4, "OLED"],
  [43.34, 0, 0, 45.88, 51, 11, "Buchsenleiste Pico"],
  [61.12, 0, 0, 63.66, 51, 11, "Buchsenleiste Pico"],
  [43, 0, 11, 64, 51, 15.5, "Pico"],
  [49.5, -1.35, 12, 57.5, 4, 14.6, "Micro-USB"],
  [-0.55, 9.53, -4.9, 6.75, 18.47, -1.6, "USB-C"],
  [36.2, 38.2, -21.6, 38.8, 48.42, -1.6, "J4 Sensor (von hinten)"],
  [18.12, 42, -21.6, 30.88, 44.6, -1.6, "J5 KY-040 (von hinten)"],
  [50.5, 27, -3.2, 56.5, 33, -1.6, "Reset-Taster"],
  [13, 20.7, -4, 22, 24.3, -1.6, "D1"],
  [3.7, 24.16, -10.1, 6.3, 29.3, -1.6, "J2 (optional)"],
  [18.3, 37.1, 10.5, 30.7, 49.5, 17.5, "KY-040 Drehgeber"],
  [15, 26.4, 6.9, 34, 52.8, 10.5, "KY-040 Platine"],
  [18, 6.4, 5.5, 31, 26.4, 11, "KY-040 Stecker"]
];
