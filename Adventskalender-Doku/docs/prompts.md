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

---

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

- Die Überraschungen für die 24 Türchen gestalten: Sprüche, Pixelgrafiken, kleine Animationen.
  Werkzeuge und Beispiele stehen in [ueberraschungen.md](ueberraschungen.md).
- Ergebnisse vom echten Aufbau zurückmelden: Bedienung mit dem Taster, Sensorwerte im Vergleich zu
  einem anderen Thermometer, mehrere Updates hintereinander. Die Dokumentation daran anpassen
  lassen.
- Das Gehäuse ausmessen und eine Bohrschablone 1:1 erstellen lassen.
- Das Display nachts dimmen und die Anzeige leicht verschieben, um Einbrennen zu vermeiden.
- Den Verlauf von Temperatur und Luftdruck im LittleFS sichern, damit er Neustarts übersteht.
- Releases mit GitHub Actions bauen. Dafür müsste `private.key` als Secret bei GitHub liegen; das
  sollte man vorher abwägen.
- Eine Lizenz festlegen.
