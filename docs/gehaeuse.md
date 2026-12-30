# Gehäuse

Zu jeder der vier [Platinen](platine.md) gibt es ein passendes Gehäuse für den 3D-Drucker. Es steht
**hochkant**: Display oben hinter einem offenen Fenster, Drehknopf darunter, ganz unten eine eigene
Kammer für den Sensor. Jedes Gehäuse besteht aus drei Druckteilen: **Gehäuse** (Front, Wände,
Sensorkammer und Standfuß in einem Stück), **Rückdeckel** und **Drehknopf**.

![Die vier Gehäuse im gleichen Maßstab](images/gehaeuse-uebersicht.png)

| Gehäuse | für Platine | außen B × H × T | mit Fuß tief | lange Schrauben |
|---|---|---|---|---|
| `front_a` | Frontplatte A (Pico aufgelötet) | 56,6 × 115,6 × 30,1 mm | 70,1 mm | 4 × M3 × 25 |
| `front_b` | Frontplatte B (Plug & Play) | 56,6 × 115,6 × 43,1 mm | 83,1 mm | 4 × M3 × 30 |
| `kompakt_a` | Kompakt A (Pico aufgelötet) | 80,3 × 82,6 × 30,1 mm | 70,1 mm | 4 × M3 × 25 |
| `kompakt_b` | Kompakt B (Plug & Play) | 80,3 × 82,6 × 44,6 mm | 84,6 mm | 4 × M3 × 30 |

Die B-Gehäuse sind tiefer, weil Pico und Display dort auf Buchsenleisten sitzen und Dupont-Stecker
Platz brauchen. Dazu kommen bei allen zwei Schrauben M3 × 8.

