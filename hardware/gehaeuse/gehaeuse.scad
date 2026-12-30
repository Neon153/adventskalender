// Adventskalender – 3D-Druck-Gehäuse, hochkant stehend, für alle vier Platinen.
//
// Diese Datei wird von den vier Variantendateien (gehaeuse_front_a.scad usw.) eingebunden. Dort
// stehen die Daten der Platine (aus daten.py) und die Auswahl des Teils:
//   teil = "gehaeuse" | "deckel" | "knopf" | "druck_gehaeuse" | "druck_deckel" | "druck_knopf"
//          | "montage" | "explosion"
// "druck_*" liefert das Teil in Druckrichtung, alles andere in Einbaulage.
//
// Koordinaten wie bei der Platine: x nach rechts, y nach unten (in OpenSCAD als -Y), z nach vorne.
// Vorderseite der Platine bei z = 0, Rückseite bei z = -1,6.

/* [Wände] */
T_WAND   = 2.0;     // Seitenwände, oben, Boden
T_FRONT  = 2.0;     // Frontplatte
T_DECKEL = 2.5;     // Rückdeckel
T_TRENN  = 1.6;     // Trennwand zur Sensorkammer
KAMMER   = 22;      // Innenhöhe der Sensorkammer
FUSS     = 40;      // Standfuß nach hinten
R_AUSSEN = 3;
R_INNEN  = 1;
SPIEL_DECKEL = 0.25;

/* [Befestigung] */
EINSATZ  = false;   // true: Löcher für Gewindeeinsätze M3 (Ø 4,0) statt selbstschneidender Schrauben
VORBOHR  = 2.6;     // Kernloch für M3 in PLA/PETG
DURCH    = 3.4;     // Durchgangsloch M3
KOPF_D   = 6.4;     // Senkung für Schraubenkopf
KOPF_T   = 2.2;
DOM_D    = 7;

/* [Display] */
FENSTER_RAND = 1.5; // Fenster pro Seite größer als die aktive Displayfläche
MUSTER   = "sterne"; // Lüftung der Sensorkammer vorne: "sterne" oder "schlitze"

/* [Knopf] */
KNOPF_D  = 24;
WELLENFORM = "D";   // "D": Welle mit Abflachung (EC11E15244G1, die meisten KY-040), "Riffel": geriffelte Welle
WELLE_SPIEL = 0.15;
SCHRIFT  = "Adventskalender";

$fn = 48;
PCB = 1.6;
EPS = 0.01;

// ---------------------------------------------------------------- abgeleitete Maße
IX0 = -RAND_L;  IX1 = BW + RAND_R;
IY0 = -RAND_O;
Y_TRENN = BH + RAND_U;                 // Oberkante Trennwand
IY1 = Y_TRENN + T_TRENN + KAMMER;      // Innenseite Boden
Z_IN_F  = SPALT_VORNE;
Z_OUT_F = Z_IN_F + T_FRONT;
Z_IN_B  = -PCB - SPALT_HINTEN;
Z_OUT_B = Z_IN_B - T_DECKEL;
OX0 = IX0 - T_WAND;  OX1 = IX1 + T_WAND;
OY0 = IY0 - T_WAND;  OY1 = IY1 + T_WAND;
TIEFE = Z_OUT_F - Z_OUT_B;
KAMMER_Y0 = Y_TRENN + T_TRENN;
DOME = [[IX0 + 5, IY1 - 6], [IX1 - 5, IY1 - 6]];   // Schrauben unten am Deckel, 8 mm über dem Tisch

echo(str("Gehäuse ", VARIANTE, ": außen ", OX1 - OX0, " x ", OY1 - OY0, " x ", TIEFE,
         " mm (B x H x T), mit Fuß ", TIEFE + FUSS, " mm tief"));

// ---------------------------------------------------------------- Hilfen
// Rechteck in Platinenkoordinaten (y nach unten) mit Eckenradius
module rr(x0, y0, x1, y1, r) {
    rr_ = max(min(r, (x1 - x0) / 2 - EPS, (y1 - y0) / 2 - EPS), EPS);
    translate([x0 + rr_, -y1 + rr_]) offset(r = rr_) square([x1 - x0 - 2 * rr_, y1 - y0 - 2 * rr_]);
}
module platte(x0, y0, x1, y1, r, z0, z1) {
    translate([0, 0, z0]) linear_extrude(z1 - z0) rr(x0, y0, x1, y1, r);
}
module bei(x, y, z = 0) { translate([x, -y, z]) children(); }

