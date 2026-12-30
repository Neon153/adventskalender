# Überraschungen einbauen

Was hinter einem Türchen steckt, zeichnet die Funktion **`drawSurprise()`** im Sketch. Für jedes
Türchen gibt es dort einen eigenen `case`. Für alle Türchen ohne eigenen `case` erscheint der
Platzhalter: ein Geschenk mit „Überraschung folgt bald …“.

Alle **24 Türchen** sind belegt. Jedes Motiv ist eine eigene Funktion
`surprise…()` direkt über `drawSurprise()`. Was sie zeigen, steht bewusst nicht in dieser Doku,
damit es eine Überraschung bleibt.

```cpp
static void drawSurprise(U8G2 &d, int door, uint32_t ms, const DoorPlay &play) {
  switch (door) {
    case 17:
      // Türchen 17 zeichnen (ersetzt den bisherigen Inhalt dieses case)
      break;
    default:
      drawSurprisePlaceholder(d, door, ms);
      break;
  }
}
```

| Parameter | Bedeutung |
|---|---|
| `d` | das Display (U8g2-Objekt), darauf wird gezeichnet |
| `door` | Nummer des Türchens, 1 bis 24 |
| `ms` | Millisekunden seit dem Start; damit lassen sich Animationen bauen |
| `play` | Zustand der Türchen zum Mitmachen, siehe [Türchen zum Mitmachen](#türchen-zum-mitmachen); für Bilder und Animationen nicht nötig |

## Zeichenfläche

- Das Display hat **128 × 64 Pixel**, Ursprung links oben, y wächst nach **unten**.
- Die obersten 6 Pixelzeilen gehören der Kästchenleiste mit allen 24 Türchen. Für die Überraschung
  bleibt **x 0–127, y 7–63**.
- Die Firmware löscht den Bildschirm vor jedem Aufruf und zeichnet die Seite etwa **20-mal pro
  Sekunde** neu. `drawSurprise()` zeichnet also immer das ganze Bild und merkt sich nichts. Was
  zwischen zwei Bildern erhalten bleiben muss, steht in `DoorPlay`.
- Es gibt nur weiß auf schwarz. `d.setDrawColor(0)` zeichnet schwarz, damit lassen sich Formen
  ausschneiden. Danach mit `d.setDrawColor(1)` zurückschalten.
- Bei Text ist **y die Grundlinie**, nicht die Oberkante. Ein 10-Pixel-Font bei y = 20 reicht also
  ungefähr von y = 10 bis 20.

## Werkzeuge

| Aufruf | Zeichnet |
|---|---|
| `d.setFont(u8g2_font_helvB10_tf);` | wählt die Schrift für alle folgenden Texte |
| `d.drawUTF8(x, y, "Text");` | Text, auch mit Umlauten |
| `drawCentered(d, y, "Text");` | Text waagrecht in der Mitte |
| `d.drawFrame(x, y, b, h);` / `d.drawBox(...)` | Rechteck als Rahmen / gefüllt |
| `d.drawRFrame(x, y, b, h, r);` / `d.drawRBox(...)` | dasselbe mit runden Ecken, Radius `r` |
| `d.drawCircle(x, y, r);` / `d.drawDisc(...)` | Kreis als Linie / gefüllt |
| `d.drawLine(x1, y1, x2, y2);` | Linie |
| `d.drawTriangle(x1, y1, x2, y2, x3, y3);` | gefülltes Dreieck |
| `drawAscii(d, x, y, BILD, zeilen, faktor);` | Pixelgrafik aus Textzeilen, siehe [Beispiel 2](#beispiel-2-pixelgrafik) |
| `d.drawXBM(x, y, b, h, BITS);` | Bild aus einer XBM-Datei, siehe [Bilder aus einem Malprogramm](#bilder-aus-einem-malprogramm) |
| `px(d, x, y);` | ein Pixel, außerhalb des Displays wird er ignoriert |
| `checker(d, x, y, b, h);` | stanzt ein Schachbrettmuster aus: Flächen wirken grau, z. B. Fell oder Flüssigkeit |
| `drawSteam(d, x, yUnten, hoehe, phase, ms);` | aufsteigender, animierter Dampf |

Bewährte Schriften, alle mit Umlauten:

| Font | Höhe | Einsatz |
|---|---|---|
| `u8g2_font_helvR08_tf` | 8 px | normaler Text |
| `u8g2_font_helvB08_tf` | 8 px | Text fett |
| `u8g2_font_helvB10_tf` | 10 px | Überschrift |
| `u8g2_font_helvB12_tf` | 12 px | große Überschrift |
| `u8g2_font_logisoso16_tn` … `u8g2_font_logisoso26_tn` | 16–26 px | große Ziffern (nur Ziffern, `.` und `:`) |

Alle Fonts zeigt die [Font-Liste von U8g2](https://github.com/olikraus/u8g2/wiki/fntlistall).
Für Umlaute braucht man einen Font mit der Endung **`_tf`** und `drawUTF8()` statt `drawStr()`.

## Beispiele

Alle drei Beispiele sind mit der Firmware kompiliert und am PC gerendert; die Bilder zeigen das
Ergebnis. Die Nummern der Türchen in den Beispielen (17 bis 19) sind nur Beispiele. Da alle 24
Türchen belegt sind, ersetzt ein neues Motiv den Aufruf im bestehenden `case`: Jede Nummer darf in
`drawSurprise()` nur einmal vorkommen, sonst meldet der Compiler `duplicate case value`.

### Beispiel 1: Text

![Gutschein als Text](images/beispiel-text.png)

```cpp
    case 17:                                       // Text: ein Gutschein
      d.drawRFrame(2, 9, 124, 54, 4);
      d.setFont(u8g2_font_helvB10_tf);
      drawCentered(d, 27, "Gutschein");
      d.setFont(u8g2_font_helvR08_tf);
      drawCentered(d, 42, "für einen Abend");
      drawCentered(d, 53, "im Kino");
      break;
```

Eine Zeile `helvR08` fasst etwa 25 Zeichen. Längere Texte auf mehrere Zeilen verteilen, Abstand
etwa 11 Pixel.

### Beispiel 2: Pixelgrafik

![Schneemann als Pixelgrafik](images/beispiel-pixelgrafik.png)

Ein Bild aus Textzeilen: `#` ist ein leuchtender Pixel, jedes andere Zeichen bleibt dunkel. Das Bild
gehört **über** `drawSurprise()` in den Sketch, weil C++ es vor seiner Verwendung kennen muss:

```cpp
static const char *const IMG_SCHNEEMANN[16] = {
  "....####....",
  "....####....",
  "...######...",
  "....####....",
  "...#....#...",
  "...#.#.##...",
  "...#....#...",
  "....####....",
  "##.#....#.##",
  "..#..##..#..",
  ".#........#.",
  "#....##....#",
  "#..........#",
  "#....##....#",
  ".#........#.",
  "..########..",
};
```

Gezeichnet wird es 3-fach vergrößert, also 36 × 48 Pixel:

```cpp
    case 18:                                       // Pixelgrafik, 3-fach vergrößert
      drawAscii(d, 46, 10, IMG_SCHNEEMANN, 16, 3);
      break;
```

Die `16` ist die Zahl der Zeilen im Bild, die `3` der Vergrößerungsfaktor. Damit das Bild in die
Zeichenfläche passt, gilt: Breite × Faktor ≤ 128 und Zeilen × Faktor ≤ 57. Im Sketch gibt es schon
`IMG_GIFT` (16 × 16), `IMG_STAR` (7 × 7) und `IMG_TREE` (15 × 16), die sich ebenso verwenden
lassen.

### Beispiel 3: Animation

![Stern fliegt über das Display](images/beispiel-animation.png)

`ms` zählt die Millisekunden seit dem Start. Daraus lässt sich eine Position berechnen, die sich
mit der Zeit ändert:

```cpp
    case 19: {                                     // Animation: Stern fliegt über den Himmel
      int x = (int)((ms / 15) % 160) - 16;         // alle 2,4 s einmal quer
      drawAscii(d, x, 12, IMG_STAR, 7, 2);
      d.setFont(u8g2_font_helvB10_tf);
      drawCentered(d, 58, "Wünsch dir was!");
      break;
    }
```

`ms / 15` bewegt den Stern um ein Pixel pro 15 ms, `% 160` lässt ihn nach 160 Pixeln von vorn
beginnen, `- 16` startet ihn links außerhalb des Displays. Was über den Rand hinausragt, schneidet
U8g2 ab. Weitere Bausteine für Animationen:

| Ausdruck | Ergebnis |
|---|---|
| `(ms / 500) % 2` | wechselt alle 0,5 s zwischen 0 und 1, zum Blinken |
| `(ms / 200) % 4` | zählt 0, 1, 2, 3 im 200-ms-Takt, für Bildfolgen |
| `sinf(ms / 1000.0f * 2 * K_PI)` | schwingt einmal pro Sekunde zwischen −1 und 1 |

Wird in einem `case` eine Variable angelegt, wie hier `int x`, braucht der `case` geschweifte
Klammern.

## Türchen zum Mitmachen

Ein Türchen kann auf den Drehknopf reagieren. Dafür braucht es drei Teile:

| Teil | Wo | Aufgabe |
|---|---|---|
| Zustand | `struct DoorPlay` oben bei den Typen | alles, was zwischen zwei Bildern erhalten bleibt; Kern 1 hält eine Instanz `g_play` |
| Bedienung | `uiInput()`, Fall `SCR_ADVENT` | fängt Drehen und kurzes Drücken ab, solange das Türchen offen zu sehen ist; sonst wechselt Drehen wie gewohnt das Türchen |
| Zeichnen | `drawSurprise()` | bekommt den Zustand als `play` und zeichnet ihn, ohne ihn zu ändern |

Langes Drücken bleibt immer beim Menü, damit man aus jedem Türchen herauskommt. Logik, die mit der
Zeit weiterläuft, gehört als eigene Funktion in den RENDER-Block: Sie bekommt die Zeit und die
Eingaben als Parameter und lässt sich so am PC testen. `loop1()` ruft sie in jedem Durchlauf auf,
solange das Türchen zu sehen ist, und setzt den Zustand zurück, sobald man es verlässt. Soll ein
Wert einen Neustart überleben, kommt er wie der Kalenderstand nach `/advent.txt` (siehe
[Firmware](firmware.md#kalenderstand)).

## Bilder aus einem Malprogramm

Größere Bilder zeichnet man bequemer in einem Malprogramm und bindet sie als XBM ein:

1. In GIMP ein Bild mit höchstens **128 × 57 Pixel** anlegen und in Schwarz auf Weiß malen.
   Schwarz wird auf dem Display leuchten.
2. *Bild → Modus → Indiziert…* mit *Schwarz-Weiß-Palette (1 Bit)*.
3. *Datei → Exportieren als…* mit der Endung `.xbm`, z. B. `rentier.xbm`.
4. Die Datei mit einem Texteditor öffnen. Sie enthält Breite, Höhe und ein Array:
   ```c
   #define rentier_width 48
   #define rentier_height 40
   static unsigned char rentier_bits[] = { 0x00, 0x1c, … };
   ```
5. Das Array in den Sketch über `drawSurprise()` kopieren und `const` ergänzen:
   `static const unsigned char rentier_bits[] = { … };`
6. Zeichnen: `d.drawXBM(40, 12, 48, 40, rentier_bits);`

Erscheint das Bild als Negativ, also mit leuchtendem Hintergrund, vor dem Export
*Farben → Invertieren* anwenden.

## Regeln

- **Kein `delay()`** und keine langen Schleifen in `drawSurprise()`. Die Funktion läuft auf
  demselben Kern wie Display und Drehknopf. Jede Pause friert die Anzeige ein und verschluckt
  Tastendrücke. Für Bewegung immer `ms` verwenden.
- **Nur zeichnen:** keine Ausgaben auf `Serial`, kein Zugriff auf Pins, WLAN oder Dateien. Die
  Funktion liegt im Block `RENDER BEGIN … RENDER END`, der ohne Hardware auskommen muss.
- **Keine Templates** im Sketch. Der Prototyp-Generator der Arduino-IDE 1.8 kommt damit nicht klar.
- Bilder als `static const` anlegen. Sie bleiben dann im Flash und belegen keinen Arbeitsspeicher.
  Platz ist reichlich: Die Firmware braucht etwa 552 KB von 2 MB.

## Testen

Damit man nicht bis Dezember warten muss:

1. *Einstellungen → Datum & Uhrzeit* auf den 24. Dezember stellen. Dann sind alle Türchen dran.
2. Im Adventskalender die Türchen öffnen und ansehen.
3. Danach *Einstellungen → Kalender zurücksetzen → Ja* und die *Zeitquelle* zurück auf „Internet“.

Den neuen Sketch am schnellsten per LAN-Upload aus der IDE aufspielen, siehe
[OTA-Updates](ota.md#lan-upload-aus-der-arduino-ide). Die geöffneten Türchen bleiben dabei erhalten.
