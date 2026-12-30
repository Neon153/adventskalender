# Platine

Für den Adventskalender gibt es eine eigene Leiterplatte, gezeichnet mit **KiCad 7**. Sie trägt
alles, was bisher per Kabel verbunden war: Pico 2 W, Display, Drehknopf, Sensoranschluss und eine
USB-C-Buchse für die Stromversorgung. Es gibt sie in zwei Formen und zwei Varianten, also vier
Projekte, dazu die kleine Variante C mit dem Mikrocontroller direkt auf der Platine:

| Projekt | Form | Pico 2 W | Display | Drehknopf | Sensor |
|---|---|---|---|---|---|
| `Adventskalender_Front_A` | Frontplatte 51 × 85 mm | aufgelötet | eingelötet | EC11 auf der Platine | JST-PH-Buchse |
| `Adventskalender_Front_B` | Frontplatte 51 × 85 mm | gesteckt | gesteckt | KY-040 von hinten angeschraubt | Stiftleiste |
| `Adventskalender_Kompakt_A` | kompakt 72 × 51 mm | aufgelötet | eingelötet | EC11 auf der Platine | JST-PH-Buchse |
| `Adventskalender_Kompakt_B` | kompakt 72 × 51 mm | gesteckt | gesteckt | KY-040 am Kabel | Stiftleiste |
| `Adventskalender_Mini_C` | 35,4 × 33,5 mm, so groß wie das Display | RP2350A und Funkmodul direkt auf der Platine | gesteckt | KY-040 am Kabel | Stiftleiste |

