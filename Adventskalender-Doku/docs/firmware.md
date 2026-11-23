# Firmware

Die Firmware besteht aus einem einzigen Sketch, `adventskalender.ino` im Hauptordner des
Repositorys. Sie nutzt den arduino-pico-Core von Earle F. Philhower und als einzige zusätzliche
Bibliothek **U8g2** für das Display. Den Sensor liest ein eigener kleiner Treiber im Sketch aus.

## Kompilieren und Hochladen

**Arduino-IDE** (1.8 und 2.x): `adventskalender.ino` öffnen und im Menü *Werkzeuge* einstellen:

| Einstellung | Wert |
|---|---|
| Board | Raspberry Pi Pico 2W |
| Flash Size | **4MB (Sketch: 2MB, FS: 2MB)**, Pflicht für OTA und für den Speicher der Türchen |
| WiFi Region | Germany (sonst findet der Pico Netze auf Kanal 12/13 eventuell nicht) |
| Debug Port | Disabled; *Serial* nur zur Fehlersuche bei Updates, siehe [Fehlersuche](fehlersuche.md#ota-updates) |

Im Sketch-Ordner darf **nur eine** `.ino`-Datei liegen, und sie muss so heißen wie der Ordner. Die
IDE öffnet jede `.ino` im Ordner als eigenen Tab und fügt alle beim Kompilieren zusammen.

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
        FS["LittleFS<br/>config.txt, advent.txt"]
    end
    subgraph K1["Kern 1: setup1() / loop1()"]
        UI["Bedienung<br/>Menü, Kalender, Einstellungen"]
        DISP["Display<br/>U8g2, SH1106"]
        SENS["BMP280/BME280<br/>Verlauf 24 h"]
        ENC["Drehknopf<br/>Interrupt, Taster"]
    end
    K0 -- "UiState (Mutex)" --> UI
    UI -- "UiRequest (Mutex)" --> K0
    SNTP -- "Systemzeit" --> UI
    ENC --> UI
    UI --> DISP
    DISP --- I2C["I2C-Bus<br/>GP4/GP5"]
    SENS --- I2C
```

Gründe für diese Aufteilung:

- **Kern 0 darf blockieren.** `WiFi.begin()` wartet bei einem Verbindungsversuch bis zu etwa 30 s,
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
| `UiState` | Kern 0 → Kern 1 | WLAN-Zustand, Signalstärke, IP, SSID, NTP-Status, Zeitquelle, Update-Fortschritt, Ergebnis der Update-Suche, beim Start der gespeicherte Kalenderstand |
| `UiRequest` | Kern 1 → Kern 0 | Aufträge aus der Bedienung: Uhrzeit setzen, Zeitquelle umschalten, Kalenderstand speichern, nach Update suchen |

Kern 1 kopiert `UiState` einmal pro Durchlauf. Kern 0 holt die Aufträge in jedem Durchlauf von
`loop()` ab, setzt sie zurück und führt sie aus. Eine Template-Funktion für den Mutex wäre kürzer,
aber der Prototyp-Generator der Arduino-IDE 1.8 erzeugt für Templates in `.ino`-Dateien
fehlerhafte Prototypen.

Die Uhrzeit teilen sich die Kerne über die Systemzeit (`time()`), die SNTP auf Kern 0 stellt.

## Aufbau des Sketches

| Abschnitt | Inhalt |
|---|---|
| Konfiguration | alle Einstellungen, siehe [unten](#konfiguration) |
| `RENDER BEGIN … RENDER END` | alle Typen, Zeichenfunktionen, Animationen, Kalender- und Datumslogik. Kein Zugriff auf Hardware, deshalb auch am PC lauffähig |
| Gemeinsamer Zustand | `UiState`, `UiRequest`, `UiLock` |
| Core 0 | Konfiguration im LittleFS, WLAN, SNTP, Internet-Update, Aufträge aus der Bedienung, serielle Befehle, `setup()`, `loop()` |
| Core 1 | I2C, Sensor-Treiber, Drehknopf, Taster, Bedienung, `setup1()`, `loop1()` |

**Alle Typen stehen am Anfang des RENDER-Blocks, vor der ersten Funktion.** Die Arduino-IDE setzt
die Funktionsprototypen, die sie automatisch erzeugt, vor die erste Funktion im Sketch. Ein Typ,
der erst danach deklariert ist, wäre in diesen Prototypen unbekannt. Wer eigene Strukturen
ergänzt, legt sie deshalb ebenfalls dort an.

## Bildschirme

| Bildschirm | Inhalt | Neu gezeichnet |
|---|---|---|
| Weihnachtsuhr | Datum, Uhrzeit, Schnee oder Kaminfeuer, Hinweis auf das heutige Türchen | alle 50 ms |
| Adventskalender | Kästchenleiste, Tür mit Nummer, Animationen, Überraschung | alle 50 ms |
| Temperatur | Übersicht oder Verlauf | alle 500 ms |
| Menü, Einstellungen, Datum & Uhrzeit, Zurücksetzen, Info | Listen und Eingabe | alle 200 ms |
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
Bedienung offen (`MENU_TIMEOUT_MS`), springt die Anzeige zur Weihnachtsuhr.

Auf der Weihnachtsuhr schaltet jede Drehung zwischen Schnee und Kamin um, aber höchstens einmal in
400 ms. Ein schneller Dreh über mehrere Rasten wechselt also nur einmal statt hin und her.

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

Beim Öffnen setzt Kern 1 das Bit, trägt das Jahr ein und beauftragt Kern 0 mit dem Speichern. Kern 0
schreibt `/advent.tmp` und benennt die Datei in `/advent.txt` um, damit ein Stromausfall keinen
halben Stand hinterlässt:

```
season=2026
mask=31
```

(31 = Bits 0 bis 4 = Türchen 1 bis 5 offen.)

**Neuer Dezember:** Liegt das Datum im Dezember, sind Türchen offen und stimmt `season` nicht mit
dem aktuellen Jahr überein, setzt Kern 1 den Stand auf null und speichert ihn. Deshalb schließen
sich die Türchen jeden Dezember von selbst, und deshalb bleiben Türchen offen, die man zum Testen
im selben Jahr mit einem gestellten Dezember-Datum geöffnet hat.

### Animationen

| Animation | Dauer | Ablauf |
|---|---|---|
| Tür öffnet | 700 ms | Die Tür dreht sich um das Scharnier links. Ihre Breite schrumpft erst schnell, dann langsamer, die freie Kante wird perspektivisch größer. Dahinter erscheint das Geschenk, danach die Überraschung. |
| Tür wackelt | 350 ms | gedämpfte Sinusschwingung um ±3 Pixel, bei einem Türchen, das noch nicht dran ist |

Während die Tür aufgeht, ignoriert die Firmware das Drehen. Was hinter den Türchen steckt, steht in
[Überraschungen einbauen](ueberraschungen.md).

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

Beim Speichern schreibt die Firmware zuerst `/config.tmp` und benennt die Datei dann um, damit ein
Stromausfall keine halbe Konfiguration hinterlässt. Die Datei bleibt bei Updates erhalten. Eingeben
lassen sich die Daten über die [seriellen Befehle](#serielle-befehle).

Ablauf in `loop()` auf Kern 0:

1. Nicht verbunden: Verbindungsversuch (`WiFi.begin()`, Timeout 10 s), bei Misserfolg nach 15 s
   erneut. Der erste Versuch nach dem Einschalten kann mit Status 6 fehlschlagen; das ist kein
   Fehler.
2. Gerade verbunden: SNTP neu starten (außer bei Uhrzeit von Hand), LAN-Upload (ArduinoOTA mit
   mDNS) neu anmelden, erste Update-Prüfung in 30 s ansetzen, IP an die Anzeige melden.
3. Verbunden: einmal pro Sekunde Signalstärke und NTP-Status an die Anzeige melden.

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
| `FW_VERSION` | 10 | Versionsnummer, vor jedem Release erhöhen, siehe [OTA](ota.md#versionslogik) |
| `HOSTNAME` | `pico2w-uhr` | mDNS-Name, erscheint in der IDE als Netzwerkport |
| `UPDATE_REPO` | `Neon153/Adventskalender` | Repository für Internet-Updates, `""` schaltet sie ab |
| `UPDATE_INTERVAL_MS` | 6 h | Abstand der Update-Prüfungen |
| `UPDATE_FIRST_DELAY_MS` | 30 s | erste Prüfung nach dem Verbinden |
| `NTP_SERVER_1`, `NTP_SERVER_2` | `de.pool.ntp.org`, `ptbtime1.ptb.de` | Zeitserver |
| `TZ_INFO` | `CET-1CEST,M3.5.0,M10.5.0/3` | Zeitzone, siehe [oben](#zeit-und-zeitzone) |
| `PIN_SDA`, `PIN_SCL` | 4, 5 | I2C0 |
| `I2C_CLOCK_HZ` | 400 000 | I2C-Takt |
| `OLED_SSD1306` | 0 | 0 = SH1106, 1 = SSD1306 |
| `ENC_CLK`, `ENC_DT`, `ENC_SW` | 28, 27, 26 | Pins des Drehknopfs |
| `ENC_STEPS_PER_DETENT` | 4 | Signalwechsel pro Raste |
| `ENC_REVERSE` | `false` | Drehrichtung umkehren |
| `LONG_PRESS_MS` | 600 | ab hier gilt ein Druck als lang |
| `DEBOUNCE_MS` | 25 | Entprellzeit des Tasters |
| `MENU_TIMEOUT_MS` | 60 s | Menü und Einstellungen schließen sich ohne Bedienung |
| `ALTITUDE_M` | 0 | Höhe über Meer in m für den Luftdruck auf Meereshöhe, 0 = absoluter Druck |
| `TEMP_OFFSET_C` | 0 | Korrektur der Temperatur in °C, z. B. `-1.5f` |
| `HIST_INTERVAL_MS` | 15 min | Abstand der Werte im Verlauf |
| `WIFI_TIMEOUT_MS`, `WIFI_RETRY_MS` | 10 s, 15 s | Verbindungsversuch, Pause dazwischen |

## Serielle Befehle

Serieller Monitor mit 115200 Baud, Zeilenende „Neue Zeile“:

| Befehl | Wirkung |
|---|---|
| `wifi` | fragt SSID und Passwort ab, speichert sie und verbindet neu (leeres Passwort = offenes Netz) |
| `otapw` | Passwort für den LAN-Upload aus der IDE setzen (leer = keins), danach Neustart |
| `update` | sofort nach einem Internet-Update suchen |
| `info` | Version, Signatur aktiv/aus, Speicher, WLAN, Uhrzeit mit Zeitquelle, offene Türchen, nächste Update-Prüfung |
| `reboot` | Neustart |
| alles andere | Hilfe |

Außerdem schreibt die Firmware ihre Arbeit mit, z. B.:

```
[ADV]  5 Tuerchen offen (Saison 2026)
[ZEIT] von Hand gestellt: 24.12.2026 18:30, NTP aus
[ADV]  gespeichert: 6 Tuerchen offen
```

## Dateien im LittleFS

| Datei | Inhalt |
|---|---|
| `/config.txt` | WLAN-Zugangsdaten und OTA-Passwort |
| `/advent.txt` | offene Türchen und Jahr, siehe [Kalenderstand](#kalenderstand) |
| `/ota_target.txt` | Zielversion eines laufenden Internet-Updates, Schutz vor Update-Schleifen, siehe [OTA](ota.md#versionslogik) |
| `/config.tmp`, `/advent.tmp` | nur kurz beim Speichern, werden danach umbenannt |
| `firmware.bin` | neues Image während eines Updates (vom Core angelegt) |
| `otacommand.bin` | Auftrag an den OTA-Bootloader (vom Core angelegt) |

Das LittleFS formatiert sich beim allerersten Start selbst. Fehlt es, weil im Werkzeuge-Menü eine
Flash-Aufteilung ohne Dateisystem gewählt ist, zeigt die Weihnachtsuhr einen Hinweis, und die
Türchen lassen sich zwar öffnen, aber nicht speichern.