> Die Gehäuse sind konstruiert und gegen die Maße der Platinen geprüft (siehe [Prüfungen](#prüfungen)),
> aber **noch nicht gedruckt**. Einige Maße der Module sind geschätzt, siehe
> [Was noch unsicher ist](#was-noch-unsicher-ist).

## Aufbau

![Frontplatte A: vorne, hinten, Explosion](images/gehaeuse-front-a.png)

- **Front:** Fenster genau über der aktiven Displayfläche (29,4 × 14,7 mm), pro Seite 1,5 mm größer
  und nach außen um 45° angeschrägt, damit man auch von schräg gut sieht. Darunter das Loch für den
  Drehgeber.
- **Platinenhalter:** Vier Säulen an der Innenseite der Front tragen die Platine an ihren
  Befestigungslöchern. Ihre Länge bestimmt, wie weit das Display hinter der Front liegt: bei A
  2 mm, bei Frontplatte B 0,6 mm, bei Kompakt B 3 mm (dort ist der gesteckte Pico höher als das
  Display).
- **Rückdeckel:** Er sitzt in der Rückseite und hat vier Distanzrohre. Die langen Schrauben gehen
  durch Deckel, Rohr und Platine in die Säulen der Front und klemmen so Deckel und Platine zugleich.
  Zwei kurze Schrauben halten den Deckel unten an der Sensorkammer. Ein Loch mit 2,5 mm sitzt genau
  über dem Reset-Taster: mit einer aufgebogenen Büroklammer drücken.
- **Sensorkammer:** Unten, durch eine Wand vom Rest getrennt, damit die Wärme von Pico und Display
  den Sensor nicht erreicht. Eigene Lüftung durch Sterne in der Front und Schlitze in Seiten, Boden
  und Deckel. Das Sensorkabel kommt durch eine Aussparung hinten in der Trennwand, groß genug für
  eine 4-polige Dupont-Buchse. Der Sensor wird mit einem Kabelbinder innen am Deckel befestigt
  (zwei Langlöcher).
- **Lüftung oben:** Schlitze in der Oberseite und im Deckel, dazu Zuluftschlitze im Deckel über der
  Trennwand. Die warme Luft vom Pico zieht nach oben ab.
- **Anschlüsse:** USB-C-Öffnung in der linken Seite (von vorne gesehen), groß genug für den
  umspritzten Stecker. Die Micro-USB-Buchse des Pico bleibt erreichbar: bei der Frontplatte ebenfalls
  links, bei Kompakt oben.
- **Standfuß:** Eine Platte in der Bodenebene reicht 40 mm nach hinten.
- **Schrift:** „Adventskalender“ ist 0,6 mm tief in die Front eingelassen, auf dem Knopf ein Stern.

### Drehknopf

Der Knopf ist mitgedruckt und hat ein D-Loch für eine 6-mm-Welle mit Abflachung. Je nach Platine
unterscheidet er sich:

| Gehäuse | Drehgeber | Knopf |
|---|---|---|
| `front_a`, `kompakt_a` | EC11 auf der Platine, Welle 20 mm | Kappe 1 mm über der Front, unten eine Senkung für die Buchse des Drehgebers |
| `front_b` | KY-040 hinter der Platine | Kappe mit 12-mm-Stiel, der durch die Front bis zur Welle reicht. Die Welle des KY-040 endet knapp hinter der Frontplatte und wäre sonst zu kurz |
| `kompakt_b` | KY-040 von innen an die Front geschraubt | Kappe mit Senkung für die M7-Mutter, 19 mm hoch für die lange Welle |

Für geriffelte Wellen (manche KY-040) `WELLENFORM = "Riffel"` setzen, dann hat der Knopf ein rundes
Loch mit 5,9 mm, das auf die Riffeln gepresst wird.

![Schnitte durch die Frontplatten-Gehäuse auf Höhe des Drehknopfs](images/gehaeuse-schnitt-front.png)

## Drucken

Die STL-Dateien in `hardware/gehaeuse/stl/<gehäuse>/` liegen schon richtig herum:

| Teil | liegt auf dem Druckbett mit | Stützmaterial |
|---|---|---|
| `*_gehaeuse.stl` | der Front | keins |
| `*_deckel.stl` | der Außenseite | keins |
| `*_knopf.stl` | der Oberseite der Kappe | keins |

PLA reicht, PETG wenn das Gehäuse in der Sonne oder an der Heizung steht. 0,2 mm Schichthöhe, drei
Wandlinien, 15–20 % Füllung. Die einzigen Überhänge sind kurze Brücken über den Lüftungsschlitzen,
den USB-Öffnungen (13,5 mm) und den Senkungen der Schraubenköpfe. Je Gehäuse etwa 55–75 g Filament,
geschätzt aus dem Volumen.

Grundfläche auf dem Druckbett: Frontplatte 57 × 116 mm, Kompakt 80 × 83 mm, Bauhöhe 70–85 mm. Das
passt auf jeden üblichen Drucker.

## Zusammenbau

Benötigt: die langen Schrauben aus der Tabelle oben und 2 × M3 × 8, am besten mit
Innensechskant (ISO 4762 oder Linsenkopf ISO 7380). Die Schrauben schneiden ihr Gewinde selbst in die
2,6-mm-Löcher; nicht zu fest anziehen. Wer Gewindeeinsätze M3 (Ø 4 mm) verwenden will, setzt in der
Variantendatei `EINSATZ = true`, empfohlen nur bei der Frontplatte (dickere Säulen).

1. **Platine vorbereiten.**
   - **Kompakt A und B:** J4 (bei B auch J5) **von der Rückseite** einlöten, sodass die Stecker nach
     hinten zeigen. Auf der Vorderseite wäre zwischen Platine und Front kein Platz für Stecker und
     Kabel. Die Löcher und damit die Belegung bleiben dieselben; der JST-Stecker ist verpolungssicher.
   - **Frontplatte B:** Das KY-040 von hinten durch die 7,2-mm-Bohrung stecken und vorne mit seiner
     Mutter festschrauben, Stiftleiste nach oben. 5-poliges Dupont-Kabel zu J5.
   - **Kompakt B:** Das KY-040 von innen durch das Loch in der Front stecken und außen mit der Mutter
     festschrauben, Stiftleiste nach oben zum Display. Das Dupont-Kabel links an der Platine vorbei
     (dafür ist dort 3,5 mm Platz) zu J5 auf der Rückseite führen.
2. **Sensor anschließen:** Kabel an J4, durch die Aussparung in der Trennwand in die Sensorkammer.
3. **Platine einlegen:** mit der Vorderseite auf die vier Säulen, das Display liegt dann im Fenster.
4. **Sensor festbinden:** innen am Deckel mit einem Kabelbinder (bis 2,5 mm breit) durch die zwei
   Langlöcher.
5. **Deckel schließen:** die vier langen Schrauben durch Deckel und Platine in die Säulen, die zwei
   kurzen unten in die Dome der Sensorkammer.
6. **Knopf aufstecken,** bis zwischen Kappe und Front etwa 1 mm Luft ist. Sonst kann man ihn nicht
   drücken.

Ab jetzt kommt neue Firmware per OTA. An die BOOTSEL-Taste des Pico kommt man bei der Frontplatte
nach Abnehmen des Deckels; bei Kompakt zeigt sie zur Front, dort muss die Platine heraus.

## Was noch unsicher ist

- **Höhe der Module:** Eingeplant sind ein Display, dessen Glas bei A 6,0 mm und bei B 14,4 mm vor der
  Platine liegt (Stiftleiste mit 2,5-mm-Abstandshalter, bei B auf 8,5-mm-Buchsenleiste), ein EC11
  bis 7,5 mm hoch und ein Pico mit höchstens 4 mm Bauhöhe. Weicht das eigene Display ab, die Länge
  der Säulen über `SPALT_VORNE` in `daten.py` anpassen.
- **KY-040:** Die Welle endet nach Datenblattmaßen etwa 27 mm über der Modulplatine. Ist sie kürzer,
  greift der Knopf bei Frontplatte B weniger tief.
- **Passung des Knopfs:** Das D-Loch hat 0,15 mm Spiel. Sitzt der Knopf zu locker oder zu fest,
  `WELLE_SPIEL` ändern und nur den Knopf neu drucken.
- **Standfestigkeit:** Der Fuß verhindert, dass der Kalender beim Drehen oder Anstoßen umfällt. Ein
  Druck auf den Knopf braucht aber mehr Kraft, als das leichte Gehäuse nach hinten abfangen kann.
  Beim Drücken mit der anderen Hand gegenhalten oder Gewicht unter den Fuß kleben.

## Anpassen

Die Gehäuse sind mit **OpenSCAD** (ab 2021.01) parametrisch beschrieben:

| Datei | Inhalt |
|---|---|
| `gehaeuse.scad` | Konstruktion aller Teile, Parameter oben in der Datei (Wandstärken, Fuß, Kammerhöhe, Fenster, Lüftungsmuster, Schrift, Knopf, Gewindeeinsätze) |
| `gehaeuse_front_a.scad` usw. | eine Datei je Gehäuse; `teil` wählt, was angezeigt wird |
| `daten/platine_*.scad` | Maße der Platine: Löcher, Fenster, Knopf, USB-Buchsen, Höhen der Module |
| `daten.py` | erzeugt die Platinendaten aus `../generator/layouts.py`, also aus denselben Positionen wie die KiCad-Platinen |
| `pruefen.py` | prüft Kollisionen und Druckbarkeit |
| `build.py` | erzeugt alle STL-Dateien, prüft sie und rendert Ansichten |

In OpenSCAD eine Variantendatei öffnen und `teil` auf `"montage"`, `"explosion"`, `"gehaeuse"`,
`"deckel"` oder `"knopf"` stellen; `"druck_gehaeuse"` usw. liefern die Teile in Druckrichtung. Wird
eine Platine geändert, erzeugt `python3 build.py <ordner>` Daten, STL, Prüfung und Bilder neu
(braucht OpenSCAD, `xvfb-run` für die Bilder und die Python-Pakete trimesh und manifold3d).

![Kompakt B: vorne, hinten, Explosion](images/gehaeuse-kompakt-b.png)

## Prüfungen

`pruefen.py` setzt die Teile in Einbaulage zusammen und prüft jedes Gehäuse gegen Hüllquader aller
Bauteile, die aus der Platine herausragen: Display mit Stiftleiste oder Buchse, Pico samt Micro-USB,
USB-C-Buchse, Drehgeber, KY-040 mit Platine und gestecktem Kabel, Sensor- und KY-040-Anschluss mit
Stecker und Kabelbogen, Reset-Taster, Diode, optionale Stiftleiste J2.

| Prüfung | Ergebnis bei allen vier Gehäusen |
|---|---|
| Teile dicht und aus einem Stück | ja |
| Gehäuse, Deckel oder Knopf schneiden ein Bauteil oder die Platine | nein |
| Gehäuse, Deckel und Knopf schneiden sich gegenseitig | nein |
| USB-C-Stecker (12,4 × 6,5 mm) und Micro-USB-Stecker (10,6 × 7,0 mm) bis zur Buchse | passen |
| D-Welle im Knopf | frei |
| Stützmaterial nötig | nein |

![Schnitte durch die kompakten Gehäuse](images/gehaeuse-schnitt-kompakt.png)
