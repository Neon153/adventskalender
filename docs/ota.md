# OTA-Updates

Neue Firmware kommt auf zwei Wegen ohne USB-Kabel auf den Pico:

| | LAN-Upload | Internet-Update |
|---|---|---|
| Auslöser | Hochladen in der Arduino-IDE | der Pico selbst: 30 s nach dem Verbinden, dann alle 6 h; sofort mit *Einstellungen → Update suchen* oder dem Befehl `update` |
| Quelle | der PC | das neueste Release dieses Repositorys |
| Reichweite | gleiches Netz wie der PC | überall mit Internet |
| Verbindung | IDE → Pico, Port 2040 | Pico → GitHub, HTTPS. Keine Portfreigabe im Router |
| Signatur nötig | ja | ja |
| Typischer Einsatz | Entwickeln und Testen | fertige Versionen verteilen |

Beide Wege schreiben das neue Image zuerst ins LittleFS. Erst nach erfolgreicher Prüfung kopiert
der OTA-Bootloader des Cores es beim nächsten Start in den Programmspeicher. WLAN-Daten und
geöffnete Türchen liegen in eigenen Dateien im LittleFS und bleiben erhalten.

## Signatur

Der Pico nimmt nur Firmware an, die mit **deinem** privaten Schlüssel signiert ist (RSA-2048,
SHA-256). Ein unsigniertes oder fremd signiertes Image lehnt er mit Fehlercode 12 ab.

### Schlüssel erzeugen

Einmalig im Sketch-Ordner `adventskalender/`, also im Hauptordner des Repositorys:

```bash
openssl genrsa -out private.key 2048
openssl rsa -in private.key -pubout -out public.key
```

Mehr ist nicht nötig. Der arduino-pico-Core prüft bei jedem Kompilieren, ob die beiden Dateien im
Sketch-Ordner liegen:

- `public.key` vorhanden: Er baut den öffentlichen Schlüssel in die Firmware ein. Die IDE meldet
  `Enabling binary signing`.
- `private.key` vorhanden: Er signiert das fertige Image. Die IDE meldet `Signed binary: …`.
  Dazu muss `openssl` im Suchpfad liegen (unter Windows z. B. aus Git for Windows).

Ob die Signaturprüfung auf dem Pico aktiv ist, zeigt der Befehl `info`:

```
Signatur   aktiv (nur signierte Updates)
```

**Drei Regeln:**

1. `private.key` **nie** ins Repository. Sie steht deshalb in `.gitignore`.
2. `private.key` **sichern**. Ohne sie lässt sich keine Firmware mehr signieren, die der Pico
   annimmt; dann hilft nur ein Upload per USB.
3. **Keine neuen Schlüssel erzeugen.** Ein Pico, der mit dem alten öffentlichen Schlüssel läuft,
   lehnt alles ab, was mit einem neuen signiert ist. `public.key` lässt sich jederzeit aus
   `private.key` neu erzeugen (zweiter Befehl oben).

Die Schlüssel liegen im Sketch-Ordner, nicht im Repository. Wer den Sketch in einen neuen Ordner
umzieht oder das Repository neu klont, kopiert beide Dateien von Hand mit. Sonst fehlt im
Build-Log die Zeile `Signed binary`, und der Pico lehnt das Update ab.

### platform.local.txt

Der Core legt die signierte Firmware als `.bin.signed` neben die unsignierte `.bin`. Zwei Stellen
greifen aber auf die `.bin` zu:

- der **Netzwerk-Upload der IDE**: Er würde die unsignierte Datei schicken, die der Pico ablehnt.
- die IDE 1.8 legt beim **Exportieren** ohnehin nur die `.uf2` in den Sketch-Ordner, keine `.bin`.

`tools/platform.local.txt` ergänzt den Build um einen Schritt: Bei einem signierten Build ersetzt
er die `.bin` durch die signierte Version und kopiert sie zusätzlich als **`firmware.bin`** in den
Sketch-Ordner. Ohne `private.key` passiert nichts, und eine alte `.bin.signed` aus einem früheren
Build wird nie verwendet.

Ablage (Versionsordner anpassen, nach jedem Update des Cores neu hineinkopieren, dann die IDE neu
starten):

