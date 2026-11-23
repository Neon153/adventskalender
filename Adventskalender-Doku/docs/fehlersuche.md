# Fehlersuche

Die meisten Probleme lassen sich mit dem **seriellen Monitor** (115200 Baud, „Neue Zeile“)
eingrenzen. Beim Start gibt die Firmware die gefundenen I2C-Geräte, den erkannten Sensor, die
Zahl der offenen Türchen, den WLAN-Verlauf und alle Update-Schritte aus. Der Befehl `info` zeigt den
aktuellen Zustand. Ohne PC hilft *Einstellungen → Info* auf dem Display.

## Kompilieren

| Symptom | Ursache | Abhilfe |
|---|---|---|
| `variable or field 'uiEdit' declared void`, `'F' was not declared in this scope` | Ältere Version des Sketches mit einer Template-Funktion. Der Prototyp-Generator der IDE 1.8 kommt damit nicht klar. | Aktuellen Sketch verwenden; dort ersetzt `UiLock` das Template. Eigene Templates in `.ino`-Dateien vermeiden oder in eine `.h`-Datei auslagern. |
| `'…' was not declared in this scope` oder `variable or field … declared void` nach eigenen Änderungen | Eigene Struktur oder eigenes `enum` steht unterhalb der ersten Funktion. Die IDE setzt ihre automatischen Prototypen vor die erste Funktion, dort ist der Typ noch unbekannt. | Eigene Typen oben im RENDER-Block zu den anderen Typen stellen, siehe [Firmware](firmware.md#aufbau-des-sketches) |
| `'IMG_…' was not declared in this scope` | Eine Pixelgrafik steht unterhalb der Funktion, die sie benutzt | Grafik über `drawSurprise()` einfügen, siehe [Überraschungen](ueberraschungen.md#beispiel-2-pixelgrafik) |
| `jump to case label` | In einem `case` wird eine Variable angelegt | Den `case` in geschweifte Klammern setzen, siehe [Überraschungen](ueberraschungen.md#beispiel-3-animation) |
| Viele Fehler wegen doppelt definierter Funktionen | Zwei `.ino`-Dateien im Sketch-Ordner, z. B. die alte `wlan-zeit.ino` neben `adventskalender.ino`. Die IDE fügt alle `.ino` eines Ordners zu einem Programm zusammen. | Nur eine `.ino` im Ordner, Name = Ordnername |
| IDE will den Sketch beim Öffnen in einen neuen Ordner verschieben | Ordnername und Name der `.ino` stimmen nicht überein | Ordner `adventskalender`, Datei `adventskalender.ino` |
| `Not signing the generated binary` | `openssl` wird beim Build nicht gefunden | `openssl` installieren bzw. in den Suchpfad aufnehmen; bei der Snap-Version der IDE kann die Kapselung das verhindern, dann die IDE als AppImage oder ZIP von arduino.cc verwenden |
| Keine `firmware.bin` im Sketch-Ordner | `platform.local.txt` fehlt, liegt im falschen Ordner oder es gibt keine `private.key` | Siehe [OTA: platform.local.txt](ota.md#platformlocaltxt); nach dem Kopieren die IDE neu starten |
| Kein `Enabling binary signing` / `Signed binary` im Build-Log | Die Schlüssel fehlen im Sketch-Ordner, z. B. nach Umzug in einen neuen Ordner oder frischem Klonen | `private.key` und `public.key` aus dem alten Ordner bzw. der Sicherung kopieren, **keine** neuen erzeugen |
| *Sketch → Kompilierte Binärdatei exportieren* liefert nur eine `.uf2` | So legt es der Core für die IDE 1.8 fest | `firmware.bin` kommt über `platform.local.txt` automatisch beim Kompilieren |

## Hochladen und serieller Port

| Symptom | Ursache | Abhilfe |
|---|---|---|
| „Fehler beim Öffnen des seriellen Ports '/dev/ttyS4'“ | Falscher Port: `ttyS*` sind eingebaute serielle Schnittstellen des PCs | Den Pico als `/dev/ttyACM0` wählen bzw. für den ersten Upload *UF2 Board* |
| „Permission denied: /dev/ttyACM0“ | Benutzer nicht in der Gruppe `dialout` | `sudo usermod -aG dialout $USER`, neu anmelden |
| Snap-IDE findet den Pico nicht oder kann nicht schreiben | Der Snap hat keinen Zugriff auf USB bzw. Wechseldatenträger | `sudo snap connect arduino:raw-usb` und `sudo snap connect arduino:removable-media` |
| Kein Port erscheint | Pico ohne laufende Firmware oder hängt | BOOTSEL gedrückt halten, einstecken, Port *UF2 Board* wählen |

## Display

| Symptom | Ursache | Abhilfe |
|---|---|---|
| Display bleibt schwarz, im Log kein Gerät auf 0x3C/0x3D | Verdrahtung, Versorgung, SDA/SCL vertauscht | Verdrahtung nach [hardware.md](hardware.md#verdrahtung) prüfen |
| Bild um 2 Pixel verschoben, rechts Pixelmüll | SSD1306-Treiber auf SH1106-Display oder umgekehrt | `OLED_SSD1306` umstellen |
| Display friert ein, zeigt aber weiter das letzte Bild | I2C-Bus hängt, z. B. nach Neustart mitten in einer Übertragung | Strom kurz trennen. Die aktuelle Firmware fängt das selbst ab, siehe [Firmware](firmware.md#robuster-i2c-bus) |
| Eigene Änderungen (Startbild, Überraschung) werden „ignoriert“ | Der Pico hat sich das neueste Release von GitHub geholt, das die Änderung nicht enthält | `FW_VERSION` mindestens so hoch wie das neueste Release setzen, siehe [OTA](ota.md#versionslogik) |
| Text erscheint nicht | Kein Font gesetzt, y-Koordinate zu klein (sie ist die Grundlinie, nicht die Oberkante) oder Umlaute mit einem `_tr`-Font | `setFont()` aufrufen, y mindestens so groß wie die Schrifthöhe, für Umlaute `_tf`-Font und `drawUTF8()` |

## Bedienung

| Symptom | Ursache | Abhilfe |
|---|---|---|
| Drücken bewirkt nichts, Menü öffnet sich nicht | SW nicht angeschlossen oder anderer Pin als `ENC_SW` | SW an GP26 (Pin 31) bzw. `ENC_SW` anpassen |
| Jeder Druck öffnet das Menü | Taster hängt dauerhaft auf GND, z. B. SW und GND vertauscht | Verdrahtung prüfen |
| Kurzer Druck wird manchmal als lang erkannt oder umgekehrt | Persönliches Tempo | `LONG_PRESS_MS` anpassen, z. B. 800 |
| Ein Druck löst zweimal aus | Sehr stark prellender Taster | `DEBOUNCE_MS` auf 40–50 erhöhen |
| Anzeige springt von selbst zur Weihnachtsuhr | Menü oder Einstellungen 60 s ohne Bedienung | So gewollt, siehe `MENU_TIMEOUT_MS` |
| Drehen auf der Uhr wechselt nicht bei jeder Raste zwischen Schnee und Kamin | Höchstens ein Wechsel pro 400 ms, damit ein schneller Dreh nicht hin und her schaltet | Kurz warten, dann erneut drehen |

## Adventskalender

| Symptom | Ursache | Abhilfe |
|---|---|---|
| Türchen wackelt nur, geht nicht auf | Es ist noch nicht dran: vor dem Dezember oder vor seinem Tag | Normal. Zum Testen das Datum stellen, siehe [Bedienung](bedienung.md#türchen-vor-dem-dezember-testen) |
| „Datum unbekannt“, kein Türchen geht auf | Noch keine Uhrzeit vom Internet und keine von Hand | WLAN prüfen oder *Einstellungen → Datum & Uhrzeit* |
| Am 1. Dezember sind schon Türchen offen | Sie wurden im selben Jahr zum Testen mit einem gestellten Dezember-Datum geöffnet | *Einstellungen → Kalender zurücksetzen* |
| Im Januar sind alle Türchen wieder zu | So gewollt: Außerhalb des Dezembers ist kein Türchen dran. Im nächsten Dezember beginnt der Kalender neu. | – |
| Geöffnete Türchen sind nach einem Neustart wieder zu | Kein LittleFS, im Log steht `[ADV]  FEHLER beim Speichern` | *Flash Size → 4MB (Sketch: 2MB, FS: 2MB)* |

## WLAN und Uhrzeit

| Symptom | Ursache | Abhilfe |
|---|---|---|
| Display zeigt „Uhrzeit fehlt – WLAN einrichten (USB)“ | Keine Zugangsdaten im LittleFS | Serieller Monitor, Befehl `wifi`, oder Uhrzeit im Menü von Hand stellen |
| Display zeigt „Kein Dateisystem“ | Flash-Aufteilung ohne LittleFS gewählt | *Flash Size → 4MB (Sketch: 2MB, FS: 2MB)*, per USB neu hochladen, WLAN neu eingeben |
| Von Hand gestellte Uhrzeit ist nach einem Neustart weg | Der Pico hat keine Uhr mit Batterie | Mit WLAN kommt die Internetzeit von selbst; ohne WLAN neu stellen |
| Uhrzeit läuft nach dem Stellen langsam davon | Die Zeitquelle steht auf „Manuell“, der Abgleich per NTP ruht. Der Quarz des Pico weicht einige Sekunden pro Tag ab. | Zeitquelle auf „Internet“ |
| „Bitte stellen unter Einstellungen“ | Zeitquelle „Manuell“, aber noch keine Uhrzeit gestellt | *Datum & Uhrzeit* stellen oder Zeitquelle auf „Internet“ |
| Schneehügel verschwinden um 0 oder 12 Uhr | So gewollt: Der Schnee wächst über 12 Stunden und schmilzt dann | – |
| Erster Verbindungsversuch mit Status 6 fehlgeschlagen | Kann beim ersten Versuch nach dem Einschalten vorkommen | Nichts tun, nach 15 s folgt der nächste Versuch |
| Netz wird nie gefunden | WLAN auf Kanal 12 oder 13 und *WiFi Region* auf *Worldwide* | *Werkzeuge → WiFi Region → Germany* |
| Verbunden, aber „Hole Uhrzeit …“ bleibt stehen | NTP (UDP-Port 123) wird blockiert, z. B. in Gast- oder Firmennetzen | Anderes Netz testen, NTP-Server des Routers in `NTP_SERVER_1` eintragen oder die Uhrzeit von Hand stellen |
| Uhrzeit um eine Stunde falsch | Zeitzone geändert oder `TZ_INFO` fehlerhaft | `TZ_INFO` prüfen, siehe [Firmware](firmware.md#zeit-und-zeitzone) |

## OTA-Updates

Für eine genaue Analyse beim Kompilieren *Werkzeuge → Debug Port → Serial* einstellen. Dann
schreibt der Core zusätzlich eigene Meldungen (`[begin]`, `[Updater]`) in den seriellen Monitor.

| Symptom | Ursache | Abhilfe |
|---|---|---|
| Update-Balken steht auf 100 %, nichts passiert | Firmware mit dem alten Update-Code (`httpUpdate`), siehe [OTA](ota.md#warum-kein-httpupdate) | Strom trennen. Den aktuellen Sketch per USB aufspielen; alle Releases nur aus dem aktuellen Sketch bauen |
| Ein Update klappt, das nächste hängt wieder | Das Release wurde mit altem Code gebaut. Entscheidend ist der Code, der auf dem Pico läuft. | Wie oben |
| „Fehlercode 12“ | Signatur ungültig: Image unsigniert oder mit anderem Schlüssel signiert | `Signed binary` im Build-Log prüfen, dieselbe `private.key` verwenden |
| „kein Release gefunden“, im Menü „Fehler“ | Kein veröffentlichtes Release, nur Entwurf oder Pre-Release, Repository privat, oder `UPDATE_REPO` zeigt auf ein anderes Repository | Release veröffentlichen, nicht als Pre-Release; Repository öffentlich; `UPDATE_REPO` prüfen |
| Releases im neuen Repository werden nicht gefunden | Auf dem Pico läuft noch Firmware, die das alte Repository abfragt | Einmal per USB oder LAN flashen, siehe [OTA: Umzug](ota.md#umzug-in-ein-neues-repository) |
| Release `v1` im neuen Repository wird ignoriert | Die Nummer ist kleiner als `FW_VERSION` (10) | Versionsnummern weiterzählen: `v11`, `v12`, … |
| Pico findet das Release, lädt aber nicht | Tag-Nummer nicht größer als `FW_VERSION` | Tag `v` + neue Versionsnummer |
| Pico lädt dasselbe Release immer wieder | `FW_VERSION` im Release nicht erhöht | Die Firmware erkennt das selbst und überspringt das Release; neues Release mit korrekter Nummer anlegen |
| Eigene Änderungen verschwinden nach 30 s | Testbuild mit kleinerer `FW_VERSION` als das neueste Release | `FW_VERSION` erhöhen oder `UPDATE_REPO ""` |
| GitHub nimmt einen Release-Anhang nicht an („Something went really wrong“) | Leere Datei (0 Byte) | Datei prüfen. `version.txt` wird nicht mehr gebraucht; nur `firmware.bin` hochladen |
| Netzwerkport erscheint nicht in der IDE | Pico nicht im WLAN oder mDNS im Netz blockiert | Mit `info` WLAN prüfen; notfalls per USB hochladen |
| LAN-Upload bricht am Ende ab | Unsignierte `.bin` gesendet | `tools/platform.local.txt` installieren, siehe [OTA](ota.md#platformlocaltxt) |

## Sensor

| Symptom | Ursache | Abhilfe |
|---|---|---|
| „Kein BMP280/BME280 gefunden“ | Sensor nicht am I2C-Bus oder CSB auf GND (SPI-Modus) | Verdrahtung, CSB auf 3V3; im Log muss 0x76 oder 0x77 auftauchen |
| `[SENS] … unbekannte Chip-ID` | Anderer Sensor auf 0x76/0x77, z. B. BMP180 oder BME680 | Wird nicht unterstützt |
| Keine Luftfeuchte auf der Temperaturseite | Es ist ein BMP280, der keine Feuchte misst | BME280 verwenden (Chip-ID 0x60) |
| Temperatur einige Grad zu hoch | Eigenerwärmung durch Pico, WLAN-Chip und Display | Sensor an ein paar Zentimeter Kabel absetzen, im Gehäuse unten; Rest mit `TEMP_OFFSET_C` ausgleichen |
| Verlauf zeigt „Noch zu wenig Daten“ | Der erste Wert kommt 10 s nach dem Start, danach alle 15 min; nach jedem Neustart beginnt der Verlauf neu | Warten; die Kurve braucht mindestens zwei Werte |
| Kein Trendpfeil beim Luftdruck | Der Trend braucht Werte von vor 3 Stunden | Nach 3 Stunden Laufzeit erscheint er |
| Luftdruck 40–60 hPa unter dem Wetterbericht | Absoluter Druck am Standort, der Wetterbericht rechnet auf Meereshöhe um | Eigene Höhe in `ALTITUDE_M` eintragen |

## Drehknopf

| Symptom | Ursache | Abhilfe |
|---|---|---|
| Keine Reaktion | CLK oder DT nicht angeschlossen, falsche Pins in `ENC_CLK`/`ENC_DT` | Beide Signale anschließen, Konstanten prüfen |
| Zwei Rasten pro Schritt nötig | Drehgeber mit zwei Signalwechseln pro Raste | `ENC_STEPS_PER_DETENT = 2` |
| Menü und Türchen laufen falsch herum | Drehrichtung vertauscht | `ENC_REVERSE = true` oder CLK und DT tauschen |
| Auswahl springt beim Drehen manchmal zurück | Schlechte Kontakte, sehr starkes Prellen | Kurze Leitungen; bei Bedarf 100 nF von CLK und DT gegen GND |
