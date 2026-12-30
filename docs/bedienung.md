# Bedienung

Bedient wird alles mit dem **Drehknopf** (Drehgeber KY-040 mit eingebautem Taster).

| Aktion | Wirkung |
|---|---|
| **lang drücken** (0,6 s) | Menü öffnen. Im Menü: Menü wieder schließen, zurück zur letzten Ansicht. |
| **drehen** | in Menüs auswählen, im Kalender ein Türchen weiter, auf der Uhr Schnee → Kamin → Polarlicht → Silvester, auf dem kleinen Planeten ein Feld weiter |
| **kurz drücken** | auswählen, Türchen öffnen, weiter zum nächsten Feld, auf dem Planeten die Kräfte öffnen |

„Lang“ gilt schon während des Haltens: Nach 0,6 s öffnet sich das Menü, das Loslassen danach zählt
nicht mehr als kurzer Druck.

Nach dem Einschalten läuft die **Weihnachtsuhr**. Menü und Einstellungen kehren nach **60 s ohne
Bedienung** von selbst zur Weihnachtsuhr zurück; eine angefangene Eingabe von Datum und Uhrzeit
wird dabei verworfen. Wer vom kleinen Planeten aus ins Menü gegangen ist, landet stattdessen wieder
dort. Weihnachtsuhr, Adventskalender, Planet und Temperatur bleiben stehen, bis man sie wechselt.

## Menü

![Menü](images/menue.png)

```mermaid
flowchart TD
    UHR["Weihnachtsuhr<br/>(nach dem Einschalten)"]
    MENU{"Menü"}
    ADV["Adventskalender"]
    WELT["Kleiner Planet"]
    TEMP["Temperatur"]
    SET["Einstellungen"]
    UHR -- "lang drücken" --> MENU
    MENU --> ADV
    MENU --> UHR
    MENU --> WELT
    MENU --> TEMP
    MENU --> SET
    UHR -- "kurz drücken" --> ADV
    SET --> DT["Datum & Uhrzeit"]
    SET --> ZQ["Zeitquelle"]
    SET --> WLAN["WLAN"]
    SET --> RST["Kalender zurücksetzen"]
    SET --> INFO["Info"]
    SET --> UPD["Update suchen"]
```

Beim Öffnen ist der Eintrag der Ansicht vorgewählt, aus der man kommt. Aus den Einstellungen
heraus ist das „Einstellungen“.

## Weihnachtsuhr

| Schnee | Kaminfeuer | Polarlicht |
|---|---|---|
| ![Weihnachtsuhr mit Schnee](images/weihnachtsuhr.png) | ![Weihnachtsuhr mit Kaminfeuer](images/kamin.png) | ![Weihnachtsuhr mit Polarlicht](images/polarlicht.png) |

| **Silvester, vorher** | **Feuerwerk ab 0:00 Uhr** | |
| ![Berge mit drei startklaren Raketen](images/silvester.png) | ![Feuerwerk über den Bergen](images/silvester-feuerwerk.png) | |

Oben steht das Datum, darunter die Uhrzeit mit Sekunden (in der Silvesteransicht ohne).

- **Schnee:** Hinter der Uhr fallen Flocken in drei Größen. Kleine fallen langsamer, das wirkt
  räumlich. Unten wachsen über **12 Stunden** ein paar Schneehügel, höchstens 11 Pixel hoch, damit
  die Uhr frei bleibt. Um **0 und 12 Uhr** schmilzt der Schnee in 2 Minuten weg, dann beginnt es
  von vorn. Die Hügel hängen an der Uhrzeit: Nach einem Neustart sind sie sofort wieder so hoch,
  wie es der Tageszeit entspricht.
- **Umschalten:** Drehen nach rechts schaltet weiter (Schnee → Kamin → Polarlicht → Silvester → Schnee),
  nach links zurück. Die zuletzt gewählte Ansicht merkt sich der Pico und zeigt sie nach einem
  Neustart wieder.