// Langloch in einer Seitenwand: Mitte (Platinenkoordinaten), Breite entlang der Wand, Höhe in z
module wandloch_x(xa, xb, y, z, b, h, r = 1.5) {      // durch linke/rechte Wand (entlang x)
    hull() for (dy = [-1, 1], dz = [-1, 1])
        translate([xa, -(y + dy * (b / 2 - r)), z + dz * (h / 2 - r)]) rotate([0, 90, 0]) cylinder(r = r, h = xb - xa);
}
module wandloch_y(ya, yb, x, z, b, h, r = 1.5) {      // durch obere Wand/Boden (entlang y)
    hull() for (dx = [-1, 1], dz = [-1, 1])
        translate([x + dx * (b / 2 - r), -ya, z + dz * (h / 2 - r)]) rotate([90, 0, 0]) cylinder(r = r, h = yb - ya);
}

// ---------------------------------------------------------------- Gehäuseschale
module aussen() {
    C = 1.0; Cb = 0.6;
    hull() {
        platte(OX0 + Cb, OY0 + Cb, OX1 - Cb, OY1 - Cb, R_AUSSEN - Cb, Z_OUT_B, Z_OUT_B + EPS);
        platte(OX0, OY0, OX1, OY1, R_AUSSEN, Z_OUT_B + Cb, Z_OUT_F - C);
        platte(OX0 + C, OY0 + C, OX1 - C, OY1 - C, R_AUSSEN - C, Z_OUT_F - EPS, Z_OUT_F);
    }
}

module innenraum() {
    platte(IX0, IY0, IX1, IY1, R_INNEN, Z_OUT_B - 1, Z_IN_F);
}

module fenster() {
    fx = FENSTER[0]; fy = FENSTER[1];
    w = FENSTER[2] / 2 + FENSTER_RAND; h = FENSTER[3] / 2 + FENSTER_RAND;
    hull() {
        platte(fx - w, fy - h, fx + w, fy + h, 1, Z_IN_F - 1, Z_IN_F);
        platte(fx - w - T_FRONT - 0.2, fy - h - T_FRONT - 0.2, fx + w + T_FRONT + 0.2, fy + h + T_FRONT + 0.2, 1 + T_FRONT,
               Z_OUT_F, Z_OUT_F + EPS);
    }
}

module knopfloch() {
    d = KNOPF_ART == "ec11" ? 9.0 : KNOPF_ART == "ky_hinten" ? 13.5 : 7.4;
    bei(KNOPF[0], KNOPF[1], Z_IN_F - 1) cylinder(d = d, h = T_FRONT + 2);
}

module usb_oeffnungen() {
    // USB-C: Platz für den Umspritzkörper des Steckers (12 x 6,5 mm)
    wandloch_x(OX0 - 1, IX0 + 1, USB_C[0], USB_C[1], 13.5, 7.5, 1.2);
    // Micro-USB des Pico
    if (MICRO_USB[0] == "links")
        wandloch_x(OX0 - 1, IX0 + 1, MICRO_USB[1], MICRO_USB[2], 11.8, 8.2, 1.2);
    else
        wandloch_y(OY0 - 1, IY0 + 1, MICRO_USB[1], MICRO_USB[2], 11.8, 8.2, 1.2);
}

module standoffs() {
    for (p = LOECHER) bei(p[0], p[1], 0) cylinder(d = STANDOFF_D, h = Z_IN_F + 0.5);
}
module standoff_loecher() {
    for (p = LOECHER) bei(p[0], p[1], -1)
        if (EINSATZ) cylinder(d = 4.0, h = 1 + 5.7); else cylinder(d = VORBOHR, h = 1 + Z_IN_F - 0.01);
}

module trennwand() {
    platte(IX0 - 0.5, Y_TRENN, IX1 + 0.5, Y_TRENN + T_TRENN, 0, Z_IN_B, Z_IN_F + 0.5);
}
module kabeldurchlass() {           // für das Sensorkabel, an der Rückseite der Trennwand; 4-polige Dupont-Buchse passt durch
    platte(SENSOR_X - 6, Y_TRENN - 1, SENSOR_X + 6, Y_TRENN + T_TRENN + 1, 1, Z_IN_B - 1, Z_IN_B + 5);
}

module dome() {
    for (p = DOME) bei(p[0], p[1], Z_IN_B) cylinder(d = DOM_D, h = Z_IN_F - Z_IN_B + 0.5);
}
module dom_loecher() {
    for (p = DOME) bei(p[0], p[1], Z_IN_B - 1)
        if (EINSATZ) cylinder(d = 4.0, h = 1 + 5.7); else cylinder(d = VORBOHR, h = 1 + 10);
}

