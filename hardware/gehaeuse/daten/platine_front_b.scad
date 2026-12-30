// Erzeugt von daten.py aus layouts.py – nicht von Hand ändern.
// Koordinaten: x rechts, y unten, z nach vorne; Platinenvorderseite bei z = 0.
VARIANTE = "front_b";
FORM = "front";
PICO = "sockel";
BW = 51;
BH = 85;
LOECHER = [[3.5, 3.5], [47.5, 3.5], [3.5, 81.5], [47.5, 81.5]];
KERBEN = [["right", 59.5, 73.5, 9]];
FENSTER = [25.5, 20.45, 29.42, 14.7];
MICRO_USB = ["links", 66.5, -14.9];
USB_C = [44, -3.25];
KNOPF = [25.5, 45];
KNOPF_ART = "ky_hinten";
WELLE = [2.2, 17.1];
KY_LOCH = [25.5, 45];
SENSOR_X = 40.5;
RESET = [41, 47.5];
RAND_L = 0.8;
RAND_R = 0.8;
RAND_O = 1;
RAND_U = 2;
STANDOFF_D = 6;
SPALT_VORNE = 15;
SPALT_HINTEN = 22;
TEILE = [
  [20.4, 3.25, 0, 30.6, 5.75, 11, "OLED-Buchse"],
  [7.75, 2.55, 11, 43.25, 36.15, 14.4, "OLED"],
  [0, 56.34, -12.6, 51, 58.88, -1.6, "Buchsenleiste Pico"],
  [0, 74.12, -12.6, 51, 76.66, -1.6, "Buchsenleiste Pico"],
  [0, 56, -17.1, 51, 77, -12.6, "Pico"],
  [-1.35, 62.5, -16.2, 4, 70.5, -13.6, "Micro-USB"],
  [-0.55, 39.53, -4.9, 6.75, 48.47, -1.6, "USB-C"],
  [20.3, 39.8, 0, 30.7, 50.2, 2.2, "Mutter M7"],
  [19.3, 38.8, -8.6, 31.7, 51.2, -1.6, "KY-040 Drehgeber"],
  [16, 28.1, -12.1, 35, 54.5, -8.6, "KY-040 Platine"],
  [19, 8.1, -14.6, 32, 28.1, -4.6, "KY-040 Stecker"],
  [36.2, 38.2, -21.6, 46.42, 40.8, -1.6, "J4 Sensor"],
  [38.7, 14.54, -21.6, 41.3, 27.3, -1.6, "J5 KY-040"],
  [38, 44.5, -3.2, 44, 50.5, -1.6, "Reset-Taster"],
  [7, 51.2, -4, 16, 54.8, -1.6, "D1"],
  [3.7, 26.16, -10.1, 6.3, 31.3, -1.6, "J2 (optional)"]
];
