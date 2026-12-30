# Adventskalender – digitaler Adventskalender mit Weihnachtsuhr auf dem Raspberry Pi Pico 2 W

Ein digitaler **Adventskalender** auf dem **Raspberry Pi Pico 2 W** mit einem **1,3"-OLED**
(SH1106, 128 × 64, I2C). Das Datum kommt per **NTP** aus dem Internet; jeden Tag im Dezember lässt
sich mit einem Druck auf den **Drehknopf** ein neues Türchen öffnen. Dazu gibt es eine
**Weihnachtsuhr** mit Schneefall, Kaminfeuer, Polarlicht oder Silvesterfeuerwerk, einen **kleinen Planeten**, auf dem eine
Zivilisation von 100 v. Chr. bis heute wächst, und eine **Temperaturanzeige** mit einem
**BMP280/BME280**. Neue Firmware kommt **ohne USB-Kabel** auf den Pico: aus der Arduino-IDE übers
WLAN oder automatisch aus GitHub-Releases, in beiden Fällen nur mit gültiger **RSA-Signatur**.

> **Spoiler:** Der Quelltext zeigt, was hinter den Türchen steckt. Während des Advents 2026 lagen hier
> deshalb nur die Releases. In dieser Dokumentation stehen die Überraschungen weiterhin nicht.