module fuss() {
    // Platte in der Bodenebene nach hinten; liegt mit der Unterseite auf dem Tisch
    hull() {
        platte(OX0 + 1, OY1 - T_WAND, OX1 - 1, OY1, 0, Z_OUT_B - FUSS + 5, Z_OUT_B + 1);
        platte(OX0 + 6, OY1 - T_WAND, OX1 - 6, OY1, 0, Z_OUT_B - FUSS, Z_OUT_B - FUSS + 5);
    }
    // Versteifung: etwas dicker hinter der Schale
    platte(OX0 + 1, OY1 - T_WAND - 0.8, OX1 - 1, OY1 - T_WAND + EPS, 0, Z_OUT_B - FUSS + 5, Z_OUT_B);
}

module lueftung() {
    zl = Z_IN_F - Z_IN_B;
    // oben: Abluft über dem Pico
    nx = floor((IX1 - IX0 - 16) / 5);
    for (i = [0 : nx - 1]) {
        x = (IX0 + IX1) / 2 + (i - (nx - 1) / 2) * 5;
        if (MICRO_USB[0] != "oben" || abs(x - MICRO_USB[1]) > 9)
            wandloch_y(OY0 - 1, IY0 + 1, x, (Z_IN_F + Z_IN_B) / 2, 2.0, zl - 8, 1);
    }
    // Sensorkammer: Sterne (oder Schlitze) in der Front, Schlitze in Seiten und Boden
    if (MUSTER == "sterne") {
        nx = floor((IX1 - IX0 - 14) / 8);
        for (r = [0 : 1], i = [0 : nx - 1 - r]) {
            x = (IX0 + IX1) / 2 + (i - (nx - 1 - r) / 2) * 8;
            y = KAMMER_Y0 + KAMMER / 2 + (r - 0.5) * 7.5;
            bei(x, y, Z_IN_F - 1) linear_extrude(T_FRONT + 2) rotate(r * 36) stern(3.4, 1.45);
        }
    } else
        for (y = [KAMMER_Y0 + 4 : 3.6 : IY1 - 4])
            platte(IX0 + 9, y, IX1 - 9, y + 1.8, 0.9, Z_IN_F - 1, Z_OUT_F + 1);
    for (y = [KAMMER_Y0 + 3 : 3.6 : IY1 - 9.5]) {
        wandloch_x(OX0 - 1, IX0 + 0.5, y + 0.9, (Z_IN_F + Z_IN_B) / 2, 1.8, zl - 10, 0.9);
        wandloch_x(IX1 - 0.5, OX1 + 1, y + 0.9, (Z_IN_F + Z_IN_B) / 2, 1.8, zl - 10, 0.9);
    }
    for (x = [IX0 + 11 : 4 : IX1 - 11])
        wandloch_y(IY1 - 1, OY1 + 1, x, (Z_IN_F + Z_IN_B) / 2 + 2, 1.8, zl - 14, 0.9);
}

module schrift_vorne() {
    if (SCHRIFT != "")
        translate([0, 0, Z_OUT_F - 0.6]) linear_extrude(1)
            if (FORM == "front")
                translate([BW / 2, -(BH - 17)]) text(SCHRIFT, size = 3.9, font = "DejaVu Sans:style=Bold",
                                                     halign = "center", valign = "center");
            else {
                // rechts vor dem Pico, zweizeilig
                translate([(BW - 21 + IX1) / 2 + 2, -18]) text("Advents-", size = 4.2, font = "DejaVu Sans:style=Bold",
                                                               halign = "center", valign = "center");
                translate([(BW - 21 + IX1) / 2 + 2, -25]) text("kalender", size = 4.2, font = "DejaVu Sans:style=Bold",
                                                               halign = "center", valign = "center");
            }
}

module gehaeuse() {
    difference() {
        union() {
            difference() { aussen(); innenraum(); }
            standoffs();
            trennwand();
            dome();
            fuss();
        }
        fenster();
        knopfloch();
        usb_oeffnungen();
        lueftung();
        standoff_loecher();
        dom_loecher();
        kabeldurchlass();
        schrift_vorne();
    }
}