| Installation | Ordner |
|---|---|
| Arduino-IDE als Snap (Ubuntu) | `~/snap/arduino/current/.arduino15/packages/rp2040/hardware/rp2040/<version>/` |
| Linux | `~/.arduino15/packages/rp2040/hardware/rp2040/<version>/` |
| Windows | `%LOCALAPPDATA%\Arduino15\packages\rp2040\hardware\rp2040\<version>\` |
| macOS | `~/Library/Arduino15/packages/rp2040/hardware/rp2040/<version>/` |

## Ein Release veröffentlichen

1. `FW_VERSION` im Sketch um 1 erhöhen, z. B. auf `11`.
2. Kompilieren (Haken in der IDE). Danach liegt die signierte `firmware.bin` im Sketch-Ordner.
3. Auf GitHub in `Neon153/adventskalender` ein Release anlegen:
   - **Tag:** `v11`, also `v` + `FW_VERSION`
   - **Anhang:** nur `firmware.bin`
   - **nicht** als Pre-Release markieren; Pre-Releases zählen nicht als „latest“

   Mit der GitHub-CLI geht das in einem Schritt:
   ```bash
   gh release create v11 firmware.bin --title "v11" --repo Neon153/adventskalender
   ```
4. Der Pico holt sich das Update bei der nächsten Prüfung. Sofort geht es mit
   *Einstellungen → Update suchen*, mit `update` im seriellen Monitor oder durch kurzes Trennen vom
   Strom.

Ein leeres Repository hat keinen Bereich *Releases*. Es braucht mindestens eine Datei, z. B. ein
kurzes README. Ob ein Release gefunden wird, lässt sich im Browser prüfen:
`https://github.com/Neon153/adventskalender/releases/latest/download/firmware.bin` muss den Download
starten.

### Öffentliches Repository

Das Repository muss **öffentlich** sein. Release-Anhänge privater Repositorys sind nur mit Token
erreichbar, und ein Token gehört nicht in eine Firmware.

- Während des Advents 2026 lagen in `Neon153/adventskalender` nur ein kurzes README und die Releases,
  weil der Quelltext alle Überraschungen im Klartext enthält. Seit dem 30.12.2026 liegt hier das ganze
  Projekt.
- GitHub hängt an jedes Release automatisch „Source code (zip)“ an, gebaut aus dem Commit, auf den
  der Tag zeigt. Bei `v3` und `v4` ist das noch der Commit mit dem README; der Quelltext zu `v4`
  steht im Hauptzweig.
- `private.key` und `public.key` stehen in `.gitignore`. Vor jedem Push trotzdem mit `git status`
  prüfen, dass `private.key` nicht dabei ist.

## Versionslogik

- Der Pico fragt über die GitHub-API (`/repos/…/releases/latest`) den Tag des neuesten Releases ab
  und liest die Zahl daraus: `v11` → 11, `v11.1` → 11.
- Er lädt nur, wenn diese Zahl **größer** als seine eigene `FW_VERSION` ist. Ältere oder gleiche
  Versionen ignoriert er.
- **Zählung:** Die Releases heißen `v1` bis `v4`. In der Entwicklung liefen eigene Nummern bis 23. Wo
  in dieser Dokumentation „Firmware 18“ oder „Firmware 20“ steht, ist diese Entwicklungsnummer
  gemeint; Release `v4` ist Entwicklungsstand 23. Das nächste Release braucht `FW_VERSION` 5 und den
  Tag `v5`.
- **Schutz vor Update-Schleifen:** Vor dem Neustart schreibt der Pico die Zielversion nach
  `/ota_target.txt`. Meldet die neue Firmware danach eine kleinere `FW_VERSION` (Zahl im Sketch
  vergessen zu erhöhen), lädt er dieses Release nicht noch einmal und schreibt eine Warnung in den
  seriellen Monitor.
- **Testbuilds per LAN-Upload oder USB** brauchen eine `FW_VERSION`, die mindestens so hoch ist wie
  das neueste Release. Sonst holt sich der Pico nach 30 s das Release zurück, und die eigenen
  Änderungen scheinen „ignoriert“ zu werden. Alternativ während der Entwicklung
  `#define UPDATE_REPO ""` setzen.
- Für die Update-Prüfung zählt der Code, der **auf dem Pico läuft**, nicht der heruntergeladene.
  Ein Release, das mit älterem Code gebaut wurde, bringt dessen Fehler wieder mit.