**Variante A** ist die feste Version: Der Pico wird über seine Halblöcher flach aufgelötet, Display
und Drehgeber direkt eingelötet. **Variante B** ist Plug & Play: Die Module, die schon im Aufbau
stecken, werden in Buchsenleisten gesteckt oder per Steckkabel angeschlossen. Gelötet werden nur
die Buchsen und Stiftleisten. **Variante C** baut den Pico 2 W selbst nach: RP2350A, Flash, Quarz
und das Funkmodul RM2 sitzen direkt auf einer 4-lagigen Platine, Display, Drehgeber und Sensor
werden gesteckt (siehe [Variante C](#variante-c-rp2350a-direkt-auf-der-platine)).

Die SMD-Bauteile sitzen bei allen Platinen auf der **Unterseite** und haben LCSC-Nummern. JLCPCB kann
sie bestücken. Bei A und B (Widerstände, Kondensatoren, Sicherung, Diode, USB-C-Buchse,
Reset-Taster) gehen sie mit 1206-Bauformen und verlängerten Pads auch von Hand. Variante C mit
0402-Teilen und dem RP2350A im QFN-Gehäuse ist für die Bestückung bei JLCPCB gedacht.

> Die Platinen sind entworfen, geroutet und mit dem DRC von KiCad geprüft, aber **noch nicht gefertigt
> und aufgebaut**. Maße, die vom eigenen Display-Modul abhängen, vor der Bestellung nachmessen
> (siehe [Vor dem Bestellen prüfen](#vor-dem-bestellen-prüfen)).

![Frontplatte, Variante A: vorne und hinten](images/platine-front-a.png)

## Schaltung

Die Belegung ist dieselbe wie im fliegenden Aufbau (siehe [Hardware](hardware.md#verdrahtung)), an der
Firmware ändert sich nichts. Neu dazu kommen nur Bauteile für Stromversorgung und Entstörung:

| Teil | Wert | Zweck |
|---|---|---|
| J1 | USB-C-Buchse (HRO TYPE-C-31-M-12) | nur Strom: VBUS, GND und die beiden CC-Leitungen |
| R1, R2 | 5,1 kΩ an CC1/CC2 | sagen dem USB-C-Netzteil „5 V bitte“; ohne sie liefern viele Netzteile nichts |
| F1 | Polyfuse 500 mA | schützt bei Kurzschluss, setzt sich selbst zurück |
| D1 | Schottky SS34 nach VSYS (Pin 39) | trennt die USB-C-Versorgung von der Micro-USB-Buchse des Pico. Beide dürfen gleichzeitig stecken, so wie es das Datenblatt des Pico für eine zweite Stromquelle empfiehlt |
| J2 | 2-polige Stiftleiste (optional) | 5-V-Eingang für ein USB-C-Breakout-Modul statt J1 |
| C2, C3 | 10 µF und 100 nF an 3V3 | Puffer für Display und Sensor |
| R3, R4 | 4,7 kΩ | I2C-Pull-ups für SDA und SCL. Die Module haben meist eigene; zusammen bleibt der Bus im zulässigen Bereich |
| R5–R7 | 10 kΩ (nur A) | Pull-ups für CLK, DT und den Taster des EC11. Das KY-040 hat sie schon auf dem Modul |
| C4, C5 | 10 nF | entprellen CLK und DT in Hardware (Zeitkonstante 0,1 ms) |
| SW2 | SMD-Taster | Reset: zieht RUN auf GND. Mit gedrückter BOOTSEL-Taste des Pico startet er als USB-Laufwerk |
| JP1, JP2 | Lötbrücken | Pinreihenfolge des Displays, siehe [unten](#lötbrücken-jp1-und-jp2-pinfolge-des-displays) |

Der Schaltplan liegt jedem Projekt als PDF bei (`*_Schaltplan.pdf`).

## Formen

### Frontplatte (51 × 85 mm)

Vorne sind nur Display und Drehknopf, alles andere sitzt hinten. Die Platine kann so direkt hinter
der Front eines Gehäuses sitzen; ein passendes Gehäuse zum Drucken steht in [Gehäuse](gehaeuse.md). Sie passt in das [Gehäusekonzept](hardware.md#gehäuse-konzept)
mit 110 mm Breite: Display oben, Drehknopf darunter.

- Der Pico liegt hinten quer am unteren Rand. Seine **Micro-USB-Buchse endet an der linken Kante**,
  die **Antenne an der rechten**. Unter der Antenne ist die Platine 14 × 9 mm ausgespart, darum
  herum ist kein Kupfer.
- USB-C (J1) sitzt hinten an der Kante über der Micro-USB-Buchse des Pico, Sensoranschluss (J4)
  und Reset-Taster liegen hinten auf der gegenüberliegenden Seite.
- Vier Löcher M3 im Abstand 44 × 78 mm.
- **Variante B:** Statt des EC11 hat die Platine eine Bohrung mit 7,2 mm. Das KY-040 wird von hinten
  durchgesteckt und vorne mit seiner M7-Mutter festgeschraubt, die Stiftleiste zeigt nach oben. Ein
  5-poliges Steckkabel führt zu J5.

![Frontplatte, Variante B](images/platine-front-b.png)

### Kompakt (72 × 51 mm)

Display, Drehknopf, Sensoranschluss und Pico liegen oben nebeneinander, die SMD-Teile und die
USB-C-Buchse unten. Die Platine ist so hoch wie der Pico lang ist: Micro-USB endet an der
Oberkante, die Antenne an der Unterkante, wieder mit Aussparung.

- Vier Löcher M3 im Abstand 65 × 44 mm. Abstandshalter ab 6 mm Länge, weil unten die
  USB-C-Buchse und die Beinchen der Steckteile herausstehen. Die optionale Stiftleiste J2 steht
  unten 8,5 mm hervor; nur bestücken, wenn man sie braucht.
- **Variante B:** Das KY-040 hängt am Kabel an J5 und kann irgendwo im Gehäuse sitzen.
- **Im Gehäuse** (siehe [Gehäuse](gehaeuse.md)) J4 und bei B auch J5 von der Rückseite einlöten.
  Vorne wäre zwischen Platine und Frontplatte kein Platz für Stecker und Kabel.

![Kompakte Platine, Variante A](images/platine-kompakt-a.png)

![Kompakte Platine, Variante B](images/platine-kompakt-b.png)

## Variante A: Pico aufgelötet

- **Pico:** Der Footprint hat Pads für die 40 Halblöcher. Unter der Micro-USB-Buchse ist eine
  Aussparung, weil deren Befestigungslaschen unten aus dem Pico herausstehen. Der Pico liegt mit
  den Bauteilen nach außen; BOOTSEL-Taste und Micro-USB bleiben erreichbar, Firmware lässt sich also
  auch nach dem Einlöten per USB aufspielen. Unter dem Pico sind keine Durchkontaktierungen, weil
  auf seiner Unterseite Testpunkte offen liegen. Seine Pads haben keine Lotpaste, damit die
  Schablone bei der Bestückung keine Lotbuckel hinterlässt, auf denen er dann kippelt.
- **Ausrichtung:** Pin 1 ist auf der Platine mit einem Punkt markiert, das USB-Ende zeigt zur
  Aussparung an der Kante.
- **Drehgeber:** Vorgesehen ist der ALPS **EC11E15244G1** (LCSC C370970): 30 Rasten, 15 Impulse,
  mit Taster. Er erzeugt **zwei** Signalwechsel pro Raste, deshalb im Sketch
  `ENC_STEPS_PER_DETENT = 2` setzen. Jeder andere EC11 passt in dieselben Löcher; einer mit 20 Rasten
  und 20 Impulsen (wie auf dem KY-040) braucht den Standardwert 4.
- **Sensor:** JST-PH-Buchse, 4-polig, 2 mm Raster. Belegung auf der Platine: 3V3, GND, SCL, SDA.
  Am Sensormodul dieselben Signale anschließen, die Reihenfolge dort ist je nach Modul anders.

## Variante B: Plug & Play

| Anschluss | Bauteil auf der Platine | Was gesteckt wird |
|---|---|---|
| U1 | 2 × Buchsenleiste 1 × 20, 2,54 mm | Pico 2 W mit eingelöteten Stiftleisten |
| J3 | Buchsenleiste 1 × 4 | OLED-Modul |
| J4 | Stiftleiste 1 × 4 | BMP280/BME280 per Dupont-Kabel |
| J5 | Stiftleiste 1 × 5: CLK, DT, SW, +, GND | KY-040 per Dupont-Kabel |

Die Firmware bleibt unverändert, auch `ENC_STEPS_PER_DETENT`.

## Variante C: RP2350A direkt auf der Platine

`Adventskalender_Mini_C` kommt ohne Pico-Modul aus. Der Mikrocontroller RP2350A sitzt mit allem,
was er braucht, direkt auf der Platine, genau wie auf dem Pico 2 W selbst. Display, Drehgeber und
Sensor bleiben steckbar.

![Variante C: vorne und hinten](images/platine-mini-c.png)

| | |
|---|---|
| Größe | **35,4 × 33,5 mm**, genau so groß wie das 1,3"-OLED-Modul |
| Lagen | **4**: außen Signale mit GND-Füllung, innen eine 3V3- und eine GND-Fläche |
| Display | steckt vorne auf der Buchsenleiste J3 und deckt die Platine ganz ab |
| Drehgeber KY-040 | Stiftleiste J5 hinten, Steckkabel |
| Sensor BMP280/BME280 | Stiftleiste J4 hinten, Steckkabel |
| WLAN/Bluetooth | Raspberry Pi **Radio Module 2** (RM2), von Hand gelötet |
| Strom und Programmieren | USB-C mit Datenleitungen |
| Bestückung | alle SMD-Teile hinten, JLCPCB bestückt sie. Von Hand: RM2, J3, J4, J5 |

Noch kleiner lohnt sich nicht: Das Display bestimmt die Größe des Geräts, die Platine sitzt als
Rucksack dahinter. Eine kleinere Platine müsste das Display an ein Kabel hängen, und das Ganze würde
größer.

### Die Firmware bleibt gleich

Elektrisch ist die Platine ein Pico 2 W: RP2350A, 4 MB QSPI-Flash, 12-MHz-Quarz und das Funkmodul an
denselben Pins wie auf dem Pico 2 W (GPIO23 WL_ON, GPIO24 Daten, GPIO25 CS, GPIO29 Takt). Display,
Sensor und Drehgeber hängen an denselben GPIOs wie im fliegenden Aufbau (GPIO0 SDA, GPIO1 SCL,
GPIO2 CLK, GPIO27 DT, GPIO26 SW). `adventskalender.ino` läuft unverändert mit dem Board
**„Raspberry Pi Pico 2 W“** und *Flash Size* **4MB (Sketch: 2MB, FS: 2MB)**. OTA-Updates, LittleFS
und WLAN funktionieren wie bisher.

### Schaltung

| Teil | Wert | Zweck |
|---|---|---|
| U1 | RP2350A (QFN-60, 7 × 7 mm) | Mikrocontroller wie im Pico 2 W |
| U3 | W25Q32JVSNIQ, 4 MB | Programm und LittleFS |
| Y1, C3, C4, R2 | 12 MHz ABM8-272-T3, 2 × 15 pF, 1 kΩ | Takt, Werte wie im Minimal-Design |
| L1 | 3,3 µH AOTA-B201610S3R3-101-T | Spule des internen Kernreglers (1,1 V), von Raspberry Pi für den RP2350 freigegeben, gepolt |
| C6, C7, C9, C10 | 4,7 µF | Kernregler: VREG_VIN, VREG_FB/DVDD, VREG_AVDD |
| R5 | 33 Ω | Filter für VREG_AVDD |
| C2, C8, C11–C18 | 100 nF | Abblockung DVDD, IOVDD, ADC, USB, QSPI und Flash |
| U2 | AP2112K-3.3 (600 mA) | 3,3 V aus den 5 V von USB für RP2350, RM2 und Module |
| C1, C5, C19, C22 | 10 µF | Ein- und Ausgang des Reglers, Puffer am RP2350 und am RM2 |
| J1, R11, R12 | USB-C, 2 × 5,1 kΩ | 5 V und USB 2.0. Mit den CC-Widerständen liefern USB-C-Netzteile 5 V |
| R7, R8 | 27 Ω | Serienwiderstände in D+ und D− |
| U4 | RM2 (RMC20452T) | WLAN 802.11n und Bluetooth 5.2, zertifiziertes Modul |
| R15, R16, C23 | 470 Ω, 10 kΩ, 100 nF | Daten- und Interrupt-Leitung des RM2 an GPIO24 (laut Datenblatt), Abblockung VDDIO |
| SW1, R6 | Taster, 1 kΩ | BOOTSEL (oben links) |
| SW2, R4 | Taster, 1 kΩ | RESET (rechts) |
| R13, R14 | 4,7 kΩ | I2C-Pull-ups |
| C20, C21 | 10 nF | entprellen CLK und DT |
| JP1, JP2 | Lötbrücken (vorne oben links) | Pinfolge des Displays, siehe unten |
| TP1–TP3 | Testpunkte | SWD (SWCLK, SWDIO, GND) für einen Debugger, optional |

### Wie die Platine entsteht

Der Spannungsregler im RP2350 ist ein Schaltregler mit externer Spule. Raspberry Pi empfiehlt, sein
Layout aus dem Referenzdesign zu übernehmen. Genau das macht der Generator: RP2350A, Spule, alle
Abblockkondensatoren, Quarz und USB-Widerstände stehen so wie im **RP2350A-Minimal-Design** von
Raspberry Pi (KiCad 7), mit Leiterbahnen, Vias und den kleinen Kupferflächen unter dem Chip. Das
Ganze ist auf die Rückseite gespiegelt und um 90° gedreht. Dazu kommen die ersten Millimeter der
Leitungen von den benutzten GPIOs, vom QSPI-Bus und von RUN/SWD.

Fünf Stellen verlegt der Generator selbst, weil die Pinfolgen dort nur mit einer bestimmten Führung
ohne Kreuzung aufgehen:

- **QSPI zum Flash:** SD0, SCLK und SD3 laufen von unten an den Flash, SD2 läuft in die Gasse unter
  dem Gehäuse, SS und SD1 laufen außen herum am oberen Rand. So macht es auch das Minimal-Design.
- **Funkmodul:** CS, Daten und WL_ON kommen rechts neben C14 herunter. Die Datenleitung kreuzt CS
  einmal auf der Vorderseite und läuft links am Modul zu Pin 5 und über R15 zu Pin 6.
- **I2C:** SDA liegt am RP2350 links von SCL, am Display-Stecker aber rechts davon. SDA läuft
  deshalb über die Pins des Steckers am oberen Rand.
- **Drehgeber:** DT und SW unterqueren die Funkleitungen auf der Vorderseite und enden direkt an J5.
- **Lötbrücken:** 3V3 kommt über eine Bahn am oberen Rand der Vorderseite von J4, ohne Vias.

Den Rest verlegt Freerouting. Jedes GND- und 3V3-Pad hat ein eigenes Via zu seiner Innenlage. Wo
vorne und hinten GND-Fläche ist, auch unter dem Funkmodul, verbinden GND-Vias im 2,5-mm-Raster beide
Seiten mit der inneren GND-Fläche.

### Funkmodul RM2

Das RM2 ist dasselbe Funkteil wie auf dem Pico 2 W (CYW43439), als fertiges, zertifiziertes Modul
mit eigener Antenne. Es sitzt unten auf der Rückseite. Die **Antenne ragt 4,85 mm über die
Unterkante hinaus**: Unter und neben der Antenne darf kein Metall sein, im Gehäuse also nichts
Metallisches vor die Unterkante legen.

Löten: Das Modul hat 21 Halblöcher im Raster 1,5 mm. Die Pads auf der Platine sind 0,6 mm länger
als das Modul, damit der Lötkolben drankommt. Erst zwei gegenüberliegende Ecken heften, die Lage
prüfen, dann den Rest löten. Erhältlich ist das Modul zum Beispiel bei Pimoroni (SC1169) und
SparkFun (WRL-29424).

### Lötbrücken JP1 und JP2

Die beiden Brücken sitzen vorne oben links, JP2 links, JP1 rechts. Die oberen Pads führen 3V3, die
unteren GND. Der Aufdruck vorne zeigt die Tabelle:

| Pinfolge am Modul | JP1 (rechts) | JP2 (links) |
|---|---|---|
| VCC GND SCL SDA | oben brücken | unten brücken |
| GND VCC SCL SDA | unten brücken | oben brücken |

### Bestellen und Aufbauen

Platine: **4 Lagen**, 1,6 mm. Variante C braucht feinere Strukturen als A und B: kleinste
Leiterbahn 0,15 mm, kleinster Abstand 0,125 mm, Vias 0,6/0,3 mm. Eine Stelle im Kern hat 0,1265 mm,
so steht sie im Minimal-Design. JLCPCB fertigt 4 Lagen ab 0,09 mm Leiterbahn und Abstand. Eine
4-lagige Platine kostet dort mehr als eine 2-lagige; den Preis zeigt die Bestellseite.

Bestückung **„Bottom side“**, BOM und CPL aus `hardware/fertigung/Adventskalender_Mini_C/`. Alle
43 bestückten Teile (21 verschiedene) haben LCSC-Nummern und waren im Dezember 2026 lieferbar. RP2350A (C42411118), Spule und Quarz
sind „Extended“-Teile; dafür berechnet JLCPCB je eine kleine Ladegebühr.

**In der Bestückungsvorschau von JLCPCB prüfen**, weil Bibliotheken Bauteile unterschiedlich drehen:

- U1 (RP2350A): Pin-1-Punkt an der Ecke mit Pin 1 des Footprints
- U2 (AP2112K, SOT-23-5) und U3 (Flash, SOIC-8): Pin 1 an der markierten Stelle
- L1: Punkt der Spule auf der Seite von Pad 1 (+1V1)
- Y1 (Quarz): Pin 1 an der Markierung
- J1: Die Öffnung der USB-C-Buchse zeigt zur Platinenkante

Danach von Hand: RM2, Buchsenleiste J3 vorne (Display), Stiftleisten J4 und J5 hinten, Lötbrücken
JP1 und JP2.

### In Betrieb nehmen

1. Vor dem ersten Einstecken mit dem Multimeter prüfen: J4 Pin 1 (3V3) gegen Pin 2 (GND) ohne
   Kurzschluss.
2. JP1 und JP2 passend zum Display brücken (Tabelle oben).
3. Per USB-C an den PC: Ein neuer RP2350 mit leerem Flash meldet sich sofort als Laufwerk
   **RP2350**. Dann die Firmware in der Arduino IDE hochladen oder als `.uf2` auf das Laufwerk ziehen.
4. Später wieder ins Laufwerk: **BOOT** gedrückt halten, **RESET** kurz drücken.

### Grenzen

- Nicht gefertigt und nicht aufgebaut. Der Kern ist das Referenzdesign, der Rest ist geroutet und
  mit dem DRC geprüft. Ein Funktionstest fehlt.
- Die Lageempfehlung für die Antenne zeigt das RM2-Datenblatt nur als Bild (Abbildung 6), das hier
  nicht auszuwerten war. Umgesetzt ist, was der Text verlangt: kein Kupfer unter der Antenne,
  Antenne über die Kante, gute GND-Fläche am Modul. Vor der Bestellung die Abbildung im Datenblatt
  mit der Platine vergleichen.
- Zwei Stellen in den übernommenen Kupferflächen unter dem Chip sind schmaler als 0,15 mm, so wie
  im Minimal-Design. Für JLCPCB mit 4 Lagen (ab 0,09 mm) ist das kein Problem.
- Die kleinen Beschriftungen (Testpunkte, Stecker J4, Lötbrücken) sind 0,6 mm hoch. JLCPCB nennt
  1,0 mm als Mindesthöhe für sicher lesbare Schrift; diese Beschriftungen können verschwommen
  werden. Die Belegung steht auch hier und im Schaltplan.
- Keine Befestigungslöcher: Jeder Millimeter ist belegt. Im Gehäuse hält man die Platine am Rand
  oder schraubt das Display an seinen eigenen Löchern fest.
- Die vorhandenen Gehäuse passen nicht. Für Variante C gibt es noch keins.

## Lötbrücken JP1 und JP2: Pinfolge des Displays

Dieser Abschnitt gilt für A und B; Variante C hat die Brücken vorne, siehe
[dort](#lötbrücken-jp1-und-jp2).

1,3"-OLED-Module gibt es mit zwei Pinfolgen: **VCC GND SCL SDA** und **GND VCC SCL SDA**. Mit JP1 und
JP2 (Unterseite, unter dem Displayanschluss) stellt man die eigene ein. **Beide Brücken immer gleich
setzen:**

| Pinfolge am Modul | JP1 | JP2 |
|---|---|---|
| VCC GND SCL SDA | 1–2 | 1–2 |
| GND VCC SCL SDA | 2–3 | 2–3 |

Die Pads 1 und 3 sind beschriftet. Ab Werk sind beide Brücken **offen**, das Display bekommt also
erst nach dem Zulöten Strom. Falsch gebrückt liegt die Versorgung verpolt am Display: vor dem
ersten Einschalten die Beschriftung am Modul mit der Tabelle vergleichen.

## Bestellen bei JLCPCB

Für jede Platine liegen im Ordner `hardware/fertigung/<Projekt>/`:

| Datei | Inhalt |
|---|---|
| `*_Gerber.zip` | Gerber und Bohrdaten, direkt hochladen |
| `*_JLCPCB_BOM.csv` | Stückliste für die Bestückung, mit LCSC-Nummern |
| `*_JLCPCB_CPL.csv` | Bestückungspositionen |
| `*_Stueckliste.csv` | alle Teile, auch die zum Selbstlöten |
| `*_Schaltplan.pdf` | Schaltplan |
| `*_vorne.png`, `*_hinten.png` | Ansicht der Platine, Module orange eingezeichnet |

Platine A und B: 2 Lagen, 1,6 mm, Standardwerte genügen (kleinste Leiterbahn 0,25 mm, kleinster
Abstand 0,2 mm, Vias 0,6/0,3 mm). Variante C braucht 4 Lagen und feinere Strukturen, siehe
[dort](#bestellen-und-aufbauen).

Bestückung: **„Bottom side“** wählen, weil alle SMD-Teile auf der Unterseite liegen, dann BOM und
CPL hochladen. In der Vorschau zwei Dinge prüfen, weil sich Bauteilbibliotheken in der Drehung
unterscheiden können: Die **Öffnung der USB-C-Buchse** zeigt zur Platinenkante, und der **Ring der
Diode D1** liegt auf der Seite, die zum Pico (VSYS) führt. Alles andere ist symmetrisch oder
unkritisch.

Danach von Hand: Pico (A) oder Buchsenleisten (B), Display bzw. Buchse, Drehgeber bzw. Stiftleiste,
Sensoranschluss, Lötbrücken JP1/JP2.

## Vor dem Bestellen prüfen

- **Display-Modul nachmessen.** Eingezeichnet ist ein typisches 1,3"-Modul mit 35,4 × 33,5 mm und
  der Stiftleiste mittig an der Oberkante. Liegt sie beim eigenen Modul anders, passt das Display
  nicht über die Platine.
- **Variante B Frontplatte:** Ob das eigene KY-040 hinter die Platine passt, ohne an den Pico zu
  stoßen. Eingeplant ist eine Modulplatine von 19 × 26,4 mm mit dem Drehgeber am oberen Ende.

## Vor dem ersten Einschalten

Für A und B (Variante C: siehe [In Betrieb nehmen](#in-betrieb-nehmen)):

1. JP1 und JP2 passend zum Display brücken.
2. Mit dem Multimeter auf Kurzschluss prüfen: J2 Pin 1 (5 V) gegen Pin 2 (GND) und J4 Pin 1 (3V3)
   gegen Pin 2 (GND).
3. Erst über Micro-USB am PC einschalten, im seriellen Monitor auf `[I2C] Geraet auf 0x3C` und den
   Sensor achten. Danach über USB-C mit einem Netzteil.

## KiCad-Projekte und Generator

```
hardware/
├── kicad/<Projekt>/         Projekt, Schaltplan, Platine, eigene Bibliothek in lib/
├── fertigung/<Projekt>/     Gerber, BOM, CPL, Stückliste, Schaltplan-PDF, Ansichten
└── generator/               Python-Skripte, die alles oben erzeugen
```

Jedes Projekt bringt seine eigene Bibliothek mit (`lib/Adventskalender.kicad_sym` und
`lib/Adventskalender.pretty`: Pico 2 W als Symbol, Footprints zum Auflöten und Stecken,
Displaymodul, Reset-Taster, Bohrung für das KY-040; für Variante C außerdem RP2350A, RM2 und die
Footprints aus dem Minimal-Design). Alles andere stammt aus den
Standardbibliotheken von KiCad. Schaltplan und Platine passen zueinander: „Platine aus Schaltplan
aktualisieren“ ändert nichts.

Die Platinen sind nicht von Hand gezeichnet, sondern erzeugt. Wer an der Platzierung etwas ändern
will, kann das direkt in KiCad tun oder im Generator und alles neu bauen lassen:

| Skript | Aufgabe |
|---|---|
| `parts.py` | Bauteile, Werte, LCSC-Nummern, Netze |
| `libgen.py` | eigene Symbole und Footprints |
| `schgen.py` | Schaltplan |
| `layouts.py` | Platinenform, Aussparungen, Position jedes Bauteils |
| `pcbgen.py` | Platine A/B: Bauteile setzen, mit Freerouting routen, GND-Flächen, DRC |
| `parts_c.py`, `libgen_c.py` | Variante C: Bauteile und Netze, RP2350A, RM2, Footprints aus dem Minimal-Design |
| `pcbgen_c.py` | Platine C: 4 Lagen, Vias zu den Innenlagen, Freerouting, Aufräumen, DRC |
| `transplant.py` | übernimmt den Kern aus `ref/rp2350a_minimal/` (gespiegelt und gedreht) |
| `preroute_c.py` | die fünf von Hand geplanten Leitungsführungen von Variante C |
| `copperconn.py`, `preview.py` | Kupferzusammenhang je Netz, schnelle Kupferansicht zum Prüfen |
| `exports.py`, `render.py` | Fertigungsdaten und Ansichten |
| `build.py` | alles für alle fünf Projekte |

Geroutet wird in zwei Durchgängen: erst alle Signale und die Versorgung, danach GND bei
festgehaltenen Leiterbahnen. Dazu kommen GND-Flächen auf beiden Lagen, Durchkontaktierungen im
5-mm-Raster und je eine Durchkontaktierung für jedes Flächenstück, das sonst keinen Anschluss hätte.
Freerouting arbeitet nicht immer gleich; `pcbgen.py` versucht es deshalb bis zu fünfmal und behält
das beste Ergebnis. `pcbgen_c.py` macht es genauso (Durchgänge in der Umgebungsvariable `PASSES`,
Standard `100,150,120,180`) und hört beim ersten Ergebnis ohne offene Verbindung auf.

Gebraucht werden KiCad 7 (Python-Modul `pcbnew` und `kicad-cli`), Java mit Freerouting 1.9
(`freerouting.jar` neben den Skripten oder Pfad in `FREEROUTING_JAR`), `xvfb-run` sowie die
Python-Pakete shapely, cairocffi, cairosvg, numpy und Pillow:

```
python3 build.py ../kicad
python3 exports.py ../kicad/Adventskalender_Front_A Adventskalender_Front_A ../fertigung/Adventskalender_Front_A
```

Nur Variante C (dauert mit Freerouting einige Minuten):

```
python3 build.py ../kicad mini
python3 exports.py ../kicad/Adventskalender_Mini_C Adventskalender_Mini_C ../fertigung/Adventskalender_Mini_C
```

### Prüfungen

| Prüfung | Ergebnis |
|---|---|
| Netzliste aus dem Schaltplan gegen `parts.py` | alle 15 Netze gleich (Variante C: alle 39), unbenutzte Pins frei |
| Platine gegen Netzliste (Bauteile, Werte, Footprints, Pfade, Netz jedes Pads) | keine Abweichung |
| DRC von KiCad 7 | 0 Fehler, 0 offene Verbindungen (Bericht `*-drc.rpt` im Projektordner) |
| Kupfer schmaler als 0,15 mm, eigene Prüfung der Geometrie | A und B: keine Stelle. C: zwei Stellen in den Kernflächen aus dem Minimal-Design |
| Variante C: Kern gegen das Minimal-Design | jedes Pad an derselben Stelle (Abweichung 0,000 mm) |
| Variante C: Kupferzusammenhang jedes Netzes über alle vier Lagen | alle 39 Netze zusammenhängend |

Die Prüfung „Copper connection too narrow“ ist in den Projekten abgeschaltet. KiCad 7.0 meldet
dort an den GND-Flächen pauschal 0,106 mm, ohne eine Stelle zu nennen. `pcbgen.py` prüft deshalb
selbst: Es vereinigt Flächen, Pads und Bahnen jedes Netzes und sucht Engstellen unter 0,15 mm.
JLCPCB fertigt ab 0,127 mm.