- **Kaminfeuer:** Die Uhrzeit wird etwas kleiner, damit der Kamin die untere Hälfte bekommt. Sechs
  Flammen flackern unabhängig voneinander, dazwischen steigen Funken auf.
- **Polarlicht:** Zwei Lichtvorhänge mit heller Unterkante wogen langsam über einem Bergrücken,
  darüber funkeln Sterne. Damit sich nichts ins Display einbrennt, wandert der Bergrücken alle
  4 Minuten um ein Pixel weiter.
- **Silvester:** Die Berge der Polarlicht-Uhr unter klarem Himmel, davor drei Raketen.
  - Am 31. Dezember um **23:55 Uhr** wechselt die Weihnachtsuhr von selbst auf diese Ansicht. Kleiner
    Planet, Kalender und Temperatur machen dafür Platz, wenn sie 5 Minuten niemand bedient hat. Wer
    danach weiterdreht, behält seine Wahl.
  - Die letzten 10 Sekunden zählt die Uhr groß herunter. Um **0:00 Uhr** startet das Feuerwerk:
    10 Minuten voll, dann bis 0:30 Uhr einzelne Raketen. Danach stehen wieder drei Raketen bereit.
  - Von **Januar bis November** startet **kurz drücken** ein Feuerwerk von einer Minute. Drücken,
    während es läuft, schickt eine Rakete mehr hoch. Im Dezember führt der Knopf wie bei den anderen
    Ansichten zum Türchen.
  - Ausprobieren: *Einstellungen → Datum & Uhrzeit* auf den 31. Dezember, 23:58 Uhr stellen, danach
    die Zeitquelle zurück auf „Internet“. Dabei keine Türchen öffnen, sie blieben offen.
- **Geschenk oben rechts:** Ist das heutige Türchen noch zu, zeigt die Uhr ein kleines Geschenk mit
  der Nummer. **Kurz drücken** springt direkt zu diesem Türchen.

![Uhrzeit fehlt](images/einrichten.png)

