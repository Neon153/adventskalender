# Entstehung des Projekts – die Prompts

Code und Dokumentation dieses Projekts sind im Dialog mit **Claude** (Anthropic, Modell Claude Opus 5.5)
entstanden. Diese Seite hält fest, welche Prompts dazu geführt haben und was jeweils dabei herauskam.

Die Prompts stehen hier **wörtlich**, einschließlich Tippfehlern, weil genau diese Formulierungen
zum Ergebnis geführt haben. Persönliche Angaben (Dateipfade, WLAN-Name, IP-Adresse, eine private
Bemerkung) sind durch `[…]` ersetzt, Screenshots und Fotos in eckigen Klammern beschrieben. Claudes Antworten sind nicht abgedruckt; ihr Ergebnis ist der
Code und die Dokumentation in diesem Repository. Zu jedem Schritt steht, welche Entscheidungen
Claude getroffen hat, ohne dass sie im Prompt verlangt waren, und welche Fehler später korrigiert
wurden. Diese Punkte sollte man kennen, wenn man den Code verändert.

## Übersicht

| # | Datum | Prompt (Kurzform) | Ergebnis |
|---|---|---|---|
| 1 | 21.11.2026 | NTP-Uhr für Pico 2 W mit 1,3"-I2C-Display | erste Version des Sketches |
| 2 | 21.11.2026 | OTA-Updates übers Internet | Signatur, LAN-Upload, Internet-Update, WLAN-Daten im LittleFS, `platform.local.txt` |
| 3 | 21.11.2026 | Anleitung Schritt für Schritt, kurz | Kurzanleitung, später Grundlage für [ota.md](ota.md) |
| 4 | 21.11.2026 | Kompilierfehler der IDE 1.8 | `UiLock` statt Template |
| 5 | 21.11.2026 | Fragen zu Dateien, Port und Build-Ausgabe | Sketch unter eigenem Namen, Port-Rechte, `firmware.bin` im Sketch-Ordner |
| 6 | 21.11.2026 | Fragen zum GitHub-Release | Version aus dem Release-Tag statt `version.txt` |
| 7 | 21.11.2026 | Update bleibt bei 100 % hängen | robuster I2C-Bus, eigener Download statt `httpUpdate` |
| 8 | 21.11.2026 | Eigenes Startbild wird ignoriert | Erklärung Versionslogik und U8g2-Grundlagen |
| 9 | 22.11.2026 | BMP280, Drehgeber, drei Bildschirme | Sensor-Treiber, Drehgeber, Klima- und Tulpen-Seite |
| 10 | 23.11.2026 | Doku für GitHub | `README.md`, `docs/`, Display-Bilder |
| 11 | 23.11.2026 | Push klappt nicht | zwei getrennte Git-Historien zusammengeführt |
| 12 | 23.11.2026 | Gehäusekonzept, dann hochkant | Anordnung von Display, Drehknopf, Sensor und USB-C, siehe [hardware.md](hardware.md#gehäuse-konzept) |
| 13 | 23.11.2026 | Adventskalender mit Menü | Menü, Weihnachtsuhr mit Schnee und Kamin, 24 Türchen, Temperaturseite, Einstellungen |
| 14 | 23.11.2026 | Neuer Sketch, neues Repository | Umzug nach `adventskalender/` und `Neon153/Adventskalender` |
| 15 | 23.11.2026 | Doku zum Adventskalender | diese Fassung der Dokumentation |
| 16 | 23.11.2026 | Überraschungen 1–10 | neun Motive eingebaut, eines folgt |
| 17 | 26.11.2026 | WLAN am Gerät | Netze suchen, Passwort per Drehknopf, sicherer Wechsel |
| 18 | 26.11.2026 | Richtiges Passwort scheitert, Suche unvollständig | Warten auf DHCP, Fehlergrund vom Treiber, Suche in drei Durchgängen |
| 19 | 29.11.2026 | Überraschungen 6 und 11–16 | sieben Motive, zwei davon zum Mitmachen |
| 20 | 29.11.2026 | Überraschungen 17–24 | acht Motive, eines nach einem Foto, eines zum Mitmachen |
| 21 | 29.11.2026 | Repository neu aufbauen | Repository enthält nur noch README und Releases, Quelltext bleibt lokal |
| 22 | 29.11.2026 | Dritte Weihnachtsuhr | Polarlicht, Umschalten reihum, Ansicht wird gespeichert |
| 23–28 | Dezember 2026 | Review, Flash-Verschleiß, Platinen, Gehäuse | siehe die Abschnitte unten |
| 29 | Dezember 2026 | Kleine Welt für nach der Adventszeit | Simulator am PC, in mehreren Anläufen |
| 30 | 22.12.2026 | Die Welt in die Firmware | Menüpunkt „Kleiner Planet“, `FW_VERSION` 21 |
| 31 | 22.12.2026 | Zeitsperre und Silvesteruhr | Planet erst ab dem 24.12., `FW_VERSION` 22; Silvesteruhr zuerst als Bild |
| 32 | 22.12.2026 | Silvesteruhr mit den Bergen der Polarlicht-Uhr | vierte Ansicht der Weihnachtsuhr, `FW_VERSION` 23 |
| 33 | 30.12.2026 | Alle Projektdaten auf GitHub | Quelltext, Doku und Hardware im öffentlichen Repository, `FW_VERSION` 4 wie das Release |

---

## 1. Die Uhr

> Schreibe mir für den Raspberry pico 2 W der bei mir über die Arduino IDE Programmiert wird ein
> Programm das über das Internet die Zeit holt und diese Anschsließend asuf dem Display das über I2C
> angebunden ist anzeigt. Das Display ist ein 1,3 IIC Display

**Ergebnis:** der erste Sketch: WLAN, Zeit per SNTP, Anzeige mit U8g2.

**Wie die Vorgabe hinterfragt wurde:** „1,3 IIC Display“ nennt keinen Controller. Claude ist davon
ausgegangen, dass es ein **SH1106** ist, wie bei fast allen 1,3"-Modulen, und hat die Umstellung
auf SSD1306 als Schalter eingebaut. Viele Anleitungen verwenden für diese Displays den
SSD1306-Treiber und bekommen dann ein verschobenes Bild. Siehe [hardware.md](hardware.md#display-sh1106-statt-ssd1306).

**Entscheidungen von Claude:**
- **arduino-pico-Core** von Earle Philhower, weil nur er den Pico 2 W in der Arduino-IDE unterstützt.
- **SNTP von lwIP direkt** statt `NTP.begin()` des Cores. Im Quelltext des Cores fiel auf, dass
  `NTP.begin()` den Servernamen nur einmal auflöst und bei einem DNS-Fehler trotzdem als
  gestartet gilt.
- **Zeitzone MEZ/MESZ mit automatischer Sommerzeit** über einen POSIX-TZ-String.
- **Display auf dem zweiten Kern**, damit die Uhr während eines WLAN-Reconnects weitertickt.
  `WiFi.begin()` blockiert bis zu etwa 30 s.

**Prüfung:** mit arduino-cli für den Pico 2 W kompiliert; die Displayausgabe mit den echten
U8g2-Fonts am PC gerendert, um Überlappungen auszuschließen.

## 2. OTA-Updates

> Ich würde gerne Over the Air Updates realisieren schreibe mir passenden Code dafür das ich den
> Raspberry nicht immer an den PC anschließen muss sondern das übers Internet machen kann

**Ergebnis:** LAN-Upload aus der IDE (ArduinoOTA), Internet-Update aus GitHub-Releases,
signierte Firmware, WLAN-Zugangsdaten im LittleFS mit seriellen Befehlen zur Einrichtung,
`tools/platform.local.txt`.

**Wie die Vorgabe hinterfragt wurde:**
- „Übers Internet“ hätte man auch mit einer Portfreigabe für den Upload-Dienst der IDE lösen
  können. Der ist aber nur mit MD5 geschützt und für das lokale Netz gedacht. Claude hat stattdessen
  ein **Pull-Verfahren** gebaut: Der Pico holt sich Updates selbst, im Router muss nichts
  freigegeben werden.
- Eine öffentlich abgelegte Firmware enthält alles, was im Sketch steht, **auch das
  WLAN-Passwort** im Klartext. Deshalb stehen die Zugangsdaten seitdem im LittleFS des Pico statt
  im Programm.

**Entscheidungen von Claude:**
- **RSA-Signatur** für beide Update-Wege. Dadurch ist es vertretbar, die HTTPS-Verbindung ohne
  Zertifikatsprüfung aufzubauen.
- **`platform.local.txt`**, weil der Netzwerk-Upload der IDE die unsignierte `.bin` schickt. Das
  hat Claude in der `platform.txt` des Cores nachgesehen und den Ersatz mit echten Schlüsseln
  getestet: Die `.bin` ist danach signiert, die Signatur mit openssl verifiziert, und ohne
  Schlüssel bleibt alles unverändert.
- **Schutz vor Update-Schleifen** über `/ota_target.txt`.
- **Fortschrittsbalken** auf dem Display.

**Fehler, später korrigiert:**
- Die erste OTA-Version enthielt eine Template-Funktion, an der die IDE 1.8 scheiterte (Schritt 4).
  Claudes Testbuild hatte den Prototyp-Generator der IDE nicht mit ausgeführt.
- Die Anleitung nannte einen `build/`-Ordner mit einer `.bin` nach dem Exportieren. Die IDE 1.8
  legt dort aber nur eine `.uf2` ab (Schritt 5).
- Die Version stand zunächst in einer eigenen `version.txt` im Release (Schritt 6).
- Das Internet-Update nutzte `httpUpdate` des Cores und blieb nach dem Download hängen (Schritt 7).

## 3. Kurzanleitung

> Kannst du nochmal die Anleitung was zu tun ist sauber schritt für schritt aufschreiben, […] kann
> gerade keine langen texte lesen

**Ergebnis:** die Einrichtung in kurzen nummerierten Schritten: einmal einrichten, Update im
Heimnetz, Update übers Internet. In ausführlicher Form steht das jetzt im README und in
[ota.md](ota.md#ein-release-veröffentlichen).

## 4. Kompilierfehler

> ```
> Arduino: 1.8.19 (Linux), Board: "Raspberry Pi Pico 2W, 4MB (Sketch: 2MB, FS: 2MB), […]"
>
> Enabling binary signing
> wlan-zeit:259:13: error: variable or field 'uiEdit' declared void
> […]
> ```

**Ergebnis:** `UiLock` (RAII-Sperre) statt der Template-Funktion `uiEdit`.

**Ursache:** Die Arduino-IDE erzeugt für jede Funktion in einer `.ino` automatisch einen
Prototyp. Bei Templates lässt sie die Zeile `template <typename F>` weg, der Prototyp verweist dann
auf einen unbekannten Typ `F`.

**Prüfung:** Claude hat den Prototyp-Generator der IDE (Arduinos ctags-Variante) aus dem Quelltext
gebaut, den Fehler damit exakt nachgestellt und die Korrektur mit demselben Werkzeug kompiliert.
Seitdem wird jeder Stand so geprüft.

## 5. Dateien, Port und Build-Ausgabe

> warum immer zwei .ino datein

> Fehler beim Öffnen des seriellen Ports '/dev/ttyS4'. Schauen Sie in die Dokumentation unter
> http://playground.arduino.cc/Linux/All#Permission

> es ist keine bin und es ist gibt auch kein build ordner sondern es ist eine .uf2 datei im
> projektordner

**Ergebnis:**
- Zwei `.ino`-Dateien: Claude hatte den Sketch unter einem anderen Namen geliefert als dem des
  Sketch-Ordners. Die IDE fügt alle `.ino` eines Ordners zusammen. Seitdem heißt die Datei
  `wlan-zeit.ino`.
- `/dev/ttyS4` ist eine serielle Schnittstelle des PCs, nicht der Pico. Dazu die Rechte für die
  Gruppe `dialout` und die Freigaben für die Snap-Version der IDE.
- Die IDE 1.8 exportiert laut `platform.txt` des Cores nur die `.uf2`. `platform.local.txt` legt
  seitdem bei jedem signierten Build `firmware.bin` direkt in den Sketch-Ordner.

## 6. GitHub-Release

> also auf github muss die firmware.bin und die version.txt datei ist das richtig

> […] Das verstehe ich nicht mein Projektverzeichhnis hat nichmal soo viele datein

> was war mit den schlüsseln?

> hat er sich das automatisch geholt also die public.key, weil ich niergends die datei angfügt

> ich seh kein realse

> bei der txt datei kann man nicht im realse uploaden irgendwie lässt er nur bin zu

> Nein Github kann keine .txt datein obwohl was drin steht

> Wann holt er sich das immer von Github also die neuste bin

**Ergebnis:**
- Erklärung, dass ein Release ein eigener Bereich mit Anhängen ist und kein Ordner im Repository,
  und dass ein leeres Repository erst eine Datei braucht, bevor es Releases gibt.
- Die Versionsnummer kommt seitdem aus dem **Release-Tag** (`v6` → 6) über die GitHub-API. Ins
  Release gehört nur noch `firmware.bin`.

**Wie das entschieden wurde:** Claude hielt die Upload-Probleme zuerst für eine leere Datei. Statt
weiter zu suchen, wurde `version.txt` ganz abgeschafft. Das spart einen Schritt pro Release und
schließt Abweichungen zwischen Tag und Datei aus.

## 7. Update bleibt hängen

> Der Update Blaken ist seit einer minute auf 100% nichts passiert was jetzt

> check nochmal dein code, weil er bekommts ja offensichtlich gedownloaded

> Also er hängt bei signatur prüfen, müssen die zwei keys wirklich nur im Projektordner liegen oder
> muss denen noch was passierne

> ```
> Pico2W_NTP_Uhr v3, Signatur aktiv
> […]
> [OTA]  neuestes Release: Tag "v4"
> [OTA]  installiert v3, verfuegbar v4
> [OTA]  Lade https://github.com/Neon153/Pico2W-NTP-Uhr/releases/latest/download/firmware.bin
> [OTA]  Download komplett, pruefe Signatur ...
> ```

> Es hat geklappt was hast du jetzt geändert

> Es hat genau einmal funktioniert jetzt wollte ich testweise nach dem erfolgreichen uodate nochmal
> eins anstoßen jetzt hängts schon wieder

**Ergebnis:**
- **Robuster I2C-Bus:** längerer Timeout mit Bus-Reset, Display vor jedem Neustart anhalten,
  blockierten Bus beim Start freigeben. Siehe [firmware.md](firmware.md#robuster-i2c-bus).
- **Eigener Download** (`downloadFirmware()`) statt `httpUpdate`: Verbindung vor der
  Signaturprüfung schließen, jeden Schritt protokollieren. Siehe
  [ota.md](ota.md#warum-kein-httpupdate).

**Wie die Ursache eingegrenzt wurde:** Das Log zeigte, dass der Pico bereits v3 lief, obwohl das
Update auf v3 vorher „gehangen“ hatte. Die Prüfung war also durchgelaufen, und der Fehler lag bei
oder nach der Signaturprüfung. Das „hängt schon wieder“ im letzten Prompt kam daher, dass Release
v4 noch mit dem alten Code gebaut war: Für ein Update zählt der Code, der auf dem Pico läuft.

**Offen:** Die genaue Ursache des Hängers ist nicht nachgewiesen. Die Erklärung mit dem
Thunk-Stack ist die wahrscheinlichste, aber nicht gemessen.

## 8. Eigenes Startbild

> ```cpp
> void setup1() {
>   […]
>   u8g2.clearBuffer();
>   startScreen(u8g2);
>   u8g2.sendBuffer();
>   delay(500);
> ```
>
> Warum wird meine funktion komplett ignoriert

> brauch man sonst noch was oder ist der font das einzige

**Ergebnis:** drei mögliche Ursachen. Die wahrscheinlichste: Der Testbuild hatte eine kleinere
`FW_VERSION` als das neueste Release, und der Pico hat sich 30 s nach dem Start das Release ohne
Startbild geholt. Dazu die U8g2-Grundlagen: Font setzen, y-Koordinate ist die Grundlinie, Umlaute
nur mit `_tf`-Fonts, XBM-Format für Bilder. Das Startbild ist seitdem fester Teil des Sketches.

## 9. Sensor, Drehgeber und drei Bildschirme

> Ich hab jetzt noch ein BMP280 hinzugefügt, und ein Poti mit CLK, SW, DT als Pins ich hab SW und
> DT an einen ADC Pin vom Pico. Ich möchte das durch drehen des Potis zwischen ein Bildschirm
> Uhrzeit und ein Bildschirm Temperatur, Luftfeuchtigkeit, und druck. Und noch ein dritter
> Bildschirm der eine Tuple anzeigt als Grafik

> Der Code für OTA ist noch drin oder

**Ergebnis:** eigener Treiber für BMP280/BME280, Drehgeber per Interrupt, drei Seiten mit
Seitenpunkten, Tulpen-Grafik.

**Wie die Vorgabe hinterfragt wurde:**
- Ein Bauteil mit CLK, DT und SW ist kein Potentiometer, sondern ein **Drehgeber**. Er liefert
  zwei digitale Signale, deshalb muss auch CLK angeschlossen sein. Die ADC-Pins funktionieren
  trotzdem, weil sie auch normale GPIOs sind.
- Der **BMP280 misst keine Luftfeuchte**. Die Firmware liest deshalb die Chip-ID und zeigt die
  Feuchte nur bei einem BME280 an.
- „Tuple“ hat Claude als **Tulpe** gelesen.

**Entscheidungen von Claude:**
- **Eigener Sensor-Treiber** statt einer Bibliothek, damit BMP280 und BME280 ohne zusätzliche
  Installation funktionieren. Die Umrechnungsformeln aus dem Datenblatt wurden am PC gegen das
  Rechenbeispiel im Datenblatt getestet.
- **Sensor und Drehgeber auf Kern 1**, damit nur ein Kern den I2C-Bus benutzt.
- **Quadratur-Tabelle und Hysterese** gegen Prellen beim Drehgeber.
- **`ALTITUDE_M`** für den Luftdruck auf Meereshöhe, weil der absolute Druck sonst nicht zum
  Wetterbericht passt.
- **Tulpen-Grafik** aus Ellipsen, Dreiecken und Linien, in zwei Runden am PC gerendert und
  nachgebessert.

**Offen:** Sensor, Drehgeber und die neuen Seiten sind noch nicht auf der Hardware bestätigt.

## 10. Erste Fassung der Dokumentation

> Schreibe mir bitte eine Doku für Github orientiere dich dabei an vorherigen Projekte

**Ergebnis:** `README.md`, die Dokumente in `docs/` und die Display-Bilder. Aufbau und Stil folgen
dem Projekt [Arduino-ADC-Plotter](https://github.com/Neon153/arduino-adc-plotter): README mit
Funktionen, Systemdiagramm, Projektstruktur, Schnellstart und Projektstatus, ausführliche
Dokumente in `docs/` und diese Prompt-Seite.

**Entscheidungen von Claude:**
- Die Display-Bilder sind mit dem Zeichencode der Firmware am PC gerendert und als solche
  gekennzeichnet, keine Fotos.
- Im Projektstatus steht getrennt, was auf der Hardware getestet ist und was nur kompiliert.
- Alle Werte in der Doku (Speicherbedarf, Registerwerte, Fehlercodes, Dateinamen) sind gegen den
  Sketch, den Build und den Quelltext des Cores abgeglichen; alle internen Links automatisch
  geprüft.

## 11. Push klappt nicht

> [Screenshot aus VS Code: `git pull` meldet „divergent branches“] ?

> [Screenshot aus VS Code: ein einziger Commit „first commit“, die Doku liegt in einem Unterordner]
> Warum kann ich das nicht pushen

**Ergebnis:** Erklärung und Befehle, um die Doku in den Hauptordner zu holen und die beiden
Historien zusammenzuführen bzw. den lokalen Stand zu übernehmen.

**Ursache:** Auf GitHub gab es bereits Commits (README, Releases), lokal einen neuen Ordner mit
`git init` und eigenem ersten Commit. Zwei Historien ohne gemeinsamen Anfang lassen sich nicht
einfach pushen. Dazu hatte das Entpacken des ZIP-Archivs die Doku in einen Unterordner gelegt,
weil das Archiv mehrere Einträge auf oberster Ebene hatte.

**Gut zu wissen:** Releases und Tags hängen nicht an der Historie des Branches. Ein Force-Push
lässt die Releases und damit die Internet-Updates unberührt.

## 12. Gehäusekonzept

> [Foto: blau durchscheinendes Gehäuse, daneben eine USB-C-Buchse] Erstelle mir ein Konzept zur
> Anordnung von Display und Poti, sowie vom BMP

> Ich glaube es könnte besser passen wenn man, hochkant nimmt anstatt quer wie du. Also oben das
> Display, in der Mitte der Poti, und irgendwo an der Seite der Temperatur Sensor, und das man es
> stellen kann kommt der USB-C Port zur Stromversorgung an einer der langen seiten

**Ergebnis:** ein Konzept mit Bohrmaßen der Front, Innenaufbau mit Verdrahtung und
Lüftungslöchern, zuerst quer, nach dem zweiten Prompt hochkant. Die Kurzfassung steht in
[hardware.md](hardware.md#gehäuse-konzept).

**Wie die Vorgabe hinterfragt wurde:**
- „Irgendwo an der Seite“ für den Sensor: Claude hat ihn **unten** in eine abgetrennte Kammer gelegt,
  weit weg vom Pico. Warme Luft steigt nach oben; oben neben dem Pico hätte er dessen Wärme gemessen.
- Hochkant steht das Gehäuse nur auf der schmalen Seite. Beim Drehen hält es, beim **Drücken** des
  Knopfs kann es nach hinten kippen. Das war beim ersten Prompt noch egal, weil der Taster damals
  keine Funktion hatte.

**Offen:** Die Maße beruhen auf einem geschätzten Gehäuse (190 × 110 × 61 mm). Eine Bohrschablone
1:1 folgt, sobald die echten Maße gemessen sind.

## 13. Der Adventskalender

> Jetzt kommen wir zum eigentlichen Projekt das soll zu einem Digitalen Adventskalender werden.
> Nenne die Datei in adventskalender.ino um. Es soll nun ein kleines Menu geben das man durch
> langes drücken des Buttons beim Potti aufrufen soll. Standard nach dem einschalten vom gerät
> soll die Weihnachtsuhr sein. Anschließend soll im Menü folgende Optionen geben.
> 1. Adventskalender
> 2. Weihnachts Uhr
> 3. Temperatur
> 4. Einstellungen
>
> Bei der Adventskalender sollen es 24 Seiten sein, die über die Uhrzeit bzw. das Datum das wir
> online Abfragen triggern, es soll jeden Tag das Passend fenster angezeigt werden, und der nutzer
> muss zum öffnen einmal kurz den poti drücken. Anschließend erscheint die Überraschung was
> dahinter wird später noch eingebaut. Sonst soll es dem Nutzer möglich sein durch drehen des
> Potis über die Seiten des Adventskalnder zu bewegen bei allen Türchen die noch in der Zukunft
> liegen sollen nur die Zahlen angezeigt werden also bspw. Türchen 12 dann die Zahl 12. Bei allen
> anderen also das aktuelle und die die inder Vergangenheit liegen soll direkt die Überraschung
> anzeigen sofern sie schon geöffnet sind ansoonsten auch wieder nur die Zahl vom Trürchen.
>
> Bei der Weihnachtsuhr soll, das heutige Datum und die Uhrzeit angezeigt werden und eine kleine
> Schneeflocken animation die im hintergrund fällt und dabei soll der Schnee über 12h hinweg so
> langsam auf dem Display ansammeln also kleine Hügel die aber nicht den ganzen Display füllen
> sondern es enstehen über 12h weg nur kleine Schnee hügel oder durch drehen vom Poti soll ein
> Kaminfeuer im Hintergrund brennen.
>
> Bei der Temperatur sollen die Messwerte vom BMP/BME ausgegeben werden ähnlich wie im jetzigen
> Prototyp nur noch bisschen schöner und Nutzer freundlicher.
>
> In den Einstellungen soll es möglich sein das Datum und die Uhrzeit manuell einzustellen. Und den
> Adventskalender zurück zu setzen sprich das alle türchen wieder geschlossen sind.

**Ergebnis:** `adventskalender.ino` mit Menü, Taster kurz/lang, Weihnachtsuhr mit Schnee und
Kaminfeuer, 24 Türchen mit Öffnen-Animation und Speicher im LittleFS, Temperaturseite mit Verlauf,
Einstellungen. Beschrieben in [bedienung.md](bedienung.md) und [firmware.md](firmware.md).

**Wie die Vorgabe hinterfragt wurde:**
- **Verpasste Türchen:** Nach dem Prompt zeigt ein vergangenes, ungeöffnetes Türchen nur seine
  Zahl. Ließe es sich nicht mehr öffnen, wäre ein verpasster Tag für immer verloren. Deshalb lassen
  sich vergangene Türchen nachträglich öffnen.
- **Lücken im Kalender:** Vom 25. bis 31. Dezember sind alle 24 Türchen dran, von Januar bis
  November keins. Im nächsten Dezember schließen sich alle von selbst.
- **Schnee nach 12 Stunden:** Der Prompt sagt nicht, was danach passiert. Der Schnee schmilzt um 0
  und 12 Uhr und wächst neu. Die Höhe hängt an der Uhrzeit und stimmt so auch nach einem Neustart.
- **Kaminfeuer „im Hintergrund“:** Hinter der großen Uhr blieben dafür knapp 20 Pixel Höhe, das
  ergab nur einen flachen Streifen. Im Kaminmodus wird die Uhr deshalb kleiner, und der Kamin
  bekommt die untere Hälfte.
- **Uhrzeit von Hand:** NTP würde die gestellte Zeit bei der nächsten Abfrage überschreiben. Deshalb
  ruht NTP, bis die Zeitquelle zurückgestellt wird oder der Pico neu startet. Ohne Uhr mit Batterie
  ist die gestellte Zeit nach einem Stromausfall ohnehin weg.
- **BMP280:** misst weiterhin keine Feuchte. Die Temperaturseite zeigt sie nur mit einem BME280.

**Entscheidungen von Claude, nicht im Prompt verlangt:**
- Kurz drücken auf der Weihnachtsuhr springt zum heutigen Türchen; ist es noch zu, zeigt die Uhr
  ein kleines Geschenk mit der Nummer.
- Menü und Einstellungen kehren nach 60 s ohne Bedienung zur Uhr zurück.
- Temperaturseite mit Verlauf über 24 Stunden, Drucktrend, Hinweis zum Raumklima und einer
  Korrektur `TEMP_OFFSET_C` für den Einbau im Gehäuse.
- In den Einstellungen zusätzlich *Info* und *Update suchen*.
- `drawAscii()` für Pixelgrafiken aus Textzeilen, als Werkzeug für die späteren Überraschungen.
- Die Tulpen-Seite ist entfallen; die Grafik ließe sich als Überraschung wiederverwenden.

**Prüfung:**
- Kompiliert mit dem Prototyp-Generator der IDE 1.8, ohne Warnungen.
- Kalenderlogik, Datumseditor, Schneehöhe, Verlauf und Tastenerkennung am PC mit 47 Prüfungen
  getestet, die Bedienabläufe mit 36 weiteren. Die Umrechnung der gestellten Zeit inklusive
  Sommerzeit ist gegen eine unabhängige Rechnung geprüft.
- Alle Bildschirme am PC gerendert. Dabei fiel auf, dass das erste Kaminfeuer als Punktraster nur
  wie Rauschen aussah. Es wurde durch gezeichnete Flammen ersetzt, bevor es auf den Pico kam.

**Offen:** Nichts davon ist bisher auf der Hardware getestet.

## 14. Neuer Sketch und neues Repository

> Erkläre mir kurz die Schritte die ich unternehmen muss um ein neues Sketch zu machen

> Kann ich auch einfach nur sagen copy paste und dann umbennen

> das ota ist noch drin ooder

> kann ich das von einem neuen Repo aus machen

**Ergebnis:**
- Sketch-Ordner kopieren, in `adventskalender` umbenennen, die `.ino` darin ebenso. Die
  Schlüssel kommen mit, der versteckte `.git`-Ordner auch. Er zeigt danach noch auf das alte
  Repository.
- Umzug in ein neues Repository: `UPDATE_REPO` ändern, `git remote set-url`, einmal per USB oder
  LAN flashen, Versionsnummern weiterzählen. Siehe [ota.md](ota.md#umzug-in-ein-neues-repository).

**Wie die Vorgabe hinterfragt wurde:** Ein neues Repository allein reicht nicht. Der Pico fragt das
Repository ab, das in der **laufenden** Firmware steht. Ein Release im neuen Repository mit `v1`
wäre außerdem kleiner als die installierte Version 10 und würde ignoriert. Auch ein Umbenennen des
alten Repositorys hilft nicht ohne neuen Upload: Die Versionsabfrage folgt keinen Weiterleitungen.

## 15. Doku zum Adventskalender

> Schreibe nun noch die passende Doku dazu

**Ergebnis:** diese Fassung der Dokumentation. Neu sind [bedienung.md](bedienung.md) und
[ueberraschungen.md](ueberraschungen.md). Alle Display-Bilder und die Animation im README sind neu
gerendert.

**Entscheidungen von Claude:**
- Der Repository-Name `Neon153/Adventskalender` steht in Doku und Sketch (`UPDATE_REPO`).
- Die Code-Beispiele für die Überraschungen sind mit der Firmware kompiliert und gerendert, bevor
  sie in die Doku kamen. Die Bilder zeigen das tatsächliche Ergebnis.

## 16. Überraschungen für die ersten zehn Türchen

> Hier die Liste was sich hinter den Türchen Verstecken soll:
> [Liste mit zehn Motiven, hier ausgelassen, damit sie eine Überraschung bleiben]
>
> Der rest folgt noch, zeig mir bevor du implementierst wie die Grafiken aussehen werden

> Ich bin mit allen zufrieden außer mit [einem Motiv] deswegen implementiere alles außer [diesem]
> beim 6. Türchen schau ich mal das ich ein besseres Bild finde

**Ergebnis:** Vorschau aller zehn Motive als Standbild und Animation, gerendert mit dem Zeichencode
der Firmware. Nach der Freigabe neun davon in `drawSurprise()` eingebaut; Türchen 6 behält den
Platzhalter. `FW_VERSION` steht auf 11.

**Wie die Vorgabe hinterfragt wurde:** Ein Motiv sollte nach einem Foto entstehen. Das Foto ließ
sich nicht automatisch in Schwarzweiß umwandeln: Das Motiv wirkt hell, ist im Schatten aber
dunkler als der beleuchtete Hintergrund, ein Schwellwert kehrt die Helligkeit deshalb um. Claude
hat die Umrisse von Hand nachgezeichnet; das Ergebnis hat nicht überzeugt, ein besseres Foto folgt.

**Entscheidungen von Claude:** Vier Motive haben eine kurze Beschriftung bekommen, weil sie auf
128 × 64 Pixeln sonst nicht eindeutig wären. Die meisten bewegen sich leicht (Dampf, Schnee,
Funkeln, Drehen); alle Animationen rechnen ohne gespeicherten Zustand nur aus der Zeit.

**Prüfung:** Kompiliert ohne Warnungen (542 KB Flash). Alle Türchen über die echte
`drawSurprise()` gerendert; die 83 Prüfungen am PC bestehen weiterhin.

## 17. WLAN am Gerät

> Füge in den Einstellungen noch ein Menü Punkt hinzu Wlan, um das Netzwerk manuell am Kästchen
> selbst zu ändern ohne es an den PC anzustecken

**Ergebnis:** *Einstellungen → WLAN* mit Netzsuche, Liste nach Signalstärke, Eingabe von Netzname
und Passwort über eine Zeichentabelle und Verbindungsaufbau mit Rückfall. Beschrieben in
[bedienung.md](bedienung.md#wlan) und [firmware.md](firmware.md#wlan-am-gerät-wechseln).

**Wie die Vorgabe hinterfragt wurde:**
- **Tippfehler beim Passwort:** Würde die Firmware die neuen Zugangsdaten sofort speichern, wäre das
  Kästchen nach einem Tippfehler offline: keine Uhrzeit, keine Updates, Rettung nur per USB. Deshalb
  speichert sie erst nach erfolgreicher Verbindung und kehrt sonst ins alte Netz zurück.
- **Fehlerursache:** Der Core meldet falsches Passwort und unbekanntes Netz mit demselben Code. Die
  Anzeige sagt deshalb nur, was am wahrscheinlichsten ist, statt eine Ursache zu behaupten.
- **Versteckte Netze** tauchen in keiner Suche auf. Dafür gibt es zusätzlich *Name eingeben*.
- **Eingabe mit einem Drehknopf** ist langsam. Die Zeichen stehen deshalb als Tabelle in vier
  Sätzen, OK liegt einen Schritt vor dem ersten Zeichen, und die Texteingabe schließt sich erst
  nach 3 statt 60 Sekunden ohne Bedienung.
- **Lesbares Passwort:** Während der Eingabe ist es auf dem Display zu sehen, sonst ließen sich
  Tippfehler kaum finden. Danach zeigt die Firmware es nirgends mehr an.

**Prüfung:** Kompiliert ohne Warnungen (552 KB Flash). Texteingabe und der ganze Ablauf mit Suche,
Auswahl, Fehlschlag, „Nochmal“, offenem Netz und Name von Hand am PC getestet (71 Prüfungen der
Bedienung, 47 der Logik). Alle neuen Bildschirme gerendert; dabei fielen ein unsichtbares
Löschen-Symbol und ein zu schmaler Knopf auf und wurden korrigiert.

**Offen:** Suche und Verbindungswechsel sind noch nicht auf der Hardware getestet.

## 18. WLAN-Fehler

> Kontrolliere nochmal die Wlan Logik irgendwas passt nicht. Ich bin mir ziemlich sicher das ich
> das Wlan Passwort richtig eingegeben habe aber trotzdem sagt er immer fehlgeschlagen, und die such
> dauer nach verfügbaren Netze ist zu kurz er findet nicht mal ansatz weiße alle

**Ursache Verbindung:** `setup()` ruft `WiFi.mode(WIFI_STA)` auf. Der Core wertet das als
ESP8266-Verhalten, und `WiFi.begin()` kehrt danach schon nach der Anmeldung am Router zurück, ohne
auf die IP zu warten (Status 6). Die Firmware hielt das für einen Fehlschlag und trennte die
Verbindung, die gerade entstand. Ein richtiges Passwort konnte so nie zum Erfolg führen. Gefunden
durch Lesen der Core-Quellen (`WiFiClass.cpp`, `CYW43shim.cpp`), nicht durch Ausprobieren. Dieselbe
Ursache steckte hinter der früher als harmlos beschriebenen Meldung „fehlgeschlagen (Status 6)“
nach dem Einschalten.

**Ursache Suche:** Ein einzelner Suchlauf des Funkchips bleibt nur kurz auf jedem Kanal; die
Wartezeiten lassen sich nicht einstellen, weil der Treiber sie überschreibt. Dazu war die Liste auf
16 Netze begrenzt.

**Ergebnis:** `wifiJoin()` wartet nach der Anmeldung bis zu 15 s auf die IP und liest bei einem
Fehlschlag den Grund direkt beim Treiber (`cyw43_wifi_link_status()`), weil der Core alle Fehler
gleich meldet. Die Anzeige sagt jetzt „Passwort falsch“, „Netz nicht gefunden“ oder „Keine IP vom
Router“. Die Suche läuft in drei Durchgängen (aktiv, passiv, aktiv), führt sie zusammen und zeigt
bis zu 32 Netze. Firmware 13.

**Wie die Vorgabe hinterfragt wurde:**
- **„Passwort richtig“ ernst genommen:** Statt den Tippfehler zu vermuten, wurde geprüft, ob die
  Firmware überhaupt eine erfolgreiche Verbindung erkennen kann. Konnte sie nicht.
- **Längere Suche allein hilft wenig:** Die Verweilzeit pro Kanal ist im Treiber fest. Mehr findet
  der Pico nur durch mehrere Durchgänge und durch passives Mithören.

**Prüfung:** Kompiliert ohne Warnungen (565 KB Flash). `wifiJoin()` am PC gegen ein nachgebautes
Core-Verhalten getestet (7 Fälle: IP kommt nach 3 s, falsches Passwort, Netz fehlt, keine IP,
sofort verbunden, sonstiger Fehler, IP kurz vor Ablauf), das Zusammenführen der Suche mit 8 Fällen
(mehrere Zugangspunkte, versteckte Netze, 32 Zeichen ohne Endnull, volle Liste). Die bisherigen 71
und 47 Prüfungen laufen weiter. Neue Bildschirme gerendert.

**Offen:** Auf der Hardware noch nicht getestet. Ob der Router ein falsches Passwort als `BADAUTH`
meldet oder den Schlüsselaustausch nur abbricht, hängt vom Router ab.

---

## 19. Überraschungen 6 und 11–16

> [neue Fotos für Türchen 6]

> [Liste mit sechs weiteren Motiven, hier ausgelassen, damit sie eine Überraschung bleiben]
> Erstelle mir zuerst die Motive bevor du sie implementierst

**Ergebnis:** Nach mehreren Runden mit Vorschauen sieben Motive eingebaut, darunter ein kleines
Spiel und eine Animation, deren Muster sich per Knopf umschalten lässt. `FW_VERSION` steht auf 15.

**Wie die Vorgabe hinterfragt wurde:**
- **Motiv nach Foto:** Ein heller Gegenstand vor hellem Hintergrund zerfällt als reines
  Schwarzweißbild zu einem Fleck. Claude hat nur den Umriss aus dem Foto freigestellt und alle
  Einzelheiten von Hand gesetzt. Das Feedback „ein Teil ist viel zu groß“ lag an einer falschen
  Deutung des Fotos (Schatten für einen Teil des Motivs gehalten), nicht an der Umsetzung.
- **Bedienung:** Der Drehknopf wechselt im Kalender das Türchen. Ein Türchen zum Mitmachen nimmt
  ihn nur, solange es tatsächlich bedient wird; im Start- und Endbild wechselt Drehen wieder das
  Türchen. Lang drücken führt immer ins Menü.
- **Rekord:** Testet man vor dem Verschenken, stünde der eigene Rekord schon drin. Er wird deshalb
  zusammen mit dem Kalender zurückgesetzt.

**Prüfung:** Kompiliert ohne Warnungen (578 KB Flash). 25 neue Prüfungen für Bedienung und Spiellogik,
darunter ein Fang bei großen Zeitschritten; insgesamt 96 Prüfungen der Bedienung und 47 der Logik.
Alle 16 Türchen mit dem Zeichencode der Firmware gerendert.

**Offen:** Auf der Hardware noch nicht getestet; Türchen 17–24 fehlen noch.

## 20. Überraschungen 17–24

> [Liste mit acht weiteren Motiven und ein Foto, hier ausgelassen, damit sie eine Überraschung bleiben]
> Erstelle erstmal eine übersicht wie es aussehen wird bevor du es implementierst

**Ergebnis:** Vorschau aller acht Motive, nach einer Korrektur eingebaut. Damit sind alle 24
Türchen belegt. `FW_VERSION` steht auf 16.

**Wie die Vorgabe hinterfragt wurde:**
- **„Mach was aus diesem Bild“:** Das Foto ist hochkant, das Display quer. Claude hat nah an den
  wichtigsten Teil herangezoomt und die Farben der Vorlage in Muster übersetzt (dicht, kariert,
  gepunktet, gestreift), weil das Display nur Schwarz und Weiß kennt. Was nicht mehr hineinpasste,
  ist weggefallen.
- **Feedback „wirkt traurig“:** Zwei Fellstriche unter den Augen lasen sich wie Tränen, eine schräge
  Strähne wie eine besorgte Augenbraue, der Mund wie ein gerader Strich. Ohne diese Striche, mit
  runden Augen und einem Lächeln wirkt das Motiv fröhlich; es gilt jetzt überall, wo es vorkommt.
- **Zweites Türchen zum Mitmachen:** Es wird nach 60 s nicht mehr viel schneller, aber weiterhin
  etwas, damit jede Runde irgendwann endet. Sein Rekord steht als `best2` in `/advent.txt` und wird
  ebenfalls mit dem Kalender zurückgesetzt.

**Prüfung:** Kompiliert ohne Warnungen (587 KB Flash). 17 neue Prüfungen für Bedienung und
Spiellogik, insgesamt 113 Prüfungen der Bedienung und 47 der Logik. Alle 24 Türchen mit dem
Zeichencode der Firmware gerendert.

**Offen:** Auf der Hardware noch nicht getestet.

## 21. Repository neu aufbauen

> Kannst du mein Repo komplett neuaufbauen

> Wir machen es so lösch den inhalt vom Repo, nur die Releases laufen noch darüber. Die stelle wo
> der pico nach updates sucht bleibt soo wie es ist nämlich in diesem Repo.

**Ergebnis:** `Neon153/adventskalender` bleibt öffentlich und enthält nur noch einen Commit mit
einem README. Sketch, Doku und Werkzeuge liegen lokal. `UPDATE_REPO` bleibt
`Neon153/adventskalender`, ein Pico mit älterer Firmware findet neue Releases also weiterhin.

**Wie die Vorgabe hinterfragt wurde:** Das Repository muss öffentlich bleiben, weil der Pico die
Releases ohne Token laden muss. Mit dem neuen Sketch stünden darin alle Überraschungen lesbar.
Zuerst war ein privates Quelltext-Repository mit eigenem Release-Repository geplant; das hätte aber
einen Umzug von `UPDATE_REPO` und einmal Flashen per USB verlangt. Nur das README zu veröffentlichen
erreicht dasselbe ohne Umzug. Die Releases v1 und v2 zeigen noch auf den alten Commit mit Sketch
Stand 10 (ohne Überraschungen); ihr „Source code“-Archiv enthält diesen alten Stand.

## 22. Dritte Weihnachtsuhr: Polarlicht

> Noch eine weitere Weihnachtsuhr soll hinzugefügt werden. Hast du Ideen?

> Ja setze das Polarlicht um

**Ergebnis:** Polarlicht als dritte Ansicht der Weihnachtsuhr. Drehen schaltet jetzt reihum in
beide Richtungen, die gewählte Ansicht steht als `face=` in `/advent.txt`. `FW_VERSION` 17.

**Wie die Vorgabe hinterfragt wurde:**
- **Einbrennen:** Das OLED zeigt die Uhr im Dezember oft stundenlang. Feste helle Teile wandern
  deshalb langsam mit der Uhrzeit, die Tannen sind nur Umrisse.
- **Rechenzeit:** Ein Polarlicht pro Pixel aus Sinuswellen zu berechnen wäre auf Kern 1 zu teuer;
  die Wellen laufen deshalb je Spalte, die Fläche entsteht durch Rastern.
- **Erster Entwurf:** Ein gleichmäßig gerastertes Band sah wie Nebel aus. Erst schmale, wandernde
  Strahlen und eine helle Unterkante machen daraus einen Vorhang.
- **Gefundener Fehler:** Tannen am Bildrand zogen waagrechte Linien quer über das Bild, weil
  `drawLine()` negative Koordinaten als große positive Zahlen liest.

**Prüfung:** Kompiliert ohne Warnungen (589 KB Flash). Prüfungen der Bedienung um das Umschalten
in beide Richtungen und das Speichern erweitert, jetzt 118 der Bedienung und 47 der Logik. Alle drei
Ansichten mit dem Zeichencode der Firmware gerendert.

## 23. Review: WLAN und Update müssen im Notfall funktionieren

> Geh nochmal durch den ganzen Code suche nach Bugs, insbesonders in der Wlan Logik, und Update
> Logik. Das muss aufjedenfall funktionieren, um notfalls zu patchen

**Ergebnis:** `FW_VERSION` 18. Gefundene Fehler und Lücken, nach Gewicht:

- **Kein Weg aus einem Hänger.** Stürzt Kern 1 ab, bleibt Kern 0 beim nächsten Schreiben ins
  LittleFS für immer stehen, weil jeder Flash-Zugriff auf die Bestätigung von Kern 1 wartet. Ein
  OTA-Download schreibt ins LittleFS; ein Notfall-Update wäre also genau dann unmöglich gewesen,
  wenn es gebraucht wird. Im Core gibt es außerdem zwei Warteschleifen ohne Zeitgrenze (Anmelden
  beim Router, LAN-Upload mit verschwundenem PC). Neu: Watchdog mit Herzschlag beider Kerne und
  ein Wartungsmodus nach drei Abstürzen der Anzeige, der alle 10 min nach einem Update sucht.
- **WLAN-Menü wertete alte Ergebnisse aus.** `loop1()` prüfte das Ergebnis im Schnappschuss von vor
  der Eingabe. „Nochmal“ nach einem falschen Passwort galt dadurch sofort als fehlgeschlagen; klappte
  die Verbindung dann doch, blieb die Anzeige bei „Verbinde mit …“ stehen. Ein zweiter Netzwechsel
  meldete sofort „WLAN gespeichert“. Neu: Auftragsnummern, eigenes Kennzeichen für die Suche.
- **Menü schloss sich während der WLAN-Suche**, wenn sie hinter einem laufenden Verbindungsversuch
  warten musste.
- **Speichern war nicht atomar.** Die alte Datei wurde vor dem Umbenennen gelöscht; ein Stromausfall
  genau dazwischen hätte die WLAN-Daten gelöscht. littlefs ersetzt beim Umbenennen atomar.
- **Update-Suche:** nach einem Netzfehler erst nach 6 h wieder, jetzt nach 30 min; Weiterleitungen
  der GitHub-API (Repository umbenannt) wurden nicht verfolgt; „läuft …“ blieb stehen, wenn das WLAN
  genau vor der Suche wegbrach.
- **Reconnect:** Ohne Netz blockierte Kern 0 bis zu 25 s von je 40 s; nach drei Fehlversuchen nur
  noch jede Minute.
- **Jahreswechsel:** Ein versehentlich auf ein früheres Jahr gestelltes Datum schloss alle Türchen.

**Geprüft und in Ordnung:** Signaturprüfung und Aufräumen bei Fehlern (`Update.end()` setzt den
Updater zurück), Weiterleitung auf das CDN mit derselben TLS-Verbindung, Neustart von ArduinoOTA nach
einem Reconnect, Schutz vor Update-Schleifen, offene Netze (der Core ruft `strlen(nullptr)` auf;
auf dem RP2350 liegt an Adresse 0 das ROM, und der Treiber nutzt die Länge bei offenen Netzen nicht).

**Wie die Vorgabe hinterfragt wurde:** „Muss auf jeden Fall funktionieren“ geht nicht ohne USB-Weg:
Ein Update, das schon in `setup()` abstürzt oder den Update-Code selbst beschädigt, kann sich nicht
selbst reparieren. Der Wartungsmodus deckt Abstürze der Anzeige ab, nicht Fehler im Update-Code.
Deshalb steht in [OTA](ota.md#notfall-patch) eine Checkliste für Notfall-Patches.

Für den Test auf der Hardware gibt es die seriellen Befehle `hang0` und `hang1`, die einen Kern
absichtlich aufhängen.

**Prüfung:** Kompiliert ohne Warnungen (592 KB Flash). Am PC getestet: 142 Prüfungen der Bedienung
(neu: Zuordnung der WLAN-Ergebnisse mit der v17-Bedingung zum Vergleich, Menü-Frist bei der Suche,
Jahreswechsel), 47 der Logik, 20 des Watchdogs. Wartungsmodus mit dem Zeichencode der Firmware
gerendert. Auf der Hardware noch ungetestet: das tatsächliche Zuschlagen des Watchdogs.

## 24. Bleiben die Türchen nach einem OTA-Update offen?

> Wie ist das wenn ich ein Update aufspiele also over the air müssen alle bereits geöffneten
> Türchen nochmal geöffnet werden

**Antwort:** Nein. Ein Update ersetzt nur das Programm, das LittleFS mit `/advent.txt` und
`/config.txt` bleibt. Beim Nachprüfen zwei Lücken gefunden und in `FW_VERSION` 19 behoben:

- Ein Türchen, das in den Sekunden geöffnet wurde, in denen Kern 0 bei GitHub nach der Version
  fragte, ging verloren: Der Speicherauftrag wartete, und nach dem Download kam der Neustart vor dem
  Speichern. Jetzt erledigt jeder gewollte Neustart offene Speicheraufträge vorher
  (`flushPendingSave()` in `safeReboot()` und im `onEnd` des LAN-Uploads).
- Ein Build mit anderer *Flash Size* hätte das LittleFS an anderer Stelle gesucht, neu formatiert
  und dabei auch die WLAN-Daten gelöscht. Danach wäre kein Update mehr angekommen. Jetzt bricht das
  Kompilieren dann mit `#error` ab (`FS_START`/`FS_END` kommen vom Board-Menü als Define).

**Prüfung:** Kompiliert mit der richtigen Aufteilung ohne Warnungen, mit 4MB/FS 1MB bricht es wie
gewollt ab. Host-Tests unverändert grün (142/47/20).

## 25. Flash-Verschleiß prüfen und minimieren

> Prüfe wie viel Daten im Betrieb in den nicht flüchtigen Speicher geschrieben werden und optimiere
> es so das der nicht flüchtige Speicher möglichst lange hält ohne kaputt zu gehen

**Ergebnis:** `FW_VERSION` 20. Erst gemessen statt geschätzt: `tools/fswear.c` bindet den
littlefs-Code des Cores mit dessen Konfiguration an einen simulierten NOR-Flash und spielt die
Schreibmuster der Firmware ab. Geschrieben wird nur bei Ereignissen (Türchen, Rekord, Ansicht, WLAN,
Update), nie periodisch. Selbst Firmware 19 hätte erst nach rund 59 Millionen Speichervorgängen
einen Block verbraucht, bei etwa 100 pro Jahr also nie.

Trotzdem drei Verbesserungen:

- **Zeitstempel aus, direkt überschreiben:** Der Core schrieb bei jedem Schließen Erstellungs- und
  Änderungszeit als eigene Commits. Zusammen mit `.tmp` + Umbenennen waren das fünf Commits pro
  Speichern, jetzt einer: 0,063 statt 0,335 Löschungen, 257 statt 1370 Bytes. littlefs übernimmt
  den Inhalt erst beim Schließen. Der Stromausfall-Test mit Abbruch an jeder Flash-Operation ergab
  0 Fehler.
- **Unveränderter Stand wird nicht geschrieben.**
- **Gescheiterte Downloads seltener wiederholen.** Das war der einzige realistische Verschleiß: Ein
  Release mit falscher Signatur wurde im Wartungsmodus alle 10 min neu geladen (je 145 gelöschte
  Blöcke). Nach knapp 4 Jahren wäre der erste Block verbraucht gewesen. Jetzt nach 6 h, bei
  Netzabbrüchen stufenweise bis 6 h: höchstens rund 4 Downloads am Tag, mehr als 100 Jahre.

**Hinterfragt:** „Möglichst lange“ hat hier keinen echten Gegenspieler. Die Speicherhäufigkeit selbst
zu senken (z. B. Türchen nur alle paar Minuten speichern) hätte nichts gebracht, aber geöffnete
Türchen bei Stromausfall riskiert. Deshalb nicht gemacht.

**Prüfung:** Kompiliert ohne Warnungen (592 KB). Host-Tests unverändert grün.

## 26. Eigene Platine mit KiCad

> Erstelle mit KIcad eine Platine die alles beinhaltet was ich jetzt in den Adventskalender an
> Hardware verbaut habe. Also Raspberry Pi pico 2 W und drehpoti und oled Display sowie
> Spannungsversorgung. Mache eine Version wo der Raspberry pi pico schon als Bauteile verbaut ist.
> Und eine plug and play methode

Rückfragen vorab: Strom über **USB-C auf der Platine**, **beide Formen** (Frontplatte und
kompakt), Sensor **am Kabel mit Stecker**, bestücken **von Hand und bei JLCPCB**.

**Ergebnis:** vier KiCad-7-Projekte, siehe [Platine](platine.md):

- **Frontplatte 51 × 85 mm:** vorne nur Display und Drehknopf, hinten der Rest. Der Pico liegt
  quer, Micro-USB endet an der einen Kante, die Antenne an der anderen über einer Aussparung.
- **Kompakt 72 × 51 mm:** oben Display, Drehknopf, Sensoranschluss und Pico, unten die SMD-Teile.
- **Variante A:** Pico über die Halblöcher aufgelötet, EC11-Drehgeber und Display direkt
  eingelötet, Sensor an JST-PH. **Variante B:** Pico, Display und KY-040 werden gesteckt.
- Stromversorgung: USB-C mit 5,1-kΩ-CC-Widerständen, Polyfuse, Schottky-Diode nach VSYS; Micro-USB
  darf gleichzeitig stecken. Dazu I2C-Pull-ups, Entprellung, Reset-Taster und Lötbrücken für die
  zwei üblichen Pinfolgen der OLED-Module.
- Alle SMD-Teile mit LCSC-Nummer auf einer Seite; Gerber, BOM und CPL für JLCPCB liegen bei.

**Hinterfragt:** „Drehpoti“ ist ein Drehgeber; auf Platine A sitzt deshalb ein EC11 statt eines
Potentiometers. Der vorgesehene ALPS EC11E15244G1 rastet doppelt so oft wie das KY-040, dafür muss
im Sketch `ENC_STEPS_PER_DETENT = 2` stehen. Beim Auflöten braucht der Pico zwei Aussparungen in der
Platine: unter der Antenne und unter den Laschen der Micro-USB-Buchse.

**Prüfung:** Schaltpläne gegen ein eigenes Datenmodell geprüft (alle 15 Netze, unbenutzte Pins
frei). Platinen mit Freerouting geroutet, DRC von KiCad ohne Fehler und ohne offene Verbindungen.
Nicht gefertigt und nicht aufgebaut.

## 27. 3D-Druck-Gehäuse für die Platinen

> Erstelle nun auch das passendes 3D Druck Gehäuse für die Platinen

Rückfragen vorab: Gehäuse für **alle vier Platinen**, **hochkant stehend**, Display hinter einem
**offenen Ausschnitt**.

**Ergebnis:** ein parametrisches OpenSCAD-Modell mit je drei Druckteilen pro Platine (Gehäuse mit
Sensorkammer und Standfuß, Rückdeckel, Drehknopf), siehe [Gehäuse](gehaeuse.md). Die Maße kommen
direkt aus den Positionen der KiCad-Platinen. Vier lange Schrauben klemmen Deckel und Platine
zugleich gegen die Säulen der Front. Der Sensor sitzt in einer eigenen belüfteten Kammer unten,
getrennt von der Wärme des Pico.

**Hinterfragt:**

- Bei Frontplatte B reicht die Welle des KY-040 nicht durch die Front, weil das gesteckte Display
  die Front weit nach vorne schiebt. Der gedruckte Knopf hat deshalb einen Stiel bis zur Welle.
- Bei den kompakten Platinen zeigen Sensor- und KY-040-Anschluss zur Front, wo kein Platz für Stecker
  ist. Lösung ohne neue Platine: J4/J5 von der Rückseite einlöten.
- Der Fuß hält beim Drehen, aber nicht beim kräftigen Drücken; das steht so in der Doku.

**Prüfung:** Alle zwölf Teile sind dicht und einteilig. Keine Kollision mit Hüllquadern aller
Bauteile, USB-Stecker passen bis zur Buchse, kein Stützmaterial nötig. Noch nicht gedruckt.

## 28. Platine mit dem RP2350A direkt drauf

> Erstelle nun rine weitere Version der Platine, bei dem der Raspberry Pi Pico 2 W also direkt auf
> die Platine gebaut ist also ohne auf die Microcontroller platine von Raspberry gebaut ist. Und
> kombiniert mit display und poti und dem Temperatur sensor, hier sollen diese Bauteile aber plug
> and play sein nur der Microkontroller soll einseln auf der Platine gebaut sein

Rückfragen vorab: Form **so klein wie möglich**, WLAN über das **Radio Module 2** von Raspberry Pi,
**JLCPCB bestückt alle SMD-Teile**.

**Ergebnis:** fünftes KiCad-Projekt `Adventskalender_Mini_C`, siehe
[Platine, Variante C](platine.md#variante-c-rp2350a-direkt-auf-der-platine):

- 35,4 × 33,5 mm, so groß wie das 1,3"-OLED-Modul. Das Display steckt vorne auf und deckt die
  Platine ab, alle Bauteile sitzen hinten.
- RP2350A mit 4 MB Flash, 12-MHz-Quarz, Kernregler, USB-C mit Daten, BOOT- und RESET-Taster.
  Drehgeber und Sensor stecken an Stiftleisten.
- Funkmodul RM2 an denselben Pins wie auf dem Pico 2 W: Die Firmware läuft unverändert mit dem
  Board „Raspberry Pi Pico 2 W“.
- Kern (RP2350A, Abblockung, Spule, Quarz) samt Leiterbahnen aus dem offiziellen Minimal-Design von
  Raspberry Pi übernommen, 4 Lagen, Gerber, BOM und CPL für JLCPCB.

**Hinterfragt:**

- „Den Pico direkt auf die Platine bauen“ heißt: seinen Inhalt nachbauen. Den Funkchip CYW43439
  samt Antenne selbst zu entwerfen, wäre ein HF-Projekt mit Zulassung. Das RM2 ist genau dieses
  Funkteil als fertiges, zertifiziertes Modul.
- Kleiner als das Display lohnt nicht: Das Display bestimmt die Größe des Geräts.
- Auf 2 Lagen ging es nicht. Mit 4 Lagen liegen 3V3 und GND innen. An Flash, Funkmodul und I2C findet
  Freerouting allein keinen Weg, weil die Pinfolgen sich kreuzen. Diese Leitungen plant der
  Generator selbst, den Rest routet Freerouting.

**Prüfung:** Netzliste gegen das Datenmodell (39 Netze), Kern Pad für Pad gegen das Minimal-Design
(Abweichung 0), DRC von KiCad ohne Fehler und ohne offene Verbindungen, Kupferzusammenhang aller
39 Netze über alle vier Lagen geprüft. Nicht gefertigt, nicht aufgebaut. Ein Gehäuse für C fehlt noch.

## 29. Eine kleine Welt für nach der Adventszeit

> Ich plane für nach der Adventszeit, folgendes zu machen. Landschaft die sich mit der Zeit verändert
> sprich mit der Jahrezeit sich verändert. In die Richtung Simulation einer kleiner Welt auf dem
> Raspberry. Leben, Wetter, Tageszeit die sich ändert, und Landschaft. Mit kleinen Interaktion
> Möglichkeiten um die Simulation zu beeinflussen. Schlag vor was für Interaktionsmöglichkeiten man
> machen könnte, um die Simulation zu beeinflussen. Und erstelle anschließend eine Simulation von
> meinem Gerät das man hier auf dem PC ausführen kann um zu sehen wie das funktioniert.

> Ich bin noch nicht zufrieden es ist noch bisschen low quality also was die grafik angeht. Also es ist
> zu viel auf dem kleinen Bildschirm. Eher weniger auf den Bildschrim und dafür alles mit bisschen
> hörer Pixelanzahl anzeigen lassen. Die Landschaft soll keine Punkte unter den Bergen haben sondern,
> ausgefüllt. Zeig mir zuerst Bilder bevor du was programmierts

> Erstelle noch einmal die Simulation der Welt von Grund auf neu mit den selben Kriterien die ich
> bereits benannt habe. Aber von Grund auf neu Designt und entwickelt ohne ein Beispiel am früheren
> Design zu nehmen

> Kannst du den Planeten bisschen größer machen, das man weniger die Rundung sieht und mehr entdecken
> kann. Und vielleicht umso länger es läuft umso mehr schreitet man durch die verschiednen Zeiten
> durch. Also bspw. 100 vChr bis heute 2026. Das Ziel ist einer kleiner Zivilisation bei der
> Entwicklung zuschauen zu können und zu erleben wie sich diese entwickeln.

**Ergebnis:** ein Simulator des Geräts als Webseite. Die erste Fassung (Landschaft von der Seite) fiel
durch: zu viel auf dem kleinen Display. Die zweite begann neu mit einem runden Planeten, tagsüber
gefüllt, nachts nur Umrisse. Die dritte vergrößerte ihn auf 80 Felder und ergänzte die Geschichte von
100 v. Chr. bis heute.

## 30. Der Planet kommt in die Firmware

> Setze es nun in Code um, die Welt soll über eine neue Option im Menü erreichbar sein, und der
> Adventskalender soll weiterhin verfügbar sein und auch über das Menu erreichbar sein

**Ergebnis:** `FW_VERSION` 21, neuer Menüpunkt „Kleiner Planet“, siehe
[Bedienung](bedienung.md#kleiner-planet) und [Firmware](firmware.md#kleiner-planet). Der Code liegt in
eigenen Dateien neben dem Sketch; am Adventskalender wurde nichts geändert.

**Ohne Vorgabe entschieden:**

- Im Simulator schloss langes Drücken die Kräfte. Auf dem Gerät öffnet es überall das Menü, deshalb
  sind ganzer Planet, Tempo und neue Welt zu Kräften im selben Rad geworden.
- Das Menü hat jetzt fünf Zeilen und dafür keine Überschrift mehr.
- Wer vom Planeten ins Menü geht und nichts tut, kehrt nach 60 s zum Planeten zurück. Nach dem
  Einschalten erscheint weiterhin die Weihnachtsuhr.
- Die Welt läuft im Hintergrund weiter und wird alle 3 Stunden gesichert.

**Unterwegs behoben:** Sinus und Potenz der C-Bibliothek hätten einzelne Bilder auf unter 3 pro Sekunde
gebremst, jetzt rechnen eigene Näherungen. Vier Meldungen waren breiter als das Display und wurden
gekürzt.

**Prüfung:** Kompiliert für den Pico 2 W (743 KB). Rechenmodell gegen den Simulator über 2115 Jahre
in vier Welten verglichen (Abweichung unter 10⁻¹²), 780 Bilder verglichen (im Mittel 5 von 8192 Pixeln
anders). Der ganze Sketch lief am PC mit nachgebildeter Uhr, Flash und Drehknopf: Menü, Türchen,
Neustart, fünf Arten beschädigter Dateien, zwei und drei Abstürze in Folge, ohne Uhrzeit, blockierter
Kern 0, eine Woche Dauerbetrieb, 24.000 zufällige Eingaben. Auf der Hardware noch ungetestet, die
Bildrate ist geschätzt.

## 31. Zeitsperre für den Planeten, Entwurf der Silvesteruhr

> Actually, bau noch eine Time sperre ein das es erst ab dem 24.12 funktioniert also der kleine Planet.
> Und bau eine neue Weihnachtsuhr die am 01.01.2027 um 0:00Uhr Silvester Raketen steigen lässt. Bau
> aber zuerst eine Beispiel Bild wie es vor Raketen aussieht und dann mit den Raketen

**Ergebnis:** `FW_VERSION` 22. Im Menü steht bis zum 24.12.2026 ein Schloss neben „Kleiner Planet“, ein
Druck zeigt die Tage bis dahin. Von der Silvesteruhr gibt es erst Bilder und eine Animation, in der
Firmware ist sie noch nicht.

**Ohne Vorgabe entschieden:** Der Menüpunkt bleibt sichtbar, statt bis zum 24. zu fehlen. Eine Welt vom
Testen löscht die Firmware, damit am 24. alles bei 100 v. Chr. beginnt.

**Prüfung:** Am PC mit dem ganzen Sketch: gesperrt am 22. und 23., offen am 24. um 0:00 Uhr, auch 2027
noch offen, ohne Uhrzeit, mit Testwelt und mit falsch gestelltem Datum.

## 32. Die Silvesteruhr

> Nimm dir Landschaft von der Weihnachtsuhr mit den Polarlichter und füge dort das Feuerwerk hinzu.
> Aber beide Uhren müssen vorhanden bleiben. Erstelle zuerst ein Bild davon

> 1\. Ja und man soll das Feuerwerk nach Silvester auch wenn man die auf die Uhr wechselt durch drücken
> vom Poti triggern können. 2. Jaa passt soo

(Antworten auf zwei Rückfragen: Soll die Uhr vor Mitternacht von selbst umschalten? 10 Minuten volles
Feuerwerk, dann bis 0:30 Uhr einzelne Raketen?)

**Ergebnis:** `FW_VERSION` 23, siehe [Bedienung](bedienung.md#weihnachtsuhr) und
[Firmware](firmware.md#silvester). Der erste Entwurf mit Schneemann und verschneitem Boden entfiel.

**Ohne Vorgabe entschieden:**

- Umschalten um 23:55 Uhr, auch vom Planeten, Kalender und der Temperatur aus, wenn 5 Minuten niemand
  am Knopf war. Sonst liefe das Feuerwerk ungesehen, sobald eine andere Ansicht offen steht.
- Der Knopf startet das Feuerwerk von Januar bis November. Im Dezember springt er wie auf den anderen
  Uhren zum Türchen; das Feuerwerk ist so vor Neujahr nicht zu sehen.

**Unterwegs behoben:** Die Zusatzrakete per Knopf verschwand bei jedem zweiten Druck sofort wieder, weil
ihr Startzeitpunkt eine Millisekunde in der Zukunft liegen konnte. Und wer die Uhr vorher mit gestelltem
Datum testet, hätte das echte Umschalten verloren.

**Prüfung:** Am PC mit dem ganzen Sketch: Silvester von 23:50 bis 0:30 Uhr, Umschalten aus Uhr, Planet
und Menü, Einschalten um 0:05 Uhr, Knopf im Januar und September, Probelauf im Dezember, 18.000 zufällige
Eingaben über Neujahr. Schnee, Kamin und Polarlicht sind in 4320 verglichenen Bildern pixelgleich mit
Firmware 22. Auf der Hardware noch ungetestet.

## 33. Alles auf GitHub

> Kannst du alle Projektdaten nun auf Github hochladen

**Ergebnis:** Der Advent ist vorbei, deshalb liegt jetzt das ganze Projekt im Repository statt nur ein
README mit den Releases. `FW_VERSION` steht auf 4 wie das Release `v4`; bis dahin liefen in der
Entwicklung eigene Nummern bis 23, siehe [Versionslogik](ota.md#versionslogik).

**Nicht enthalten:** die Signaturschlüssel und die Referenzdateien von Raspberry Pi für den
Platinen-Generator. Woher man sie bekommt, steht in
[hardware/generator/ref](../hardware/generator/ref/rp2350a_minimal/README.md).

## Erfahrungen

- **Fehlermeldungen und Logs vollständig einfügen hat am schnellsten geholfen.** Am Log in
  Schritt 7 ließ sich ablesen, dass der Pico bereits v3 lief. Daraus folgte, wo der Fehler liegen
  musste.
- **Nachhaken lohnt sich.** „check nochmal dein code“ hat zu zwei echten Fehlern im Display-Code
  geführt, die mit dem eigentlichen Hänger nur indirekt zu tun hatten.
- **Ein Testbuild ist nur so gut wie seine Werkzeuge.** Claudes erster Build lief ohne den
  Prototyp-Generator der IDE und hat den Template-Fehler deshalb nicht gefunden. Seitdem wird mit
  genau dem Werkzeug geprüft, das auch die IDE benutzt.
- **Genaue Bauteilnamen helfen.** „Poti“ und „BMP280“ hätten zu falschem Code geführt, wenn man sie
  wörtlich genommen hätte: ein Analogeingang und eine Feuchteanzeige, die nie einen Wert zeigt.
- **Bei OTA zählt der Code auf dem Gerät.** Ein Fehler im Update-Code lässt sich nicht mit einem
  Update beheben, das genau dieser Code herunterladen muss. Dafür braucht es einmal USB. Dasselbe
  gilt für einen Umzug des Repositorys.
- **Lücken im Prompt werden zu Entscheidungen.** Was nach 12 Stunden mit dem Schnee passiert oder ob
  sich ein verpasstes Türchen noch öffnen lässt, stand nicht im Prompt. Claude hat entschieden und es
  dokumentiert; wer es anders will, sagt es im nächsten Prompt.
- **Am PC rendern spart Runden auf der Hardware.** Das erste Kaminfeuer sah auf dem Bildschirm des
  PCs schon schlecht aus und wurde ersetzt, bevor es je auf dem Pico lief.

## Mögliche nächste Prompts

- Die Überraschungen für Türchen 6 und 11–24 gestalten. Werkzeuge und Beispiele stehen in
  [ueberraschungen.md](ueberraschungen.md).
- Ergebnisse vom echten Aufbau zurückmelden: Bedienung mit dem Taster, Sensorwerte im Vergleich zu
  einem anderen Thermometer, mehrere Updates hintereinander. Die Dokumentation daran anpassen
  lassen.
- Ein Gehäuse drucken und die Passung zurückmelden (Fenster, Knopf, Schrauben), dann die Maße in
  `daten.py` nachziehen lassen.
- Die Platine fertigen lassen und Erfahrungen vom Aufbau zurückmelden (Display-Maße, Drehrichtung,
  Bestückung bei JLCPCB).
- Ein Gehäuse für Variante C (Display vorne, Antenne des RM2 unten frei, Stecker für Sensor und
  Drehgeber hinten).
- Das Display nachts dimmen und die Anzeige leicht verschieben, um Einbrennen zu vermeiden.
- Den Verlauf von Temperatur und Luftdruck im LittleFS sichern, damit er Neustarts übersteht.
- Releases mit GitHub Actions bauen. Dafür müsste `private.key` als Secret bei GitHub liegen; das
  sollte man vorher abwägen.
- Eine Lizenz festlegen.