Fertige Firmware liegt unter [Releases](https://github.com/Neon153/adventskalender/releases); dort
sucht der Pico auch nach Updates.

![Weihnachtsuhr mit Schnee, Kaminfeuer und ein Türchen, das aufgeht](docs/images/animation.gif)

## Funktionen

- **Adventskalender mit 24 Türchen:** Im Dezember ist Türchen N ab dem N. dran. Ein kurzer Druck
  öffnet es mit einer kleinen Animation, dahinter steckt eine Überraschung. Zukünftige Türchen
  zeigen nur ihre Nummer und wie viele Tage es noch dauert. Geöffnete Türchen bleiben über Neustarts
  und Updates hinweg offen; im nächsten Dezember schließen sie sich von selbst.
- **Weihnachtsuhr:** Datum und Uhrzeit, dahinter fallender Schnee, der über 12 Stunden kleine
  Schneehügel bildet. Drehen schaltet reihum auf ein **Kaminfeuer**, ein **Polarlicht** über
  Bergen und **Silvester**: An Neujahr um 0:00 Uhr steigen dort Raketen auf. Die zuletzt gewählte Ansicht bleibt nach einem Neustart erhalten. Ist das heutige Türchen
  noch zu, zeigt die Uhr oben rechts ein kleines Geschenk mit seiner Nummer.
- **Kleiner Planet:** eine Welt mit Tag und Nacht, Wetter, Jahreszeiten, Pflanzen und Tieren. Vier
  Orte entwickeln sich in 30 Tagen von der Eisenzeit bis heute, auch wenn man nicht hinschaut oder
  der Pico aus ist. Eingreifen geht mit Regen, Sonne, Land, Samen, Wind und Ideen; ein Zeitraffer
  zeigt die ganze Geschichte in 5 Minuten bis 1 Stunde. Spielbar ab dem 24.12.2026.
- **Temperatur:** Temperatur, Luftdruck mit Trend und, mit einem BME280, Luftfeuchte. Dazu ein
  Hinweis zum Raumklima und der Verlauf von Temperatur und Luftdruck über 24 Stunden.
- **Menü per Drehknopf:** lang drücken öffnet das Menü, drehen wählt, kurz drücken bestätigt.
- **Einstellungen:** Datum und Uhrzeit von Hand stellen, Zeitquelle Internet/Hand, WLAN wechseln,
  Kalender zurücksetzen, Info zu WLAN und Firmware, sofort nach Updates suchen.
- **WLAN am Gerät wechseln:** Netze suchen, Passwort mit dem Drehknopf eingeben. Klappt die
  Verbindung nicht, bleibt das bisherige WLAN; gespeichert wird nur, was funktioniert.
- **Uhrzeit per NTP** (`de.pool.ntp.org`, `ptbtime1.ptb.de`) mit **MEZ/MESZ und automatischer
  Sommerzeit**
- **Internet-Update:** Der Pico prüft nach dem Verbinden und dann alle 6 Stunden das neueste
  GitHub-Release, lädt `firmware.bin`, prüft die Signatur und startet neu. Keine Portfreigabe im
  Router nötig.
- **LAN-Upload** direkt aus der Arduino-IDE über den Netzwerkport `pico2w-uhr`
- **Keine Zugangsdaten im Programm:** WLAN-Name und Passwort liegen im Dateisystem des Pico.
  Die Firmware kann deshalb öffentlich als Release liegen.
- **Anzeige läuft immer weiter:** WLAN, Dateisystem und Updates laufen auf Kern 0; Display,
  Sensor, Drehknopf und Bedienung auf Kern 1.
- **Notfall-Updates kommen an:** Ein Watchdog überwacht beide Kerne. Stürzt die Anzeige dreimal
  in Folge ab, wartet der Pico im Wartungsmodus auf ein Update und sucht alle 10 Minuten danach.

| Türchen | Überraschung | Kaminfeuer |
|---|---|---|
| ![Heutiges Türchen](docs/images/tuerchen.png) | ![Geöffnetes Türchen](docs/images/ueberraschung.png) | ![Weihnachtsuhr mit Kaminfeuer](docs/images/kamin.png) |
| **Menü** | **Temperatur** | **Verlauf** |
| ![Menü](docs/images/menue.png) | ![Temperatur](docs/images/temperatur.png) | ![Luftdruck über 24 Stunden](docs/images/verlauf-luftdruck.png) |
| **Planet: Römerzeit** | **Planet: Mittelalter** | **Planet: heute** |
| ![Römische Siedlung](docs/images/planet-roemer.png) | ![Dom und Burg](docs/images/planet-mittelalter.png) | ![Hochhaus, Fernsehturm und Glasturm](docs/images/planet-heute.png) |

## Systemüberblick

```mermaid
flowchart LR
    NTP["NTP-Server<br/>de.pool.ntp.org<br/>ptbtime1.ptb.de"] -- "Datum und Uhrzeit" --> PICO
    GH["GitHub-Releases<br/>firmware.bin, signiert"] -- "HTTPS, alle 6 h" --> PICO
    IDE["Arduino-IDE<br/>Netzwerkport"] -- "LAN-Upload, Port 2040" --> PICO
    PICO["Raspberry Pi Pico 2 W<br/>Firmware adventskalender"]
    PICO -- "I2C, GP0/GP1" --> OLED["OLED 1,3 Zoll<br/>SH1106"]
    PICO -- "I2C, GP0/GP1" --> BME["BMP280 / BME280"]
    ENC["Drehknopf KY-040<br/>drehen, drücken"] -- "CLK, DT, SW" --> PICO
    PICO --- FS["LittleFS<br/>WLAN-Daten, offene Türchen,<br/>kleiner Planet"]
```

## Projektstruktur

```
adventskalender.ino        Firmware (Arduino-Sketch)
planet.h, planet_*         Kleiner Planet: Zeichnen, Rechenmodell, Ablauf (gehören zum Sketch)
private.key, public.key    Signaturschlüssel, NICHT im Repository (siehe docs/ota.md)
tools/
  platform.local.txt       Ergänzung für den Pico-Core: signierte Netzwerk-Uploads, firmware.bin
docs/                      Ausführliche Dokumentation
hardware/                  Platine (KiCad, Fertigungsdaten, Generator) und Gehäuse (OpenSCAD, STL),
                           siehe docs/platine.md und docs/gehaeuse.md
```

Der Projektordner ist selbst der Sketch-Ordner. Die Arduino-IDE verlangt, dass der Ordner so
heißt wie der Sketch, also `adventskalender/`. Die Ordner `docs/`, `tools/` und `hardware/` stören
beim Kompilieren nicht; die IDE übersetzt nur die Dateien im Hauptordner.

## Schnellstart

1. **Hardware anschließen.** Siehe [docs/hardware.md](docs/hardware.md). Alle Module an **3V3**,
   nicht an 5 V.
2. **Arduino-IDE einrichten:** Boardpaket *Raspberry Pi Pico/RP2040/RP2350* von Earle F. Philhower
   (Boardverwalter-URL
   `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`),
   Bibliothek **U8g2** über den Bibliotheksverwalter.
3. **Werkzeuge-Menü einstellen:**
   - Board: *Raspberry Pi Pico 2W*
   - Flash Size: **4MB (Sketch: 2MB, FS: 2MB)** (ohne Dateisystem kein OTA und kein Speicher für
     die Türchen)
   - WiFi Region: **Germany**
4. **Signaturschlüssel erzeugen** im Sketch-Ordner `adventskalender/`:
   ```bash
   openssl genrsa -out private.key 2048
   openssl rsa -in private.key -pubout -out public.key
   ```
   `private.key` sichern und **nie** hochladen. Wer schon Schlüssel hat, kopiert die vorhandenen in
   den Ordner, statt neue zu erzeugen. Danach `tools/platform.local.txt` in den Ordner des Cores
   kopieren, siehe [docs/ota.md](docs/ota.md#signatur).
5. **Erster Upload per USB:** BOOTSEL gedrückt halten, Pico einstecken, Port *UF2 Board* wählen,
   hochladen.
6. **WLAN einrichten:** am Gerät lang drücken, *Einstellungen → WLAN → Netz suchen*, Netz wählen,
   Passwort eingeben, siehe [Bedienung](docs/bedienung.md#wlan). Alternativ im seriellen Monitor
   (115200 Baud, „Neue Zeile“) `wifi` eingeben. Nach wenigen Sekunden zeigt die Weihnachtsuhr
   Datum und Uhrzeit. Ohne WLAN lässt sich die Uhrzeit auch unter
   *Einstellungen → Datum & Uhrzeit* stellen.

Unter Linux braucht der Benutzer Zugriff auf den seriellen Port:
`sudo usermod -aG dialout $USER`, danach neu anmelden.

**Ab jetzt ohne Kabel:** Neue Versionen über *Werkzeuge → Port → pico2w-uhr* hochladen oder als
Release in `Neon153/adventskalender` veröffentlichen, siehe [docs/ota.md](docs/ota.md#ein-release-veröffentlichen).

## Dokumentation

| Dokument | Inhalt |
|---|---|
| [Bedienung](docs/bedienung.md) | Drehknopf, Menü, Weihnachtsuhr, Adventskalender, Kleiner Planet, Temperatur, Einstellungen, WLAN am Gerät, Türchen vor Dezember testen |
| [Überraschungen einbauen](docs/ueberraschungen.md) | Was hinter den Türchen steckt: Zeichenfläche, Text, Pixelgrafik, Animation, Beispiele |
| [Hardware](docs/hardware.md) | Teile, Verdrahtung, Display-Controller, BMP280 vs. BME280, Drehknopf, Gehäuse |
| [Platine](docs/platine.md) | Eigene Leiterplatte in KiCad: Frontplatte oder kompakt, Pico aufgelötet oder gesteckt, oder ganz klein mit dem RP2350A direkt auf der Platine; Bestellung bei JLCPCB |
| [Gehäuse](docs/gehaeuse.md) | 3D-Druck-Gehäuse für die vier Platinen mit Pico: Drucken, Schrauben, Zusammenbau, Anpassen in OpenSCAD |
| [Firmware](docs/firmware.md) | Aufteilung auf die Kerne, Bildschirme, Animationen, Kalenderlogik, Zeit, WLAN, Sensor, Konfiguration |
| [OTA-Updates](docs/ota.md) | Signatur und Schlüssel, Release veröffentlichen, Versionslogik, Notfall-Patch, Umzug in ein neues Repository, Sicherheit |
| [Fehlersuche](docs/fehlersuche.md) | Typische Fehlerbilder bei Build, Upload, Display, Bedienung, Kalender, Uhrzeit, OTA und Sensor |
| [Entstehung (Prompts)](docs/prompts.md) | Die Prompts, mit denen das Projekt zusammen mit Claude entstanden ist, und was jeweils dabei herauskam |

## Projektstatus

- Der Quelltext entspricht Release `v4` und kompiliert mit dem arduino-pico-Core 6.5.0 für den Pico 2 W: 749 KB Flash,
  145 KB statischer RAM von 512 KB. Geprüft mit demselben Prototyp-Generator, den die
  Arduino-IDE 1.8 verwendet.
- **Am PC getestet:** Kalenderlogik, Datumseditor, Schneehöhe, Verlauf, Drucktrend und die
  Tastenerkennung kurz/lang (47 Prüfungen), dazu die Bedienabläufe durch Menü, Türchen,
  Zurücksetzen, Uhrzeit stellen, WLAN-Liste und Texteingabe (71 Prüfungen). Die Umrechnung der von Hand gestellten Zeit
  inklusive Sommerzeit ist gegen eine unabhängige Rechnung geprüft.
- **Kleiner Planet, am PC getestet:** Der komplette Sketch lief mit nachgebildeter Uhr, Flash und
  Drehknopf: Menü, Türchen, Speichern, Neustart, beschädigte Datei, Absturzschutz, eine Woche
  Dauerbetrieb und zufällige Bedienung. Auf dem Pico ist er noch nicht gelaufen; die Bildrate dort
  ist nur geschätzt.
- **Auf der Hardware getestet** (mit der Vorgängerversion, der NTP-Uhr): Uhrzeit per NTP, signierte
  Firmware, ein Internet-Update über GitHub-Releases.
- **Noch nicht auf Hardware getestet:** alles, was mit dem Adventskalender neu dazugekommen ist
  (Menü, Taster, Türchen, Animationen, Temperaturseite, Uhrzeit von Hand, WLAN-Suche und
  -Wechsel am Gerät), außerdem LAN-Upload,
  BMP280/BME280 und Drehknopf. Die Umrechnung der Sensorwerte ist gegen das Rechenbeispiel im
  Bosch-Datenblatt geprüft (25,08 °C, 100 653 Pa).
- Hinter allen 24 Türchen steckt eine Überraschung, siehe
  [docs/ueberraschungen.md](docs/ueberraschungen.md).
- Die Display-Bilder in dieser Dokumentation sind mit dem Zeichencode der Firmware und der
  U8g2-Bibliothek am PC gerendert, keine Fotos.
- **Platine:** fünf KiCad-Projekte (vier mit dem Pico 2 W, eins mit dem RP2350A direkt auf der
  Platine), geroutet und ohne Fehler im DRC, aber noch nicht gefertigt, siehe
  [docs/platine.md](docs/platine.md).
- **Gehäuse:** vier Gehäuse zum Drucken, gegen die Bauteilmaße der Platinen auf Kollisionen geprüft,
  aber noch nicht gedruckt, siehe [docs/gehaeuse.md](docs/gehaeuse.md).
- Das Repository hat noch keine Lizenz.