Solange keine gültige Uhrzeit vorliegt, steht statt der Uhr ein Hinweis, woran es liegt: WLAN noch
nicht eingerichtet, Verbindung wird aufgebaut, Uhrzeit wird geholt, WLAN getrennt oder kein
Dateisystem. Das WLAN lässt sich direkt am Gerät einrichten, siehe [WLAN](#wlan), oder die Uhrzeit
von Hand stellen, siehe [Datum & Uhrzeit](#datum--uhrzeit).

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

Manche Überraschungen lassen sich bedienen. Dann steht auf dem Display, was Drehen und Drücken
bewirken; solange sie bedient werden, wechselt Drehen nicht das Türchen. **Lang drücken** führt
auch dort ins Menü.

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

## Kleiner Planet

| Eisenzeit | Mittelalter | Nacht, um 1775 |
|---|---|---|
| ![Hütten und Obstbaum](images/planet-eisenzeit.png) | ![Dom und Burg](images/planet-mittelalter.png) | ![Kontur einer Stadt mit Mond](images/planet-nacht.png) |
| **Industriezeit** | **Heute** | **Ganzer Planet** |
| ![Fabrik mit Schornstein](images/planet-industrie.png) | ![Hochhaus, Fernsehturm und Glasturm](images/planet-heute.png) | ![Planet mit Jahr, Einwohnern, Datum und Temperatur](images/planet-ganz.png) |

**Erst ab dem 24. Dezember 2026:** Bis dahin steht im Menü rechts neben „Kleiner Planet“ das Datum mit
einem Schloss. Ein Druck zeigt nur, wie viele Tage es noch sind. Um 0:00 Uhr verschwindet das Schloss
von selbst. Ohne gültige Uhrzeit bleibt der Planet zu, außer es gibt schon eine Welt.

![Menü mit gesperrtem Planeten](images/planet-gesperrt.png)

Zum Testen vorher: Datum von Hand auf den 24. Dezember stellen, danach die Zeitquelle zurück auf
„Internet“. Die Testwelt löscht der Pico dann nach einer Minute, und am 24. beginnt alles neu.

Beim ersten Öffnen entsteht in ein paar Sekunden eine Welt. Jede ist anders: Berge, Meer, Wälder und
vier Orte, die im Jahr **100 v. Chr.** als ein paar Hütten beginnen. In **30 Tagen** wachsen sie bis in
die Gegenwart. Danach läuft die Welt mit dem heutigen Datum weiter.

- **Uhrzeit, Jahreszeit und Wetter sind echt.** Ist es draußen Nacht, ist es auch auf dem Planeten
  Nacht: Dann sind nur noch Umrisse zu sehen. Im Winter liegt Schnee, im Herbst fallen die Blätter.
  Sinkt der gemessene Luftdruck, wird es auf dem Planeten eher regnerisch, steigt er, eher sonnig.
  Wer den Sensor in der Hand wärmt, wärmt auch den Planeten.
- **Die Welt läuft ohne Zuschauer weiter,** auch hinter einer anderen Ansicht. War der Pico aus,
  rechnet er die verpasste Zeit beim nächsten Mal nach, bis zu 400 Tage; dauert das länger, steht
  „Die Welt holt auf“ da.
- **Der Blick reist von selbst** zu dem, was gerade passiert, etwa zu einer neuen Burg oder zum ersten
  Auto. Drehen übernimmt die Führung; nach 25 Sekunden Ruhe wandert der Blick wieder allein.

**Kurz drücken** öffnet die Kräfte. Drehen wählt aus, noch einmal drücken wendet die Kraft auf das
Feld in der Mitte an.

![Kräfte: Regen](images/planet-kraefte.png)

| Kraft | Wirkung |
|---|---|
| Regen | holt Wasser aus dem Meer und lässt es über dem Feld regnen, bei Kälte schneien |
| Sonne | löst die Wolken auf und wärmt |
| Land | drehen hebt oder senkt das Feld, von Meer bis Gipfel; drücken beendet |
| Samen | sät, was zum Klima des Feldes passt; bei Kälte keimt es erst im Frühling |
| Wind | drehen stellt Richtung und Stärke, das hält etwa 5 Tage; drücken beendet |
| Idee | bringt dem Ort in der Nähe die nächste Erfindung früher |
| Planet | zeigt den ganzen Planeten mit Jahr, Einwohnern, Datum und Temperatur |
| Tempo | „30 Tage“ mit echter Uhr oder ein Zeitraffer: ganze Geschichte in 1 Stunde, 15 oder 5 Minuten |
| Neue Welt | fragt nach und beginnt dann mit einer neuen Welt; die alte verschwindet |

Der **Zeitraffer** läuft nur, solange der Planet zu sehen ist. In der Gegenwart angekommen, schaltet
er von selbst auf die echte Uhr zurück.

Gut zu wissen: Wer unter *Einstellungen → Datum & Uhrzeit* das Datum vorstellt, etwa um Türchen zu
testen, lässt auch die Welt um diese Tage altern. Das Zurückstellen macht das nicht rückgängig.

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

### WLAN

Wechselt das WLAN direkt am Gerät, ohne PC. Rechts neben dem Eintrag steht das aktuelle Netz.

| WLAN | Netze | Passwort | Fehlschlag |
|---|---|---|---|
| ![WLAN-Menü](images/wlan.png) | ![Gefundene Netze](images/wlan-liste.png) | ![Passwort eingeben](images/passwort.png) | ![Keine Verbindung](images/wlan-fehler.png) |

**WLAN:** oben der aktuelle Zustand, darunter drei Einträge:

| Eintrag | Wirkung |
|---|---|
| Netz suchen | sucht Netze in der Umgebung (drei Durchgänge, rund 10 Sekunden) und zeigt sie als Liste |
| Name eingeben | für versteckte Netze, die in keiner Suche auftauchen: erst den Netznamen, dann das Passwort eingeben |
| Zurück | zurück zu den Einstellungen |

**Netze:** sortiert nach Signalstärke, rechts die Balken, ein Schloss steht vor Netzen mit Passwort.
Sendet ein Netz über mehrere Zugangspunkte, erscheint es nur einmal. Die Liste zeigt höchstens 32
Netze; darunter stehen „Neu suchen“ und „Zurück“. Ein Netz ohne Schloss verbindet sofort, bei den
anderen folgt die Passworteingabe.

**Passwort und Netzname eingeben:** Unter der Eingabezeile steht eine Zeichentabelle, darunter
eine Zeile mit Feldern.

| Aktion | Wirkung |
|---|---|
| drehen | wandert durch die Zeichen, nach dem letzten Zeichen weiter durch die Felder unten |
| kurz drücken auf ein Zeichen | hängt es an; die Auswahl bleibt stehen, doppelte Buchstaben gehen also mit zweimal Drücken |
| `abc` `ABC` `123` `#+!` | wechselt die Zeichentabelle: Klein-, Großbuchstaben, Ziffern, Sonderzeichen; das Leerzeichen steht bei `#+!` als kleine Wanne ganz vorn |
| Pfeil mit Kreuz | löscht das letzte Zeichen |
| `OK` | fertig |
| lang drücken | bricht ab, zurück ins Menü |

Vom ersten Zeichen aus führt **ein Schritt zurück direkt auf OK**, zwei auf Löschen. Oben rechts
steht, wie viele Zeichen schon eingegeben sind und wie viele höchstens gehen (Netzname 32,
Passwort 63). WPA-Passwörter haben mindestens 8 Zeichen; ein leeres Passwort bedeutet „Netz ohne
Passwort“. Das Passwort ist während der Eingabe lesbar, damit sich Tippfehler finden lassen. Für
die Eingabe bleiben 3 Minuten ohne Bedienung, statt der sonst üblichen 60 Sekunden.

**Verbinden:** Der Pico meldet sich beim Router an (bis zu 10 s) und wartet dann auf seine
IP-Adresse (bis zu 15 s). Klappt es, speichert er die neuen Zugangsdaten und meldet „WLAN
gespeichert“. Klappt es nicht, nennt die Anzeige den Grund: „Passwort falsch“, „Netz nicht
gefunden“ oder „Keine IP vom Router“; lässt sich der Grund nicht bestimmen, steht dort „Passwort
falsch?“. Klappt es nicht, **bleibt alles beim Alten:** Die
bisherigen Zugangsdaten werden nicht überschrieben, und der Pico verbindet sich wieder mit dem
bisherigen Netz. „Nochmal“ führt zurück zur Eingabe, das Passwort steht noch drin und lässt sich
korrigieren.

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

## Wartungsmodus

![Wartungsmodus](images/wartungsmodus.png)

Steht oben „Wartung“, ist die Anzeige mehrmals hintereinander abgestürzt. Der Kalender wartet dann
auf ein Update, das den Fehler behebt, und sucht dafür alle 10 Minuten im Internet. Die Zeile über
dem Strich zeigt den Stand: WLAN, „Suche Update …“, „Noch kein neues Update“. Kommt das Update,
erscheint die Update-Anzeige, danach läuft alles wieder normal.

- Nichts tun und den Kalender eingeschaltet im WLAN lassen ist richtig.
- **Knopf lang drücken** oder kurz den Stecker ziehen startet normal neu. Tritt der Fehler wieder
  auf, kommt der Wartungsmodus nach drei Abstürzen zurück.
- Geöffnete Türchen und WLAN-Daten bleiben erhalten.
