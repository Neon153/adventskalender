// Erzeugt von daten.py aus layouts.py – nicht von Hand ändern.
// Koordinaten: x rechts, y unten, z nach vorne; Platinenvorderseite bei z = 0.
VARIANTE = "kompakt_a";
FORM = "kompakt";
PICO = "smd";
BW = 72;
BH = 51;
LOECHER = [[3.5, 3.5], [3.5, 47.5], [68.5, 3.5], [68.5, 47.5]];
KERBEN = [["bottom", 46.5, 60.5, 9], ["top", 49, 58, 5]];
FENSTER = [24.5, 19.75, 29.42, 14.7];
MICRO_USB = ["oben", 53.5, 2.3];
USB_C = [14, -3.25];
KNOPF = [24.5, 43.3];
KNOPF_ART = "ec11";
WELLE = [7.5, 20];
KY_LOCH = [];
SENSOR_X = 37.5;
RESET = [53.5, 30];
RAND_L = 3.5;
RAND_R = 0.8;
RAND_O = 1;
RAND_U = 3;
STANDOFF_D = 5.5;
SPALT_VORNE = 8;
SPALT_HINTEN = 16;
TEILE = [
  [19.4, 2.55, 0, 29.6, 5.05, 2.5, "OLED-Stiftleiste"],
  [6.75, 1.85, 2.5, 42.25, 35.45, 6, "OLED"],
  [43, 0, 0, 64, 51, 4, "Pico"],
  [49.5, -1.35, 1, 57.5, 4, 3.6, "Micro-USB"],
  [-0.55, 9.53, -4.9, 6.75, 18.47, -1.6, "USB-C"],
  [18.3, 37.1, 0, 30.7, 49.5, 7.5, "EC11"],
  [35.8, 37.55, -16.6, 40.83, 47.45, -1.6, "J4 Sensor (von hinten)"],
  [50.5, 27, -3.2, 56.5, 33, -1.6, "Reset-Taster"],
  [13, 20.7, -4, 22, 24.3, -1.6, "D1"],
  [3.7, 24.16, -10.1, 6.3, 29.3, -1.6, "J2 (optional)"]
];
