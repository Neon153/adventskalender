# Firmware

Die Firmware besteht aus dem Sketch `adventskalender.ino` im Hauptordner und den Dateien `planet.h`
und `planet_*` daneben, die den [kleinen Planeten](#kleiner-planet) enthalten. Sie nutzt den arduino-pico-Core von Earle F. Philhower und als einzige zusätzliche
Bibliothek **U8g2** für das Display. Den Sensor liest ein eigener kleiner Treiber im Sketch aus.

## Kompilieren und Hochladen

**Arduino-IDE** (1.8 und 2.x): `adventskalender.ino` öffnen und im Menü *Werkzeuge* einstellen:

| Einstellung | Wert |
|---|---|
| Board | Raspberry Pi Pico 2W |
| Flash Size | **4MB (Sketch: 2MB, FS: 2MB)**, Pflicht für OTA und für den Speicher der Türchen. Mit jeder anderen Aufteilung bricht das Kompilieren ab (`#error`), weil ein Update sonst das LittleFS samt WLAN-Daten verlöre |
| WiFi Region | Germany (sonst findet der Pico Netze auf Kanal 12/13 eventuell nicht) |
| Debug Port | Disabled; *Serial* nur zur Fehlersuche bei Updates, siehe [Fehlersuche](fehlersuche.md#ota-updates) |

Im Sketch-Ordner darf **nur eine** `.ino`-Datei liegen, und sie muss so heißen wie der Ordner. Die
IDE öffnet jede `.ino` im Ordner als eigenen Tab und fügt alle beim Kompilieren zusammen. Die
sechs `planet`-Dateien müssen im selben Ordner liegen, sonst bricht das Kompilieren mit
`planet.h: No such file or directory` ab.

**arduino-cli:**
```bash
arduino-cli core install rp2040:rp2040
arduino-cli lib install U8g2
arduino-cli compile --fqbn "rp2040:rp2040:rpipico2w:flash=4194304_2097152,wificountry=germany" adventskalender   # Pfad zum Sketch-Ordner
```

**Erster Upload** per USB: BOOTSEL gedrückt halten, Pico einstecken, als Port *UF2 Board* wählen.
Danach meldet sich der Pico als serieller Port (`/dev/ttyACM0` bzw. `COMx`). Alle weiteren
Uploads gehen auch ohne Kabel, siehe [OTA-Updates](ota.md).

## Aufteilung auf die Kerne

Der RP2350 hat zwei Kerne. Der arduino-pico-Core startet den zweiten Kern automatisch, sobald der
Sketch `setup1()` und `loop1()` enthält.

```mermaid
flowchart TB
    subgraph K0["Kern 0: setup() / loop()"]
        SER["Serielle Befehle"]
        NET["WLAN-Verbindung<br/>und Reconnect"]
        SNTP["SNTP (lwIP)<br/>Uhr stellen"]
        LAN["LAN-Upload<br/>ArduinoOTA"]
        WEB["Internet-Update<br/>GitHub-Releases"]
        FS["LittleFS<br/>config.txt, advent.txt,<br/>world.bin"]
    end
    subgraph K1["Kern 1: setup1() / loop1()"]
        UI["Bedienung<br/>Menü, Kalender, Einstellungen"]
        DISP["Display<br/>U8g2, SH1106"]
        SENS["BMP280/BME280<br/>Verlauf 24 h"]
        WELT["Kleiner Planet<br/>rechnen und zeichnen"]
        ENC["Drehknopf<br/>Interrupt, Taster"]
    end
    K0 -- "UiState (Mutex)" --> UI
    UI -- "UiRequest (Mutex)" --> K0
    SNTP -- "Systemzeit" --> UI
    ENC --> UI
    UI --> DISP
    DISP --- I2C["I2C-Bus<br/>GP0/GP1"]
    SENS --- I2C
```

Gründe für diese Aufteilung:

- **Kern 0 darf blockieren.** Ein Verbindungsversuch dauert bis zu 25 s (Anmelden plus Warten auf die IP),
  die WLAN-Suche rund 10 s,
  ein Internet-Update dauert einige Sekunden. Auf einem einzigen Kern würden Uhr, Schneefall und
  Drehknopf so lange stehen bleiben.
- **Der I2C-Bus gehört allein Kern 1.** Display und Sensor teilen sich den Bus; greifen nie zwei
  Kerne gleichzeitig darauf zu, braucht es keine Sperre für den Bus.
- **Netzwerk, Uhr stellen und Dateisystem gehören allein Kern 0.** LittleFS ist nicht dafür
  gebaut, von zwei Kernen gleichzeitig benutzt zu werden.

### Gemeinsamer Zustand

Zwei Strukturen verbinden die Kerne, beide unter einem Mutex (`UiLock`, ein RAII-Objekt um einen
pico-sdk-Mutex):

| Struktur | Richtung | Inhalt |
|---|---|---|
| `UiState` | Kern 0 → Kern 1 | WLAN-Zustand, Signalstärke, IP, SSID, NTP-Status, Zeitquelle, Update-Fortschritt, Ergebnis der Update-Suche, Stand von WLAN-Suche (`scanBusy`) und -Wechsel (`wifiOp` mit der Auftragsnummer `connDone`), beim Start der gespeicherte Kalenderstand |
| `UiRequest` | Kern 1 → Kern 0 | Aufträge aus der Bedienung: Uhrzeit setzen, Zeitquelle umschalten, Kalenderstand speichern, nach Update suchen, WLAN-Netze suchen, mit neuem WLAN verbinden (mit Auftragsnummer `connId`), Neustart aus dem Wartungsmodus |
| `g_worldBuf`, `g_worldIo` | beide | Abzug der Welt (9888 Bytes). `g_worldIo` sagt, welchem Kern der Puffer gerade gehört, siehe [Kleiner Planet](#kleiner-planet) |
| `WifiScan` | Kern 0 → Kern 1 | Ergebnis der letzten WLAN-Suche; Kern 1 kopiert es nur, wenn `UiState.scanSeq` hochgezählt hat |

Kern 1 kopiert `UiState` einmal pro Durchlauf und nach jeder Eingabe noch einmal, weil die Eingabe
selbst `g_ui` ändern kann (Suche oder Verbinden gestartet). Kern 0 holt die Aufträge in jedem
Durchlauf von `loop()` ab, setzt sie zurück und führt sie aus. Eine Template-Funktion für den Mutex wäre kürzer,
aber der Prototyp-Generator der Arduino-IDE 1.8 erzeugt für Templates in `.ino`-Dateien
fehlerhafte Prototypen.

Die Uhrzeit teilen sich die Kerne über die Systemzeit (`time()`), die SNTP auf Kern 0 stellt.

## Watchdog und Wartungsmodus

Ein Notfall-Update muss auch dann ankommen, wenn die Firmware einen Fehler hat. Zwei Lagen würden
das ohne Watchdog verhindern:

- **Kern 0 hängt im Core.** `CYW43::begin()` wartet nach dem letzten Anmeldeversuch in einer
  Schleife ohne Zeitgrenze, bis sich der Linkstatus ändert. Der LAN-Upload von ArduinoOTA wartet
  ebenfalls ohne Grenze auf Daten, solange die TCP-Verbindung als offen gilt; verschwindet der PC
  mitten im Upload (Laptop zugeklappt), passiert das. Dann läuft weder Reconnect noch Update-Suche.
- **Kern 1 stürzt ab.** Jeder Schreibzugriff aufs Flash (LittleFS) hält zuerst den anderen Kern an
  (`rp2040.idleOtherCore()`) und wartet ohne Zeitgrenze auf dessen Bestätigung. Ein abgestürzter
  Kern 1 bestätigt nie. Ein OTA-Download schreibt ins LittleFS, also bliebe Kern 0 beim ersten Block
  für immer stehen.

**Herzschlag:** `loop()` ruft `beat0()`, `loop1()` ruft `beat1()` auf; beide merken sich die Zeit.
`wdtService()` füttert den Hardware-Watchdog (8 s) nur, solange beide Herzschläge frisch sind:
Kern 0 höchstens 180 s alt, Kern 1 höchstens 120 s. Die Grenzen sind großzügig, weil beide Kerne
legitim blockieren: Kern 0 bis zu rund einer Minute (WLAN-Wechsel, TLS), Kern 1 bei hängendem
I2C-Bus bis zu 1 s pro Übertragung. Gefüttert wird von beiden Kernen und aus den Warteschleifen
von Kern 0 (DHCP, WLAN-Suche); der Fortschritt eines Downloads oder LAN-Uploads zählt als
Herzschlag von Kern 0. Bleibt ein Herzschlag aus, hört das Füttern auf, und der Watchdog startet den
Pico neu.

**Auswertung beim Start:** Die Scratch-Register des Watchdogs überleben dessen Neustart, nicht
aber das Ausschalten. `wdtService()` schreibt vor dem Aufhören nach `scratch[1]`, welcher Kern
hing. `bootCheck()` (beide Kerne rufen es als Erstes auf, der erste wertet aus) liest das zusammen
mit `watchdog_enable_caused_reboot()`. Diese SDK-Funktion unterscheidet den echten Watchdog-Neustart
von `rp2040.reboot()`, das intern ebenfalls den Watchdog benutzt.

| Letzter Neustart | Absturzzähler (`scratch[0]`) |
|---|---|
| Einschalten, Reset, `rp2040.reboot()` (Update, Befehl `reboot`) | 0 |
| Watchdog, Kern 0 hing | bleibt |
| Watchdog, Kern 1 hing, oder keine Ursache notiert (beide Kerne blockiert) | +1 |
| 5 min stabil gelaufen | 0 |

**Wartungsmodus** ab drei Abstürzen von Kern 1 in Folge: Kern 1 initialisiert nur das Display und
den Taster und zeigt einen Textbildschirm mit dem Stand der Update-Suche (`drawSafeMode()`); keine
Türchen, keine Animationen, kein Sensor. Kern 0 läuft normal, sucht aber 5 s nach dem Verbinden nach
einem Update und danach alle 10 min. Lang drücken startet normal neu, ebenso kurz Strom weg. Ein
Absturz von Kern 0 führt nie in den Wartungsmodus: Dort liefe derselbe Kern-0-Code, es wäre nichts
gewonnen, und bei schwachem WLAN stünde sonst der Kalender still.

**Grenzen:** Stürzt eine neue Firmware schon in `setup()` ab, bevor der Watchdog läuft, oder ist der
WLAN-/Update-Code selbst kaputt, hilft nur USB. Die Logik von `bootCheck()` und `wdtService()` ist am
PC getestet (`wdttest.cpp`, 20 Prüfungen).

**Auf der Hardware prüfen** (vor dem Verschenken, serieller Monitor):

1. `hang0`: Kern 0 hängt. Nach rund 3 min startet der Pico neu, im Log steht
   `letzter Neustart: Watchdog: Core 0 (WLAN/OTA) hing`.
2. `hang1`: Die Anzeige friert ein, nach rund 2 min Neustart mit
   `Watchdog: Core 1 (Anzeige) hing` und `Abstuerze der Anzeige in Folge: 1`.
3. `hang1` noch zweimal (jeweils innerhalb von 5 min nach dem Start): Der Pico startet im
   Wartungsmodus und sucht 5 s nach dem Verbinden nach einem Update.
4. Knopf lang drücken: normaler Neustart, `letzter Neustart: normal`.

## Aufbau des Sketches

| Abschnitt | Inhalt |
|---|---|
| Konfiguration | alle Einstellungen, siehe [unten](#konfiguration) |
| `RENDER BEGIN … RENDER END` | alle Typen, Zeichenfunktionen, Animationen, Kalender- und Datumslogik. Kein Zugriff auf Hardware, deshalb auch am PC lauffähig |
| Gemeinsamer Zustand | `UiState`, `UiRequest`, `UiLock` |
| Watchdog und Wartungsmodus | `bootCheck()`, `wdtService()`, `beat0()`, `beat1()` |
| Core 0 | Konfiguration im LittleFS, WLAN, SNTP, Internet-Update, Aufträge aus der Bedienung, serielle Befehle, `setup()`, `loop()` |
| Core 1 | I2C, Sensor-Treiber, Drehknopf, Taster, Bedienung, `setup1()`, `loop1()` |

**Alle Typen stehen am Anfang des RENDER-Blocks, vor der ersten Funktion.** Die Arduino-IDE setzt
die Funktionsprototypen, die sie automatisch erzeugt, vor die erste Funktion im Sketch. Ein Typ,
der erst danach deklariert ist, wäre in diesen Prototypen unbekannt. Wer eigene Strukturen
ergänzt, legt sie deshalb ebenfalls dort an.

## Bildschirme

| Bildschirm | Inhalt | Neu gezeichnet |
|---|---|---|
| Weihnachtsuhr | Datum, Uhrzeit, Schnee, Kaminfeuer, Polarlicht oder Silvester, Hinweis auf das heutige Türchen | alle 50 ms |
| Adventskalender | Kästchenleiste, Tür mit Nummer, Animationen, Überraschung | alle 50 ms |
| Kleiner Planet | Nahansicht, Kräfte, ganzer Planet, Tempo, neue Welt | alle 50 ms |
| Temperatur | Übersicht oder Verlauf | alle 500 ms |
| Menü, Einstellungen, Datum & Uhrzeit, Zurücksetzen, Info, WLAN, Netze, Texteingabe, Verbinden | Listen und Eingabe | alle 200 ms |
| Update | Quelle (LAN/Web), Fortschrittsbalken, Ergebnis | alle 150 ms, hat Vorrang vor allem anderen |

Nach jeder Bedienung zeichnet Kern 1 sofort neu, unabhängig vom Intervall. Ein Bild mit 1 KB
braucht bei 400 kHz I2C-Takt rund 25 ms. Bei 20 Bildern pro Sekunde ist der Bus also etwa zur
Hälfte belegt; der Sensor kommt dazwischen problemlos zum Zug.

Hinweise wie „Uhrzeit gestellt“ legt die Firmware für 1,8 s als Kasten über den aktuellen
Bildschirm. Beim Einschalten zeigt `startScreen()` für 1,5 s ein Startbild.

## Bedienung

**Taster:** `buttonPoll()` liest SW bei jedem Durchlauf von `loop1()`. Ein Pegelwechsel gilt erst,
wenn er 25 ms stabil bleibt (`DEBOUNCE_MS`). Bleibt der Taster 0,6 s gedrückt (`LONG_PRESS_MS`),
meldet die Funktion sofort „lang“, ohne auf das Loslassen zu warten; das Loslassen zählt danach
nicht mehr. Kürzere Drücke melden beim Loslassen „kurz“.

**Zustandsautomat:** `uiInput()` bekommt die Rasten seit dem letzten Durchlauf und die beiden
Tastenereignisse und schaltet je nach Bildschirm (`enum Scr`). „Lang“ öffnet überall das Menü, im
Menü schließt es zurück zur letzten Inhaltsansicht. Sind Menü oder Einstellungen 60 s ohne
Bedienung offen (`MENU_TIMEOUT_MS`), springt die Anzeige zur Weihnachtsuhr, oder zurück zum kleinen
Planeten, wenn man von dort kam; bei der Texteingabe erst nach 3 min (`TEXT_TIMEOUT_MS`), während eines WLAN-Wechsels gar nicht.

Auf der Weihnachtsuhr schaltet jede Drehung die Ansicht (`ClockFace`: Schnee, Kamin, Polarlicht, Silvester)
weiter, rechts vor, links zurück, aber höchstens einmal in 400 ms. Ein schneller Dreh über mehrere
Rasten wechselt also nur einmal. Die Ansicht landet als `face=` in `/advent.txt`, aber erst, wenn
sie 3 s nicht mehr gewechselt hat; so schreibt ein Durchdrehen nicht dreimal in den Flash.

## Weihnachtsuhr

### Schnee

28 Flocken in drei Größen. Kleine fallen langsamer, das wirkt räumlich:

| Art | Anteil | Geschwindigkeit |
|---|---|---|
| Punkt | 55 % | 5–9 Pixel/s |
| Kreuz | 33 % | 9–15 Pixel/s |
| Stern | 12 % | 14–20 Pixel/s |

Jede Flocke pendelt mit einer eigenen Sinusschwingung seitlich. Erreicht sie die Schneedecke,
startet sie neu über dem oberen Rand. Die Bewegung rechnet mit der tatsächlich vergangenen Zeit,
sie bleibt also gleich schnell, auch wenn ein Bild länger dauert.

Die **Schneedecke** besteht aus fünf weichen Hügeln (Kosinusbögen) auf einer dünnen Grundschicht,
höchstens 11 Pixel hoch. Ihre Höhe wird mit dem Füllstand multipliziert:

```
s = Sekunden seit 0 bzw. 12 Uhr
Füllstand = 1 − s / 120                  in den ersten 120 s (Schnee schmilzt)
Füllstand = (s − 120) / (43200 − 120)    danach (wächst über 12 h)
```

Weil der Füllstand nur von der Uhrzeit abhängt, braucht er keinen Speicher und stimmt auch nach
einem Neustart.

Die Schrift hat einen schwarzen Rand von einem Pixel (`drawHalo()`). Flocken laufen hinter den
Ziffern vorbei, ohne sie anzuknabbern.

### Kaminfeuer

Sechs Flammen in Tropfenform: ein gefüllter Kreis unten, ein Dreieck als Spitze, darin ein dunkler
Kern in halber Größe. Höhe und Neigung jeder Flamme schwanken:

```
Höhe    = Grundhöhe · (0,80 + 0,13·sin(6,1·t + 1,7·i) + 0,07·sin(15,3·t + 2,9·i) + 0,05·Zufall)
Neigung = 3 Pixel · sin(3,7·t + 2,3·i)
```

`t` ist die Zeit in Sekunden, `i` die Nummer der Flamme. Die überlagerten Schwingungen mit
unterschiedlichen Frequenzen sorgen dafür, dass sich das Bild nicht sichtbar wiederholt. Dazu
steigen vier Funken auf. Im Kaminmodus wird die Uhrzeit kleiner (`logisoso20` statt `logisoso26`),
damit der Kamin die untere Hälfte bekommt.

Der erste Entwurf nutzte den bekannten „Doom-Feuer“-Algorithmus mit Punktraster. Auf 128 × 64 Pixeln
in Schwarzweiß und knapp 20 Pixeln Höhe war das nur Rauschen; gezeichnete Flammen lesen sich
deutlich besser.

### Polarlicht

Zwei Lichtvorhänge (`drawAuroraCurtain()`), hinten schwächer und höher, vorne hell. Für jede der
128 Spalten bestimmen langsam laufende Sinuswellen drei Werte:

| Wert | Bedeutung |
|---|---|
| Unterkante | wellige Linie, die den Faltenwurf des Vorhangs zeigt; vorne als heller Saum |
| Strahl | schmale Streifen: `r = (0,5 + 0,5·sin(0,55·x + 0,8·t + 3·sin(0,04·x + 0,15·t)))³` |
| Strahlhöhe, Helligkeit | wachsen mit `r`, dazu ein langsames Pulsieren |

Nach oben nimmt die Helligkeit quadratisch ab, wie bei einem echten Polarlicht, das unten am
hellsten ist. Aus der Helligkeit wird mit einer 4×4-Bayer-Matrix ein Punktmuster; weil sich die
Werte bewegen, schimmert die Fläche. Die Sinusrechnungen laufen je Spalte, nicht je Pixel, und der
Bergrücken wird einmal je Bild berechnet: knapp 2000 `sinf` pro Bild, bei 20 Bildern pro Sekunde ein
kleiner Teil der Rechenzeit von Kern 1.

Gegen Einbrennen ins OLED verschiebt sich der Bergrücken mit der Uhrzeit um ein Pixel alle
4 Minuten (`drift = Minuten seit Mitternacht / 4`). Die Tannen sind nur Umrisse. `drawLine()`
verträgt keine negativen Koordinaten (sie werden als große positive Zahlen gelesen und ziehen eine
Linie quer über das Bild), deshalb zeichnet die Firmware Tannen nur, wenn sie ganz im Bild liegen.

### Silvester

`drawNewYear()` zeichnet in dieser Reihenfolge: Sterne oder Feuerwerk, davor die Berge
(`drawMountains()`, dieselbe Funktion wie beim Polarlicht), dann Text und wartende Raketen. Die Berge
decken alles unter dem Kamm schwarz ab, deshalb scheinen die Raketen dahinter aufzusteigen. Jede
Explosion erhöht in `glow[]` die Helligkeit der Spalten um sie herum; `drawMountains()` setzt dort mehr
Schneepixel.

**Kein Zustand je Rakete:** Gespeichert ist nur, wann ein Feuerwerk begann (`struct NewYear`). Rakete
Nummer `k` startet `k · 0,75 s` danach; Ziel, Größe und Art folgen aus `k` über eine Hashfunktion
(`nyShot()`). Jedes Bild berechnet daraus, was gerade zu sehen ist.

| Phase | Zeit | Abstand der Raketen |
|---|---|---|
| Countdown | 23:59:50 bis 0:00 Uhr | – |
| voll | 0:00 bis 0:10 Uhr | 0,75 s |
| einzeln | 0:10 bis 0:30 Uhr | 6 s |
| per Knopf | 60 s ab dem Druck, Januar bis November | 0,75 s |

**Uhr und Bewegung:** Die Systemzeit liefert nur ganze Sekunden. `nyUpdate()` rechnet daraus einmal den
Zeitpunkt 0:00 Uhr in `millis()` aus und korrigiert ihn erst, wenn er mehr als 1,5 s danebenliegt. Die
Bewegung läuft dadurch gleichmäßig, und wer den Pico erst um 0:05 Uhr einschaltet, ist mitten im
Feuerwerk.

**Umschalten:** `newYearSwitch()` wechselt zwischen 23:55 und 0:30 Uhr einmal auf diese Ansicht. Danach
gilt wieder, was der Benutzer wählt.

**Rechenzeit:** etwa zwei Drittel eines Polarlicht-Bilds (Befehle am PC gezählt).

## Adventskalender

### Wann ein Türchen dran ist

```
heute = Tag im Monat, aber höchstens 24     im Dezember
heute = 0                                   Januar bis November
Türchen N ist dran, wenn N ≤ heute
Türchen N ist offen, wenn es dran ist UND sein Bit im Kalenderstand gesetzt ist
```

Die Tage bis zu einem Türchen rechnet die Firmware über den Tag im Jahr (`tm_yday`) aus. Der
1. Dezember ist Tag 334, im Schaltjahr 335 (0-basiert).

### Kalenderstand

Kern 1 hält den Stand in zwei Werten:

| Wert | Bedeutung |
|---|---|
| `g_advMask` | 24 Bits, Bit 0 = Türchen 1 offen |
| `g_advSeason` | Jahr, in dem die Türchen geöffnet wurden |
| `g_play.game.best`, `g_play.slope.best` | Rekorde der Türchen zum Mitmachen; werden mit dem Kalender zurückgesetzt |

Beim Öffnen setzt Kern 1 das Bit, trägt das Jahr ein und beauftragt Kern 0 mit dem Speichern. Kern 0
überschreibt `/advent.txt`; littlefs übernimmt den neuen Inhalt erst beim Schließen in einem
Commit, ein Stromausfall hinterlässt also nie einen halben Stand (siehe
[Flash-Verschleiß](#flash-verschleiß)). Ist der Stand unverändert, schreibt Kern 0 nichts:

```
season=2026
mask=31
best=0
best2=0
face=0
```

(31 = Bits 0 bis 4 = Türchen 1 bis 5 offen.)

**Neuer Dezember:** Liegt das Datum im Dezember, sind Türchen offen und ist das aktuelle Jahr
**größer** als `season`, setzt Kern 1 den Stand auf null und speichert ihn (`adventRollover()`).
Deshalb schließen sich die Türchen jeden Dezember von selbst, und deshalb bleiben Türchen offen,
die man zum Testen im selben Jahr mit einem gestellten Dezember-Datum geöffnet hat. Bis Firmware 17
genügte ein *anderes* Jahr: Wurde das Datum von Hand versehentlich auf ein früheres Jahr gestellt,
waren alle Türchen zu.

### Animationen

| Animation | Dauer | Ablauf |
|---|---|---|
| Tür öffnet | 700 ms | Die Tür dreht sich um das Scharnier links. Ihre Breite schrumpft erst schnell, dann langsamer, die freie Kante wird perspektivisch größer. Dahinter erscheint das Geschenk, danach die Überraschung. |
| Tür wackelt | 350 ms | gedämpfte Sinusschwingung um ±3 Pixel, bei einem Türchen, das noch nicht dran ist |

Während die Tür aufgeht, ignoriert die Firmware das Drehen. Was hinter den Türchen steckt, steht in
[Überraschungen einbauen](ueberraschungen.md).

## Kleiner Planet

| Datei | Inhalt |
|---|---|
| `planet.h` | die einzige Schnittstelle zum Sketch: laden, sichern, öffnen, drehen, drücken, rechnen, zeichnen |
| `planet_kern.h` | Datentypen und schnelle Näherungen für Sinus, Potenz und Logarithmus |
| `planet_modell.cpp` | Natur (Temperatur, Wasser, Wolken, Pflanzen, Tiere) und Geschichte (vier Orte, Gebäude, Ereignisse) |
| `planet_bild.cpp` | alles, was gezeichnet wird: 128 × 64 Pixel in einen eigenen Puffer |
| `planet_ablauf.cpp` | Bedienung, Zeit, Kamera, Verkehr, Sichern und Laden |
| `planet_schrift.h` | die beiden Schriften als Daten |

Die Dateien greifen nicht auf Hardware zu. Der Planet ist ein Ring aus 80 Feldern.

**Ablauf auf Kern 1:** `worldService()` läuft in jedem Durchlauf von `loop1()`, auch hinter anderen
Ansichten. Dort rechnet `planetRechnen()` die Welt bis zur aktuellen Uhrzeit nach: alle 10 Minuten
ein Schritt im Hintergrund, jede Minute, wenn sie zu sehen ist, und in Schritten von 2 bis 3 Stunden
beim Aufholen. Gezeichnet wird nur, wenn der Planet zu sehen ist. Eine neue Welt durchläuft 240 Tage
Vorlauf am Stück; dabei zeigt `worldWait()` den Fortschritt und meldet den Herzschlag.

**Zeit:** Im Tempo „30 Tage“ folgt das Wetter der echten Uhr und dem Luftdruck (Abweichung vom
Mittel der letzten 10 Tage, deshalb spielt die Höhe des Orts keine Rolle). Die Geschichte läuft
schneller, nach einem festen Fahrplan: 30 Tage für 2126 Jahre. Ohne gültige Uhrzeit zählt die Welt ab dem letzten
Stand mit `millis()` weiter.

**Sichern:** Kern 1 füllt `g_worldBuf`, Kern 0 schreibt `/world.bin`. `g_worldIo` wechselt dabei
zwischen `WIO_FREE` (Kern 1 darf füllen) und `WIO_SAVE` (Kern 0 schreibt). Gesichert wird

- alle 3 Stunden (`WORLD_SAVE_MS`),
- direkt nach dem Entstehen einer neuen Welt,
- nach einem Eingriff und im Zeitraffer: frühestens 10 Minuten nach dem letzten Sichern, solange die
  Welt zu sehen ist, sonst frühestens nach 1 Minute.

Ein Stromausfall kostet also höchstens die Eingriffe der letzten 10 Minuten; die Zeit selbst wird
nachgerechnet. Die Datei trägt Version, Größe und Prüfsumme (CRC-32). Passt etwas nicht, ignoriert die
Firmware sie, und beim nächsten Öffnen entsteht eine neue Welt. Wer die Struktur `Welt` ändert, muss
`SAVE_VER` erhöhen.

**Schutz vor Absturzschleifen:** Weil die Welt nach jedem Start weiterrechnet, könnte ein beschädigter
Stand die Anzeige immer wieder abstürzen lassen. Nach dem zweiten Absturz in Folge löscht
`loadWorld()` deshalb `/world.bin`, bevor der dritte in den Wartungsmodus führen würde. Türchen und
WLAN-Daten sind davon nicht betroffen.

**Zeitsperre:** Vor dem Tag `WORLD_UNLOCK` (JJJJMMTT, `20261224`; `0` schaltet die Sperre ab) führt der
Menüpunkt nicht auf den Bildschirm, und die Welt wird weder gerechnet noch gesichert (`worldLocked()`,
`worldHold()`). Eine Welt, die in dieser Zeit schon existiert, stammt vom Testen und wird gelöscht,
aber nur, wenn NTP die Uhrzeit 60 s lang bestätigt. Ein von Hand falsch gestelltes Datum sperrt den
Planeten also nur, solange es falsch ist, und kostet keine echte Welt.

**Rechenzeit:** Ein Bild kostet rund 1,1 Millionen Befehle (höchstens 1,5), gezählt in einem Emulator
für den Cortex-M33. Bei 150 MHz sind das geschätzt 10 bis 15 ms, dazu 25 ms für die Übertragung zum
Display. Auf dem Pico gemessen ist das noch nicht. Die Mathefunktionen der C-Bibliothek waren dafür
zu langsam (bis zu 55 Millionen Befehle pro Bild), daher die Näherungen in `planet_kern.h`.

## Zeit und Zeitzone

Die Firmware nutzt den **SNTP-Client von lwIP direkt** (`sntp_setservername()`, `sntp_init()`)
statt der Klasse `NTP` des Cores. `NTP.begin("pool.ntp.org")` löst den Servernamen nur einmal auf
und gilt auch dann als gestartet, wenn diese DNS-Abfrage fehlschlägt. Mit `sntp_setservername()`
löst lwIP den Namen bei jeder Abfrage neu auf. lwIP fragt nach dem Start einmal und danach
**stündlich** ab und stellt die Systemzeit. Nach jedem WLAN-Reconnect startet die Firmware SNTP neu,
damit sofort abgeglichen wird.

Die Zeitzone ist ein POSIX-TZ-String:

```
CET-1CEST,M3.5.0,M10.5.0/3
│    │    │          └ Ende der Sommerzeit: Oktober, 5. (= letzte) Woche, Sonntag, 03:00
│    │    └ Beginn: März, letzte Woche, Sonntag, 02:00 (Standard)
│    └ Sommerzeit heißt CEST (MESZ)
└ Normalzeit CET, UTC+1 (POSIX zählt das Vorzeichen umgekehrt)
```

Bis zur ersten Synchronisation zählt die Systemzeit ab dem 1.1.1970. Liegt sie vor
`VALID_EPOCH` (November 2023), zeigt die Weihnachtsuhr einen Hinweis statt einer falschen Uhrzeit,
und alle Türchen bleiben zu.

### Uhrzeit von Hand

Kern 1 rechnet die eingegebene Ortszeit mit `mktime()` und `tm_isdst = −1` in eine Unix-Zeit um;
die Bibliothek entscheidet dabei selbst, ob Sommer- oder Winterzeit gilt. Den Auftrag führt Kern 0
aus: `sntp_stop()`, dann `settimeofday()`. Solange die Zeitquelle auf „Manuell“ steht, startet die
Firmware SNTP auch nach einem WLAN-Reconnect nicht neu. Die Einstellung wird nicht gespeichert:
Nach einem Neustart gilt wieder die Internetzeit, denn ohne Uhr mit Batterie wäre die gestellte
Zeit dann ohnehin verloren.

Kern 1 liest die Zeit zweimal hintereinander und verwirft das Paar, wenn es mehr als eine Sekunde
auseinanderliegt. Stellt Kern 0 die 64-Bit-Systemzeit genau in diesem Moment um, könnte eine
einzelne Lesung einen halb aktualisierten Wert liefern.

## WLAN

Die Zugangsdaten stehen **nicht im Programm**, sondern in der Datei `/config.txt` im LittleFS des
Pico:

```
ssid=MeinWLAN
pass=geheim
otapw=
```

Beim Speichern überschreibt die Firmware `/config.txt` direkt. littlefs übernimmt den neuen Inhalt
erst beim Schließen in einem Commit: Auch bei einem Stromausfall gibt es immer entweder die alte oder
die neue Fassung (siehe [Flash-Verschleiß](#flash-verschleiß)). Bis Firmware 17 wurde beim
Speichern erst die Datei gelöscht und dann eine `.tmp` umbenannt; fiel genau dazwischen der Strom
aus, fehlten die WLAN-Daten. Findet die Firmware beim Start nur noch die `.tmp`, übernimmt sie diese,
sonst löscht sie den Rest. Die Datei bleibt bei Updates erhalten. Eingeben
lassen sich die Daten am Gerät unter *Einstellungen → WLAN* (siehe
[WLAN am Gerät wechseln](#wlan-am-gerät-wechseln)) oder über die
[seriellen Befehle](#serielle-befehle).

Ablauf in `loop()` auf Kern 0:

1. Nicht verbunden: Verbindungsversuch mit `wifiJoin()` (siehe unten), bei Misserfolg nach 15 s
   erneut, nach drei Fehlversuchen in Folge nur noch jede Minute. Jeder Versuch blockiert Kern 0
   bis zu 25 s; ist das Netz länger weg, kämen Aufträge aus dem WLAN-Menü sonst kaum noch dran.
   Das Log nennt den Grund: Passwort falsch, Netz nicht gefunden oder keine IP vom Router.
2. Gerade verbunden: SNTP neu starten (außer bei Uhrzeit von Hand), LAN-Upload (ArduinoOTA mit
   mDNS) neu anmelden, erste Update-Prüfung in 30 s ansetzen, IP an die Anzeige melden.
3. Verbunden: einmal pro Sekunde Signalstärke und NTP-Status an die Anzeige melden.

### WLAN am Gerät wechseln

**Suchen** (`wifiScan()`, blockiert Kern 0 rund 10 s): Ein einzelner Suchlauf des Funkchips bleibt
nur kurz auf jedem Kanal und verpasst dabei regelmäßig Netze, vor allem schwache und solche, deren
Router auf eine Anfrage zu spät antworten. Deshalb laufen drei Durchgänge, deren Ergebnisse
zusammengeführt werden:

| Durchgang | Art | Aufruf |
|---|---|---|
| 1 | aktiv: fragt die Router nach ihrem Namen | `WiFi.scanNetworks()`, schaltet den Funkchip bei Bedarf ein |
| 2 | passiv: hört die Kennungen (Beacons) der Router ab | `cyw43_wifi_scan()` mit `scan_type = 1` |
| 3 | aktiv | `cyw43_wifi_scan()` mit `scan_type = 0` |

Die Durchgänge 2 und 3 gehen direkt an den Treiber, weil der Core nur aktiv sucht. Die Wartezeiten
pro Kanal lassen sich nicht einstellen; der Treiber überschreibt sie. `scanAdd()` sammelt alle
Treffer: versteckte Netze (leerer Name) fallen weg, gleiche Namen werden zusammengefasst, der
stärkste Zugangspunkt zählt. Ist die Liste mit 32 Netzen voll, ersetzt ein stärkeres Netz das
schwächste. Danach wird nach Signalstärke sortiert. Ein Netz gilt als offen, wenn der Router keine
Verschlüsselung meldet (`ENC_TYPE_NONE` bzw. `auth_mode == 0`). Die Anzeige zeigt, welcher
Durchgang läuft (`UiState.scanPass`).

**Wechseln** (`wifiSwitch()`):

1. Alte Zugangsdaten merken. `WiFi.begin()` trennt die alte Verbindung selbst.
2. `wifiJoin()`, bei unklarem Fehler ein zweites Mal. Bei „Passwort falsch“ und „Netz nicht
   gefunden“ gibt es keinen zweiten Versuch, er würde nur 10 s kosten.
3. **Erfolg:** Zugangsdaten übernehmen, in `/config.txt` speichern, `g_wasConnected` zurücksetzen.
   `handleNetwork()` behandelt das wie eine frische Verbindung: SNTP neu starten, LAN-Upload neu
   anmelden, IP melden, Update-Prüfung ansetzen.
4. **Fehlschlag:** alte Zugangsdaten zurück, nichts speichern, Grund an die Anzeige melden
   (`UiState.wifiFail`), sofort neu mit dem alten Netz verbinden (`g_forceReconnect`).

**Ergebnis zuordnen:** Jeder Verbindungsauftrag bekommt auf Kern 1 eine Nummer (`g_connId`), die
mit dem Auftrag zu Kern 0 geht. Kern 0 meldet das Ergebnis zusammen mit dieser Nummer
(`UiState.connDone`), beides unter derselben Sperre. Kern 1 übernimmt nur ein Ergebnis mit der
Nummer des laufenden Auftrags (`uiTakeResults()`). Bis Firmware 17 prüfte `loop1()` nur `wifiOp`,
und zwar im Schnappschuss von **vor** der Eingabe. Nach einem Fehlschlag galt „Nochmal“ dadurch
sofort wieder als fehlgeschlagen; die Anzeige blieb dann bei „Verbinde mit …“ stehen, auch wenn die
Verbindung klappte. Nach einem erfolgreichen Wechsel meldete der nächste Wechsel sofort „WLAN
gespeichert“, auch wenn er später scheiterte. Die Suche hat ein eigenes Kennzeichen (`scanBusy`),
damit sich Suche und Verbinden nicht gegenseitig überschreiben; solange sie läuft, schließt sich das
Menü nicht, und mit dem Ergebnis beginnt die Frist von 60 s neu.

**Verbinden** (`wifiJoin()`): `setup()` ruft `WiFi.mode(WIFI_STA)` auf. Damit setzt der Core intern
`_calledESP` und verhält sich wie beim ESP8266: `WiFi.begin()` kehrt zurück, sobald der Pico beim
Router angemeldet ist, und wartet **nicht** auf die IP-Adresse per DHCP. Der Rückgabewert ist dann
6 (`WL_DISCONNECTED`), obwohl gleich darauf die IP kommt. Bis Firmware 12 wurde dieser Wert als
Fehlschlag gewertet; beim Wechsel trennte die Firmware dann eine gerade entstehende Verbindung,
und ein richtiges Passwort endete immer mit „Keine Verbindung“. Das war auch die Ursache der
früheren Meldung „fehlgeschlagen (Status 6)“ im Log. `wifiJoin()` macht es so:

1. `WiFi.begin()` aufrufen. Das Anmelden am Router dauert höchstens 10 s (`WIFI_TIMEOUT_MS`); der
   Core wiederholt es in dieser Zeit selbst.
2. Gibt `begin()` `WL_IDLE_STATUS` zurück, ist das Anmelden gescheitert. Den Grund liefert nur der
   Treiber über `cyw43_wifi_link_status()`, weil `WiFi.status()` alle Fehler auf
   `WL_CONNECT_FAILED` abbildet:

   | Linkstatus | Bedeutung | Anzeige |
   |---|---|---|
   | `CYW43_LINK_BADAUTH` (−3) | Router lehnt den Schlüssel ab | „Passwort falsch“ |
   | `CYW43_LINK_NONET` (−2) | kein Netz mit diesem Namen | „Netz nicht gefunden“ |
   | `CYW43_LINK_FAIL` (−1), andere | sonstiger Fehler | „Passwort falsch?“ bzw. „Name oder Passwort falsch?“ |

   Ein falsches Passwort meldet der Treiber nicht immer als `BADAUTH`: Manche Router brechen den
   Schlüsselaustausch einfach ab, dann bleibt nur der allgemeine Fehler.
3. Angemeldet: bis zu 15 s (`DHCP_TIMEOUT_MS`) auf `WL_CONNECTED` warten, also auf die IP. Kommt
   keine, lautet die Meldung „Keine IP vom Router“ (DHCP aus, Adressen erschöpft, MAC-Filter).

Der Core verbindet immer mit **WPA2 (AES)**. Netze, die ausschließlich WPA3 erlauben, gehen daher
nicht; der übliche Mischbetrieb WPA2/WPA3 funktioniert. Der Funkchip des Pico 2 W kann nur
**2,4 GHz**.

**Texteingabe:** Ein Ring aus den Zeichen des aktuellen Satzes und sechs Feldern dahinter (vier
Sätze, Löschen, OK). Drehen bewegt die Auswahl mit Überlauf an beiden Enden; deshalb liegt OK nur
einen Schritt vor dem ersten Zeichen. Nach einem Satzwechsel bleibt die Auswahl auf dem Feld des
Satzes, nach einem Zeichen auf dem Zeichen. Die Logik (`textStep()`, `textPress()`) steht im
RENDER-Block und ist am PC getestet.

## Display

Das Display steuert U8g2 im Vollbildpuffer-Modus (`U8G2_SH1106_128X64_NONAME_F_HW_I2C`, 1 KB RAM),
Kontrast 160 von 255. Die Schrift ist transparent eingestellt (`setFontMode(1)`); nur so lässt sich
schwarze Schrift auf einen weißen Balken schreiben, wie bei der Auswahl im Menü.

Jede Ansicht ist eine reine Zeichenfunktion ohne Hardwarezugriff im Block
`RENDER BEGIN … RENDER END`. Dadurch lässt sich alles am PC rendern und testen; so sind die Bilder
in dieser Dokumentation entstanden.

### Robuster I2C-Bus

Während eines Updates und beim Speichern der Türchen schreibt Kern 0 in den Flash. Dafür hält der
Core den anderen Kern bei jedem Schreibvorgang kurz an, ein Sektor-Löschen dauert bis zu einige
100 ms. Daraus ergaben sich zwei Probleme, die die Firmware so behandelt:

| Problem | Maßnahme |
|---|---|
| Die Wire-Bibliothek bricht eine I2C-Übertragung standardmäßig nach 25 ms ab und setzt den Bus nicht zurück. Das Display friert ein. | `Wire.setTimeout(1000, true)`: längerer Timeout, bei Überschreitung Bus-Reset |
| Ein Neustart mitten in einer Übertragung kann das Display in einem Zustand zurücklassen, in dem es SDA auf Low hält. Die neue Firmware erreicht es dann nicht mehr. | Vor jedem Neustart `holdDisplay()`: Kern 1 beendet die laufende Übertragung und startet keine neue. Beim Start gibt `i2cBusRecover()` einen blockierten Bus mit bis zu neun Takten auf SCL und einem STOP frei. |

## Sensor: BMP280 / BME280

Ein eigener Treiber statt einer Bibliothek, damit beide Chips ohne zusätzliche Installation
funktionieren:

1. **Suchen:** Chip-ID aus Register 0xD0 auf den Adressen 0x76 und 0x77 lesen
   (0x58 = BMP280, 0x60 = BME280).
2. **Initialisieren:** Soft-Reset, warten bis die Kalibrierwerte geladen sind, Kalibrierung lesen
   (0x88–0x9F, beim BME280 zusätzlich 0xA1 und 0xE1–0xE7), dann konfigurieren:

   | Register | Wert | Bedeutung |
   |---|---|---|
   | `ctrl_hum` 0xF2 (nur BME280) | 0x01 | Feuchte 1-fach |
   | `config` 0xF5 | 0x90 | Pause 500 ms zwischen Messungen, IIR-Filter 16 |
   | `ctrl_meas` 0xF4 | 0x57 | Temperatur 2-fach, Druck 16-fach überabgetastet, Normalbetrieb |

3. **Messen:** Der Sensor misst selbstständig. Kern 1 liest einmal pro Sekunde 6 bzw. 8 Bytes ab
   Register 0xF7 und rechnet sie mit den Integer-Formeln aus dem Bosch-Datenblatt um. Die Formeln
   sind gegen das Rechenbeispiel im Datenblatt geprüft: 25,08 °C und 100 653 Pa.
4. **Korrektur:** `TEMP_OFFSET_C` wird zur Temperatur addiert. Bei `ALTITUDE_M > 0` rechnet die
   Firmware den Druck auf Meereshöhe um: p₀ = p / (1 − h / 44330)^5,255.
5. **Verlauf:** 10 s nach dem Start der erste Wert, dann alle 15 min (`HIST_INTERVAL_MS`) ein
   Wertepaar aus Temperatur und Druck in einen Ringpuffer mit 96 Plätzen (24 h, 384 Bytes). Der
   Drucktrend vergleicht den neuesten Wert mit dem 12 Plätze älteren, also von vor 3 h.
6. **Ausfall:** Antwortet der Sensor nicht mehr, zeigt die Temperaturseite einen Hinweis, und die
   Firmware sucht alle 5 s erneut.

## Drehknopf

CLK und DT lösen bei jeder Flanke einen Interrupt aus. Den Interrupt meldet `setup1()` an, deshalb
läuft er auf Kern 1. Die Routine liest beide Pins gleichzeitig und schlägt den Übergang in einer
Tabelle nach:

```
alter Zustand (CLK,DT) → neuer Zustand → Schritt
00 → 10, 10 → 11, 11 → 01, 01 → 00         +1
00 → 01, 01 → 11, 11 → 10, 10 → 00         −1
ungültige Sprünge (beide Bits ändern sich)   0
```

Prellen erzeugt Paare aus +1 und −1, die sich aufheben. `encTakeDetents()` meldet erst dann eine
Raste, wenn sich der Zähler um `ENC_STEPS_PER_DETENT` vom letzten Bezugspunkt entfernt hat. Kleines
Zittern um die Rastposition löst deshalb nichts aus. Drehungen während des Startbilds werden
verworfen.

## Konfiguration

Alle Einstellungen stehen oben im Sketch:

| Konstante | Standard | Bedeutung |
|---|---|---|
| `FW_VERSION` | 4 | Versionsnummer, vor jedem Release erhöhen, siehe [OTA](ota.md#versionslogik) |
| `HOSTNAME` | `pico2w-uhr` | mDNS-Name, erscheint in der IDE als Netzwerkport |
| `UPDATE_REPO` | `Neon153/adventskalender` | öffentliches Repository mit den Releases, `""` schaltet Internet-Updates ab |
| `UPDATE_INTERVAL_MS` | 6 h | Abstand der Update-Prüfungen |
| `UPDATE_FIRST_DELAY_MS` | 30 s | erste Prüfung nach dem Verbinden |
| `UPDATE_RETRY_MS` | 30 min | nächste Prüfung nach einem Netzfehler |
| `NTP_SERVER_1`, `NTP_SERVER_2` | `de.pool.ntp.org`, `ptbtime1.ptb.de` | Zeitserver |
| `TZ_INFO` | `CET-1CEST,M3.5.0,M10.5.0/3` | Zeitzone, siehe [oben](#zeit-und-zeitzone) |
| `PIN_SDA`, `PIN_SCL` | 0, 1 | I2C0 |
| `I2C_CLOCK_HZ` | 400 000 | I2C-Takt |
| `OLED_SSD1306` | 0 | 0 = SH1106, 1 = SSD1306 |
| `ENC_CLK`, `ENC_DT`, `ENC_SW` | 2, 27, 26 | Pins des Drehknopfs |
| `ENC_STEPS_PER_DETENT` | 4 | Signalwechsel pro Raste |
| `ENC_REVERSE` | `false` | Drehrichtung umkehren |
| `LONG_PRESS_MS` | 600 | ab hier gilt ein Druck als lang |
| `DEBOUNCE_MS` | 25 | Entprellzeit des Tasters |
| `MENU_TIMEOUT_MS` | 60 s | Menü und Einstellungen schließen sich ohne Bedienung |
| `NEWYEAR_IDLE_MS` | 5 min | So lange muss eine andere Ansicht unbedient sein, damit sie an Silvester der Uhr Platz macht |
| `TEXT_TIMEOUT_MS` | 3 min | dasselbe für die Texteingabe (WLAN-Passwort) |
| `ALTITUDE_M` | 0 | Höhe über Meer in m für den Luftdruck auf Meereshöhe, 0 = absoluter Druck |
| `TEMP_OFFSET_C` | 0 | Korrektur der Temperatur in °C, z. B. `-1.5f` |
| `HIST_INTERVAL_MS` | 15 min | Abstand der Werte im Verlauf |
| `WIFI_TIMEOUT_MS`, `DHCP_TIMEOUT_MS`, `WIFI_RETRY_MS` | 10 s, 15 s, 15 s | Anmelden am Router, Warten auf die IP, Pause zwischen zwei Versuchen |
| `WIFI_RETRY_SLOW_MS` | 60 s | Pause nach drei Fehlversuchen in Folge |
| `WDT_HW_MS`, `WDT_CORE0_MS`, `WDT_CORE1_MS` | 8 s, 180 s, 120 s | Hardware-Watchdog, erlaubtes Alter der Herzschläge, siehe [Watchdog](#watchdog-und-wartungsmodus) |
| `SAFE_MODE_AFTER`, `CRASH_CLEAR_MS` | 3, 5 min | Abstürze von Kern 1 bis zum Wartungsmodus, stabile Laufzeit bis zum Vergessen |
| `SAFE_CHECK_DELAY_MS`, `SAFE_CHECK_INTERVAL_MS` | 5 s, 10 min | Update-Suche im Wartungsmodus |
| `SCAN_MAX`, `SCAN_PASSES` | 32, 3 | Netze in der Liste, Durchgänge der WLAN-Suche |

## Serielle Befehle

Serieller Monitor mit 115200 Baud, Zeilenende „Neue Zeile“:

| Befehl | Wirkung |
|---|---|
| `wifi` | fragt SSID und Passwort ab, speichert sie und verbindet neu (leeres Passwort = offenes Netz); am Gerät geht das unter *Einstellungen → WLAN* |
| `otapw` | Passwort für den LAN-Upload aus der IDE setzen (leer = keins), danach Neustart |
| `update` | sofort nach einem Internet-Update suchen |
| `info` | Version, Signatur aktiv/aus, Speicher, WLAN, Uhrzeit mit Zeitquelle, offene Türchen, nächste Update-Prüfung, Grund des letzten Neustarts (Watchdog), Wartungsmodus |
| `reboot` | Neustart |
| `hang0`, `hang1` | Watchdog testen: Kern 0 bzw. die Anzeige hängt absichtlich, siehe [Watchdog](#watchdog-und-wartungsmodus) |
| alles andere | Hilfe |

Außerdem schreibt die Firmware ihre Arbeit mit, z. B.:

```
[ADV]  5 Tuerchen offen (Saison 2026)
[ZEIT] von Hand gestellt: 24.12.2026 18:30, NTP aus
[ADV]  gespeichert: 6 Tuerchen offen
```

## Flash-Verschleiß

Ein Sektor des QSPI-Flashs übersteht laut Hersteller mindestens 100.000 Lösch-/Programmierzyklen
(Winbond W25Q-Familie). Das LittleFS umfasst 2 MB, also 512 Blöcke à 4 KB. littlefs verteilt die
Schreibzugriffe selbst (Copy-on-Write; ein Metadaten-Block zieht nach 16 Löschungen um,
`block_cycles = 16` im Core).

**Was im Betrieb geschrieben wird:** nur bei Ereignissen, mit einer Ausnahme: Der kleine Planet wird
regelmäßig gesichert, sobald es ihn gibt.

| Anlass | Datei | Häufigkeit |
|---|---|---|
| Türchen öffnen, neuer Rekord, Ansicht der Uhr (erst 3 s nach dem letzten Drehen), Kalender zurücksetzen, neuer Dezember | `/advent.txt` | etwa 50–100 Mal pro Saison |
| WLAN wechseln, Befehl `otapw` | `/config.txt` | selten |
| Kleiner Planet | `/world.bin` (9888 Bytes) | 8-mal am Tag, dazu nach Eingriffen |
| Internet- oder LAN-Update | `firmware.bin` (rund 749 KB), `otacommand.bin`, `/ota_target.txt` | pro Update |

Uhrzeit, Messwerte, Absturzzähler und WLAN-Zustand stehen nur im RAM bzw. in den
Watchdog-Registern. Der OTA-Bootloader beschreibt danach den Programmbereich, aber nur die 4-KB-Sektoren,
die sich wirklich geändert haben.

**Gemessen** mit `tools/fswear.c`: der littlefs-Code des Cores (2.11) mit dessen Konfiguration auf
einem simulierten NOR-Flash, mit den Schreibmustern der Firmware, einer liegengebliebenen
`firmware.bin` und 20.000 Speichervorgängen je Variante:

| Speichern von `/advent.txt` | Löschungen pro Speichern | Bytes programmiert pro Speichern |
|---|---|---|
| bis Firmware 19: `.tmp` schreiben + umbenennen, Zeitstempel an | 0,335 | 1370 |
| ab Firmware 20: direkt überschreiben, Zeitstempel aus | 0,063 | 257 |

Bis Firmware 19 kostete ein Speichern fünf Commits: Datei anlegen, Inhalt, Erstellungszeit,
Änderungszeit, Umbenennen. Die Zeitstempel schreibt der Core von sich aus als eigene Attribute
(`FS::_defaultTimeCB`); die Firmware nutzt sie nicht und schaltet sie mit
`LittleFS.setTimeCallback(nullptr)` ab. Übrig bleibt ein Commit.

Ein OTA-Download löscht rund 180 Blöcke. Weil littlefs freie Blöcke reihum vergibt, verteilen sich
auch die Downloads: Nach 300 Downloads hatte kein Block mehr als 150 Löschungen, das reicht für rund
200.000 Downloads.

Den kleinen Planeten zu sichern kostet 3,1 Löschungen. Nach 20.000 Mal hatte kein Block mehr als
211 Löschungen; bei 8-mal am Tag dauert es rechnerisch über 3000 Jahre bis zu den 100.000. Selbst
wenn der Zeitraffer rund um die Uhr liefe (alle 10 Minuten sichern), wären es noch rund 180 Jahre.

**Was das bedeutet:** Selbst Firmware 19 hätte erst nach rund 59 Millionen Speichervorgängen den
ersten Block auf 100.000 Löschungen gebracht. Bei 100 pro Jahr ist der Flash kein Thema. Den
einzigen realistischen Verschleiß verursachten wiederholt scheiternde Downloads: Ein kaputtes Release
(falsche Signatur) wurde im Wartungsmodus alle 10 min neu geladen, 144 Mal am Tag, nach knapp
4 Jahren wäre der erste Block verbraucht. Ab Firmware 20 wird ein verworfenes Image erst nach 6 h
wieder geladen, auch im Wartungsmodus; abgebrochene Downloads werden mit 30 min, 1 h, 2 h, 4 h und
dann 6 h wiederholt. Damit sind es höchstens rund 4 Downloads am Tag, mehr als 100 Jahre.

**Stromausfall:** `tools/fswear.c` bricht jeden Speichervorgang an jeder Flash-Operation ab
(Programmieren bzw. Löschen gar nicht oder zur Hälfte ausgeführt), bei 160 verschiedenen Füllständen
der Metadaten-Blöcke, und bindet das Dateisystem danach neu ein. `/advent.txt` war jedes Mal
vollständig alt oder vollständig neu, `/config.txt` unverändert, das Dateisystem arbeitete normal
weiter (340 Abbrüche beim direkten Schreiben, 1820 bei `.tmp` + Umbenennen, 182 während eines
OTA-Downloads, 3444 beim Sichern des kleinen Planeten; 0 Fehler).

## Dateien im LittleFS

| Datei | Inhalt |
|---|---|
| `/config.txt` | WLAN-Zugangsdaten und OTA-Passwort |
| `/advent.txt` | offene Türchen und Jahr, siehe [Kalenderstand](#kalenderstand) |
| `/world.bin` | Stand des kleinen Planeten, siehe [Kleiner Planet](#kleiner-planet) |
| `/ota_target.txt` | Zielversion eines laufenden Internet-Updates, Schutz vor Update-Schleifen, siehe [OTA](ota.md#versionslogik) |
| `/config.tmp`, `/advent.tmp` | nur Reste älterer Firmware (bis 19), werden beim Start übernommen oder gelöscht |
| `firmware.bin` | neues Image während eines Updates (vom Core angelegt) |
| `otacommand.bin` | Auftrag an den OTA-Bootloader (vom Core angelegt) |

Das LittleFS formatiert sich beim allerersten Start selbst. Fehlt es, weil im Werkzeuge-Menü eine
Flash-Aufteilung ohne Dateisystem gewählt ist, zeigt die Weihnachtsuhr einen Hinweis, und die
Türchen lassen sich zwar öffnen, aber nicht speichern.