// ---------------------------------------------------------------- Rückdeckel
module deckel() {
    S = SPIEL_DECKEL;
    zl = Z_IN_F - Z_IN_B;
    difference() {
        union() {
            platte(IX0 + S, IY0 + S, IX1 - S, IY1 - S, max(R_INNEN - S, 0.2), Z_OUT_B, Z_IN_B);
            // Distanzrohre: die langen Schrauben gehen durch Deckel und Platine in die Säulen der Front
            for (p = LOECHER) bei(p[0], p[1], Z_IN_B - 0.5) cylinder(d = STANDOFF_D + 0.5, h = SPALT_HINTEN + 0.5);
        }
        for (p = concat(LOECHER, DOME)) bei(p[0], p[1], Z_OUT_B - 1) {
            cylinder(d = DURCH, h = TIEFE + 2);
            cylinder(d = KOPF_D, h = 1 + KOPF_T);
        }
        // Reset: mit einer aufgebogenen Büroklammer drücken
        bei(RESET[0], RESET[1], Z_OUT_B - 1) cylinder(d = 2.5, h = T_DECKEL + 2);
        mirror([1, 0, 0]) translate([-RESET[0], -(RESET[1] + 4.2), Z_OUT_B - 0.01])
            linear_extrude(0.4) text("RESET", size = 2.6, font = "DejaVu Sans:style=Bold", halign = "center", valign = "center");
        // Lüftung: unten Zuluft, oben Abluft
        w = IX1 - IX0;
        for (y = [IY0 + 7, IY0 + 10.5, IY0 + 14])
            platte(IX0 + 11, y, IX1 - 11, y + 1.8, 0.9, Z_OUT_B - 1, Z_IN_B + 1);
        for (y = [Y_TRENN - 7, Y_TRENN - 3.5])
            platte(IX0 + 11, y, IX1 - 11, y + 1.8, 0.9, Z_OUT_B - 1, Z_IN_B + 1);
        // Sensorkammer: Schlitze und zwei Langlöcher für einen Kabelbinder (Sensor innen am Deckel)
        for (y = [KAMMER_Y0 + 3, KAMMER_Y0 + 6.6])
            platte(IX0 + 11, y, IX1 - 11, y + 1.8, 0.9, Z_OUT_B - 1, Z_IN_B + 1);
        for (dx = [-9, 9]) platte((IX0 + IX1) / 2 + dx - 1.5, KAMMER_Y0 + 11, (IX0 + IX1) / 2 + dx + 1.5,
                                  KAMMER_Y0 + 15.5, 1.4, Z_OUT_B - 1, Z_IN_B + 1);
    }
}

// ---------------------------------------------------------------- Drehknopf
KNOPF_Z0 = Z_OUT_F + 1.0;                                   // Unterkante Kappe: 1 mm über der Front
SENKUNG  = KNOPF_ART == "ky_platte" ? 4.0 : 2.5;            // Platz für Buchse/Mutter unter der Kappe
KAPPE_H  = KNOPF_ART == "ky_hinten" ? 14 : max(14, ceil(WELLE_ENDE_MAX() - KNOPF_Z0 + 1.5));
function WELLE_ENDE_MAX() = KNOPF_ART == "ky_platte" ? SPALT_VORNE + 20.3 : 20.0;
STIEL_Z0 = 4.0;                                             // Front B: Stiel reicht bis knapp über die Mutter

module d_loch(z0, z1) {
    r = 3.0 + WELLE_SPIEL / 2;
    translate([0, 0, z0])
        if (WELLENFORM == "D") intersection() {
            cylinder(r = r, h = z1 - z0);
            translate([-r, -r, 0]) cube([2 * r, r + 1.5 + WELLE_SPIEL / 2, z1 - z0]);
        }
        else cylinder(d = 5.9, h = z1 - z0);
}

module stern(r1, r2) {
    polygon([for (i = [0 : 9]) let (a = 90 + i * 36, r = i % 2 == 0 ? r1 : r2) [r * cos(a), r * sin(a)]]);
}

module knopf() {
    bei(KNOPF[0], KNOPF[1], 0) difference() {
        union() {
            translate([0, 0, KNOPF_Z0]) {
                difference() {
                    hull() {
                        cylinder(d = KNOPF_D - 1.6, h = EPS);
                        translate([0, 0, 0.8]) cylinder(d = KNOPF_D, h = KAPPE_H - 2.0);
                        translate([0, 0, KAPPE_H - EPS]) cylinder(d = KNOPF_D - 2.4, h = EPS);
                    }
                    for (i = [0 : 29]) rotate(i * 12) translate([KNOPF_D / 2 + 0.35, 0, 1.2]) cylinder(d = 1.6, h = KAPPE_H);
                    translate([0, 0, KAPPE_H - 0.6]) linear_extrude(1) stern(6, 2.6);
                }
            }
            if (KNOPF_ART == "ky_hinten") translate([0, 0, STIEL_Z0]) cylinder(d = 12, h = KNOPF_Z0 - STIEL_Z0 + 0.5);
        }
        if (KNOPF_ART == "ky_hinten") {
            translate([0, 0, STIEL_Z0 - 1]) cylinder(d = 8.4, h = 1 + 3.0);      // Platz für Buchse/Mutter
            d_loch(STIEL_Z0 + 2.9, KNOPF_Z0 + KAPPE_H - 1.5);
        } else {
            translate([0, 0, KNOPF_Z0 - 1]) cylinder(d = 11.5, h = 1 + SENKUNG);
            d_loch(KNOPF_Z0 + SENKUNG - 0.1, KNOPF_Z0 + KAPPE_H - 1.5);
        }
    }
}