**Wann geprüft wird:**

| Lage | nächste Prüfung |
|---|---|
| nach dem Verbinden mit dem WLAN | 30 s später |
| kein neues Release, oder keine `firmware.bin` im Release | 6 h später (Wartungsmodus: 10 min) |
| Netzfehler bei der Abfrage (GitHub nicht erreichbar) | 30 min später (Wartungsmodus: 10 min) |
| Download abgebrochen | 30 min, 1 h, 2 h, 4 h, danach alle 6 h (Wartungsmodus ab 10 min) |
| Image verworfen (Signatur falsch) | 6 h später, auch im Wartungsmodus |
| Wartungsmodus | 5 s nach dem Verbinden, dann alle 10 min |
| *Einstellungen → Update suchen*, Befehl `update` | sofort |

Gescheiterte Downloads werden seltener wiederholt, weil jeder rund 145 Flash-Blöcke löscht, siehe
[Flash-Verschleiß](firmware.md#flash-verschleiß). Eine bloße Abfrage schreibt nichts.

GitHub erlaubt ohne Anmeldung 60 API-Abfragen pro Stunde und IP-Adresse. Bei diesen Abständen spielt
das keine Rolle; das Intervall sollte aber nicht unter einige Minuten sinken. Wird das Repository
umbenannt oder übertragen, antwortet die API mit einer Weiterleitung; der Pico folgt ihr (ab
Firmware 18).

## Umzug in ein neues Repository

Das Projekt begann als NTP-Uhr im Repository `Neon153/Pico2W-NTP-Uhr` und ist für den
Adventskalender nach `Neon153/adventskalender` umgezogen. Der Pico fragt immer das Repository ab,
das in `UPDATE_REPO` steht, und zwar das der Firmware, **die gerade auf ihm läuft**. Für einen
Umzug gilt deshalb:

1. Neues Repository auf GitHub anlegen, **öffentlich**.
2. Im Sketch `#define UPDATE_REPO "Neon153/<Neues-Repo>"` eintragen.
3. Den lokalen Ordner auf das neue Repository umstellen und hochladen:
   ```bash
   git remote set-url origin https://github.com/Neon153/<Neues-Repo>.git
   git push -u origin main
   ```
4. Die Firmware **einmal per USB oder LAN-Upload** aufspielen. Ein Release im neuen Repository
   findet die alte Firmware nicht, sie fragt ja noch das alte ab.
5. Ab jetzt Releases nur noch im neuen Repository. Die Versionsnummern **zählen weiter**; ein
   Release `v1` im neuen Repository wäre für einen Pico mit `FW_VERSION` 10 „älter“ und würde
   ignoriert.

Ein Repository nur **umzubenennen** (*Settings → Repository name*) hilft nicht ohne diese Schritte.
GitHub leitet die alte Adresse zwar weiter, aber die Abfrage der Versionsnummer folgt keinen
Weiterleitungen. Auch dann also `UPDATE_REPO` anpassen und einmal per USB oder LAN flashen.

## Ablauf eines Internet-Updates

```mermaid
sequenceDiagram
    participant P as Pico (Kern 0)
    participant API as api.github.com
    participant GH as github.com / CDN
    participant FS as LittleFS
    participant BL as OTA-Bootloader
    P->>API: GET /repos/…/releases/latest
    API-->>P: tag_name "v11"
    Note over P: 11 > FW_VERSION?
    P->>GH: GET …/releases/latest/download/firmware.bin
    GH-->>P: 302-Weiterleitung auf das CDN
    GH-->>P: firmware.bin (ca. 550 KB)
    P->>FS: Image schreiben, Fortschritt aufs Display
    Note over P: HTTPS-Verbindung schließen
    P->>FS: SHA-256 bilden, RSA-Signatur prüfen
    P->>FS: Auftrag für den Bootloader, /ota_target.txt
    P->>BL: Neustart
    BL->>BL: Image in den Programmspeicher kopieren
    BL->>P: neue Firmware startet
```

Der serielle Monitor protokolliert jeden Schritt (Zahlen durch `…` ersetzt):

```
[OTA]  Pruefe https://api.github.com/repos/Neon153/adventskalender/releases/latest
[OTA]  neuestes Release: Tag "v11"
[OTA]  installiert v10, verfuegbar v11
[OTA]  Lade https://github.com/Neon153/adventskalender/releases/latest/download/firmware.bin
[OTA]  firmware.bin: … Bytes
[OTA]  … von … Bytes gespeichert, Verbindung geschlossen
[OTA]  Thunk-Stack bisher max. … von 6400 Bytes
[OTA]  pruefe Signatur ...
[OTA]  Signaturpruefung ok, Update bereitgestellt (Fehler 0)
[OTA]  Neustart, der Bootloader kopiert jetzt die neue Firmware (ca. 10 s)
```

Laut Dokumentation des Cores übersteht das Update einen Stromausfall: Der Auftrag an den
Bootloader liegt im Flash, und nach dem Wiedereinschalten beginnt der Bootloader von vorn.

### Warum kein HTTPUpdate

Die erste Version nutzte die Bibliotheksfunktion `httpUpdate.update()` des Cores. Sie lädt,
prüft und legt das Image in einem Aufruf ab und schließt die HTTPS-Verbindung erst danach. Damit
blieb der Pico nach dem Download reproduzierbar bei der Signaturprüfung hängen.

Die genaue Ursache ist nicht nachgewiesen. Wahrscheinlich ist ein Überlauf des sogenannten
Thunk-Stacks: einem separaten Stapelspeicher von 6400 Bytes, den die Verschlüsselung und die
Signaturprüfung gemeinsam nutzen. Die eigene Funktion `downloadFirmware()` schließt die
Verbindung deshalb **vor** der Prüfung und protokolliert jeden Schritt. Seitdem läuft das Update
durch. Die Zeile `Thunk-Stack bisher max. … von 6400 Bytes` im Protokoll zeigt, wie viel davon
die Übertragung belegt hat.

## LAN-Upload aus der Arduino-IDE

Sobald der Pico im WLAN ist, erscheint er in der IDE unter *Werkzeuge → Port → Netzwerkports* als
`pico2w-uhr at 192.168.x.y` (der Name stammt noch aus der Zeit als NTP-Uhr und ist gleich
geblieben). Hochladen funktioniert dann wie per USB, nur über das Netz. Ohne
`tools/platform.local.txt` würde die IDE dabei die unsignierte `.bin` schicken, siehe
[oben](#platformlocaltxt).

Ein Passwort für den LAN-Upload setzt der Befehl `otapw`. Es wirkt erst nach einem Neustart, den
der Befehl selbst auslöst. Den Port 2040 **nie** im Router freigeben: ArduinoOTA schützt das
Passwort nur mit MD5 und ist für das lokale Netz gedacht.

## Was ein Update übersteht

Ein Update ersetzt nur das Programm. Das LittleFS mit den Daten bleibt, wie es ist; die neue
Firmware liest es beim Start wieder ein. Erhalten bleiben:

- geöffnete Türchen, Rekorde der beiden Spiele, gewählte Ansicht der Weihnachtsuhr (`/advent.txt`),
- WLAN-Zugangsdaten und LAN-OTA-Passwort (`/config.txt`).

Nicht erhalten bleibt die Uhrzeit, weil der Pico neu startet. Mit Internet holt er sie in wenigen
Sekunden wieder per NTP. War sie von Hand gestellt (WLAN ohne Internet, Update per LAN), muss sie
nach dem Update neu gestellt werden.

Zwei Bedingungen:

- **Gleiche Flash-Aufteilung.** *Flash Size* muss bei jedem Build **4MB (Sketch: 2MB, FS: 2MB)**
  sein. Mit einer anderen Aufteilung sucht die neue Firmware das LittleFS an der falschen Stelle,
  formatiert neu und verliert Türchen **und WLAN-Daten**; danach kommt kein Update mehr an. Ab
  Firmware 19 bricht das Kompilieren mit einer anderen Aufteilung deshalb mit `#error` ab.
- **Dateiformat.** `/advent.txt` besteht aus `schlüssel=wert`-Zeilen, unbekannte Schlüssel werden
  übersprungen. Neue Werte also immer als neuen Schlüssel ergänzen; die Bedeutung von `mask`
  (Bit 0 = Türchen 1) nie ändern.

Bis Firmware 18 ging ein Türchen verloren, das genau in den Sekunden geöffnet wurde, in denen der
Pico bei GitHub nach der Version fragte: Der Speicherauftrag wartete auf Kern 0, und der startete
nach dem Download neu, ohne ihn auszuführen. Ab Firmware 19 erledigt jeder gewollte Neustart
(Update aus dem Internet, LAN-Upload, Befehl `reboot`) offene Speicheraufträge vorher.

## Notfall-Patch

Der Fall, für den der Update-Weg da ist: Ein Fehler zeigt sich erst beim Beschenkten, und der Pico
ist nicht in Reichweite.

1. Den Fehler am eigenen Aufbau oder am PC (Vorschau-Werkzeuge) nachstellen.
2. Nur das Nötigste ändern. **WLAN-, Update- und Watchdog-Code nicht anfassen:** Ein Fehler dort
   lässt sich nur noch per USB beheben, weil genau dieser Code das nächste Update holen müsste.
3. `FW_VERSION` erhöhen und kompilieren. Im Build-Log muss `Signed binary` stehen; ohne Signatur
   lehnt der Pico das Image ab. `private.key` muss dafür im Sketch-Ordner liegen.
4. Wenn möglich zuerst am eigenen Aufbau testen (USB oder LAN-Upload) und dabei ein Türchen, die
   Weihnachtsuhr und *Update suchen* durchgehen. Ob der Watchdog greift, zeigen die Befehle `hang0`
   und `hang1`, siehe [Firmware](firmware.md#watchdog-und-wartungsmodus).
5. Release `v<FW_VERSION>` mit genau einer Datei `firmware.bin`, nicht als Pre-Release.
6. Der Pico holt es bei der nächsten Prüfung, siehe [Versionslogik](#versionslogik). Schneller geht
   es mit *Einstellungen → Update suchen* oder kurz Strom weg.

Was der Pico tut, wenn die laufende Firmware einen Fehler hat:

| Lage | Verhalten |
|---|---|
| Fehler beim Öffnen eines Türchens, Anzeige stürzt ab | Watchdog startet nach spätestens gut 2 min neu, danach läuft die Weihnachtsuhr. Update-Suche 30 s nach dem Verbinden. |
| Anzeige stürzt dreimal in Folge ab (z. B. schon in der Weihnachtsuhr) | [Wartungsmodus](firmware.md#watchdog-und-wartungsmodus): nur Text, Update-Suche 5 s nach dem Verbinden und alle 10 min |
| WLAN-Anmeldung oder LAN-Upload hängt im Core | Neustart nach spätestens gut 3 min, kein Wartungsmodus |
| Update kaputt: stürzt in `setup()` ab, WLAN- oder Update-Code defekt | nur noch USB |

## Sicherheit

- **Echtheit:** prüft die RSA-Signatur. Die HTTPS-Verbindung zu GitHub läuft deshalb ohne
  Prüfung des Serverzertifikats (`setInsecure()`); Zertifikate von GitHub und dem CDN wechseln, und
  eingebaute Zertifikate würden irgendwann ablaufen.
- **Was ein Angreifer im Netz erreichen kann:** ein Update verhindern oder eine **ältere**, von dir
  signierte Firmware unterschieben. Eigenen Code kann er nicht einspielen.
- **Keine Geheimnisse in der Firmware:** WLAN-Daten und OTA-Passwort liegen im LittleFS des Pico,
  nicht im Image. `firmware.bin` kann deshalb öffentlich im Release liegen.
- **Physischer Zugriff:** Wer den Pico per USB ausliest, kommt an die WLAN-Daten im LittleFS.

## Grenzen

- **Kein automatisches Zurückrollen.** Watchdog und Wartungsmodus fangen Hänger und Abstürze ab,
  solange der WLAN- und Update-Code intakt ist. Kommt eine neue Firmware nicht mehr ins WLAN, stürzt
  sie schon in `setup()` ab oder ist ihr Update-Code defekt, hilft nur ein Upload per USB. Neue
  Versionen deshalb erst per LAN-Upload testen und dann als Release veröffentlichen.
- Das Flash ist zweigeteilt (2 MB Programm, 2 MB Dateisystem). Ein Image darf höchstens so groß sein,
  wie im Dateisystem frei ist; derzeit sind es rund 550 KB.
- Zwischen zwei Prüfungen vergehen bis zu 6 Stunden, wenn man nicht *Update suchen* wählt, `update`
  eingibt oder den Pico neu startet.
