// Erzeugt von daten.py aus layouts.py – nicht von Hand ändern.
// Koordinaten: x rechts, y unten, z nach vorne; Platinenvorderseite bei z = 0.
VARIANTE = "front_a";
FORM = "front";
PICO = "smd";
BW = 51;
BH = 85;
LOECHER = [[3.5, 3.5], [47.5, 3.5], [3.5, 81.5], [47.5, 81.5]];
KERBEN = [["right", 59.5, 73.5, 9], ["left", 62, 71, 5]];
FENSTER = [25.5, 20.45, 29.42, 14.7];
MICRO_USB = ["links", 66.5, -3.9];
USB_C = [44, -3.25];
KNOPF = [25.5, 45];
KNOPF_ART = "ec11";
WELLE = [7.5, 20];
KY_LOCH = [];
SENSOR_X = 40.5;
RESET = [41, 47.5];
RAND_L = 0.8;
RAND_R = 0.8;
RAND_O = 1;
RAND_U = 2;
STANDOFF_D = 6;
SPALT_VORNE = 8;
SPALT_HINTEN = 16;
TEILE = [
  [20.4, 3.25, 0, 30.6, 5.75, 2.5, "OLED-Stiftleiste"],
  [7.75, 2.55, 2.5, 43.25, 36.15, 6, "OLED"],
  [0, 56, -5.6, 51, 77, -1.6, "Pico"],
  [-1.35, 62.5, -5.2, 4, 70.5, -2.6, "Micro-USB"],
  [-0.55, 39.53, -4.9, 6.75, 48.47, -1.6, "USB-C"],
  [19.3, 38.8, 0, 31.7, 51.2, 7.5, "EC11"],
  [35.55, 36.7, -16.6, 45.45, 42.3, -1.6, "J4 Sensor"],
  [38, 44.5, -3.2, 44, 50.5, -1.6, "Reset-Taster"],
  [7, 51.2, -4, 16, 54.8, -1.6, "D1"],
  [3.7, 26.16, -10.1, 6.3, 31.3, -1.6, "J2 (optional)"]
];
