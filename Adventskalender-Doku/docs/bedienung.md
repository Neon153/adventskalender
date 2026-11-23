# Bedienung

Bedient wird alles mit dem **Drehknopf** (Drehgeber KY-040 mit eingebautem Taster).

| Aktion | Wirkung |
|---|---|
| **lang drücken** (0,6 s) | Menü öffnen. Im Menü: Menü wieder schließen, zurück zur letzten Ansicht. |
| **drehen** | in Menüs auswählen, im Kalender ein Türchen weiter, auf der Uhr Schnee ↔ Kamin |
| **kurz drücken** | auswählen, Türchen öffnen, weiter zum nächsten Feld |

„Lang“ gilt schon während des Haltens: Nach 0,6 s öffnet sich das Menü, das Loslassen danach zählt
nicht mehr als kurzer Druck.

Nach dem Einschalten läuft die **Weihnachtsuhr**. Menü und Einstellungen kehren nach **60 s ohne
Bedienung** von selbst zur Weihnachtsuhr zurück; eine angefangene Eingabe von Datum und Uhrzeit
wird dabei verworfen. Weihnachtsuhr, Adventskalender und Temperatur bleiben stehen, bis man sie
wechselt.

## Menü

![Menü](images/menue.png)

```mermaid
flowchart TD
    UHR["Weihnachtsuhr<br/>(nach dem Einschalten)"]
    MENU{"Menü"}
    ADV["Adventskalender"]
    TEMP["Temperatur"]
    SET["Einstellungen"]
    UHR -- "lang drücken" --> MENU
    MENU --> ADV
    MENU --> UHR
    MENU --> TEMP
    MENU --> SET
    UHR -- "kurz drücken" --> ADV
    SET --> DT["Datum & Uhrzeit"]
    SET --> ZQ["Zeitquelle"]
    SET --> RST["Kalender zurücksetzen"]
    SET --> INFO["Info"]
    SET --> UPD["Update suchen"]
```

Beim Öffnen ist der Eintrag der Ansicht vorgewählt, aus der man kommt. Aus den Einstellungen
heraus ist das „Einstellungen“.

## Weihnachtsuhr

| Schnee | Kaminfeuer |
|---|---|
| ![Weihnachtsuhr mit Schnee](images/weihnachtsuhr.png) | ![Weihnachtsuhr mit Kaminfeuer](images/kamin.png) |

Oben steht das Datum, darunter die Uhrzeit mit Sekunden.

- **Schnee:** Hinter der Uhr fallen Flocken in drei Größen. Kleine fallen langsamer, das wirkt
  räumlich. Unten wachsen über **12 Stunden** ein paar Schneehügel, höchstens 11 Pixel hoch, damit
  die Uhr frei bleibt. Um **0 und 12 Uhr** schmilzt der Schnee in 2 Minuten weg, dann beginnt es
  von vorn. Die Hügel hängen an der Uhrzeit: Nach einem Neustart sind sie sofort wieder so hoch,
  wie es der Tageszeit entspricht.
- **Kaminfeuer:** Ein Dreh am Knopf, egal in welche Richtung, schaltet auf den Kamin um, der
  nächste wieder zurück. Die Uhrzeit wird dabei etwas kleiner, damit der Kamin die untere Hälfte
  bekommt. Sechs Flammen flackern unabhängig voneinander, dazwischen steigen Funken auf.
- **Geschenk oben rechts:** Ist das heutige Türchen noch zu, zeigt die Uhr ein kleines Geschenk mit
  der Nummer. **Kurz drücken** springt direkt zu diesem Türchen.

![Uhrzeit fehlt](images/einrichten.png)