// ---------------------------------------------------------------- Platine und Module (nur zur Ansicht)
module platine() {
    color("darkgreen") difference() {
        platte(0, 0, BW, BH, 1, -PCB, 0);
        for (k = KERBEN)
            if (k[0] == "left")   platte(-1, k[1], k[3], k[2], 0, -PCB - 1, 1);
            else if (k[0] == "right") platte(BW - k[3], k[1], BW + 1, k[2], 0, -PCB - 1, 1);
            else if (k[0] == "top")   platte(k[1], -1, k[2], k[3], 0, -PCB - 1, 1);
            else                      platte(k[1], BH - k[3], k[2], BH + 1, 0, -PCB - 1, 1);
        for (p = LOECHER) bei(p[0], p[1], -PCB - 1) cylinder(d = 3.2, h = PCB + 2);
        if (len(KY_LOCH) > 0) bei(KY_LOCH[0], KY_LOCH[1], -PCB - 1) cylinder(d = 7.2, h = PCB + 2);
    }
    for (t = TEILE)
        color(t[6] == "OLED" ? "#203040" : search("Pico", t[6]) != [] ? "#2e7d32" : "#b0b0b0")
            platte(t[0], t[1], t[3], t[4], 0.2, t[2], t[5]);
    // Welle des Drehgebers
    color("silver") bei(KNOPF[0], KNOPF[1], 0)
        if (KNOPF_ART == "ec11") translate([0, 0, 7.5]) cylinder(d = 6, h = 12.5);
        else if (KNOPF_ART == "ky_hinten") translate([0, 0, 2.2]) cylinder(d = 6, h = WELLE_ENDE_MAX_HINTEN() - 2.2);
        else translate([0, 0, SPALT_VORNE]) cylinder(d = 6, h = 20.3);
    // Sensor in der Kammer, am Deckel festgebunden
    color("purple") platte((IX0 + IX1) / 2 - 7.5, KAMMER_Y0 + 6, (IX0 + IX1) / 2 + 7.5, KAMMER_Y0 + 19, 0.5, Z_IN_B, Z_IN_B + 1.6);
}
function WELLE_ENDE_MAX_HINTEN() = -PCB - 7 + 27.3;

// ---------------------------------------------------------------- Auswahl
module druck(t) {
    if (t == "gehaeuse") translate([0, 0, Z_OUT_F]) rotate([180, 0, 0]) gehaeuse();   // Front auf dem Druckbett
    else if (t == "deckel") translate([0, 0, -Z_OUT_B]) deckel();                     // Außenseite unten
    else if (t == "knopf") translate([0, 0, KNOPF_Z0 + KAPPE_H]) rotate([180, 0, 0])  // Kappe unten
        translate([-KNOPF[0], KNOPF[1], 0]) knopf();
}

module zeige(teil) {
    if (teil == "gehaeuse") gehaeuse();
    else if (teil == "deckel") deckel();
    else if (teil == "knopf") knopf();
    else if (teil == "druck_gehaeuse") druck("gehaeuse");
    else if (teil == "druck_deckel") druck("deckel");
    else if (teil == "druck_knopf") druck("knopf");
    else rotate([90, 0, 0]) ansicht(teil);           // aufrecht, Front zeigt nach -Y (Ansicht „vorne“)
}

module ansicht(teil) {
    if (teil == "montage") {
        color("#3a6fb0", 0.55) gehaeuse();
        color("#e8e8e8") deckel();
        color("#c62828") knopf();
        platine();
    } else if (teil == "explosion") {
        color("#3a6fb0") gehaeuse();
        translate([0, 0, -45]) color("#e8e8e8") deckel();
        translate([0, 0, 30]) color("#c62828") knopf();
        translate([0, 0, -20]) platine();
    } else if (teil == "schnitt") {
        difference() {
            union() { color("#3a6fb0") gehaeuse(); color("#e8e8e8") deckel(); color("#c62828") knopf(); platine(); }
            translate([KNOPF[0], -500, -500]) cube(1000);
        }
    }
}