Solange keine gültige Uhrzeit vorliegt, steht statt der Uhr ein Hinweis, woran es liegt: WLAN noch
nicht eingerichtet, Verbindung wird aufgebaut, Uhrzeit wird geholt, WLAN getrennt oder kein
Dateisystem. Die Uhrzeit lässt sich dann auch von Hand stellen, siehe
[Einstellungen](#datum--uhrzeit).

## Adventskalender

| Heute | Später | Öffnen | Geöffnet |
|---|---|---|---|
| ![Heutiges Türchen](images/tuerchen.png) | ![Zukünftiges Türchen](images/tuerchen-zukunft.png) | ![Türchen geht auf](images/tuerchen-oeffnet.png) | ![Überraschung](images/ueberraschung.png) |

Beim Öffnen des Kalenders ist das **heutige Türchen** ausgewählt, vor dem Dezember Türchen 1.
Drehen wechselt zwischen den Türchen 1 bis 24; die Pfeile links und rechts zeigen, ob es in diese
Richtung weitergeht.

| Türchen | Anzeige | kurz drücken |
|---|---|---|
| noch nicht dran | Nummer, darunter „Noch N Tage“ | Tür wackelt, bleibt zu |
| heute dran, zu | Nummer mit Stern, „Heute! Bitte drücken“ | Tür schwingt auf, dahinter die Überraschung |
| früher dran, zu | Nummer, „Drücken zum Öffnen“ | wie heute: verpasste Türchen lassen sich nachholen |
| offen | direkt die Überraschung | – |

Wann ein Türchen dran ist, richtet sich allein nach dem Datum:

- Im **Dezember** ist Türchen N ab dem N. dran. Vom 24. bis 31. Dezember sind alle 24 dran.
- **Januar bis November** ist keins dran. Alle zeigen ihre Nummer und die Tage bis zum
  1. Dezember; auch die im letzten Dezember geöffneten erscheinen wieder geschlossen.
- Beginnt ein **neuer Dezember**, schließt die Firmware alle Türchen aus dem Vorjahr von selbst.
- Ohne gültiges Datum („Datum unbekannt“) bleibt jedes Türchen zu.

Die **Leiste ganz oben** zeigt alle 24 Türchen auf einen Blick: gefülltes Kästchen = offen,
Rahmen = darf geöffnet werden, Punkt = noch nicht dran. Der Strich darunter markiert das gewählte
Türchen.

Welche Türchen offen sind, speichert die Firmware im Dateisystem des Pico. Das überlebt Neustarts,
Stromausfälle und Updates. Zurücksetzen geht über *Einstellungen → Kalender zurücksetzen*.

### Türchen vor dem Dezember testen

1. *Einstellungen → Datum & Uhrzeit* auf einen Tag im Dezember stellen, z. B. den 24.
2. Türchen öffnen und Überraschungen ansehen.
3. *Einstellungen → Kalender zurücksetzen → Ja*. Sonst sind diese Türchen am echten 1. Dezember
   schon offen: Sie wurden im Dezember desselben Jahres geöffnet, die Firmware hält sie also für
   gültig.
4. *Einstellungen → Zeitquelle* zurück auf „Internet“ oder den Pico neu starten.

## Temperatur

| Übersicht | Temperatur 24 h | Luftdruck 24 h |
|---|---|---|
| ![Raumklima](images/temperatur.png) | ![Temperaturverlauf](images/verlauf-temperatur.png) | ![Luftdruckverlauf](images/verlauf-luftdruck.png) |

Drehen oder kurz drücken wechselt zwischen drei Ansichten; die Punkte oben rechts zeigen, welche
gerade zu sehen ist.

**Übersicht:** Temperatur groß mit Thermometer, darunter Luftfeuchte (nur BME280) und Luftdruck mit
Trendpfeil, ganz unten ein Hinweis zum Raumklima. Mit einem BMP280 steht dort nur der Luftdruck,
weil dieser Sensor keine Feuchte misst.

| Hinweis | Bedingung |
|---|---|
| Feucht: lüften | Luftfeuchte über 65 % (nur BME280) |
| Luft sehr trocken | Luftfeuchte unter 30 % (nur BME280) |
| Kalt | unter 16 °C |
| Etwas kühl | 16 bis unter 19 °C |
| Wohlfühlklima | 19 bis unter 24 °C |
| Warm | 24 bis unter 27 °C |
| Sehr warm | ab 27 °C |

Die Feuchte-Hinweise haben Vorrang, weil man dagegen etwas tun kann.

**Trendpfeil:** Er vergleicht den Luftdruck mit dem Wert von vor 3 Stunden. Steigend oder fallend
heißt: mindestens 1 hPa Änderung, sonst waagrecht. In den ersten 3 Stunden nach dem Einschalten
fehlt der Pfeil.

**Verlauf:** Alle 15 Minuten ein Messwert, 96 Werte = 24 Stunden. Links stehen der höchste und der
niedrigste Wert, unten die Zeitachse. Die Kurve ist mindestens 1 °C bzw. 4 hPa hoch skaliert, damit
Rauschen nicht wie eine Schwankung aussieht. Der Verlauf liegt nur im Arbeitsspeicher und beginnt
nach jedem Neustart von vorn.

## Einstellungen

![Einstellungen](images/einstellungen.png)

Vier Einträge sind gleichzeitig sichtbar, der Balken rechts zeigt die Position in der Liste.

### Datum & Uhrzeit

![Datum und Uhrzeit stellen](images/datum.png)

Nacheinander Tag, Monat, Jahr, Stunde und Minute: drehen ändert das markierte Feld, kurz drücken
geht zum nächsten, nach der Minute wird gespeichert. Lang drücken bricht ab. Der Tag passt sich dem
Monat an (31. Januar → Februar wird zum 28. bzw. 29.). Sommer- und Winterzeit bestimmt die Firmware
selbst.

Mit dem Speichern schaltet die Zeitquelle auf „Manuell“: Der Abgleich per NTP ruht, sonst würde er
die gestellte Zeit bei der nächsten Abfrage überschreiben. Der Pico hat **keine Uhr mit Batterie**.
Nach einem Neustart oder Stromausfall gilt deshalb wieder die Internetzeit. Ohne WLAN muss die Zeit
dann neu gestellt werden.

### Zeitquelle

Schaltet zwischen „Internet“ (NTP) und „Manuell“ um. Zurück auf „Internet“ holt sich der Pico die
Zeit nach wenigen Sekunden neu, sofern er mit dem WLAN verbunden ist.

### Kalender zurücksetzen

![Kalender zurücksetzen](images/zuruecksetzen.png)

Schließt nach einer Rückfrage alle 24 Türchen. Vorgewählt ist „Nein“.

### Info

![Info](images/info.png)

WLAN-Zustand mit Signalstärke, Netzname, IP-Adresse, Zeitquelle und Firmware-Version. Kurz drücken
führt zurück zu den Einstellungen.

### Update suchen

Startet sofort die Suche nach einem neuen GitHub-Release, statt auf die nächste Prüfung zu warten.
Rechts neben dem Eintrag steht das Ergebnis: „läuft …“, „aktuell“, „Fehler“ oder „kein WLAN“.
Findet der Pico eine neuere Version, erscheint die Update-Anzeige, siehe unten.

## Während eines Updates

![Update-Anzeige](images/update.png)

Läuft ein Update, zeigt das Display den Fortschritt, egal welche Ansicht gerade offen war. Der
Drehknopf ist dann ohne Funktion. Nach dem Neustart läuft wieder die Weihnachtsuhr. Geöffnete
Türchen und WLAN-Daten bleiben erhalten. Mehr dazu in [OTA-Updates](ota.md).
