/*
  adventskalender.ino
  -------------------
  Digitaler Adventskalender mit Weihnachtsuhr auf dem Raspberry Pi Pico 2 W.
  1,3"-OLED (SH1106, 128x64, I2C), BMP280/BME280, Drehgeber KY-040 mit Taster.
  Uhrzeit per NTP aus dem Internet oder von Hand gestellt, Updates per OTA.

  Bedienung (Drehgeber):
    lang drücken (0,6 s)  Menü öffnen. Im Menü: Menü wieder schließen.
    Menü                  drehen: auswählen, kurz drücken: öffnen
    Weihnachtsuhr         drehen: Schneefall, Kaminfeuer, Polarlicht, Silvester
                          (Silvester: ab Januar startet kurz drücken ein Feuerwerk)
                          kurz drücken: zum heutigen Türchen
    Adventskalender       drehen: Türchen wählen, kurz drücken: Türchen öffnen
    Kleiner Planet        drehen: den Planeten drehen, kurz drücken: Kräfte
                          (Regen, Sonne, Land, Samen, Wind, Idee, ganzer Planet,
                          Tempo, neue Welt)
    Temperatur            drehen oder drücken: Übersicht, Verlauf Temperatur,
                          Verlauf Luftdruck
    Einstellungen         Datum & Uhrzeit, Zeitquelle, WLAN, Kalender zurücksetzen,
                          Info, Update suchen
  Nach dem Einschalten läuft die Weihnachtsuhr. Menü und Einstellungen kehren
  nach 60 s ohne Bedienung zur Weihnachtsuhr zurück, oder zum Planeten, wenn man
  von dort kam.

  Adventskalender:
    Im Dezember ist Türchen N ab dem N. verfügbar (ab dem 24. alle). Geöffnete
    Türchen stehen im LittleFS (/advent.txt) und überleben Neustarts und
    Updates. Beginnt ein neuer Dezember, schließen sich alle Türchen von
    selbst. Die Überraschungen kommen in drawSurprise().

  Kleiner Planet (planet.h, planet_*.cpp):
    Eine Welt mit Wetter, Jahreszeiten, Tieren und vier Orten, die von 100 v. Chr.
    bis heute wachsen. Sie entsteht beim ersten Öffnen und läuft danach nach der
    echten Uhr weiter, auch wenn sie nicht zu sehen oder der Pico aus ist (bis zu
    400 Tage werden nachgerechnet). Gespeichert wird sie in /world.bin. Bis zum
    24.12.2026 ist sie gesperrt (WORLD_UNLOCK).

  Zeit:
    Standard ist die Internetzeit (NTP). Wird Datum/Uhrzeit in den
    Einstellungen von Hand gestellt, schaltet NTP ab, bis die Zeitquelle
    wieder auf "Internet" steht oder der Pico neu startet. Der Pico hat keine
    Uhr mit Batterie: Nach einem Stromausfall gilt wieder die Internetzeit.

  Updates ohne USB-Kabel:
    1) LAN / Arduino IDE (ArduinoOTA)
       Werkzeuge -> Port -> Netzwerkports -> "pico2w-uhr at 192.168.x.y"
       und normal hochladen. PC und Pico müssen im selben Netz sein.
    2) Internet / GitHub Releases (Pull-Prinzip)
       Der Pico fragt nach dem Verbinden und dann alle 6 h über die GitHub-API
       das neueste Release ab und liest die Versionsnummer aus dem Tag
       (v10 -> 10). Ist sie größer als FW_VERSION, lädt er firmware.bin aus
       diesem Release, prüft die Signatur und startet neu.
       Ins Release gehört nur firmware.bin, der Tag heißt v<FW_VERSION>.

  Sicherheit:
    - Firmware wird mit RSA-2048 signiert (private.key/public.key im
      Sketch-Ordner, Signatur erzeugt der Core automatisch beim Kompilieren).
    - WLAN-Zugangsdaten und OTA-Passwort stehen NICHT im Programm, sondern
      im LittleFS des Pico.

  Arduino-IDE-Einstellungen:
    Board:       Raspberry Pi Pico 2W (Core von Earle F. Philhower)
    Flash Size:  4MB (Sketch: 2MB, FS: 2MB)   <- PFLICHT für OTA
    WiFi Region: Germany
    Bibliothek:  U8g2

  Ersteinrichtung (einmalig per USB):
    Sketch per USB hochladen. WLAN entweder am Gerät einrichten
    (Einstellungen -> WLAN) oder im seriellen Monitor (115200, "Neue Zeile")
    mit "wifi". Befehle: "help".

  Verdrahtung (alle Module an 3V3, nicht an 5 V):
    OLED SH1106:      VCC->3V3(OUT) Pin 36, GND->Pin 38, SDA->GP0 Pin 1, SCL->GP1 Pin 2
    BMP280/BME280:    am selben I2C-Bus: VCC->3V3, GND, SDA->GP0, SCL->GP1
                      SDO an GND = Adresse 0x76, an 3V3 = 0x77 (wird automatisch erkannt)
    Drehgeber KY-040: +->3V3, GND, CLK->GP2 Pin 4, DT->GP27 Pin 32, SW->GP26 Pin 31

  Aufteilung auf die Kerne:
    Core 0: WLAN, SNTP, OTA, Dateisystem, serielle Befehle   (darf blockieren)
    Core 1: Display, Sensor, Drehgeber, Bedienung, I2C-Bus    (tickt immer weiter)

  Watchdog und Wartungsmodus (damit ein Notfall-Update immer ankommt):
    Beide Kerne melden regelmäßig, dass sie noch laufen. Hängt einer zu lange,
    startet der Hardware-Watchdog den Pico neu. Stürzt Core 1 (Anzeige) dreimal
    in Folge ab, startet der Pico im Wartungsmodus: nur ein Textbildschirm,
    keine Türchen, und Core 0 sucht sofort und dann alle 10 min nach einem Update.
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Updater.h>
#include <StackThunk.h>
#include <ArduinoOTA.h>
#include <LittleFS.h>
#include <Updater_Signing.h>      // vom Core erzeugt: ARDUINO_SIGNING = 1, wenn public.key im Sketch-Ordner liegt
#include <Wire.h>
#include <U8g2lib.h>
#include <time.h>
#include <sys/time.h>
#include <math.h>
#include <pico/mutex.h>
#include <hardware/gpio.h>
#include <lwip/apps/sntp.h>
#include <pico/cyw43_arch.h>         // Linkstatus und Suche direkt beim Funktreiber
#include <hardware/watchdog.h>       // Watchdog und seine Scratch-Register (überleben einen Watchdog-Neustart)
#include "planet.h"                  // Kleiner Planet: planet_bild.cpp, planet_modell.cpp, planet_ablauf.cpp

// Das LittleFS (WLAN-Daten, OTA-Passwort, offene Türchen) liegt an einer festen
// Stelle im Flash, die "Werkzeuge -> Flash Size" festlegt. Ein Update mit anderer
// Aufteilung sucht es an der falschen Stelle, formatiert neu und verliert alles,
// auch die WLAN-Daten. Danach käme kein weiteres Update mehr an.
#if !defined(FS_START) || FS_START != 270524416 || FS_END != 272621568
#error "Werkzeuge -> Flash Size muss '4MB (Sketch: 2MB, FS: 2MB)' sein, sonst sind nach dem Update WLAN und Tuerchen weg"
#endif

// ============================ Konfiguration ============================

// Vor JEDEM Release um 1 erhöhen. Der Release-Tag muss v<FW_VERSION> heißen.
// Muss größer sein als das neueste GitHub-Release, sonst holt sich der Pico
// nach 30 s das (ältere) Release zurück.
#define FW_VERSION 4

static const char *HOSTNAME = "pico2w-uhr";           // mDNS-Name, erscheint als Netzwerkport in der IDE

// GitHub-Repository für Internet-Updates ("" = Internet-Updates aus).
// Muss öffentlich sein: Release-Assets privater Repos brauchen einen Token,
// und der gehört nicht in eine Firmware. Das Repository enthält deshalb nur ein
// README und die Releases; der Quelltext wird nicht veröffentlicht.
#define UPDATE_REPO "Neon153/adventskalender"
static const uint32_t UPDATE_INTERVAL_MS    = 6UL * 60UL * 60UL * 1000UL;   // alle 6 h
static const uint32_t UPDATE_FIRST_DELAY_MS = 30UL * 1000UL;                // 30 s nach WLAN-Verbindung
static const uint32_t UPDATE_RETRY_MS       = 30UL * 60UL * 1000UL;         // nach einem Netzfehler schon nach 30 min

static const char *NTP_SERVER_1 = "de.pool.ntp.org";
static const char *NTP_SERVER_2 = "ptbtime1.ptb.de";
static const char *TZ_INFO      = "CET-1CEST,M3.5.0,M10.5.0/3";   // MEZ/MESZ

static const uint8_t  PIN_SDA = 0;
static const uint8_t  PIN_SCL = 1;
static const uint32_t I2C_CLOCK_HZ = 400000;
#define OLED_SSD1306 0                                    // 0 = SH1106 (1,3"), 1 = SSD1306

// Drehgeber (KY-040). Die Pins an deine Verdrahtung anpassen.
static const uint8_t  ENC_CLK = 2;
static const uint8_t  ENC_DT  = 27;
static const uint8_t  ENC_SW  = 26;                       // Taster: kurz = auswählen, lang = Menü
static const int      ENC_STEPS_PER_DETENT = 4;           // Flanken pro Raste; braucht es 2 Rasten pro Schritt: auf 2 setzen
static const bool     ENC_REVERSE = false;                // Drehrichtung umkehren
static const uint32_t LONG_PRESS_MS  = 600;               // ab hier gilt der Druck als lang
static const uint32_t DEBOUNCE_MS    = 25;
static const uint32_t MENU_TIMEOUT_MS = 60000;            // Menüs -> Weihnachtsuhr ohne Bedienung
static const uint32_t NEWYEAR_IDLE_MS = 5UL * 60UL * 1000UL;   // Silvester: so lange unbedient, dann von Planet & Co. zur Uhr wechseln
static const uint32_t TEXT_TIMEOUT_MS = 180000;           // Texteingabe (WLAN-Passwort) braucht länger

// Höhe über Meeresspiegel in m. 0 = absoluter Luftdruck am Standort.
// Wetterberichte zeigen den auf Meereshöhe umgerechneten Druck; mit deiner
// Höhe hier sind die Werte vergleichbar (pro 100 m etwa 12 hPa Unterschied).
static const float    ALTITUDE_M = 0.0f;
// Korrektur der Temperatur in °C. Liegt der Sensor im Gehäuse nah am Pico,
// misst er zu warm: Wert mit einem Thermometer vergleichen, z. B. -1.5f.
static const float    TEMP_OFFSET_C = 0.0f;
static const uint32_t HIST_INTERVAL_MS = 15UL * 60UL * 1000UL;   // Verlauf: ein Wert alle 15 min, 96 Werte = 24 h

static const uint32_t WIFI_TIMEOUT_MS = 10000;           // Anmelden am Router
static const uint32_t DHCP_TIMEOUT_MS = 15000;           // danach auf die IP-Adresse warten
static const uint32_t WIFI_RETRY_MS   = 15000;
static const uint32_t WIFI_RETRY_SLOW_MS = 60000;        // nach 3 Fehlversuchen in Folge: Core 0 bleibt für die Bedienung frei
static const time_t   VALID_EPOCH     = 1700000000;      // ab hier gilt die Uhrzeit als gesetzt

// Watchdog: Jeder Kern meldet sich regelmäßig ("Herzschlag"). Bleibt ein
// Herzschlag länger aus als hier erlaubt, wird der Hardware-Watchdog nicht mehr
// gefüttert und startet den Pico nach WDT_HW_MS neu.
static const uint32_t WDT_HW_MS       = 8000;            // Hardware-Watchdog
static const uint32_t WDT_CORE0_MS    = 180000;          // Core 0 blockiert legitim bis ca. 1 min (WLAN, TLS)
static const uint32_t WDT_CORE1_MS    = 120000;          // Core 1, auch bei hängendem I2C-Bus (1 s Timeout je Übertragung)
static const uint8_t  SAFE_MODE_AFTER = 3;               // Abstürze von Core 1 in Folge -> Wartungsmodus
static const uint32_t CRASH_CLEAR_MS  = 5UL * 60UL * 1000UL;    // 5 min stabil: Absturzzähler zurück auf 0
static const uint32_t SAFE_CHECK_DELAY_MS    = 5000;            // Wartungsmodus: erste Update-Suche 5 s nach WLAN
static const uint32_t SAFE_CHECK_INTERVAL_MS = 10UL * 60UL * 1000UL;   // ... danach alle 10 min

// ======================================================================

static const bool  INTERNET_UPDATE = sizeof(UPDATE_REPO) > 1;
static const char *RELEASE_API_URL = "https://api.github.com/repos/" UPDATE_REPO "/releases/latest";
static const char *FIRMWARE_URL    = "https://github.com/" UPDATE_REPO "/releases/latest/download/firmware.bin";

static const char *CONFIG_PATH   = "/config.txt";
static const char *CONFIG_TMP    = "/config.tmp";
static const char *OTA_MARK_PATH = "/ota_target.txt";
static const char *ADVENT_PATH   = "/advent.txt";
static const char *ADVENT_TMP    = "/advent.tmp";
static const char *WORLD_PATH    = "/world.bin";      // Kleiner Planet
static const int      WORLD_UNLOCK        = 20261224;                     // ab diesem Tag (JJJJMMTT) spielbar, 0 = keine Sperre
static const char    *WORLD_UNLOCK_TEXT   = "24.12.";                     // so steht es im Menü
static const uint32_t WORLD_FORGET_MS     = 60UL * 1000UL;                // gesperrt und Uhr per NTP bestätigt: so lange, dann Testwelt löschen
static const uint32_t WORLD_SAVE_MS       = 3UL * 60UL * 60UL * 1000UL;   // alle 3 h sichern
static const uint32_t WORLD_SAVE_DIRTY_MS = 10UL * 60UL * 1000UL;         // nach einem Eingriff, solange die Welt zu sehen ist
static const uint32_t WORLD_SAVE_LEAVE_MS = 60UL * 1000UL;                // nach einem Eingriff, wenn man die Welt verlassen hat

#if OLED_SSD1306
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#else
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#endif

// ==== RENDER BEGIN ====  (reine Funktionen: Zeichnen, Animation, Kalenderlogik; kein Hardwarezugriff)

// Alle Typen stehen hier oben, vor der ersten Funktion: Die Arduino IDE 1.8
// setzt ihre automatisch erzeugten Funktionsprototypen vor die erste Funktion.

enum NetState : uint8_t { NET_NO_CONFIG, NET_CONNECTING, NET_CONNECTED, NET_DISCONNECTED };
enum UpdState : uint8_t { UPD_NONE, UPD_RUNNING, UPD_DONE, UPD_FAILED };
enum ChkState : uint8_t { CHK_IDLE, CHK_RUNNING, CHK_LATEST, CHK_FAILED, CHK_NO_WIFI };

enum Scr : uint8_t { SCR_XCLOCK, SCR_ADVENT, SCR_CLIMATE, SCR_WORLD, SCR_MENU, SCR_SETTINGS, SCR_DATEEDIT, SCR_CONFIRM, SCR_INFO,
                     SCR_WIFI, SCR_WIFI_LIST, SCR_TEXT, SCR_WIFI_CONN };
enum SetItem : uint8_t { SET_DATETIME, SET_SOURCE, SET_WIFI, SET_RESET, SET_INFO, SET_UPDATE, SET_BACK, SET_COUNT };
enum WifiOp : uint8_t { WOP_IDLE, WOP_CONNECTING, WOP_OK, WOP_OK_NOSAVE, WOP_FAILED };   // Verbinden aus dem WLAN-Menü
enum WifiFail : uint8_t { WF_UNKNOWN, WF_AUTH, WF_NONET, WF_NOIP };
enum TxtPurpose : uint8_t { TXT_SSID, TXT_PASS };
enum TxtResult : uint8_t { TXT_NONE, TXT_DONE };
enum Anim : uint8_t { ANIM_NONE, ANIM_OPEN, ANIM_SHAKE };
enum ClockFace : uint8_t { FACE_SNOW, FACE_FIRE, FACE_AURORA, FACE_NEWYEAR, FACE_COUNT };   // Ansichten der Weihnachtsuhr
enum NyKind : uint8_t { NY_BALL, NY_WILLOW, NY_RING, NY_HEART };   // Arten von Feuerwerk
enum WdtCause : uint8_t { WDT_CAUSE_NONE, WDT_CAUSE_CORE0, WDT_CAUSE_CORE1, WDT_CAUSE_HW };   // Grund für einen Watchdog-Neustart

// Alles, was das Display von Core 0 braucht. Core 0 schreibt, Core 1 kopiert (beides unter Mutex).
struct UiState {
  uint8_t  netState;
  int8_t   rssi;
  bool     ntpOk;          // letzte NTP-Abfrage beantwortet
  bool     fsOk;           // LittleFS vorhanden
  uint32_t attempts;       // WLAN-Verbindungsversuche
  uint32_t fwVersion;
  uint8_t  updState;
  uint8_t  updPercent;
  bool     updInternet;    // Quelle: true = GitHub, false = Arduino IDE (LAN)
  int      updError;
  char     ssid[33];
  uint8_t  ip[4];
  bool     timeManual;     // Uhrzeit von Hand gestellt, NTP aus
  uint8_t  chkState;       // Ergebnis der letzten Update-Suche
  bool     advLoaded;      // Kalenderstand aus dem LittleFS gelesen (nur beim Start)
  uint32_t advMask;
  uint16_t advSeason;
  uint16_t gameBest;       // Rekord im Spiel hinter Türchen 12
  uint16_t slopeBest;      // Rekord im Spiel hinter Türchen 19 (m)
  uint8_t  clockFace;      // zuletzt gewählte Ansicht der Weihnachtsuhr (ClockFace)
  uint8_t  wifiOp;         // Verbinden aus dem WLAN-Menü (WifiOp)
  uint8_t  connDone;       // connId des Auftrags, zu dem wifiOp das Ergebnis ist
  uint8_t  wifiAttempt;    // Verbindungsversuch 1 oder 2
  uint8_t  wifiFail;       // Grund des letzten Fehlschlags (WifiFail)
  bool     scanBusy;       // WLAN-Suche läuft (Core 1 setzt, Core 0 löscht)
  uint8_t  scanPass;       // Suchdurchgang 1..SCAN_PASSES
  uint8_t  scanSeq;        // zählt hoch, sobald neue Suchergebnisse bereitliegen
};

// Aufträge von Core 1 an Core 0 (Netzwerk, Zeit und Dateisystem gehören Core 0)
struct UiRequest {
  bool     setTime;        // epoch übernehmen, NTP aus
  time_t   epoch;
  bool     setSource;      // Zeitquelle umschalten
  bool     manual;
  bool     saveAdvent;     // Kalenderstand speichern
  uint32_t advMask;
  uint16_t advSeason;
  uint16_t gameBest;
  uint16_t slopeBest;
  uint8_t  clockFace;
  bool     checkUpdate;    // sofort nach Update suchen
  bool     wifiScan;       // WLAN-Netze suchen
  bool     wifiConnect;    // mit wSsid/wPass verbinden, nur bei Erfolg speichern
  uint8_t  connId;         // Nummer des Verbindungsauftrags, kommt in UiState.connDone zurück
  char     wSsid[33];
  char     wPass[64];
  bool     reboot;         // Neustart (Wartungsmodus: Knopf lang gedrückt)
};

// Ergebnis einer WLAN-Suche (Core 0 schreibt, Core 1 kopiert)
static const uint8_t SCAN_MAX    = 32;
static const uint8_t SCAN_PASSES = 3;
struct WifiScan {
  uint8_t count;
  char    ssid[SCAN_MAX][33];
  int8_t  rssi[SCAN_MAX];
  bool    open[SCAN_MAX];  // ohne Passwort
};

// Texteingabe mit dem Drehknopf (Netzname, Passwort)
struct TextEdit {
  char    buf[64];         // bis 63 Zeichen (WPA) + Ende
  uint8_t len;
  uint8_t maxLen;
  uint8_t set;             // Zeichensatz: 0 abc, 1 ABC, 2 123, 3 Sonderzeichen
  uint8_t sel;             // Auswahl: erst die Zeichen des Satzes, dann 6 Felder (Sätze, Löschen, OK)
  uint8_t purpose;         // TXT_SSID oder TXT_PASS
};

// Zustand der Türchen zum Mitmachen (Core 1): Spiele hinter Türchen 12 und 19,
// Muster der Lichterkette hinter Türchen 14
static const uint8_t GAME_ITEMS = 6;               // gleichzeitig fallende Geschenke
enum GameState : uint8_t { GAME_START, GAME_RUN, GAME_END };
struct GameItem {
  float   x, y, v;         // Position (links oben), Fallgeschwindigkeit in px/s
  uint8_t kind;            // 0 Geschenk (+1), 1 Stern (+3)
  bool    on;
};
struct GiftGame {
  uint8_t  state;          // GameState
  uint32_t t0, last, nextSpawn, popT, missT;
  int      sledX, score, best, popX, popY, popVal, missX;
  uint32_t seed;
  bool     newBest;
  GameItem it[GAME_ITEMS];
};
struct SlopeObs {
  float   y;
  int16_t x;
  uint8_t kind;            // 0 Tanne, 1 Stein, 2 Schneemann
  bool    on;
};
static const uint8_t SLOPE_OBS = 8;                // gleichzeitige Hindernisse
struct SlopeGame {
  uint8_t  state;          // GameState
  uint32_t t0, last, nextSpawn, hitT;
  float    dist;           // gefahrene Strecke in m
  int      sledX, lives, best;
  bool     newBest;
  uint32_t seed;
  SlopeObs ob[SLOPE_OBS];
};
struct StarPt {            // Stern eines Sternbilds
  int8_t x, y, mag;        // mag: 2 hell, 1 mittel
};
struct DoorPlay {
  GiftGame  game;          // Türchen 12
  SlopeGame slope;         // Türchen 19
  uint8_t  lightPat;       // Muster der Lichterkette ab lightBase
  uint32_t lightBase;
};

// Messwerte des BMP280/BME280 (nur Core 1)
struct Climate {
  bool  present;           // Sensor gefunden
  bool  valid;             // letzte Messung gültig
  bool  hasHum;            // BME280: mit Luftfeuchte
  float tempC;
  float humPct;
  float pressHpa;          // bei ALTITUDE_M > 0 auf Meereshöhe umgerechnet
};

static const uint8_t HIST_LEN = 96;                       // 96 x 15 min = 24 h
struct ClimateHist {
  int16_t  t10[HIST_LEN];  // Temperatur in 0,1 °C
  uint16_t p10[HIST_LEN];  // Luftdruck in 0,1 hPa
  uint8_t  count;
  uint8_t  head;           // nächster Schreibplatz
};

static const uint8_t FLAKE_COUNT = 28;
struct Flake {
  float   x, y;
  float   vy;              // Fallgeschwindigkeit in Pixel/s
  float   phase;           // seitliches Pendeln
  uint8_t kind;            // 0 = Punkt, 1 = Kreuz, 2 = Stern
};
// Silvesteransicht: laufende Feuerwerke. Das von Mitternacht folgt der Uhrzeit,
// das andere startet per Knopf.
struct NewYear {
  bool     autoOn;         // 1. Januar, 0:00 bis 0:30 Uhr
  uint32_t autoMs;         // millis() um 0:00 Uhr
  bool     manOn;          // per Knopf gestartet
  uint32_t manMs;
  uint32_t extraMs[4];     // einzelne Raketen per Knopf, 0 = keine
  uint8_t  extraNext;
  int      switchedYear;   // für dieses Neujahr hat die Uhr schon umgeschaltet
};

// Eine Rakete: Alter, Start und Ziel, Größe, Art, Startwert für den Zufall
struct NyShot {
  float    age, sx, tx, ty, r;
  uint8_t  kind;
  uint32_t seed;
};

struct Snow {
  Flake    f[FLAKE_COUNT];
  uint32_t rng;
  bool     init;
};

struct DateEdit {
  int16_t v[5];            // Tag, Monat, Jahr, Stunde, Minute
  uint8_t field;           // gerade bearbeitetes Feld
};

static const int DISP_W = 128;
static const int DISP_H = 64;
static const float K_PI = 3.14159265f;
static const uint8_t SET_VISIBLE = 4;                     // sichtbare Zeilen in den Einstellungen

static const char *const WOCHENTAG[7] = { "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" };
static const char *const MONAT[12] = { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli",
                                       "August", "September", "Oktober", "November", "Dezember" };

// ---------- Pixelgrafiken: '#' = Pixel an ----------

static const char *const ICON_CAL[9] = {
  "..#...#..",
  "#########",
  "#########",
  "#.......#",
  "#.#.#.#.#",
  "#.......#",
  "#.#.#.#.#",
  "#.......#",
  "#########",
};
static const char *const ICON_CLOCK[9] = {
  "..#####..",
  ".#.....#.",
  "#...#...#",
  "#...#...#",
  "#...###.#",
  "#.......#",
  "#.......#",
  ".#.....#.",
  "..#####..",
};
static const char *const ICON_PLANET[9] = {
  ".......##",
  "..####..#",
  ".######.#",
  ".#####.#.",
  ".####.##.",
  ".#...###.",
  "#..#####.",
  "#..####..",
  "##.......",
};
static const char *const ICON_LOCK[9] = {
  "..###..",
  ".#...#.",
  ".#...#.",
  "#######",
  "#######",
  "###.###",
  "###.###",
  "#######",
  "#######",
};
static const char *const ICON_THERMO[9] = {
  "...#.....",
  "..#.#.##.",
  "..#.#....",
  "..###.##.",
  "..###....",
  ".#####...",
  ".#####...",
  ".#####...",
  "..###....",
};
static const char *const ICON_GEAR[9] = {
  "...#.#...",
  ".#.###.#.",
  "..#####..",
  "####.####",
  "###...###",
  "####.####",
  "..#####..",
  ".#.###.#.",
  "...#.#...",
};
static const char *const ICON_GIFT7[7] = {
  ".#.#.#.",
  "..###..",
  "#######",
  "#..#..#",
  "#######",
  "#..#..#",
  "#######",
};
static const char *const IMG_STAR[7] = {
  "...#...",
  "...#...",
  "#######",
  ".#####.",
  "..###..",
  ".##.##.",
  ".#...#.",
};
static const char *const IMG_GIFT[16] = {
  "...##......##...",
  "..#..#....#..#..",
  "..#...#..#...#..",
  "...#...##...#...",
  "....########....",
  "################",
  "#......##......#",
  "#......##......#",
  "################",
  ".#.....##.....#.",
  ".#.....##.....#.",
  ".#.....##.....#.",
  ".#.....##.....#.",
  ".#.....##.....#.",
  ".#.....##.....#.",
  ".##############.",
};
static const char *const IMG_TREE[16] = {
  ".......#.......",
  "......###......",
  ".......#.......",
  "......###......",
  ".....#####.....",
  "....###.###....",
  "......###......",
  ".....#####.....",
  "....##.####....",
  "...#########...",
  ".....#####.....",
  "...####.####...",
  "..###########..",
  ".#############.",
  "......###......",
  "......###......",
};

// ---------- kleine Helfer ----------

static int clampi(int v, int lo, int hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

static int wrapRange(int v, int lo, int hi) {
  int n = hi - lo + 1;
  return lo + ((v - lo) % n + n) % n;
}

static bool isLeap(int y) {
  return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static int daysInMonth(int m, int y) {
  static const uint8_t D[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  return (m == 2 && isLeap(y)) ? 29 : D[(m - 1) % 12];
}

// xorshift32: schneller Zufall für die Animationen
static uint32_t rnd(uint32_t &s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}

static float rnd01(uint32_t &s) {
  return (float)(rnd(s) >> 8) * (1.0f / 16777216.0f);
}

// Zahl mit einer Nachkommastelle ohne printf-Float-Unterstützung, z. B. "-0.3"
static void fmtTenths(char *buf, size_t n, float v) {
  long t = lroundf(v * 10.0f);
  long a = labs(t);
  snprintf(buf, n, "%s%ld.%ld", (t < 0) ? "-" : "", a / 10, a % 10);
}

static void px(U8G2 &d, int x, int y) {
  if (x >= 0 && x < DISP_W && y >= 0 && y < DISP_H) {
    d.drawPixel(x, y);
  }
}

// Pixelgrafik aus Textzeilen zeichnen, scale vergrößert jeden Pixel zu einem Quadrat
static void drawAscii(U8G2 &d, int x, int y, const char *const *rows, int n, int scale) {
  for (int r = 0; r < n; r++) {
    for (int c = 0; rows[r][c]; c++) {
      if (rows[r][c] != '#') {
        continue;
      }
      if (scale <= 1) {
        px(d, x + c, y + r);
      } else {
        d.drawBox(x + c * scale, y + r * scale, scale, scale);
      }
    }
  }
}

static void drawCentered(U8G2 &d, int y, const char *s) {
  d.drawUTF8((DISP_W - (int)d.getUTF8Width(s)) / 2, y, s);
}

// Text mit schwarzem Rand: Schneeflocken laufen dahinter vorbei, ohne die Schrift anzuknabbern
static void drawHalo(U8G2 &d, int x, int y, const char *s) {
  d.setDrawColor(0);
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      if (dx || dy) {
        d.drawUTF8(x + dx, y + dy, s);
      }
    }
  }
  d.setDrawColor(1);
  d.drawUTF8(x, y, s);
}

static void drawHaloCentered(U8G2 &d, int y, const char *s) {
  drawHalo(d, (DISP_W - (int)d.getUTF8Width(s)) / 2, y, s);
}

// WLAN-Symbol, 11x9 Pixel, linke obere Ecke (x, y)
static void drawWifiIcon(U8G2 &d, int x, int y, uint8_t netState, int8_t rssi) {
  if (netState != NET_CONNECTED) {
    d.drawLine(x + 1, y,     x + 9, y + 8);
    d.drawLine(x + 9, y,     x + 1, y + 8);
    return;
  }
  int bars = (rssi >= -55) ? 4 : (rssi >= -67) ? 3 : (rssi >= -78) ? 2 : (rssi >= -89) ? 1 : 0;
  for (int i = 0; i < 4; i++) {
    int h  = 3 + i * 2;
    int bx = x + i * 3;
    if (i < bars) {
      d.drawBox(bx, y + 9 - h, 2, h);
    } else {
      d.drawHLine(bx, y + 8, 2);
    }
  }
}

// Überschrift mit Linie darunter
static void drawTitle(U8G2 &d, const char *title) {
  d.setFont(u8g2_font_helvB10_tf);
  d.drawUTF8(0, 11, title);
  d.drawHLine(0, 13, DISP_W);
}

// Punkte rechts oben: gefüllt = aktuelle Ansicht
static void drawDots(U8G2 &d, int count, int sel) {
  for (int i = 0; i < count; i++) {
    int x = DISP_W - 3 - (count - 1 - i) * 7;
    if (i == sel) {
      d.drawDisc(x, 6, 2);
    } else {
      d.drawCircle(x, 6, 2);
    }
  }
}

// Schild "Geschenk + Nummer", rechtsbündig bis xRight
static void drawDoorBadge(U8G2 &d, int xRight, int y, int door) {
  char buf[12];
  snprintf(buf, sizeof buf, "%d", door);
  d.setFont(u8g2_font_helvB08_tf);
  int w = 7 + 3 + (int)d.getUTF8Width(buf) + 5;
  int x = xRight - w + 1;
  d.setDrawColor(0);
  d.drawBox(x - 1, y, w + 1, 12);                 // Abstand zu den Schneeflocken
  d.setDrawColor(1);
  d.drawRBox(x, y, w, 11, 2);
  d.setDrawColor(0);
  drawAscii(d, x + 3, y + 2, ICON_GIFT7, 7, 1);
  d.drawUTF8(x + 12, y + 9, buf);
  d.setDrawColor(1);
}

// Startbild für ca. 1,5 s nach dem Einschalten
static void startScreen(U8G2 &d) {
  char buf[24];
  drawAscii(d, (DISP_W - 15) / 2, 3, IMG_TREE, 16, 1);
  d.setFont(u8g2_font_helvB10_tf);
  drawCentered(d, 37, "Adventskalender");
  d.setFont(u8g2_font_helvR08_tf);
  snprintf(buf, sizeof buf, "Firmware v%d", FW_VERSION);
  drawCentered(d, 54, buf);
}

// ---------- Weihnachtsuhr: Schnee ----------

// Schneehöhe 0..1: wächst über 12 h, um 0 und 12 Uhr schmilzt sie in 2 min weg
static float snowLevel(const struct tm &t) {
  const long MELT_S = 120;
  long s = (t.tm_hour % 12) * 3600L + t.tm_min * 60L + t.tm_sec;
  if (s < MELT_S) {
    return 1.0f - (float)s / MELT_S;
  }
  return (float)(s - MELT_S) / (float)(43200L - MELT_S);
}

// Höhe der Schneedecke je Spalte in Pixel: ein paar weiche Hügel, höchstens 11 px
static void snowSurface(uint8_t *h, float level) {
  static const float HC[5] = { 12.0f, 44.0f, 76.0f, 104.0f, 124.0f };   // Mitte
  static const float HW[5] = { 22.0f, 24.0f, 22.0f, 17.0f, 13.0f };     // halbe Breite
  static const float HA[5] = { 7.5f,  4.5f,  9.0f,  5.0f,  6.0f };      // Höhe
  for (int x = 0; x < DISP_W; x++) {
    float v = 1.5f;
    for (int i = 0; i < 5; i++) {
      float dx = fabsf(x - HC[i]);
      if (dx < HW[i]) {
        v += HA[i] * 0.5f * (1.0f + cosf(K_PI * dx / HW[i]));
      }
    }
    if (v > 11.0f) {
      v = 11.0f;
    }
    h[x] = (uint8_t)(v * level + 0.5f);
  }
}

static void flakeSpawn(Flake &f, uint32_t &rng, bool anywhere) {
  static const float VMIN[3]   = { 5.0f, 9.0f, 14.0f };   // kleine Flocken sind "weiter weg" und langsamer
  static const float VRANGE[3] = { 4.0f, 6.0f, 6.0f };
  float r = rnd01(rng);
  f.kind  = (r < 0.55f) ? 0 : (r < 0.88f) ? 1 : 2;
  f.vy    = VMIN[f.kind] + rnd01(rng) * VRANGE[f.kind];
  f.x     = rnd01(rng) * DISP_W;
  f.y     = anywhere ? rnd01(rng) * DISP_H : -3.0f - rnd01(rng) * 12.0f;
  f.phase = rnd01(rng) * 2.0f * K_PI;
}

static void snowStep(Snow &s, const uint8_t *surf, float dt) {
  if (!s.init) {
    if (s.rng == 0) {
      s.rng = 0x9E3779B9u;
    }
    for (int i = 0; i < FLAKE_COUNT; i++) {
      flakeSpawn(s.f[i], s.rng, true);
    }
    s.init = true;
  }
  for (int i = 0; i < FLAKE_COUNT; i++) {
    Flake &f = s.f[i];
    f.phase += dt * (0.7f + 0.2f * f.kind);
    f.y     += f.vy * dt;
    f.x     += sinf(f.phase) * (2.0f + 2.5f * f.kind) * dt;
    if (f.x < -2.0f) {
      f.x += DISP_W + 4;
    } else if (f.x > DISP_W + 2) {
      f.x -= DISP_W + 4;
    }
    int col = clampi((int)f.x, 0, DISP_W - 1);
    if (f.y >= DISP_H - 1 - surf[col]) {
      flakeSpawn(f, s.rng, false);               // gelandet: gehört jetzt zur Schneedecke
    }
  }
}

static void drawSnow(U8G2 &d, const Snow &s, const uint8_t *surf) {
  for (int i = 0; i < FLAKE_COUNT; i++) {
    const Flake &f = s.f[i];
    int x = (int)lroundf(f.x);
    int y = (int)lroundf(f.y);
    px(d, x, y);
    if (f.kind >= 1) {
      px(d, x - 1, y);
      px(d, x + 1, y);
      px(d, x, y - 1);
      px(d, x, y + 1);
    }
    if (f.kind == 2) {
      px(d, x - 2, y);
      px(d, x + 2, y);
      px(d, x, y - 2);
      px(d, x, y + 2);
      px(d, x - 1, y - 1);
      px(d, x + 1, y + 1);
      px(d, x - 1, y + 1);
      px(d, x + 1, y - 1);
    }
  }
  for (int x = 0; x < DISP_W; x++) {
    if (surf[x]) {
      d.drawVLine(x, DISP_H - surf[x], surf[x]);
    }
  }
}

// ---------- Weihnachtsuhr: Kaminfeuer ----------
// Sechs gezeichnete Flammenzungen statt Pixelrauschen: Auf 128x64 Pixeln in
// Schwarzweiß liest sich das klarer als Feuer. Höhe und Neigung jeder Flamme
// schwanken mit mehreren überlagerten Sinuskurven, dazu etwas Zufall.

// Tropfenform: unten rund, oben spitz. lean = seitlicher Versatz der Spitze
static void drawFlame(U8G2 &d, int cx, int by, int r, int h, int lean) {
  d.drawDisc(cx, by - r, r);
  d.drawTriangle(cx - r, by - r, cx + r + 1, by - r, cx + lean, by - h);
}

static void drawFireplace(U8G2 &d, uint32_t ms, uint32_t &rng) {
  static const int8_t FX[6] = { 38, 48, 58, 68, 78, 88 };   // Mitte
  static const int8_t FR[6] = { 4, 5, 6, 6, 5, 4 };         // Radius unten
  static const int8_t FH[6] = { 15, 20, 24, 23, 19, 14 };   // Höhe
  const int   BASE = 60;
  const float t    = ms / 1000.0f;
  int h[6], lean[6];

  for (int i = 0; i < 6; i++) {
    float fl = 0.80f + 0.13f * sinf(t * 6.1f + i * 1.7f) + 0.07f * sinf(t * 15.3f + i * 2.9f)
             + 0.05f * rnd01(rng);
    h[i]    = (int)lroundf(FH[i] * fl);
    lean[i] = (int)lroundf(3.0f * sinf(t * 3.7f + i * 2.3f));
    drawFlame(d, FX[i], BASE, FR[i], h[i], lean[i]);
  }
  d.setDrawColor(0);                               // dunkler Kern in jeder Flamme
  for (int i = 0; i < 6; i++) {
    drawFlame(d, FX[i], BASE, (FR[i] + 1) / 2, h[i] / 2, lean[i] / 2);
  }
  d.setDrawColor(1);

  // Funken: steigen aus den Flammen auf und verlöschen
  for (int i = 0; i < 4; i++) {
    float ph = fmodf(t * 0.7f + i * 0.27f, 1.0f);
    int   fx = FX[1 + i] + (int)lroundf(3.0f * sinf(t * 5.0f + i * 1.3f));
    int   fy = BASE - FH[1 + i] + 2 - (int)(ph * 14.0f);
    if (ph < 0.8f && fy > 38) {
      px(d, fx, fy);
    }
  }

  // Holzscheite vor dem Feuer
  d.setDrawColor(0);
  d.drawRBox(34, 57, 30, 6, 2);
  d.drawRBox(62, 57, 30, 6, 2);
  d.setDrawColor(1);
  d.drawRFrame(34, 57, 30, 6, 2);
  d.drawRFrame(62, 57, 30, 6, 2);
  d.drawCircle(37, 59, 1);
  d.drawCircle(88, 59, 1);

  // Sims, Sturz und Seitenteile mit Ziegelfugen
  d.drawBox(8, 33, 112, 3);
  d.drawHLine(10, 36, 108);
  d.drawFrame(12, 37, 12, 27);
  d.drawFrame(104, 37, 12, 27);
  for (int y = 42; y < 64; y += 5) {
    int off = ((y - 42) / 5) % 2 ? 4 : 8;
    d.drawHLine(12, y, 12);
    d.drawHLine(104, y, 12);
    d.drawVLine(12 + off, y - 4, 4);
    d.drawVLine(104 + off, y - 4, 4);
  }
}

// ---------- Weihnachtsuhr ----------
// t == nullptr: Uhrzeit unbekannt. badgeDoor > 0: heutiges Türchen ist noch zu.

// ---------- Weihnachtsuhr: Polarlicht ----------
// Lichtvorhänge über einem Bergrücken. Je Spalte bestimmen langsam laufende
// Sinuswellen Unterkante, Höhe und Helligkeit der Strahlen; die Fläche
// entsteht durch geordnetes Rastern (Bayer 4x4) und schimmert dadurch, wenn
// sie sich bewegt. Die Sinusrechnungen laufen je Spalte, nicht je Pixel.
// Unten ist ein echtes Polarlicht am hellsten und läuft nach oben aus.
static const uint8_t BAYER4[4][4] = {
  { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 },
};

// Bergrücken mit Gipfeln. drift verschiebt ihn langsam (1 px alle 4 min),
// damit sich die feste Linie nicht ins OLED einbrennt.
static int auroraRidge(int x, int drift) {
  float w = (float)(x + drift);
  float p = fabsf(sinf(w * 0.028f + 0.6f));        // spitze Gipfel statt runder Hügel
  float q = fabsf(sinf(w * 0.061f + 2.2f));
  return 61 - (int)lroundf(9.0f * p * p + 4.0f * q + 1.0f * sinf(w * 0.4f));
}

// Ein Vorhang: base = mittlere Unterkante, amp = Faltenwurf, len = größte Strahlhöhe,
// gain = Helligkeit 0..1, ph = Phase, edge = helle Unterkante zeichnen
static void drawAuroraCurtain(U8G2 &d, float t, float base, float amp, float len, float gain,
                              float ph, bool edge, const uint8_t *ridge) {
  for (int x = 0; x < DISP_W; x++) {
    float fx = (float)x;
    float yl = base + amp * sinf(fx * 0.05f + t * 0.23f + ph) +
               0.5f * amp * sinf(fx * 0.12f - t * 0.37f + 1.3f + ph);
    // Strahlen: schmale helle Streifen, die langsam seitlich wandern
    float r = 0.5f + 0.5f * sinf(fx * 0.55f + t * 0.8f + 3.0f * sinf(fx * 0.04f + t * 0.15f + ph));
    r = r * r * r;
    float rayLen = len * (0.35f + 0.65f * r) * (1.0f + 0.25f * sinf(fx * 0.03f - t * 0.2f + ph));
    float b      = gain * (0.30f + 0.70f * r) * (0.85f + 0.15f * sinf(t * 0.5f + ph));
    int   ye     = (int)lroundf(yl);
    int   y0     = ye - (int)rayLen;
    y0 = y0 < 8 ? 8 : y0;
    for (int y = y0; y <= ye + 1 && y < ridge[x] - 1; y++) {
      float in;
      if (y >= ye - 1) {
        in = edge ? 1.0f : b;                      // Saum unten: hell
        if (y == ye + 1) {
          in *= 0.45f;
        }
      } else {
        float k = 1.0f - (float)(ye - y) / rayLen;
        in = b * k * k;
      }
      if (in * 16.0f > BAYER4[y & 3][x & 3] + 0.5f) {
        px(d, x, y);
      }
    }
  }
}

// Bergrücken und Tannen, davor alles schwarz. glow (oder nullptr): Helligkeit je
// Spalte, mit der ein Feuerwerk den Schnee beleuchtet
static void drawMountains(U8G2 &d, const uint8_t *ridge, int drift, const float *glow) {
  for (int x = 0; x < DISP_W; x++) {               // Berge: dunkel, helle Kante, Schnee an den Gipfeln
    int y = ridge[x];
    d.setDrawColor(0);
    d.drawVLine(x, y, 64 - y);
    d.setDrawColor(1);
    px(d, x, y);
    for (int k = 1; k < 8 && y + k < 64; k++) {
      bool snow = (k == 2 || k == 4) && y < 55 && ((x + drift + k) % 3) == 0;   // je höher, desto mehr Schnee
      bool lit  = glow && glow[x] * (1.0f - k * 0.11f) * 15.0f > BAYER4[k & 3][(x + drift) & 3] + 2.0f;
      if (snow || lit) {
        px(d, x, y + k);
      }
    }
  }
  static const int16_t PX[3] = { 30, 82, 128 };     // Tannen im Tal
  for (int i = 0; i < 3; i++) {
    int x = ((PX[i] - drift) % 150 + 150) % 150 - 11;
    if (x < 7 || x > DISP_W - 8) {
      continue;                                    // drawLine verträgt keine negativen Koordinaten
    }
    int yb = ridge[x];
    if (yb < 56) {
      continue;                                    // nur in Senken, nicht auf Gipfeln
    }
    d.setDrawColor(0);
    d.drawTriangle(x - 5, yb + 1, x + 5, yb + 1, x, yb - 10);
    d.setDrawColor(1);
    for (int k = 0; k < 3; k++) {                  // Umriss in drei Etagen
      int yt = yb - 10 + k * 3, w = 2 + k;
      d.drawLine(x, yt, x - w - 1, yt + 4);
      d.drawLine(x, yt, x + w + 1, yt + 4);
    }
  }
}

// ---------- Weihnachtsuhr: Silvester ----------
// Die Berge der Polarlicht-Uhr unter klarem Himmel. Im Vordergrund stehen drei
// Raketen bereit. Am 1. Januar um 0:00 Uhr steigen sie auf, dann folgt das
// Feuerwerk: 10 min voll, bis 0:30 Uhr einzelne Raketen. Von Januar bis November
// startet auch ein Knopfdruck ein Feuerwerk. Wo welche Rakete ist, folgt allein
// aus der Zeit seit dem Start; gespeichert ist nur der Startzeitpunkt.

static const int     NY_FULL_S  = 600;             // volles Feuerwerk
static const int     NY_END_S   = 1800;            // danach einzelne Raketen bis hier
static const int     NY_PRESS_S = 60;              // Feuerwerk per Knopf
static const int     NY_BURN_S  = 4;               // so lange verglüht die letzte Rakete
static const float   NY_STEP    = 0.75f;           // Abstand der Starts, voll
static const float   NY_STEP_FEW = 6.0f;           // ... und danach
static const float   NY_RISE    = 1.1f;            // Steigzeit
static const uint8_t NY_X[3]    = { 99, 110, 121 };   // die drei Raketen im Vordergrund
static const uint8_t NY_H[3]    = { 36, 45, 33 };
static const int8_t  NY_LEAN[3] = { -2, 0, 2 };

static float nyHash(uint32_t n) {
  n = (n ^ 61u) ^ (n >> 16);
  n *= 9u;
  n ^= n >> 4;
  n *= 0x27d4eb2du;
  n ^= n >> 15;
  return (n & 0xFFFFu) / 65536.0f;
}

static void nyDot(U8G2 &d, int x, int y, bool big) {
  if (big) {
    px(d, x, y);
    px(d, x + 1, y);
    px(d, x, y + 1);
    px(d, x + 1, y + 1);
  } else {
    px(d, x, y);
  }
}

static void nyLine(U8G2 &d, float x0, float y0, float x1, float y1) {
  float dx = x1 - x0, dy = y1 - y0;
  int   n  = (int)ceilf(fmaxf(fabsf(dx), fabsf(dy)));
  for (int i = 0; i <= n; i++) {
    float k = n ? (float)i / n : 0.0f;
    px(d, (int)lroundf(x0 + dx * k), (int)lroundf(y0 + dy * k));
  }
}

// Rakete am Stab, unten bei x im Schnee, h Pixel hoch, oben um lean Pixel geneigt:
// spitze Kappe, Körper mit Schrägstreifen, Lunte, langer Stab
static void nyRocket(U8G2 &d, int x, int h, float lean) {
  static const uint8_t CAP[7] = { 0, 1, 1, 2, 2, 3, 3 };
  const int BODY = 11, y0 = 64 - h;
  for (int i = 0; i < h; i++) {
    int xx = x + (int)lroundf(lean * (h - i) / h), y = y0 + i;
    int hw = i < 7 ? CAP[i] + 1 : i <= 8 + BODY ? 4 : 2;           // dunkler Rand, damit sie vor den Bergen stehen
    d.setDrawColor(0);
    for (int k = -hw; k <= hw; k++) {
      px(d, xx + k, y);
    }
    d.setDrawColor(1);
    if (i < 7) {
      d.drawHLine(xx - CAP[i], y, 2 * CAP[i] + 1);
    } else if (i > 7 && i <= 8 + BODY) {
      for (int k = -3; k <= 3; k++) {
        if (k == -3 || k == 3 || i == 8 || i == 8 + BODY || ((i + k) % 6 + 6) % 6 < 3) {
          px(d, xx + k, y);
        }
      }
    } else if (i > 8 + BODY) {
      px(d, xx, y);
      if (i < 13 + BODY) {
        px(d, xx + 1 + (i - 8 - BODY + 1) / 2, y); // Lunte
      }
    }
  }
}

static float nyGrow(float u) {
  return 1.0f - expf(-3.6f * u);
}

// Explosion der Art kind, t Sekunden nach dem Zünden, Größe R
static void nyBurst(U8G2 &d, float cx, float cy, float R, int kind, float t, uint32_t seed) {
  const float LIFE = kind == NY_WILLOW ? 2.3f : 1.8f;
  if (t < 0.0f || t > LIFE) {
    return;
  }
  float g = t / LIFE;                              // 0..1
  if (t < 0.12f) {                                 // Zündblitz
    d.drawDisc((int)cx, (int)cy, 3 + (int)(t * 20));
    return;
  }
  int   n    = kind == NY_WILLOW ? 13 : kind == NY_HEART ? 24 : 16;
  float turn = nyHash(seed) * 6.283f;
  for (int i = 0; i < n; i++) {
    float a = turn + i * 6.2832f / n, ux = cosf(a), uy = sinf(a), k = 1.0f;
    if (kind == NY_HEART) {                        // Herzkurve
      float q = i * 6.2832f / n, s = sinf(q);
      ux = 0.95f * s * s * s;
      uy = -(0.80f * cosf(q) - 0.31f * cosf(2 * q) - 0.12f * cosf(3 * q) - 0.06f * cosf(4 * q));
    } else if (kind == NY_BALL) {
      k = (i & 1) ? 0.66f : 1.0f;                  // zwei Schalen
    }
    float fall = (kind == NY_WILLOW ? 15.0f : kind == NY_HEART ? 3.0f : 6.0f) * g * g;
    float r1 = R * k * nyGrow(g * 1.25f);
    float x1 = cx + ux * r1, y1 = cy + uy * r1 + fall;
    if (g > 0.72f && nyHash(seed + i * 7 + (uint32_t)(t * 14) * 31) < (g - 0.72f) * 3.6f) {
      continue;                                    // verglimmt funkelnd
    }
    if (kind == NY_WILLOW) {                       // Goldregen: lange hängende Schweife
      float px0 = x1, py0 = y1;
      for (int q = 1; q <= 5; q++) {
        float h = g - q * 0.075f;
        if (h < 0.0f) {
          break;
        }
        float rr = R * nyGrow(h * 1.25f), xx = cx + ux * rr, yy = cy + uy * rr + 15.0f * h * h;
        nyLine(d, px0, py0, xx, yy);
        px0 = xx;
        py0 = yy;
      }
      continue;
    }
    if (kind != NY_HEART) {
      float r0 = r1 * (g < 0.3f ? 0.35f : 0.35f + (g - 0.3f) * 1.3f);     // Strahlen lösen sich von innen auf
      if (g < 0.72f && kind == NY_BALL && r0 < r1) {
        nyLine(d, cx + ux * r0, cy + uy * r0 + fall * (r0 / r1), x1, y1);
      }
    }
    nyDot(d, (int)lroundf(x1), (int)lroundf(y1), k == 1.0f && g < 0.85f);
  }
  if (kind == NY_RING && g < 0.6f) {               // Stern in der Mitte des Rings
    float r = 3.0f + 3.0f * g;
    for (int i = 0; i < 4; i++) {
      float a = i * 0.7854f;
      nyLine(d, cx - cosf(a) * r, cy - sinf(a) * r, cx + cosf(a) * r, cy + sinf(a) * r);
    }
  }
}

static void nyFlying(U8G2 &d, float x, float y, float age, uint32_t sd) {
  int xi = (int)lroundf(x), yi = (int)lroundf(y);
  px(d, xi, yi);
  d.drawBox(xi - 1, yi + 1, 3, 2);
  d.drawBox(xi - 2, yi + 3, 5, 5);
  for (int i = 0; i < 11; i++) {                   // Funkenschweif, wird nach unten breiter und lichter
    float yy = y + 9 + i * 1.4f;
    for (int q = 0; q < 2; q++) {
      uint32_t h = sd + i * 3 + q * 101 + (uint32_t)(age * 20) * 17;
      if (nyHash(h) > i * 0.085f) {
        px(d, (int)lroundf(x + (nyHash(h + 7) - 0.5f) * (1.0f + i * 0.4f)), (int)lroundf(yy));
      }
    }
  }
}

// Rakete Nummer k einer Reihe, t Sekunden nach deren Beginn
static NyShot nyShot(int k, float age) {
  static const uint8_t LANE[5] = { 74, 106, 24, 60, 96 };
  static const uint8_t KIND[8] = { NY_BALL, NY_WILLOW, NY_BALL, NY_HEART, NY_RING, NY_BALL, NY_WILLOW, NY_BALL };
  NyShot s;
  s.age  = age;
  s.seed = 977u * (uint32_t)(k + 3);
  s.kind = KIND[k % 8];
  s.tx   = LANE[k % 5] + (nyHash(s.seed) - 0.5f) * 8.0f;
  s.ty   = (s.kind == NY_WILLOW ? 24.0f : 26.0f) + nyHash(s.seed + 1) * 5.0f;
  s.r    = s.kind == NY_HEART ? 16.0f : s.kind == NY_WILLOW ? 20.0f : 16.0f + nyHash(s.seed + 2) * 4.0f;
  s.sx   = 64.0f + (s.tx - 64.0f) * 0.85f;
  return s;
}

// Rakete im Steigen oder als Explosion; glow[] sammelt je Spalte, wie hell der Schnee leuchtet
static void nyDrawShot(U8G2 &d, const NyShot &s, float *glow) {
  if (s.age < 0.0f) {
    return;
  }
  if (s.age < NY_RISE) {
    float u = 1.0f - s.age / NY_RISE, e = 1.0f - u * u;
    nyFlying(d, s.sx + (s.tx - s.sx) * e, 58.0f + (s.ty - 58.0f) * e, s.age, s.seed);
    return;
  }
  float b = s.age - NY_RISE;
  if (b > 2.5f) {
    return;
  }
  nyBurst(d, s.tx, s.ty, s.r, s.kind, b, s.seed);
  float g = b < 0.1f ? 1.0f : expf(-(b - 0.1f) * 1.9f);
  for (int x = 0; x < DISP_W; x++) {
    float q = (x - s.tx) * 0.02f, f = 1.0f - q * q;   // läuft 50 Pixel links und rechts aus
    if (f > 0.0f) {
      glow[x] += g * f * f * f;
    }
  }
}

// Reihe von Raketen: alle step Sekunden eine, die letzte startet vor end
static void nyVolley(U8G2 &d, float t, float end, float step, int first, float *glow) {
  int last = (int)floorf(t / step);
  for (int k = last - (int)(NY_BURN_S / step) - 1; k <= last; k++) {
    if (k >= 0 && k * step < end) {
      NyShot s = nyShot(first + k, t - k * step);
      if (first + k < 3) {
        s.sx = NY_X[k];                            // die ersten drei starten, wo sie standen
      }
      nyDrawShot(d, s, glow);
    }
  }
}

// Sekunden seit Neujahr 0:00 Uhr, solange das Feuerwerk läuft, sonst -1
static int nySeconds(const struct tm *t) {
  if (!t || t->tm_mon != 0 || t->tm_mday != 1) {
    return -1;
  }
  int s = t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
  return s < NY_END_S + NY_BURN_S ? s : -1;
}

// Startzeiten auf dem Stand halten. autoMs folgt der Uhr nur, wenn sie mehr als
// 1,5 s danebenliegt: Die Uhrzeit kennt nur ganze Sekunden, millis() läuft glatt.
static void nyUpdate(NewYear &n, const struct tm *t, uint32_t ms) {
  int s = nySeconds(t);
  if (s >= 0) {
    uint32_t start = ms - (uint32_t)s * 1000u;
    int32_t  off   = (int32_t)(start - n.autoMs);
    if (!n.autoOn || off > 1500 || off < -1500) {
      n.autoMs = start;
    }
  }
  n.autoOn = s >= 0;
  if (n.manOn && ms - n.manMs >= (uint32_t)(NY_PRESS_S + NY_BURN_S) * 1000u) {
    n.manOn = false;
  }
  for (uint8_t i = 0; i < 4; i++) {
    if (n.extraMs[i] && ms - n.extraMs[i] >= (uint32_t)NY_BURN_S * 1000u) {
      n.extraMs[i] = 0;
    }
  }
}

// Im Dezember führt der Knopf wie bei den anderen Ansichten zum Türchen
static bool nyCanPress(const struct tm *t) {
  return t && t->tm_mon != 11;
}

// Knopf: Feuerwerk starten. Läuft schon ein volles, steigt eine Rakete mehr.
static void nyPress(NewYear &n, uint32_t ms) {
  bool full = (n.autoOn && ms - n.autoMs < (uint32_t)NY_FULL_S * 1000u) ||
              (n.manOn && ms - n.manMs < (uint32_t)NY_PRESS_S * 1000u);
  if (full) {
    n.extraMs[n.extraNext] = ms;
    n.extraNext = (uint8_t)((n.extraNext + 1) % 4);
  } else {
    n.manOn = true;
    n.manMs = ms;
  }
}

// 31. Dezember 23:55 Uhr bis 1. Januar 0:30 Uhr: das Jahr, das gerade beginnt, sonst 0
static int nySwitchYear(const struct tm *t) {
  if (!t) {
    return 0;
  }
  if (t->tm_mon == 11 && t->tm_mday == 31 && t->tm_hour == 23 && t->tm_min >= 55) {
    return t->tm_year + 1901;
  }
  if (t->tm_mon == 0 && t->tm_mday == 1 && t->tm_hour == 0 && t->tm_min < 30) {
    return t->tm_year + 1900;
  }
  return 0;
}

static void drawNewYear(U8G2 &d, const struct tm *t, const NewYear &n, int badgeDoor, uint32_t ms) {
  char  buf[40];
  int   minute = t->tm_hour * 60 + t->tm_min;
  int   drift  = ((minute + 720) % 1440) / 4;      // springt mittags statt um Mitternacht
  bool  show   = n.autoOn || n.manOn;
  float ta     = n.autoOn ? (ms - n.autoMs) / 1000.0f : 0.0f;
  float tm     = n.manOn ? (ms - n.manMs) / 1000.0f : 0.0f;
  bool  count  = !show && t->tm_mon == 11 && t->tm_mday == 31 && minute == 1439 && t->tm_sec >= 50;

  uint8_t ridge[DISP_W];
  float   glow[DISP_W];
  for (int x = 0; x < DISP_W; x++) {
    ridge[x] = (uint8_t)auroraRidge(x, drift);
    glow[x]  = 0.0f;
  }
  if (!show) {
    for (int i = 0; i < 26; i++) {                 // Sterne, aber keine zwischen den Ziffern
      uint32_t h = (uint32_t)i * 2654435761u ^ 0x5bd1e995u;
      h ^= h >> 13;
      int x = (int)(h % DISP_W), y = 9 + (int)((h >> 8) % 40);
      if (!(x < 88 && y < 43) && ((ms / 500) + i * 3) % 11 != 0) {
        px(d, x, y);
      }
    }
  }
  if (n.autoOn) {
    nyVolley(d, ta, NY_FULL_S, NY_STEP, 0, glow);
    if (ta >= NY_FULL_S) {
      nyVolley(d, ta - NY_FULL_S, NY_END_S - NY_FULL_S, NY_STEP_FEW, 1000, glow);
    }
  }
  if (n.manOn) {
    nyVolley(d, tm, NY_PRESS_S, NY_STEP, 0, glow);
  }
  for (uint8_t i = 0; i < 4; i++) {
    if (n.extraMs[i]) {
      nyDrawShot(d, nyShot(2000 + (int)(n.extraMs[i] / 64u % 997u), (ms - n.extraMs[i]) / 1000.0f), glow);
    }
  }
  drawMountains(d, ridge, drift, show ? glow : nullptr);

  if (count) {                                     // letzte 10 Sekunden
    d.setFont(u8g2_font_logisoso42_tn);
    snprintf(buf, sizeof buf, "%d", 60 - t->tm_sec);
    drawHalo(d, 52 - d.getStrWidth(buf) / 2, 45, buf);
  } else if (show) {                               // eine Zeile oben, der Himmel bleibt frei
    char clock[12];
    d.setFont(u8g2_font_helvB08_tf);
    snprintf(clock, sizeof clock, "%d:%02d", t->tm_hour, t->tm_min);
    int xc = DISP_W - 1 - (int)d.getStrWidth(clock);
    if (t->tm_mon == 0) {
      snprintf(buf, sizeof buf, "Frohes neues Jahr!");
    } else {
      snprintf(buf, sizeof buf, "%d. %s", t->tm_mday, MONAT[t->tm_mon]);
    }
    drawHalo(d, 1, 9, buf);
    drawHalo(d, xc, 9, clock);
  } else {
    d.setFont(u8g2_font_helvB08_tf);
    snprintf(buf, sizeof buf, "%s, %d. %s", WOCHENTAG[t->tm_wday], t->tm_mday, MONAT[t->tm_mon]);
    drawHalo(d, 1, 9, buf);
    d.setFont(u8g2_font_logisoso26_tn);
    snprintf(buf, sizeof buf, "%02d:%02d", t->tm_hour, t->tm_min);
    drawHalo(d, 5, 40, buf);
    if (badgeDoor > 0) {
      drawDoorBadge(d, DISP_W - 1, 0, badgeDoor);
    }
  }

  // Wartende Raketen. Ohne Feuerwerk rücken sie halbstündlich ein Pixel, das schont das OLED.
  float tl = n.autoOn ? ta : tm;
  for (int i = 0; i < 3; i++) {
    if (!show || tl < i * NY_STEP) {
      nyRocket(d, NY_X[i] - (show ? 0 : minute / 30 % 5), NY_H[i], NY_LEAN[i]);
    }
  }
}


static void drawAurora(U8G2 &d, uint32_t ms, int drift) {
  const float t = ms / 1000.0f;
  uint8_t ridge[DISP_W];                           // Bergrücken einmal je Bild berechnen
  for (int x = 0; x < DISP_W; x++) {
    ridge[x] = (uint8_t)auroraRidge(x, drift);
  }
  for (int i = 0; i < 24; i++) {                   // Sterne, leicht funkelnd
    uint32_t h = (uint32_t)i * 2654435761u ^ 0x5bd1e995u;
    h ^= h >> 13;
    int x = (int)(h % DISP_W), y = 9 + (int)((h >> 8) % 40);
    if (((ms / 500) + i * 3) % 11 != 0) {
      px(d, x, y);
    }
  }
  drawAuroraCurtain(d, t, 28.0f, 5.0f, 14.0f, 0.55f, 2.1f, false, ridge);   // hinten, schwächer
  drawAuroraCurtain(d, t, 41.0f, 6.0f, 24.0f, 1.00f, 0.0f, true, ridge);    // vorne
  drawMountains(d, ridge, drift, nullptr);
}

static void drawXmasClock(U8G2 &d, const struct tm *t, const UiState &s, uint8_t face,
                          const Snow &snow, uint32_t &fireRng, const uint8_t *surf,
                          const NewYear &ny, int badgeDoor, uint32_t ms) {
  static const char *const DOTS[4] = { "", ".", "..", "..." };
  char buf[40];
  if (t && face == FACE_NEWYEAR) {
    drawNewYear(d, t, ny, badgeDoor, ms);
    return;
  }
  if (t && face == FACE_FIRE) {                    // ohne Uhrzeit braucht der Hinweistext den Platz
    drawFireplace(d, ms, fireRng);
  } else if (t && face == FACE_AURORA) {
    drawAurora(d, ms, (t->tm_hour * 60 + t->tm_min) / 4);
  } else {
    drawSnow(d, snow, surf);
  }

  if (!t) {
    const char *l1;
    const char *l2;
    char        b2[36];
    if (!s.fsOk) {
      l1 = "Kein Dateisystem:";
      l2 = "Flash Size 4MB, FS 2MB";
    } else if (s.timeManual) {
      l1 = "Bitte stellen unter";
      l2 = "Einstellungen";
    } else if (s.netState == NET_NO_CONFIG) {
      l1 = "WLAN einrichten:";
      l2 = "Einstellungen > WLAN";
    } else if (s.netState == NET_CONNECTED) {
      snprintf(buf, sizeof buf, "Hole Uhrzeit%s", DOTS[(ms / 400) % 4]);
      l1 = buf;
      l2 = "aus dem Internet";
    } else if (s.netState == NET_CONNECTING) {
      snprintf(buf, sizeof buf, "Verbinde WLAN%s", DOTS[(ms / 400) % 4]);
      l1 = buf;
      snprintf(b2, sizeof b2, "%.20s", s.ssid);
      l2 = b2;
    } else {
      l1 = "WLAN getrennt";
      snprintf(b2, sizeof b2, "Versuch %lu", (unsigned long)s.attempts);
      l2 = b2;
    }
    d.setFont(u8g2_font_helvB10_tf);
    drawHaloCentered(d, 16, "Uhrzeit fehlt");
    d.setFont(u8g2_font_helvR08_tf);
    drawHaloCentered(d, 29, l1);
    drawHaloCentered(d, 39, l2);
    return;
  }

  // Datum oben links
  d.setFont(u8g2_font_helvB08_tf);
  snprintf(buf, sizeof buf, "%s, %d. %s", WOCHENTAG[t->tm_wday], t->tm_mday, MONAT[t->tm_mon]);
  drawHalo(d, 1, 9, buf);
  if (badgeDoor > 0) {
    drawDoorBadge(d, DISP_W - 1, 0, badgeDoor);
  }

  // HH:MM groß, Sekunden klein; feste Breiten -> nichts springt.
  // Beim Kaminfeuer etwas kleiner, damit der Kamin Platz hat.
  const bool     small  = face == FACE_FIRE;
  const uint8_t *fontHM = small ? u8g2_font_logisoso20_tn : u8g2_font_logisoso26_tn;
  const uint8_t *fontS  = small ? u8g2_font_helvB08_tf   : u8g2_font_logisoso16_tn;
  const int      BASE   = small ? 31 : 40;
  const int      GAP    = 3;
  d.setFont(fontHM);
  int wHM = d.getStrWidth("00:00");
  d.setFont(fontS);
  int wS = d.getStrWidth("00");
  int x  = (DISP_W - (wHM + GAP + wS)) / 2;
  d.setFont(fontHM);
  snprintf(buf, sizeof buf, "%02d:%02d", t->tm_hour, t->tm_min);
  drawHalo(d, x, BASE, buf);
  d.setFont(fontS);
  snprintf(buf, sizeof buf, "%02d", t->tm_sec);
  drawHalo(d, x + wHM + GAP, BASE, buf);
}

// ---------- Adventskalender ----------

// Heutiges Türchen: im Dezember 1..24 (ab dem 24. bleibt es 24), sonst 0
static int adventToday(const struct tm *t) {
  if (!t || t->tm_mon != 11) {
    return 0;
  }
  return t->tm_mday > 24 ? 24 : t->tm_mday;
}

static bool doorOpen(uint32_t mask, int door, int today) {
  return door >= 1 && door <= today && ((mask >> (door - 1)) & 1u);
}

// Tage bis Türchen "door" im Dezember dieses Jahres (tm_yday kommt von localtime)
static int daysUntilDoor(const struct tm &t, int door) {
  int dec1 = 334 + (isLeap(t.tm_year + 1900) ? 1 : 0);   // 1. Dezember, 0-basiert
  return dec1 + door - 1 - t.tm_yday;
}

// Tag als Zahl JJJJMMTT, damit sich Tage einfach vergleichen lassen
static int dayNumber(const struct tm &t) {
  return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}

// Volle Tage bis zum Tag "ymd" (JJJJMMTT); mittags gerechnet, dann stört die Sommerzeit nicht
static int daysUntil(const struct tm &t, int ymd) {
  struct tm a = {}, b = {};
  a.tm_year = t.tm_year;
  a.tm_mon  = t.tm_mon;
  a.tm_mday = t.tm_mday;
  b.tm_year = ymd / 10000 - 1900;
  b.tm_mon  = ymd / 100 % 100 - 1;
  b.tm_mday = ymd % 100;
  a.tm_hour = b.tm_hour = 12;
  a.tm_isdst = b.tm_isdst = -1;
  return (int)lround(difftime(mktime(&b), mktime(&a)) / 86400.0);
}

static void adventHint(char *buf, size_t n, int door, int today, const struct tm *t) {
  if (!t) {
    snprintf(buf, n, "Datum unbekannt");
  } else if (door > today) {
    int days = daysUntilDoor(*t, door);
    snprintf(buf, n, "Noch %d %s", days, days == 1 ? "Tag" : "Tage");
  } else if (door == today && t->tm_mday == today) {
    snprintf(buf, n, "Heute! Bitte drücken");
  } else {
    snprintf(buf, n, "Drücken zum Öffnen");
  }
}

// Übersicht oben: 24 Kästchen. Gefüllt = offen, Rahmen = darf geöffnet
// werden, Punkt = noch nicht dran. Strich darunter = gewähltes Türchen.
static void drawAdventMini(U8G2 &d, int door, int today, uint32_t mask) {
  const int X0 = 4;
  for (int i = 1; i <= 24; i++) {
    int x = X0 + (i - 1) * 5;
    if (doorOpen(mask, i, today)) {
      d.drawBox(x, 0, 4, 4);
    } else if (i <= today) {
      d.drawFrame(x, 0, 4, 4);
    } else {
      d.drawPixel(x + 1, 2);
    }
    if (i == door) {
      d.drawHLine(x, 5, 4);
    }
  }
}

static const int DOOR_X = 34;
static const int DOOR_Y = 8;
static const int DOOR_W = 60;
static const int DOOR_H = 46;

static void drawAdventDoor(U8G2 &d, int door, bool isToday, int shake, const char *hint) {
  const int x = DOOR_X + shake;
  char buf[12];
  d.drawRFrame(x, DOOR_Y, DOOR_W, DOOR_H, 3);
  d.drawRFrame(x + 3, DOOR_Y + 3, DOOR_W - 6, DOOR_H - 6, 2);
  d.drawDisc(x + DOOR_W - 9, DOOR_Y + DOOR_H / 2 + 5, 2);           // Knauf
  d.drawBox(x - 2, DOOR_Y + 7, 2, 5);                               // Scharniere
  d.drawBox(x - 2, DOOR_Y + DOOR_H - 12, 2, 5);

  snprintf(buf, sizeof buf, "%d", door);
  d.setFont(u8g2_font_logisoso24_tn);
  int w = d.getStrWidth(buf);
  d.drawStr(x + (DOOR_W - w) / 2 - 2, DOOR_Y + 37, buf);
  if (isToday) {                                   // Stern: heutiges Türchen
    drawAscii(d, x + (DOOR_W - 7) / 2 - 2, DOOR_Y + 5, IMG_STAR, 7, 1);
  }

  if (door > 1) {
    d.drawTriangle(19, 31, 25, 25, 25, 37);
  }
  if (door < 24) {
    d.drawTriangle(108, 31, 102, 25, 102, 37);
  }

  d.setFont(u8g2_font_helvR08_tf);
  drawCentered(d, 63, hint);
}

// Tür schwingt auf (p = 0..1), dahinter das Geschenk
static void drawDoorOpening(U8G2 &d, float p) {
  if (p > 1.0f) {
    p = 1.0f;
  }
  float e  = sinf(p * K_PI / 2.0f);
  int   w  = (int)lroundf(DOOR_W * (1.0f - e));
  int   dy = (int)lroundf(6.0f * e);
  const int L = DOOR_X, T = DOOR_Y, B = DOOR_Y + DOOR_H - 1;

  d.drawRFrame(L, T, DOOR_W, DOOR_H, 3);
  drawAscii(d, L + (DOOR_W - 32) / 2, T + 7, IMG_GIFT, 16, 2);
  if (w < 2) {
    return;
  }
  // Türflügel: Scharnier links, die freie Kante kommt perspektivisch auf uns zu
  d.setDrawColor(0);
  d.drawTriangle(L, T, L, B, L + w, T - dy);
  d.drawTriangle(L, B, L + w, T - dy, L + w, B + dy);
  d.setDrawColor(1);
  d.drawLine(L, T, L + w, T - dy);
  d.drawLine(L, B, L + w, B + dy);
  d.drawVLine(L, T, DOOR_H);
  d.drawLine(L + w, T - dy, L + w, B + dy);
  int iw = w * (DOOR_W - 6) / DOOR_W;
  if (iw > 3) {
    int idy = dy * iw / w;
    d.drawLine(L + 3, T + 3, L + 3 + iw - 3, T + 3 - idy);
    d.drawLine(L + 3, B - 3, L + 3 + iw - 3, B - 3 + idy);
    d.drawVLine(L + 3, T + 3, DOOR_H - 6);
    d.drawLine(L + iw, T + 3 - idy, L + iw, B - 3 + idy);
  }
}

// Platzhalter, bis die echten Überraschungen da sind
static void drawSurprisePlaceholder(U8G2 &d, int door, uint32_t ms) {
  static const int8_t SX[5] = { 4, 42, 30, 2, 44 };
  static const int8_t SY[5] = { 14, 18, 56, 52, 46 };
  char buf[16];
  drawAscii(d, 8, 18, IMG_GIFT, 16, 2);
  for (int i = 0; i < 5; i++) {                   // funkelnde Sterne um das Geschenk
    if ((ms / 250 + i * 3) % 7 < 4) {
      px(d, SX[i], SY[i]);
      px(d, SX[i] - 1, SY[i]);
      px(d, SX[i] + 1, SY[i]);
      px(d, SX[i], SY[i] - 1);
      px(d, SX[i], SY[i] + 1);
    }
  }
  d.setFont(u8g2_font_helvB10_tf);
  snprintf(buf, sizeof buf, "Türchen %d", door);
  d.drawUTF8(50, 28, buf);
  d.setFont(u8g2_font_helvR08_tf);
  d.drawUTF8(50, 42, "Überraschung");
  d.drawUTF8(50, 53, "folgt bald ...");
}

// ---------- Überraschungen hinter den Türchen (Zeichenfläche x 0..127, y 7..63) ----------

static const char *const IMG_TULIP[8] = {
  "#..#..#",
  "##.#.##",
  "#######",
  "#######",
  "#######",
  ".#####.",
  "..###..",
  "...#...",
};
static const char *const IMG_ASTER[9] = {
  "....#....",
  ".#..#..#.",
  "..#.#.#..",
  "...###...",
  "####.####",
  "...###...",
  "..#.#.#..",
  ".#..#..#.",
  "....#....",
};
static const char *const IMG_ROSE[9] = {
  "..#####..",
  ".#.....#.",
  "#..###..#",
  "#.#...#.#",
  "#.#.#.#.#",
  "#.#..##.#",
  "#..#....#",
  ".#..###.#",
  "..#####..",
};

// Schachbrettmuster in einem Rechteck schwarz ausstanzen: wirkt grau bzw. flauschig
static void checker(U8G2 &d, int x, int y, int w, int h) {
  d.setDrawColor(0);
  for (int yy = y; yy < y + h; yy++) {
    for (int xx = x + ((yy + x) & 1); xx < x + w; xx += 2) {
      px(d, xx, yy);
    }
  }
  d.setDrawColor(1);
}

// Dampf: eine Wellenlinie, die nach oben steigt und oben ausdünnt
static void drawSteam(U8G2 &d, int x, int yBottom, int height, float phase, uint32_t ms) {
  float t = ms / 1000.0f;
  for (int i = 0; i < height; i++) {
    if (i > height * 2 / 3 && (i % 2)) {
      continue;                                    // oben lückenhaft: Dampf verfliegt
    }
    float w = 1.5f + 1.5f * i / height;            // weiter oben breiter
    int   xx = x + (int)lroundf(w * sinf(i * 0.45f - t * 4.0f + phase));
    px(d, xx, yBottom - i);
  }
}

// ---------- 1: Fuck ein Adventskalender ----------
static void drawSantaHat(U8G2 &d, int x, int y) {   // x, y: linke untere Ecke der Krempe
  d.drawTriangle(x + 1, y - 5, x + 21, y - 5, x + 15, y - 21);   // Mütze
  d.drawTriangle(x + 10, y - 16, x + 15, y - 22, x + 30, y - 12); // Zipfel fällt nach rechts
  d.drawTriangle(x + 12, y - 12, x + 22, y - 16, x + 30, y - 12);
  d.drawRBox(x - 2, y - 6, 26, 8, 3);                             // Krempe aus Fell
  checker(d, x, y - 4, 22, 4);
  d.drawDisc(x + 31, y - 11, 4);                                  // Bommel
  checker(d, x + 29, y - 13, 5, 5);
}

static void surpriseFuck(U8G2 &d, uint32_t ms) {
  static const int8_t SX[4] = { 8, 118, 104, 20 };
  static const int8_t SY[4] = { 14, 12, 50, 52 };
  d.setFont(u8g2_font_helvB24_tf);
  int w = d.getStrWidth("Fuck");
  int x = (DISP_W - w) / 2;
  d.drawStr(x, 47, "Fuck");
  drawSantaHat(d, x - 4, 28);                      // Krempe sitzt auf dem oberen Balken des F
  d.setFont(u8g2_font_helvB08_tf);
  drawCentered(d, 61, "ein Adventskalender");
  for (int i = 0; i < 4; i++) {                    // Funkeln
    if ((ms / 300 + i * 2) % 6 < 3) {
      px(d, SX[i], SY[i]); px(d, SX[i] - 1, SY[i]); px(d, SX[i] + 1, SY[i]);
      px(d, SX[i], SY[i] - 1); px(d, SX[i], SY[i] + 1);
    }
  }
}

// ---------- 2: Lángos ----------
static void surpriseLangos(U8G2 &d, uint32_t ms) {
  static const int8_t BX[7] = { -30, -22, -8, 10, 24, 31, 16 };   // Beulen am Rand
  static const int8_t BY[7] = { -1, 6, 9, 9, 5, -2, -8 };
  static const int8_t CX[14] = { -10, -6, -1, 4, 9, -12, -3, 6, 12, -8, 1, 8, -4, 3 };
  static const int8_t CY[14] = { -3, -1, -4, -2, -3, 1, 1, 0, 0, 3, 3, 2, -1, -5 };
  const int cx = 64, cy = 47;
  d.drawEllipse(cx, cy + 4, 50, 13);               // Teller
  d.drawEllipse(cx, cy + 4, 44, 10);
  d.setDrawColor(0);
  d.drawFilledEllipse(cx, cy, 36, 12);
  d.setDrawColor(1);
  d.drawFilledEllipse(cx, cy, 34, 11);             // Teig
  for (int i = 0; i < 7; i++) {
    d.drawDisc(cx + BX[i], cy + BY[i], 4);
  }
  checker(d, cx - 30, cy - 9, 61, 19);             // goldbraun gebacken
  d.drawFilledEllipse(cx, cy - 1, 21, 6);          // Schmand
  d.drawFilledEllipse(cx - 12, cy + 1, 7, 4);
  d.drawFilledEllipse(cx + 13, cy - 2, 7, 4);
  d.setDrawColor(0);
  for (int i = 0; i < 14; i++) {                   // geriebener Käse
    d.drawLine(cx + CX[i], cy + CY[i], cx + CX[i] + 2, cy + CY[i] - 1);
  }
  d.setDrawColor(1);
  for (int i = 0; i < 3; i++) {
    drawSteam(d, cx - 14 + i * 14, 33, 14, i * 2.1f, ms);
  }
  d.setFont(u8g2_font_helvB12_tf);
  d.drawUTF8(2, 21, "Lángos");
}

// ---------- 3: Glühweintasse ----------
static void surpriseMug(U8G2 &d, uint32_t ms) {
  const int X = 46, Y = 32, W = 32, H = 29;
  d.drawCircle(X + W + 2, Y + 12, 8);              // Henkel
  d.drawCircle(X + W + 2, Y + 12, 6);
  d.setDrawColor(0);
  d.drawBox(X, Y, W, H);
  d.setDrawColor(1);
  d.drawRFrame(X, Y, W, H, 4);                      // Tasse
  d.drawEllipse(X + W / 2, Y + 2, W / 2 - 3, 2);   // Glühwein-Oberfläche
  drawAscii(d, X + 9, Y + 9, IMG_STAR, 7, 2);      // Stern auf der Tasse
  d.drawLine(X + 22, Y + 1, X + 30, Y - 14);       // Zimtstange
  d.drawLine(X + 24, Y + 1, X + 32, Y - 13);
  d.setDrawColor(0);
  d.drawDisc(X + 3, Y - 1, 7);
  d.setDrawColor(1);
  d.drawCircle(X + 3, Y - 1, 6);                   // Orangenscheibe am Rand
  d.drawCircle(X + 3, Y - 1, 4);
  for (int i = 0; i < 4; i++) {
    float a = i * K_PI / 4;
    d.drawLine(X + 3 - (int)lroundf(4 * cosf(a)), Y - 1 - (int)lroundf(4 * sinf(a)),
               X + 3 + (int)lroundf(4 * cosf(a)), Y - 1 + (int)lroundf(4 * sinf(a)));
  }
  d.drawHLine(24, 62, 80);                         // Tisch
  for (int i = 0; i < 3; i++) {
    drawSteam(d, X + 10 + i * 7, Y - 3, 20, i * 1.9f, ms);
  }
}

// ---------- 4: Schneemann ----------
static void surpriseSnowman(U8G2 &d, uint32_t ms) {
  const float t = ms / 1000.0f;
  for (int i = 0; i < 18; i++) {                   // Schneefall ohne Zustand: Position aus der Zeit
    float v = 6.0f + (i * 7) % 9;
    int   y = 7 + (int)fmodf(t * v + i * 29.0f, 60.0f);
    int   x = (i * 53 + 11) % DISP_W + (int)lroundf(2.0f * sinf(t * 0.8f + i));
    px(d, x, y);
    if (i % 4 == 0) { px(d, x - 1, y); px(d, x + 1, y); px(d, x, y - 1); px(d, x, y + 1); }
  }
  const int X = 64;
  d.drawHLine(0, 63, DISP_W);                      // Boden
  d.drawLine(X - 12, 44, X - 27, 35);              // Arme
  d.drawLine(X - 22, 38, X - 24, 32);
  d.drawLine(X + 12, 44, X + 27, 35);
  d.drawLine(X + 22, 38, X + 26, 33);
  d.drawDisc(X, 49, 14);                           // Bauch
  d.drawDisc(X, 27, 9);                            // Kopf
  d.setDrawColor(0);
  d.drawDisc(X, 42, 1);                            // Knöpfe
  d.drawDisc(X, 48, 1);
  d.drawDisc(X, 54, 1);
  d.drawBox(X - 2, 24, 2, 2);                      // Augen
  d.drawBox(X + 3, 24, 2, 2);
  d.drawTriangle(X + 1, 27, X + 1, 29, X + 8, 28); // Karottennase
  px(d, X - 3, 31); px(d, X - 1, 32); px(d, X + 1, 32); px(d, X + 3, 31);   // Mund
  d.drawBox(X - 9, 34, 18, 3);                     // Schal
  d.drawBox(X + 4, 36, 4, 9);
  d.setDrawColor(1);
  px(d, X + 5, 44); px(d, X + 7, 44);              // Fransen
  for (int xx = X - 7; xx < X + 8; xx += 3) {
    px(d, xx, 35);
  }
  d.drawBox(X - 11, 18, 22, 2);                    // Hut: Krempe
  d.drawFrame(X - 7, 8, 14, 11);                   // Hut: Zylinder
  d.drawHLine(X - 6, 15, 12);                      // Hutband
}

// ---------- 5: Glühweinflasche ----------
static void surpriseBottle(U8G2 &d, uint32_t ms) {
  const int X = 18;                                // linke Kante des Bauchs
  d.drawBox(X + 8, 7, 8, 4);                       // Korken
  d.drawFrame(X + 7, 11, 10, 11);                  // Hals
  d.drawLine(X + 7, 21, X, 30);                    // Schultern
  d.drawLine(X + 16, 21, X + 23, 30);
  d.drawRFrame(X, 29, 24, 34, 3);                  // Bauch
  d.drawBox(X + 2, 33, 20, 28);                    // Glühwein ...
  checker(d, X + 2, 33, 20, 28);                   // ... dunkelrot = Raster
  d.drawBox(X + 2, 39, 20, 15);                    // Etikett
  d.setDrawColor(0);
  d.drawFrame(X + 3, 40, 18, 13);
  d.setDrawColor(1);
  d.setDrawColor(0);
  drawAscii(d, X + 9, 43, IMG_STAR, 7, 1);
  d.setDrawColor(1);
  d.setFont(u8g2_font_helvB12_tf);
  d.drawUTF8(50, 30, "Glühwein");
  d.setFont(u8g2_font_helvR08_tf);
  d.drawUTF8(51, 46, "heiß machen,");
  d.drawUTF8(51, 57, "nicht kochen!");
  if ((ms / 400) % 2) {                            // Funkeln an der Flasche
    px(d, X + 26, 26); px(d, X + 27, 25); px(d, X + 25, 25); px(d, X + 26, 24);
  }
}

// ---------- 7: große Schneeflocke ----------
static void flakeLine(U8G2 &d, float x0, float y0, float x1, float y1) {
  d.drawLine((int)lroundf(x0), (int)lroundf(y0), (int)lroundf(x1), (int)lroundf(y1));
}

static void surpriseSnowflake(U8G2 &d, uint32_t ms) {
  static const int8_t SX[6] = { 12, 110, 20, 104, 30, 96 };
  static const int8_t SY[6] = { 16, 20, 50, 54, 32, 38 };
  const float cx = 64.0f, cy = 35.0f, R = 26.0f;
  const float rot = ms / 1000.0f * 0.18f;          // langsam drehen
  for (int k = 0; k < 6; k++) {
    float a  = rot + k * K_PI / 3.0f;
    float ux = cosf(a), uy = sinf(a);
    float nx = -uy, ny = ux;
    flakeLine(d, cx, cy, cx + ux * R, cy + uy * R);                         // Arm, 2 px breit
    flakeLine(d, cx + nx * 0.7f, cy + ny * 0.7f, cx + ux * R + nx * 0.7f, cy + uy * R + ny * 0.7f);
    static const float POS[2] = { 0.42f, 0.70f };
    static const float LEN[2] = { 0.30f, 0.20f };
    for (int b = 0; b < 2; b++) {                  // Seitenäste unter 50°
      float bx = cx + ux * R * POS[b], by = cy + uy * R * POS[b];
      for (int sgn = -1; sgn <= 1; sgn += 2) {
        float ba = a + sgn * 0.87f;
        flakeLine(d, bx, by, bx + cosf(ba) * R * LEN[b], by + sinf(ba) * R * LEN[b]);
      }
    }
    float tx = cx + ux * (R + 2), ty = cy + uy * (R + 2);
    d.drawDisc((int)lroundf(tx), (int)lroundf(ty), 1);                       // Spitze
  }
  d.drawCircle((int)cx, (int)cy, 4);
  for (int i = 0; i < 6; i++) {                    // Glitzern
    if ((ms / 250 + i * 3) % 8 < 3) {
      px(d, SX[i], SY[i]); px(d, SX[i] - 1, SY[i]); px(d, SX[i] + 1, SY[i]);
      px(d, SX[i], SY[i] - 1); px(d, SX[i], SY[i] + 1);
    }
  }
}

// ---------- 8: Mikado ----------
static void drawStick(U8G2 &d, int x0, int y0, int x1, int y1) {
  d.setDrawColor(0);                               // schwarzer Rand: Stäbchen liegen sichtbar übereinander
  d.drawLine(x0, y0 - 1, x1, y1 - 1);
  d.drawLine(x0, y0 + 2, x1, y1 + 2);
  d.setDrawColor(1);
  d.drawLine(x0, y0, x1, y1);
  d.drawLine(x0, y0 + 1, x1, y1 + 1);
  static const float BAND[4] = { 0.07f, 0.11f, 0.89f, 0.93f };   // Ringe an den Enden
  d.setDrawColor(0);
  for (int i = 0; i < 4; i++) {
    int x = x0 + (int)lroundf((x1 - x0) * BAND[i]);
    int y = y0 + (int)lroundf((y1 - y0) * BAND[i]);
    px(d, x, y);
    px(d, x, y + 1);
  }
  d.setDrawColor(1);
}

static void surpriseMikado(U8G2 &d, uint32_t ms) {
  static const int8_t S[12][4] = {               // Anfang x, y, Ende x, y: kreuzen sich an vielen Stellen
    { 6, 22, 98, 44 },  { 20, 46, 116, 30 }, { 34, 12, 90, 50 }, { 10, 36, 82, 14 },
    { 44, 48, 122, 22 }, { 28, 10, 120, 40 }, { 4, 44, 70, 10 },  { 58, 50, 110, 10 },
    { 16, 14, 66, 48 },  { 72, 46, 124, 44 }, { 38, 30, 126, 14 }, { 2, 30, 50, 46 },
  };
  for (int i = 0; i < 12; i++) {
    drawStick(d, S[i][0], S[i][1], S[i][2], S[i][3]);
  }
  // Das oberste Stäbchen wackelt ab und zu
  uint32_t ph = ms % 2600;
  int w = (ph < 700) ? (((ph / 90) % 2) ? 1 : -1) : 0;
  drawStick(d, 18, 26 + w, 112, 34 - w);
  d.setFont(u8g2_font_helvB08_tf);
  drawCentered(d, 63, "Wer wackelt, verliert!");
}

// ---------- 9: Blumenstrauß ----------
static void surpriseBouquet(U8G2 &d, uint32_t ms) {
  (void)ms;
  // Blüten: x, y (linke obere Ecke), Art (0 Tulpe, 1 Aster, 2 Rose), Vergrößerung
  static const int8_t F[8][4] = {
    { 34, 20, 0, 2 }, { 50, 8, 2, 2 }, { 70, 9, 0, 2 }, { 86, 20, 1, 2 },
    { 54, 28, 1, 1 }, { 66, 27, 2, 1 }, { 30, 9, 1, 1 }, { 92, 8, 2, 1 },
  };
  static const char *const *const IMG[3] = { IMG_TULIP, IMG_ASTER, IMG_ROSE };
  static const int8_t IW[3] = { 7, 9, 9 };
  static const int8_t IH[3] = { 8, 9, 9 };
  for (int i = 0; i < 8; i++) {                    // Stiele laufen in der Tüte zusammen
    int t = F[i][2], k = F[i][3];
    d.drawLine(F[i][0] + IW[t] * k / 2, F[i][1] + IH[t] * k, 60 + i, 46);
  }
  d.drawLine(56, 44, 40, 38);                      // Blätter
  d.drawLine(56, 44, 42, 42);
  d.drawLine(41, 38, 42, 42);
  d.drawLine(72, 44, 88, 38);
  d.drawLine(72, 44, 87, 42);
  d.drawLine(88, 38, 87, 42);
  for (int i = 0; i < 8; i++) {
    int t = F[i][2], k = F[i][3];
    d.setDrawColor(0);
    d.drawBox(F[i][0] - 1, F[i][1] - 1, IW[t] * k + 2, IH[t] * k + 2);
    d.setDrawColor(1);
    drawAscii(d, F[i][0], F[i][1], IMG[t], IH[t], k);
  }
  d.setDrawColor(0);                               // Papiertüte
  d.drawTriangle(46, 44, 82, 44, 64, 63);
  d.setDrawColor(1);
  d.drawLine(46, 44, 82, 44);
  d.drawLine(46, 44, 64, 63);
  d.drawLine(82, 44, 64, 63);
  d.drawLine(55, 44, 62, 60);                      // Falten
  d.drawLine(73, 44, 66, 60);
  d.drawCircle(59, 51, 3);                         // Schleife
  d.drawCircle(69, 51, 3);
  d.drawDisc(64, 51, 2);
  d.drawLine(63, 53, 60, 59);
  d.drawLine(65, 53, 68, 59);
}

// ---------- 10: Sternschnuppe ----------
static void surpriseShootingStar(U8G2 &d, uint32_t ms) {
  static const int8_t SX[14] = { 6, 20, 35, 52, 70, 88, 104, 120, 14, 44, 80, 112, 60, 28 };
  static const int8_t SY[14] = { 12, 30, 15, 26, 10, 22, 14, 30, 44, 40, 42, 46, 36, 24 };
  for (int i = 0; i < 14; i++) {                   // Sternenhimmel, einige blinken
    if (i % 3 == 0 && (ms / 350 + i) % 7 < 2) {
      continue;
    }
    px(d, SX[i], SY[i]);
    if (i % 5 == 0) {
      px(d, SX[i] - 1, SY[i]); px(d, SX[i] + 1, SY[i]); px(d, SX[i], SY[i] - 1); px(d, SX[i], SY[i] + 1);
    }
  }
  const uint32_t CYCLE = 3200, FLY = 1700;         // fliegt 1,7 s, dann kurze Pause
  uint32_t n  = ms / CYCLE;
  uint32_t ph = ms % CYCLE;
  if (ph < FLY) {
    float p  = ph / (float)FLY;
    float y0 = 8.0f + (float)((n * 7) % 12);       // jede Runde etwas andere Bahn
    float hx = -20.0f + 170.0f * p;
    float hy = y0 + 32.0f * p;
    float dx = 170.0f, dy = 32.0f, len = sqrtf(dx * dx + dy * dy);
    dx /= len; dy /= len;
    for (int i = 1; i < 36; i++) {                 // Schweif: hinten immer lückenhafter
      if ((i > 10 && i % 2) || (i > 22 && i % 3)) {
        continue;
      }
      int x = (int)lroundf(hx - dx * i), y = (int)lroundf(hy - dy * i);
      px(d, x, y);
      if (i < 7) {
        px(d, x, y - 1);
      }
    }
    int x = (int)lroundf(hx), y = (int)lroundf(hy);
    px(d, x, y); px(d, x - 1, y); px(d, x + 1, y); px(d, x, y - 1); px(d, x, y + 1);
    px(d, x - 2, y); px(d, x + 2, y); px(d, x, y - 2); px(d, x, y + 2);
  }
  d.setFont(u8g2_font_helvB10_tf);
  drawCentered(d, 62, "Wünsch dir was!");
}

// ---------- 6: Henry ----------
// Nach einem Foto gezeichnet: Umriss aus dem Foto freigestellt, Augen, Nase,
// Maul, Ohren und Fellsträhnen von Hand gesetzt. Weiß = Pixel an.
// Wird auch in Türchen 24 (mit Mütze) und verkleinert in Türchen 22 benutzt.
static const uint8_t HENRY_W = 100, HENRY_H = 57;
static const uint8_t HENRY_BITS[] U8X8_PROGMEM = {   // 100 x 57, XBM (Bit 0 = linkes Pixel)
  0x00, 0x00, 0x00, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0xc4, 0x77, 0x34, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0xbc, 0xff, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0xf6, 0xff, 0xfd, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xc0, 0xfe, 0xff, 0xff, 0x68, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xe0, 0xff, 0xff, 0xff, 0xd5, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xe0, 0xff, 0xff, 0xfe, 0xff, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfc, 0xff, 0xfb, 0xfe, 0xff, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfe, 0xff, 0xfb, 0xfd, 0xff, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfc, 0xff, 0xf7, 0xfd, 0xff, 0x7f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfe, 0xfd, 0xf7, 0xff, 0x7f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfc, 0xfd, 0xff, 0xff, 0x7f, 0x7f, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfa, 0xfd, 0xff, 0xff, 0x7f, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfc, 0xfe, 0xff, 0xff, 0xbf, 0xff, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfc, 0xfe, 0xff, 0xff, 0xbf, 0xef, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfc, 0xfe, 0xff, 0xff, 0xbf, 0xef, 0x0f, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xfc, 0x7e, 0xfc, 0x8f, 0xbf, 0xef, 0x17, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xf2, 0xbe, 0xf8, 0x17, 0xbf, 0xef, 0x0f, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x64, 0x3f, 0xf8, 0x07, 0xbf, 0xdf, 0x0f, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x58, 0x7f, 0xfc, 0x8f, 0xbf, 0xdf, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x70, 0xff, 0xff, 0xff, 0xbf, 0xdf, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x40, 0xff, 0xff, 0xff, 0xbf, 0xdf, 0x5e, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x80, 0xff, 0xff, 0xff, 0xbf, 0xdf, 0x3e, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xe0, 0xff, 0xff, 0xff, 0xbf, 0xdf, 0xbe, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xc0, 0xff, 0xff, 0xff, 0xbf, 0xdf, 0x7e, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xc0, 0xff, 0x07, 0xfe, 0xbf, 0xdf, 0x7d, 0x02, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x40, 0xff, 0x13, 0xfc, 0xbf, 0xdf, 0xfd, 0x06, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x40, 0xff, 0x03, 0xfc, 0xbf, 0xdf, 0xfd, 0x7f, 0x14, 0x00, 0x00, 0x00,
  0x00, 0x40, 0xff, 0x03, 0xfc, 0x7f, 0xdf, 0xff, 0xff, 0x2f, 0x00, 0x00, 0x00,
  0x00, 0xe0, 0xfe, 0x07, 0xfe, 0x7f, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00,
  0x00, 0x80, 0xfe, 0x0f, 0xff, 0x7f, 0xff, 0xff, 0xff, 0xbf, 0x01, 0x00, 0x00,
  0x00, 0xc0, 0xfe, 0x9f, 0xff, 0x7f, 0xff, 0xff, 0xff, 0xff, 0x0d, 0x00, 0x00,
  0x00, 0x00, 0xfd, 0x9d, 0xfb, 0x7f, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x00, 0x00,
  0x00, 0x80, 0xfc, 0x9b, 0xfd, 0x7f, 0xff, 0xff, 0xff, 0xff, 0x5f, 0x00, 0x00,
  0x00, 0x00, 0xf8, 0x67, 0xfe, 0xff, 0xfe, 0xff, 0xff, 0xff, 0x3f, 0x00, 0x00,
  0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff, 0xff, 0x01, 0x00,
  0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff, 0xff, 0x09, 0x00,
  0x00, 0x00, 0xc0, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff, 0xff, 0x05, 0x00,
  0x00, 0x00, 0x80, 0xff, 0xff, 0xff, 0xfd, 0xff, 0xff, 0xfc, 0xff, 0x1f, 0x00,
  0x00, 0x00, 0x80, 0xff, 0xff, 0xf9, 0xfb, 0xdf, 0xff, 0xe3, 0xff, 0x3f, 0x00,
  0x00, 0x00, 0x80, 0xf0, 0x3f, 0xfe, 0xf7, 0xe7, 0xff, 0x1f, 0xff, 0x7f, 0x00,
  0x00, 0x00, 0x80, 0x0f, 0xc0, 0xff, 0x0f, 0xf8, 0xff, 0xff, 0xfc, 0xff, 0x00,
  0x00, 0x00, 0x80, 0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfb, 0xff, 0x00,
  0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xf7, 0x7f, 0x00,
  0x00, 0x00, 0x00, 0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xef, 0xff, 0x00,
  0x00, 0x00, 0x80, 0xef, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xdf, 0x7f, 0x00,
  0x00, 0x00, 0x00, 0xef, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xbf, 0xff, 0x00,
  0x00, 0x00, 0x40, 0xef, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x7f, 0x01,
  0x00, 0x00, 0xc0, 0xdf, 0xfb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 0x00,
  0x00, 0x00, 0x90, 0xdf, 0xfb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03,
  0x00, 0x00, 0xa0, 0xdf, 0xf7, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03,
  0x00, 0x00, 0xb0, 0xff, 0xf7, 0xff, 0xff, 0xe3, 0xff, 0xff, 0xff, 0xff, 0x05,
  0x00, 0x00, 0xbd, 0xff, 0xef, 0xff, 0xff, 0x1f, 0xfe, 0xff, 0xf7, 0xff, 0x03,
  0x00, 0x80, 0x7d, 0xff, 0xff, 0xff, 0xff, 0xff, 0xe1, 0xff, 0xcf, 0xff, 0x01,
  0x00, 0x80, 0x7e, 0xff, 0xff, 0xff, 0xff, 0xff, 0x9f, 0xff, 0xbf, 0xff, 0x05,
  0x00, 0x00, 0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0xfe, 0x7f, 0xfe, 0x03,
  0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xf9, 0xff, 0xfd, 0x01,
};
static const int8_t HENRY_EYE_X[2] = { 22, 35 };   // linke obere Ecke der Augen (5 x 4) im Bild
static const int8_t HENRY_EYE_Y[2] = { 16, 16 };

static void drawHenry(U8G2 &d, int x, int y, uint32_t ms) {
  d.setBitmapMode(1);                              // nur gesetzte Bits zeichnen
  d.drawXBMP(x, y, HENRY_W, HENRY_H, HENRY_BITS);
  d.setBitmapMode(0);
  if (ms % 4200 < 160) {                           // alle 4,2 s kurz blinzeln
    for (int i = 0; i < 2; i++) {
      int ex = x + HENRY_EYE_X[i], ey = y + HENRY_EYE_Y[i];
      d.drawBox(ex, ey, 5, 4);
      d.setDrawColor(0);
      d.drawHLine(ex, ey + 2, 5);
      d.setDrawColor(1);
    }
  }
}

static void surpriseHenry(U8G2 &d, uint32_t ms) {
  static const int8_t SX[3] = { 6, 122, 64 };
  static const int8_t SY[3] = { 14, 40, 12 };
  drawHenry(d, 0, 7, ms);
  d.setFont(u8g2_font_helvB14_tf);
  int w = d.getUTF8Width("Henry");
  d.drawUTF8(96 - w / 2, 27, "Henry");
  for (int i = 0; i < 3; i++) {                    // Funkeln
    if ((ms / 300 + i * 2) % 6 < 3) {
      px(d, SX[i], SY[i]); px(d, SX[i] - 1, SY[i]); px(d, SX[i] + 1, SY[i]);
      px(d, SX[i], SY[i] - 1); px(d, SX[i], SY[i] + 1);
    }
  }
}

// Pseudozufall für Animationen: gleiche Eingabe, gleiches Ergebnis
static uint32_t hash32(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  return h;
}

// ---------- 11: Ein Kuss ----------
static const char *const IMG_HEART_S[6] = {
  ".##.##.",
  "#######",
  "#######",
  ".#####.",
  "..###..",
  "...#...",
};

// Gespitzter Kussmund: Umriss aus Kurven berechnet, Öffnung und Falten von Hand gesetzt.
// Zwei Bilder: Ruhe und Kuss (enger, Öffnung kleiner). Weiß = Pixel an.
static const uint8_t LIPS_W = 52, LIPS_H = 32, LIPS_MOUTH_Y = 16;   // Mundöffnung bei y = LIPS_MOUTH_Y
// gespitzter Mund, Ruhe
static const uint8_t LIPS_BITS[] U8X8_PROGMEM = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x80, 0x07,
  0x00, 0x00, 0x00, 0x80, 0x7f, 0xe0, 0x1f, 0x00, 0x00, 0x00, 0xe0, 0xff,
  0xf0, 0x7f, 0x00, 0x00, 0x00, 0xf0, 0xff, 0xf9, 0xff, 0x00, 0x00, 0x00,
  0xfc, 0xff, 0xff, 0xff, 0x03, 0x00, 0x00, 0xfe, 0xfb, 0xff, 0xfd, 0x07,
  0x00, 0x80, 0xef, 0xfb, 0xff, 0x7d, 0x1f, 0x00, 0xc0, 0xef, 0xfb, 0xff,
  0x7d, 0x3f, 0x00, 0xc0, 0xdf, 0xf7, 0xff, 0xbe, 0x3f, 0x00, 0xe0, 0xdf,
  0xf7, 0xff, 0xbe, 0x7f, 0x00, 0xf0, 0xbf, 0xf7, 0xff, 0xde, 0xff, 0x00,
  0xf0, 0xbf, 0xff, 0xff, 0xdf, 0xff, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff,
  0xff, 0x01, 0xf8, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01, 0xf8, 0xff, 0x3f,
  0xc0, 0xff, 0xff, 0x01, 0xf8, 0x0f, 0x00, 0x00, 0x00, 0xff, 0x01, 0xf8,
  0xff, 0x1f, 0x80, 0xff, 0xff, 0x01, 0xf8, 0xff, 0x7f, 0xe0, 0xff, 0xff,
  0x01, 0xf0, 0xfb, 0xff, 0xff, 0xff, 0xfd, 0x00, 0xf0, 0xfb, 0xde, 0xbf,
  0xf7, 0xfb, 0x00, 0xf0, 0xfd, 0xde, 0xbf, 0xf7, 0xfb, 0x00, 0xe0, 0x7e,
  0xdf, 0xbf, 0xef, 0x7b, 0x00, 0xc0, 0x7e, 0xef, 0xbf, 0xef, 0x37, 0x00,
  0x80, 0xbf, 0xef, 0x7f, 0xdf, 0x1f, 0x00, 0x00, 0xbf, 0xef, 0x7f, 0xdf,
  0x0f, 0x00, 0x00, 0xfe, 0xef, 0x7f, 0xff, 0x07, 0x00, 0x00, 0xf8, 0xff,
  0xff, 0xff, 0x01, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00,
  0x80, 0xff, 0xff, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xfc, 0xff, 0x03, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x0f, 0x00, 0x00, 0x00,
};
// gespitzter Mund beim Kuss: enger, Öffnung kleiner
static const uint8_t LIPS_KISS_BITS[] U8X8_PROGMEM = {
  0x00, 0x00, 0x3c, 0xc0, 0x03, 0x00, 0x00, 0x00, 0x00, 0x7e, 0xe0, 0x07,
  0x00, 0x00, 0x00, 0x80, 0xff, 0xf0, 0x1f, 0x00, 0x00, 0x00, 0xc0, 0xff,
  0xf9, 0x3f, 0x00, 0x00, 0x00, 0xe0, 0xff, 0xff, 0x7f, 0x00, 0x00, 0x00,
  0xf0, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0xf8, 0xf7, 0xff, 0xfe, 0x01,
  0x00, 0x00, 0xbc, 0xf7, 0xff, 0xde, 0x03, 0x00, 0x00, 0xbe, 0xf7, 0xff,
  0xde, 0x07, 0x00, 0x00, 0x7f, 0xef, 0x7f, 0xef, 0x0f, 0x00, 0x00, 0x7f,
  0xef, 0x7f, 0xef, 0x0f, 0x00, 0x80, 0xff, 0xee, 0x7f, 0xf7, 0x1f, 0x00,
  0x80, 0xff, 0xfe, 0xff, 0xf7, 0x1f, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff,
  0x1f, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0xc0, 0xff, 0xff,
  0xf0, 0xff, 0x3f, 0x00, 0xc0, 0xff, 0x01, 0x00, 0xf8, 0x3f, 0x00, 0x80,
  0xff, 0x7f, 0xe0, 0xff, 0x1f, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0x1f,
  0x00, 0x80, 0xdf, 0xff, 0xff, 0xbf, 0x1f, 0x00, 0x80, 0xdf, 0xbb, 0xdf,
  0xbd, 0x1f, 0x00, 0x00, 0xef, 0xbb, 0xdf, 0x7d, 0x0f, 0x00, 0x00, 0xef,
  0xbd, 0xdf, 0x7b, 0x0f, 0x00, 0x00, 0xf6, 0xbd, 0xdf, 0xfb, 0x06, 0x00,
  0x00, 0xf6, 0xdd, 0xbf, 0xfb, 0x06, 0x00, 0x00, 0xfc, 0xde, 0xbf, 0xf7,
  0x03, 0x00, 0x00, 0xf8, 0xde, 0xbf, 0xf7, 0x01, 0x00, 0x00, 0xf0, 0xdf,
  0xbf, 0xff, 0x00, 0x00, 0x00, 0xe0, 0xff, 0xff, 0x7f, 0x00, 0x00, 0x00,
  0x80, 0xff, 0xff, 0x1f, 0x00, 0x00, 0x00, 0x00, 0xfe, 0xff, 0x07, 0x00,
  0x00, 0x00, 0x00, 0xf0, 0xff, 0x00, 0x00, 0x00,
};
static const char *const IMG_HEART_L[8] = {
  ".###.###.",
  "#########",
  "#########",
  "#########",
  ".#######.",
  "..#####..",
  "...###...",
  "....#....",
};

// Herz mit dunklem Rand, damit es auch vor den hellen Lippen zu sehen ist
static void drawHeartOutlined(U8G2 &d, int x, int y, bool big) {
  const char *const *img = big ? IMG_HEART_L : IMG_HEART_S;
  int n = big ? 8 : 6;
  d.setDrawColor(0);
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      drawAscii(d, x + dx, y + dy, img, n, 1);
    }
  }
  d.setDrawColor(1);
  drawAscii(d, x, y, img, n, 1);
}

static void surpriseKiss(U8G2 &d, uint32_t ms) {
  const uint32_t PER = 2000;                       // alle 2 s ein Kuss
  const int      LX = (DISP_W - LIPS_W) / 2, LY = 13;
  uint32_t ph   = ms % PER;
  int      side = ((ms / PER) % 2) ? 1 : -1;       // Herz fliegt abwechselnd nach links und rechts
  d.setBitmapMode(1);
  d.drawXBMP(LX, LY, LIPS_W, LIPS_H, ph < 260 ? LIPS_KISS_BITS : LIPS_BITS);
  d.setBitmapMode(0);
  if (ph >= 150 && ph < 1750) {                    // Herz kommt aus dem Mund und fliegt davon
    float p = (ph - 150) / 1600.0f;
    float e = 1.0f - (1.0f - p) * (1.0f - p);      // erst schnell, dann langsamer
    bool  big = p > 0.25f;
    int   x = 64 + (int)lroundf(side * 46.0f * e) - (big ? 4 : 3);
    int   y = LY + LIPS_MOUTH_Y - 4 - (int)lroundf(14.0f * e + 3.0f * sinf(p * 3.1416f));
    if (p < 0.85f || ((ms / 70) % 2)) {
      drawHeartOutlined(d, x, y, big);
    }
  }
  d.setFont(u8g2_font_helvB08_tf);
  drawCentered(d, 62, "Ein Kuss für dich");
}

// ---------- 12: Geschenke fangen (Spiel) ----------
static const char *const IMG_GIFT9[8] = {
  "..##.##..",
  "...###...",
  "#########",
  "#...#...#",
  "#...#...#",
  "#########",
  "#...#...#",
  "#########",
};

static const uint32_t GAME_MS     = 30000;         // Spieldauer
static const int      GAME_SLED_W = 22;
static const int      GAME_SLED_Y = 56;            // Oberkante des Schlittens
static const int      GAME_STEP   = 5;             // Pixel pro Raste des Drehknopfs
static void gameReset(GiftGame &g, uint32_t ms) {
  int best = g.best;
  memset(&g, 0, sizeof g);
  g.best  = best;
  g.state = GAME_RUN;
  g.t0    = ms;
  g.last  = ms;
  g.sledX = (DISP_W - GAME_SLED_W) / 2;
  g.seed  = ms ^ 0x5A17u;
  g.nextSpawn = ms + 400;
  g.popT  = 0;
  g.missT = 0;
}

static uint32_t gameRand(GiftGame &g) {
  g.seed = g.seed * 1664525u + 1013904223u;
  return g.seed >> 8;
}

// steps: Rasten seit dem letzten Aufruf, press: kurzer Druck
static void gameStep(GiftGame &g, uint32_t ms, int steps, bool press) {
  if (g.state != GAME_RUN) {
    if (press) {
      gameReset(g, ms);
    }
    return;
  }
  g.sledX = constrain(g.sledX + steps * GAME_STEP, 0, DISP_W - GAME_SLED_W);
  float dt      = (ms - g.last) / 1000.0f;
  dt            = dt > 0.1f ? 0.1f : dt;
  g.last        = ms;
  uint32_t el   = ms - g.t0;
  float    lvl  = el / (float)GAME_MS;             // 0..1: wird schneller
  if (el >= GAME_MS) {
    g.state   = GAME_END;
    g.newBest = g.score > g.best;
    if (g.newBest) {
      g.best = g.score;
    }
    return;
  }
  if ((int32_t)(ms - g.nextSpawn) >= 0) {
    for (int i = 0; i < GAME_ITEMS; i++) {
      if (!g.it[i].on) {
        GameItem &e = g.it[i];
        e.on   = true;
        e.kind = (gameRand(g) % 10 == 0) ? 1 : 0;
        e.x    = 2 + gameRand(g) % (DISP_W - 13);
        e.y    = 9;
        e.v    = 20.0f + 26.0f * lvl + (gameRand(g) % 9);
        break;
      }
    }
    g.nextSpawn = ms + 1050 - (uint32_t)(600 * lvl) + gameRand(g) % 250;
  }
  for (int i = 0; i < GAME_ITEMS; i++) {
    GameItem &e = g.it[i];
    if (!e.on) {
      continue;
    }
    float yb0 = e.y + 8;                           // Unterkante vor und nach dem Schritt
    e.y += e.v * dt;
    float yb1 = e.y + 8;
    if (yb1 >= GAME_SLED_Y && yb0 <= GAME_SLED_Y + 4 &&
        e.x + 8 >= g.sledX && e.x <= g.sledX + GAME_SLED_W - 1) {
      int val  = e.kind ? 3 : 1;                   // gefangen
      g.score += val;
      g.popX   = (int)e.x;
      g.popY   = GAME_SLED_Y - 9;
      g.popVal = val;
      g.popT   = ms;
      e.on     = false;
    } else if (e.y > 63) {                         // daneben
      g.missX = (int)e.x + 4;
      g.missT = ms;
      e.on    = false;
    }
  }
}

static void drawGameSled(U8G2 &d, int x, int y) {
  d.drawBox(x + 1, y, GAME_SLED_W - 4, 2);         // Sitz
  d.drawVLine(x + 3, y + 2, 2);                    // Streben
  d.drawVLine(x + 10, y + 2, 2);
  d.drawVLine(x + 17, y + 2, 2);
  d.drawHLine(x, y + 4, GAME_SLED_W - 1);          // Kufe
  px(d, x + GAME_SLED_W - 1, y + 3);               // vorn hochgebogen
  px(d, x + GAME_SLED_W - 1, y + 2);
  px(d, x + GAME_SLED_W - 2, y + 1);
}

static void drawGame(U8G2 &d, const GiftGame &g, uint32_t ms) {
  char buf[24];
  if (g.state == GAME_START) {
    d.setFont(u8g2_font_helvB10_tf);
    drawCentered(d, 19, "Geschenke");
    drawCentered(d, 31, "fangen!");
    drawAscii(d, 10, 9 + (int)((ms / 40) % 36), IMG_GIFT9, 8, 1);
    drawAscii(d, 110, 9 + (int)((ms / 55 + 14) % 36), IMG_GIFT9, 8, 1);
    drawGameSled(d, 53, 44);
    drawAscii(d, 59, 36, IMG_GIFT9, 8, 1);
    d.setFont(u8g2_font_helvR08_tf);                // Hinweis wechselt
    drawCentered(d, 62, (ms / 1500) % 2 ? "Drehen: Schlitten lenken" : "Drücken: Start");
    return;
  }
  if (g.state == GAME_END) {
    d.setFont(u8g2_font_helvB10_tf);
    drawCentered(d, 20, "Zeit um!");
    snprintf(buf, sizeof buf, "%d Punkte", g.score);
    drawCentered(d, 34, buf);
    d.setFont(u8g2_font_helvR08_tf);
    if (g.newBest) {
      if ((ms / 300) % 2) {
        drawCentered(d, 46, "Neuer Rekord!");
      }
    } else {
      snprintf(buf, sizeof buf, "Rekord: %d", g.best);
      drawCentered(d, 46, buf);
    }
    drawCentered(d, 60, "Drücken: nochmal");
    return;
  }
  uint32_t el  = ms - g.t0;
  uint32_t rem = el >= GAME_MS ? 0 : (GAME_MS - el + 999) / 1000;
  d.setFont(u8g2_font_helvB08_tf);
  drawAscii(d, 1, 8, IMG_GIFT9, 8, 1);
  snprintf(buf, sizeof buf, "%d", g.score);
  d.drawStr(12, 16, buf);
  snprintf(buf, sizeof buf, "0:%02u", (unsigned)rem);
  d.drawStr(DISP_W - d.getStrWidth(buf) - 1, 16, buf);
  for (int i = 0; i < GAME_ITEMS; i++) {
    const GameItem &e = g.it[i];
    if (e.on) {
      if (e.kind) {
        drawAscii(d, (int)e.x + 1, (int)e.y, IMG_STAR, 7, 1);
      } else {
        drawAscii(d, (int)e.x, (int)e.y, IMG_GIFT9, 8, 1);
      }
    }
  }
  drawGameSled(d, g.sledX, GAME_SLED_Y);
  if (g.popT && ms - g.popT < 500) {               // "+1" steigt auf
    d.setFont(u8g2_font_helvB08_tf);
    snprintf(buf, sizeof buf, "+%d", g.popVal);
    d.drawStr(g.popX, g.popY - (int)((ms - g.popT) / 50), buf);
  }
  if (g.missT && ms - g.missT < 250) {             // Aufprall im Schnee
    int r = 1 + (int)((ms - g.missT) / 60);
    px(d, g.missX - r, 62); px(d, g.missX + r, 62); px(d, g.missX - r / 2, 61); px(d, g.missX + r / 2, 61);
  }
}

// ---------- 13: Lebkuchenherz ----------
static const uint8_t LEBKUCHEN_W = 90, LEBKUCHEN_H = 55, LEBKUCHEN_HOLE_Y = 10;
static const uint8_t LEBKUCHEN_BITS[] U8X8_PROGMEM = {   // 90 x 55, XBM, Zuckergussperlen ausgespart
  0x00, 0x00, 0xe0, 0x0f, 0x00, 0x00, 0x00, 0xc0, 0x1f, 0x00, 0x00, 0x00,
  0x00, 0x80, 0xff, 0xff, 0x07, 0x00, 0x80, 0xff, 0xff, 0x07, 0x00, 0x00,
  0x00, 0xf0, 0xff, 0xfe, 0x3f, 0x00, 0xf0, 0x7f, 0xfb, 0x3f, 0x00, 0x00,
  0x00, 0xfc, 0xdb, 0xb7, 0xfd, 0x01, 0xfe, 0xed, 0xdf, 0xfe, 0x00, 0x00,
  0x00, 0x7f, 0xff, 0xff, 0xef, 0x87, 0xbf, 0xff, 0xff, 0xf7, 0x03, 0x00,
  0xc0, 0xef, 0xff, 0xff, 0x7f, 0xcf, 0xf7, 0xff, 0xff, 0xbf, 0x0f, 0x00,
  0xe0, 0xfd, 0xff, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff, 0x1f, 0x00,
  0xf0, 0xff, 0xff, 0xff, 0xff, 0xfb, 0xff, 0xff, 0xff, 0xff, 0x3d, 0x00,
  0xb8, 0xff, 0xff, 0xff, 0xff, 0xdf, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x00,
  0xfc, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xef, 0x00,
  0xfc, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00,
  0xee, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01,
  0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xbf, 0x01,
  0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01,
  0xf7, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03,
  0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x03,
  0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03,
  0xfb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03,
  0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x03,
  0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03,
  0xf7, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03,
  0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xbf, 0x01,
  0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01,
  0xee, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01,
  0xfc, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xdf, 0x00,
  0xfc, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00,
  0xd8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x00,
  0xf8, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x77, 0x00,
  0x70, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f, 0x00,
  0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1d, 0x00,
  0xc0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00,
  0xc0, 0xfd, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x0f, 0x00,
  0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x07, 0x00,
  0x00, 0xef, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x03, 0x00,
  0x00, 0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xef, 0x01, 0x00,
  0x00, 0xbc, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00,
  0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3b, 0x00, 0x00,
  0x00, 0xe0, 0xfd, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00,
  0x00, 0xc0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f, 0x0f, 0x00, 0x00,
  0x00, 0x80, 0xef, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x07, 0x00, 0x00,
  0x00, 0x00, 0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xef, 0x01, 0x00, 0x00,
  0x00, 0x00, 0x7c, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfd, 0x00, 0x00, 0x00,
  0x00, 0x00, 0xf0, 0xfb, 0xff, 0xff, 0xff, 0xff, 0x3f, 0x00, 0x00, 0x00,
  0x00, 0x00, 0xc0, 0xff, 0xff, 0xff, 0xff, 0xbf, 0x0f, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0xdf, 0xff, 0xff, 0xff, 0xf7, 0x03, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0xfc, 0xfe, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0xf0, 0xff, 0xff, 0xff, 0x3e, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0xc0, 0xf7, 0xff, 0xdf, 0x0f, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0xbf, 0xff, 0xfb, 0x03, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0xfc, 0xfd, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0xe0, 0x7f, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x80, 0xef, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0xfe, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static void surpriseGingerbread(U8G2 &d, uint32_t ms) {
  const int X = (DISP_W - LEBKUCHEN_W) / 2, Y = 9;
  d.drawLine(61, 7, 63, Y + 6);                    // Band, oben verknotet
  d.drawLine(67, 7, 65, Y + 6);
  d.drawHLine(61, 7, 7);
  d.setBitmapMode(1);
  d.drawXBMP(X, Y, LEBKUCHEN_W, LEBKUCHEN_H, LEBKUCHEN_BITS);
  d.setBitmapMode(0);
  d.setDrawColor(0);                               // Schrift aus Zuckerguss: dunkel im Herz
  d.setFont(u8g2_font_helvB10_tf);
  drawCentered(d, 30, "Hipp Hipp");
  d.setFont(u8g2_font_helvB12_tf);
  drawCentered(d, 47, "Hurra!");
  d.setDrawColor(1);
  for (int i = 0; i < 12; i++) {                   // Konfetti links und rechts
    uint32_t h  = hash32(i, 77);
    int      sp = 18 + h % 14;                     // px/s
    int      y  = 7 + (int)((ms * sp / 1000 + h % 57) % 57);
    int      bx = (i % 2) ? 112 + (int)(h % 13) : 3 + (int)(h % 13);
    int      x  = bx + (int)lroundf(2.0f * sinf(ms / 300.0f + i));
    if (((ms / 200 + i) % 3) == 0) {
      d.drawHLine(x, y, 2);                        // dreht sich: mal quer, mal hochkant
    } else if (((ms / 200 + i) % 3) == 1) {
      d.drawVLine(x, y, 2);
    } else {
      px(d, x, y);
    }
  }
}

// ---------- 14: Lichterkette ----------
static const uint8_t LIGHT_N = 15;                 // 8 oben, 7 unten
static const uint8_t LIGHT_PATTERNS = 6;
static const char *const LIGHT_NAMES[LIGHT_PATTERNS] = { "Lauflicht", "Abwechselnd", "Funkeln", "Auffüllen", "Welle", "Blinken" };
static const uint32_t LIGHT_PATTERN_MS = 4000;     // so lange läuft ein Muster, dann kommt das nächste

static int lightPattern(const DoorPlay &p, uint32_t ms) {
  return (int)((p.lightPat + (ms - p.lightBase) / LIGHT_PATTERN_MS) % LIGHT_PATTERNS);
}

static int lightWireY(int wire, int x) {           // durchhängender Draht
  float t = (x - 64) / 64.0f;
  return wire == 0 ? 8 + (int)lroundf(10.0f * (1.0f - t * t)) : 28 + (int)lroundf(11.0f * (1.0f - t * t));
}

static bool lightOn(int pattern, int i, uint32_t ms) {
  switch (pattern) {
    case 0: {                                      // Lauflicht mit kurzem Schweif
      int p = (ms / 110) % LIGHT_N;
      return i == p || i == (p + LIGHT_N - 1) % LIGHT_N;
    }
    case 1: return ((i + ms / 450) % 2) == 0;      // Abwechselnd
    case 2: return hash32(i, ms / 160) % 3 == 0;   // Funkeln
    case 3: {                                      // Auffüllen, kurz voll, dann von vorn
      int c = (ms / 140) % (LIGHT_N + 8);
      return i < c;
    }
    case 4: return ((i + LIGHT_N * 4 - (int)(ms / 120) % (LIGHT_N * 4)) % 5) < 2;   // Welle
    default: return ((ms / 350) % 2) == 0;         // Blinken
  }
}

static void drawBulb(U8G2 &d, int x, int y, bool on) {   // x, y: Aufhängepunkt am Draht
  d.drawBox(x - 1, y, 3, 2);                       // Fassung
  if (on) {
    d.drawBox(x - 2, y + 3, 5, 4);
    d.drawHLine(x - 1, y + 2, 3);
    d.drawHLine(x - 1, y + 7, 3);
    px(d, x, y + 8);
    px(d, x - 4, y + 4); px(d, x + 4, y + 4);      // Schein
    px(d, x - 3, y + 8); px(d, x + 3, y + 8);
    px(d, x, y + 10);
  } else {
    d.drawHLine(x - 1, y + 2, 3);
    d.drawVLine(x - 2, y + 3, 4);
    d.drawVLine(x + 2, y + 3, 4);
    d.drawHLine(x - 1, y + 7, 3);
    px(d, x, y + 8);
  }
}

static void surpriseLights(U8G2 &d, const DoorPlay &p, uint32_t ms) {
  int      pattern = lightPattern(p, ms);
  uint32_t t       = (ms - p.lightBase) % LIGHT_PATTERN_MS;
  for (int w = 0; w < 2; w++) {
    for (int x = 0; x < DISP_W; x++) {
      px(d, x, lightWireY(w, x));
    }
  }
  for (int i = 0; i < LIGHT_N; i++) {
    int w = i < 8 ? 0 : 1;
    int x = w == 0 ? 8 + i * 16 : 16 + (i - 8) * 16;
    drawBulb(d, x, lightWireY(w, x) + 1, lightOn(pattern, i, t));
  }
  d.setFont(u8g2_font_helvR08_tf);
  drawCentered(d, 63, LIGHT_NAMES[pattern]);
}

// ---------- 15: Schlittenfahrt ----------
static float sledGround(float x) {                 // Schneeboden in Weltkoordinaten
  return 56.0f + 2.5f * sinf(x * 0.045f) + 1.5f * sinf(x * 0.11f + 1.0f);
}

static void drawPine(U8G2 &d, int x, int yBase) {  // Tanne, x: Mitte
  d.drawVLine(x, yBase - 2, 3);
  d.drawTriangle(x - 6, yBase - 2, x + 6, yBase - 2, x, yBase - 9);
  d.drawTriangle(x - 5, yBase - 7, x + 5, yBase - 7, x, yBase - 13);
  d.drawTriangle(x - 3, yBase - 11, x + 3, yBase - 11, x, yBase - 16);
}

// Formen zeichnen in der aktuellen Farbe; so lassen sie sich auch als dunkler Rand verwenden.
// x, y: linkes Ende der Kufe
static void sledBaseShape(U8G2 &d, int x, int y, uint32_t ms) {
  d.drawBox(x + 1, y - 4, 28, 2);                  // Sitz
  d.drawVLine(x + 4, y - 2, 2);                    // Streben
  d.drawVLine(x + 14, y - 2, 2);
  d.drawVLine(x + 24, y - 2, 2);
  d.drawHLine(x, y, 31);                           // Kufe, vorn hochgebogen
  d.drawPixel(x + 31, y - 1); d.drawPixel(x + 32, y - 2); d.drawPixel(x + 32, y - 3); d.drawPixel(x + 31, y - 4);
  for (int i = 0; i < 10; i++) {                   // Schal des hinteren Fahrers flattert
    int yy = y - 11 + (int)lroundf(1.5f * sinf(ms / 90.0f - i * 0.8f)) + i / 4;
    d.drawVLine(x + 5 - i, yy, 2);
  }
}

static void sledRearShape(U8G2 &d, int x, int y) {
  d.drawRBox(x + 3, y - 11, 10, 8, 2);             // Körper
  d.drawDisc(x + 8, y - 15, 4);                    // Kopf
  d.drawRBox(x + 4, y - 21, 9, 5, 2);              // Mütze
  d.drawDisc(x + 6, y - 22, 1);                    // Bommel
}

static void sledFrontShape(U8G2 &d, int x, int y) {
  d.drawRBox(x + 15, y - 10, 9, 7, 2);
  d.drawDisc(x + 20, y - 14, 4);
  d.drawRBox(x + 16, y - 20, 9, 5, 2);
  d.drawDisc(x + 18, y - 21, 1);
  d.drawBox(x + 21, y - 6, 8, 3);                  // Beine nach vorn
  d.drawBox(x + 27, y - 9, 2, 4);                  // Stiefel
}

static void drawSledGroup(U8G2 &d, int x, int y, uint32_t ms) {
  d.setDrawColor(0);                               // dunkler Rand um alles: hebt es vom Hintergrund ab
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      sledBaseShape(d, x + dx, y + dy, ms);
      sledRearShape(d, x + dx, y + dy);
      sledFrontShape(d, x + dx, y + dy);
    }
  }
  d.setDrawColor(1);
  sledRearShape(d, x, y);
  d.setDrawColor(0);                               // vorderer Fahrer hebt sich vom hinteren ab
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      sledFrontShape(d, x + dx, y + dy);
    }
  }
  d.setDrawColor(1);
  sledFrontShape(d, x, y);
  sledBaseShape(d, x, y, ms);
  d.setDrawColor(0);
  for (int i = 0; i < 4; i++) {                    // Strickmützen: Rippen
    d.drawVLine(x + 5 + i * 2, y - 19, 2);
    d.drawVLine(x + 17 + i * 2, y - 18, 2);
  }
  d.drawHLine(x + 4, y - 17, 9);                   // Mützenrand
  d.drawHLine(x + 16, y - 16, 9);
  d.drawHLine(x + 5, y - 11, 7);                   // Hals: Kopf und Körper getrennt
  d.drawHLine(x + 17, y - 10, 7);
  d.drawPixel(x + 10, y - 15);                     // Augen, beide schauen nach vorn
  d.drawPixel(x + 22, y - 14);
  d.drawPixel(x + 11, y - 13);                     // Lächeln
  d.drawPixel(x + 23, y - 12);
  d.setDrawColor(1);
  d.drawLine(x + 23, y - 8, x + 31, y - 4);        // Zugseil in der Hand
}

static void surpriseSledRide(U8G2 &d, uint32_t ms) {
  float off = ms * 0.045f;                         // Fahrt: 45 px/s
  d.drawDisc(112, 16, 6);                          // Mondsichel
  d.setDrawColor(0);
  d.drawDisc(115, 14, 5);
  d.setDrawColor(1);
  static const int8_t SX[5] = { 12, 38, 70, 92, 124 };
  static const int8_t SY[5] = { 11, 18, 10, 20, 27 };
  for (int i = 0; i < 5; i++) {
    if (((ms / 400) + i) % 5) {
      px(d, SX[i], SY[i]);
    }
  }
  for (int x = 0; x < DISP_W; x++) {               // ferne Hügel, langsamer
    float wx = x + off * 0.35f;
    px(d, x, 40 + (int)lroundf(4.0f * sinf(wx * 0.035f) + 2.0f * sinf(wx * 0.09f)));
  }
  const int GAP = 58;
  for (int k = -1; k < 4; k++) {                   // Tannen am Wegrand
    float wx = floorf(off / GAP) * GAP + k * GAP + 20;
    int   x  = (int)lroundf(wx - off);
    drawPine(d, x, (int)lroundf(sledGround(wx)) - 1);
  }
  for (int x = 0; x < DISP_W; x++) {               // Schneeboden
    int y = (int)lroundf(sledGround(x + off));
    px(d, x, y);
    if (hash32((uint32_t)(x + off), 3) % 9 == 0) {
      px(d, x, y + 3);
    }
  }
  const int SXL = 40;
  int sy = (int)lroundf(sledGround(SXL + 16 + off)) - 1;
  for (int i = 0; i < 7; i++) {                    // Schneestaub hinter der Kufe
    float a = ((ms + i * 113) % 520) / 520.0f;
    px(d, SXL - 1 - (int)(a * 18), sy - (int)(7.0f * a * (1.2f - a)) - (i % 3));
  }
  drawSledGroup(d, SXL, sy, ms);
  for (int i = 0; i < 10; i++) {                   // Schneeflocken, vom Fahrtwind schräg
    uint32_t h = hash32(i, 99);
    int y = 7 + (int)((ms * (12 + h % 10) / 1000 + h % 50) % 50);
    int x = (int)((h % 128) + DISP_W * 4 - (int)((ms * (20 + h % 15)) / 1000) % (DISP_W * 4)) % DISP_W;
    px(d, x, y);
  }
}

// ---------- 16: Zigarette und Kaffee ----------
static void surpriseCoffee(U8G2 &d, uint32_t ms) {
  // Untertasse
  d.drawEllipse(34, 58, 23, 3);
  d.setDrawColor(0);
  d.drawBox(12, 52, 46, 6);
  d.setDrawColor(1);
  // Henkel
  d.drawCircle(50, 45, 6);
  d.drawCircle(50, 45, 4);
  // Tasse: nach unten schmaler
  for (int y = 38; y <= 56; y++) {
    float f = (y - 38) / 18.0f;
    int   w = (int)lroundf(16.0f - 5.0f * f * f);
    d.drawHLine(34 - w, y, 2 * w + 1);
  }
  // Kaffee von oben: dunkle Fläche im hellen Rand, darin ein Milchschaum-Herz
  d.setDrawColor(0);
  d.drawFilledEllipse(34, 38, 14, 3);
  d.setDrawColor(1);
  d.drawEllipse(34, 38, 16, 4);
  d.drawHLine(32, 37, 2); d.drawHLine(35, 37, 2);
  d.drawHLine(32, 38, 5);
  px(d, 34, 39);
  for (int i = 0; i < 2; i++) {                    // Dampf
    drawSteam(d, 29 + i * 10, 32, 18, i * 2.1f, ms);
  }
  // Aschenbecher
  d.drawFilledEllipse(98, 57, 22, 6);
  d.setDrawColor(0);
  d.drawFilledEllipse(98, 56, 17, 3);
  d.setDrawColor(1);
  px(d, 89, 57); px(d, 92, 58); px(d, 103, 56); px(d, 107, 57);   // Asche in der Schale
  d.setDrawColor(0);                               // Kerben im Rand, in einer liegt die Zigarette
  d.drawBox(84, 51, 3, 2);
  d.drawBox(111, 51, 3, 2);
  d.drawBox(97, 61, 3, 2);
  d.setDrawColor(1);
  // Zigarette liegt auf dem hinteren Rand
  const int X0 = 80, X1 = 116, Y1 = 48;            // Filterende, Spitze, obere Kante
  d.drawBox(X0, Y1, X1 - X0, 3);
  d.setDrawColor(0);
  for (int x = X0; x < X0 + 10; x++) {             // Filter: gesprenkelt
    for (int k = 0; k < 3; k++) {
      if (((x + k) % 3) == 0) {
        px(d, x, Y1 + k);
      }
    }
  }
  d.drawVLine(X0 + 10, Y1, 3);                     // Übergang Filter/Papier
  for (int x = X1 - 4; x < X1; x++) {              // Asche an der Spitze
    for (int k = 0; k < 3; k++) {
      if (((x + k) % 2) == 0) {
        px(d, x, Y1 + k);
      }
    }
  }
  d.setDrawColor(1);
  bool glow = hash32(ms / 220, 5) % 3 != 0;        // Glut flackert
  d.drawBox(X1, Y1, 2, 3);
  if (glow) {
    px(d, X1 + 2, Y1 + 1); px(d, X1 + 3, Y1 + 1); px(d, X1 + 1, Y1 - 1); px(d, X1 + 1, Y1 + 3);
  }
  drawSteam(d, X1, Y1 - 2, 26, 0.7f, ms / 2);      // Rauch: langsamer und länger als der Kaffeedampf
  drawSteam(d, X1 - 3, Y1 - 6, 14, 2.5f, ms / 3);
}

// ---------- 17: Hundepfote ----------
static const char *const IMG_PAW_S[8] = {
  "..##.##..",
  "..##.##..",
  "##.....##",
  "##.###.##",
  "..#####..",
  ".#######.",
  ".#######.",
  "..##.##..",
};

static void drawPawBig(U8G2 &d, int cx, int cy) {   // cx, cy: Mitte des Ballens
  d.drawFilledEllipse(cx, cy, 11, 8);              // Ballen, unten zweigeteilt
  d.drawDisc(cx - 6, cy + 5, 5);
  d.drawDisc(cx + 6, cy + 5, 5);
  d.setDrawColor(0);
  d.drawTriangle(cx - 2, cy + 12, cx + 2, cy + 12, cx, cy + 8);
  d.setDrawColor(1);
  d.drawFilledEllipse(cx - 15, cy - 9, 4, 5);      // Zehen im Bogen
  d.drawFilledEllipse(cx - 6, cy - 16, 4, 6);
  d.drawFilledEllipse(cx + 6, cy - 16, 4, 6);
  d.drawFilledEllipse(cx + 15, cy - 9, 4, 5);
}

static void surprisePaw(U8G2 &d, uint32_t ms) {
  const uint32_t PER = 4200;                       // Spur läuft von links nach rechts über den Boden
  uint32_t ph = ms % PER;
  for (int i = 0; i < 10; i++) {
    uint32_t t0 = i * 260;
    if (ph >= t0 && ph < t0 + 2600 && (ph < t0 + 2300 || (ms / 80) % 2)) {
      drawAscii(d, -2 + i * 13, (i % 2) ? 55 : 50, IMG_PAW_S, 8, 1);
    }
  }
  drawPawBig(d, 30, 31);
  d.setFont(u8g2_font_helvB12_tf);
  d.drawUTF8(62, 24, "Henry");
  d.setFont(u8g2_font_helvB10_tf);
  d.drawUTF8(62, 38, "war hier");
}

// ---------- 18: Kerze ----------
static void surpriseCandle(U8G2 &d, uint32_t ms) {
  const int CX = 64, TOP = 34, BOT = 59;
  const float t = ms / 1000.0f;
  int h    = 18 + (int)lroundf(2.5f * sinf(t * 7.3f) + 1.5f * sinf(t * 17.1f));
  int lean = (int)lroundf(2.0f * sinf(t * 3.1f) + sinf(t * 11.7f));
  // Schein: zwei gepunktete Ringe um die Flamme, die mit ihr atmen
  int r0 = 17 + (int)lroundf(1.5f * sinf(t * 5.3f) + sinf(t * 13.1f));
  for (int k = 0; k < 2; k++) {
    int r = r0 + k * 7, n = 28 + k * 12;
    for (int i = 0; i < n; i++) {
      float a = i * 6.2832f / n + t * 0.4f * (k ? -1 : 1);
      int   x = CX + (int)lroundf(r * cosf(a)), y = TOP - 9 + (int)lroundf(r * 0.75f * sinf(a));
      if (y < TOP - 1 && y > 7) {
        px(d, x, y);
      }
    }
  }
  // Kerze mit Wachsnasen, rechts schattiert
  d.drawFrame(CX - 11, TOP, 23, BOT - TOP);
  static const int8_t DRIP_X[3] = { -8, -1, 6 };
  static const int8_t DRIP_L[3] = { 7, 4, 10 };
  for (int i = 0; i < 3; i++) {
    int x = CX + DRIP_X[i];
    d.drawBox(x, TOP, 2, DRIP_L[i]);
    d.drawDisc(x + 1, TOP + DRIP_L[i], 1);
  }
  for (int y = TOP + 2; y < BOT - 1; y++) {        // Schatten: dichter zum Rand hin
    px(d, CX + 9, y);
    if (y % 2) {
      px(d, CX + 7, y);
    }
  }
  // Teller
  d.drawEllipse(CX, BOT + 1, 20, 3);
  d.setDrawColor(0);
  d.drawBox(CX - 11, BOT - 2, 23, 3);
  d.setDrawColor(1);
  d.drawHLine(CX - 11, BOT, 23);
  // Docht und Flamme: hell außen, dunkel in der Mitte, kleiner heller Kern
  d.drawVLine(CX, TOP - 3, 3);
  drawFlame(d, CX, TOP - 2, 5, h, lean);
  d.setDrawColor(0);
  drawFlame(d, CX, TOP - 2, 3, h * 3 / 5, lean / 2);
  d.setDrawColor(1);
  drawFlame(d, CX, TOP - 2, 1, h / 4, 0);
  for (int i = 0; i < 4; i++) {                    // Funkeln ringsum
    static const int8_t SX[4] = { 22, 104, 30, 98 };
    static const int8_t SY[4] = { 18, 14, 48, 50 };
    if (((ms / 300) + i * 2) % 6 < 3) {
      px(d, SX[i], SY[i]); px(d, SX[i] - 1, SY[i]); px(d, SX[i] + 1, SY[i]);
      px(d, SX[i], SY[i] - 1); px(d, SX[i], SY[i] + 1);
    }
  }
}

// ---------- 19: Abfahrt (Spiel) ----------
static const char *const IMG_RIDER[13] = {         // von oben: Fahrer auf dem Schlitten, vorn = unten
  "..#####..",
  ".#######.",
  ".#.#.#.#.",
  "..#####..",
  ".#######.",
  "#########",
  "##.###.##",
  "#.#####.#",
  "#.......#",
  "#.......#",
  "#.......#",
  ".#.....#.",
  "..#####..",
};
static const char *const IMG_SLOPE_TREE[12] = {
  "....#....",
  "...###...",
  "..#####..",
  "...###...",
  "..#####..",
  ".#######.",
  "...###...",
  ".#######.",
  "#########",
  "....#....",
  "....#....",
  "...###...",
};
static const char *const IMG_ROCK[5] = {
  "..####...",
  ".#.#.##..",
  "##.#.#.#.",
  "#.#.#.#.#",
  "#########",
};
static const char *const IMG_SNOWMAN[11] = {
  "..###..",
  "..###..",
  ".#####.",
  ".#.#.#.",
  ".#####.",
  "..###..",
  ".#####.",
  "##.#.##",
  "#######",
  "#######",
  ".#####.",
};
static const char *const IMG_HEART_HUD[4] = {
  "##.##",
  "#####",
  ".###.",
  "..#..",
};

static const int      SLOPE_SLED_Y = 17;           // Oberkante des Schlittens
static const int      SLOPE_STEP   = 4;            // Pixel pro Raste
static const uint8_t  SLOPE_LIVES  = 3;
static const uint32_t SLOPE_SAFE_MS = 1500;        // nach einem Sturz kurz unverwundbar

static uint32_t slopeRand(SlopeGame &g) {
  g.seed = g.seed * 1664525u + 1013904223u;
  return g.seed >> 8;
}

static void slopeReset(SlopeGame &g, uint32_t ms) {
  int best = g.best;
  memset(&g, 0, sizeof g);
  g.best      = best;
  g.state     = GAME_RUN;
  g.t0        = ms;
  g.last      = ms;
  g.lives     = SLOPE_LIVES;
  g.sledX     = (DISP_W - 9) / 2;
  g.seed      = ms ^ 0x3C6Fu;
  g.nextSpawn = ms + 300;
}

static float slopeSpeed(const SlopeGame &g, uint32_t ms) {   // px/s: in 60 s von 28 auf 70, danach langsam weiter
  float k = (ms - g.t0) / 60000.0f;
  return 28.0f + 42.0f * (k > 1.0f ? 1.0f : k) + (k > 1.0f ? 15.0f * (k - 1.0f) : 0.0f);
}

static void slopeHitbox(uint8_t kind, int &x0, int &y0, int &x1, int &y1) {
  switch (kind) {
    case 0:  x0 = 2; y0 = 4; x1 = 6; y1 = 11; break;   // Tanne: Stamm und unterer Teil
    case 1:  x0 = 0; y0 = 1; x1 = 8; y1 = 4;  break;   // Stein
    default: x0 = 1; y0 = 2; x1 = 5; y1 = 10; break;   // Schneemann
  }
}

static void slopeStep(SlopeGame &g, uint32_t ms, int steps, bool press) {
  if (g.state != GAME_RUN) {
    if (press) {
      slopeReset(g, ms);
    }
    return;
  }
  g.sledX  = constrain(g.sledX + steps * SLOPE_STEP, 0, DISP_W - 9);
  float dt = (ms - g.last) / 1000.0f;
  dt       = dt > 0.1f ? 0.1f : dt;
  g.last   = ms;
  float v  = slopeSpeed(g, ms);
  float dy = v * dt;
  g.dist  += dy / 4.0f;                            // 4 px = 1 m
  if ((int32_t)(ms - g.nextSpawn) >= 0) {
    for (int i = 0; i < SLOPE_OBS; i++) {
      if (!g.ob[i].on) {
        SlopeObs &o = g.ob[i];
        o.on   = true;
        uint32_t r = slopeRand(g) % 10;
        o.kind = r < 6 ? 0 : (r < 8 ? 1 : 2);
        o.x    = (int16_t)(slopeRand(g) % (DISP_W - 9));
        o.y    = 64;
        break;
      }
    }
    float k = (ms - g.t0) / 60000.0f;
    k = k > 1.0f ? 1.0f : k;
    g.nextSpawn = ms + 700 - (uint32_t)(380 * k) + slopeRand(g) % 300;
  }
  bool safe = g.hitT && ms - g.hitT < SLOPE_SAFE_MS;
  for (int i = 0; i < SLOPE_OBS; i++) {
    SlopeObs &o = g.ob[i];
    if (!o.on) {
      continue;
    }
    o.y -= dy;
    if (o.y < -14) {
      o.on = false;
      continue;
    }
    int hx0, hy0, hx1, hy1;
    slopeHitbox(o.kind, hx0, hy0, hx1, hy1);
    int ox = o.x, oy = (int)o.y;
    bool hit = ox + hx1 >= g.sledX + 1 && ox + hx0 <= g.sledX + 7 &&
               oy + hy1 >= SLOPE_SLED_Y + 4 && oy + hy0 <= SLOPE_SLED_Y + 12;
    if (hit && !safe) {
      g.lives--;
      g.hitT = ms;
      safe   = true;
      if (g.lives <= 0) {
        g.state   = GAME_END;
        int m     = (int)g.dist;
        g.newBest = m > g.best;
        if (g.newBest) {
          g.best = m;
        }
        return;
      }
    }
  }
}

static void drawSlope(U8G2 &d, const SlopeGame &g, uint32_t ms) {
  char buf[24];
  if (g.state == GAME_START) {
    d.setFont(u8g2_font_helvB12_tf);
    drawCentered(d, 23, "Abfahrt!");
    for (int i = 0; i < 4; i++) {                  // Hang zieht nach oben vorbei
      int y = 64 - (int)((ms / 30 + i * 17) % 60);
      drawAscii(d, i % 2 ? 98 + i * 4 : 8 + i * 3, y, i == 2 ? IMG_SNOWMAN : IMG_SLOPE_TREE, i == 2 ? 11 : 12, 1);
    }
    drawAscii(d, 60, 29, IMG_RIDER, 13, 1);
    d.setFont(u8g2_font_helvR08_tf);
    drawCentered(d, 62, (ms / 1500) % 2 ? "Drehen: lenken" : "Drücken: Start");
    return;
  }
  if (g.state == GAME_END) {
    d.setFont(u8g2_font_helvB10_tf);
    drawCentered(d, 20, "Gestürzt!");
    snprintf(buf, sizeof buf, "%d m", (int)g.dist);
    drawCentered(d, 34, buf);
    d.setFont(u8g2_font_helvR08_tf);
    if (g.newBest) {
      if ((ms / 300) % 2) {
        drawCentered(d, 46, "Neuer Rekord!");
      }
    } else {
      snprintf(buf, sizeof buf, "Rekord: %d m", g.best);
      drawCentered(d, 46, buf);
    }
    drawCentered(d, 60, "Drücken: nochmal");
    return;
  }
  d.setClipWindow(0, 16, DISP_W - 1, 63);          // nichts in die Anzeige oben ragen lassen
  int off = (int)(g.dist * 4.0f);                  // Schneekörner ziehen mit der Fahrt nach oben
  for (int i = 0; i < 14; i++) {
    uint32_t h = hash32(i, 61);
    px(d, h % DISP_W, 16 + (int)(((h >> 8) % 48 + 48 * 64 - off % (48 * 64)) % 48));
  }
  for (int i = 0; i < SLOPE_OBS; i++) {
    const SlopeObs &o = g.ob[i];
    if (!o.on) {
      continue;
    }
    if (o.kind == 0) {
      drawAscii(d, o.x, (int)o.y, IMG_SLOPE_TREE, 12, 1);
    } else if (o.kind == 1) {
      drawAscii(d, o.x, (int)o.y, IMG_ROCK, 5, 1);
    } else {
      drawAscii(d, o.x + 1, (int)o.y, IMG_SNOWMAN, 11, 1);
    }
  }
  d.setMaxClipWindow();
  bool safe = g.hitT && ms - g.hitT < SLOPE_SAFE_MS;
  if (!safe || (ms / 100) % 2) {
    drawAscii(d, g.sledX, SLOPE_SLED_Y, IMG_RIDER, 13, 1);
  }
  if (g.hitT && ms - g.hitT < 400) {               // Sternchen beim Aufprall
    for (int k = 0; k < 4; k++) {
      int a = (int)((ms - g.hitT) / 40);
      px(d, g.sledX + 4 + (k < 2 ? -a : a), SLOPE_SLED_Y + 4 + (k % 2 ? -a / 2 : a / 2));
    }
  }
  d.setDrawColor(0);                               // Anzeige oben auf dunklem Grund
  d.drawBox(0, 7, DISP_W, 9);
  d.setDrawColor(1);
  d.setFont(u8g2_font_helvB08_tf);
  snprintf(buf, sizeof buf, "%d m", (int)g.dist);
  d.drawStr(1, 15, buf);
  for (int i = 0; i < SLOPE_LIVES; i++) {
    if (i < g.lives) {
      drawAscii(d, DISP_W - 6 - i * 7, 9, IMG_HEART_HUD, 4, 1);
    } else {
      px(d, DISP_W - 4 - i * 7, 11);
    }
  }
}

// ---------- 20: Schneelandschaft ----------
static float snowGround(int x) {
  return 47.0f + 3.0f * sinf(x * 0.05f + 0.6f) + 1.5f * sinf(x * 0.13f);
}

static void drawSnowHouse(U8G2 &d, int x, int yb, int w, int h, bool chimney, uint32_t ms) {
  // dunkles Haus auf hellem Schnee: Wand freistellen, Dach mit Schnee, Fenster leuchten
  d.setDrawColor(0);
  d.drawBox(x, yb - h, w, h);
  d.drawTriangle(x - 3, yb - h, x + w + 2, yb - h, x + w / 2, yb - h - w / 2 - 2);
  d.setDrawColor(1);
  d.drawLine(x - 3, yb - h, x + w / 2, yb - h - w / 2 - 2);
  d.drawLine(x + w + 2, yb - h, x + w / 2, yb - h - w / 2 - 2);
  d.drawLine(x - 2, yb - h, x + w / 2, yb - h - w / 2 - 1);
  d.drawLine(x + w + 1, yb - h, x + w / 2, yb - h - w / 2 - 1);
  d.drawHLine(x - 3, yb - h, w + 6);
  d.drawFrame(x, yb - h, w, h);
  d.drawBox(x + 2, yb - h + 3, 3, 3);              // Fenster
  d.drawBox(x + w - 5, yb - h + 3, 3, 3);
  d.drawFrame(x + w / 2 - 1, yb - 5, 3, 5);        // Tür
  if (chimney) {
    int cx = x + w - 5, cy = yb - h - w / 4 - 3;
    d.setDrawColor(0);
    d.drawBox(cx, cy, 3, 5);
    d.setDrawColor(1);
    d.drawFrame(cx, cy, 3, 5);
    d.drawHLine(cx - 1, cy, 5);
    drawSteam(d, cx + 1, cy - 1, 14, 1.3f, ms / 2);
  }
}

static void surpriseSnowScape(U8G2 &d, uint32_t ms) {
  d.drawDisc(108, 15, 5);                          // Mond
  d.setDrawColor(0);
  d.drawDisc(111, 13, 4);
  d.setDrawColor(1);
  for (int x = 0; x < DISP_W; x++) {               // ferne Hügel als Linie
    px(d, x, 34 + (int)lroundf(3.0f * sinf(x * 0.04f + 1.7f) + 2.0f * sinf(x * 0.09f)));
  }
  for (int x = 0; x < DISP_W; x++) {               // Schnee im Vordergrund: hell
    int y = (int)lroundf(snowGround(x));
    d.drawVLine(x, y, 64 - y);
  }
  drawSnowHouse(d, 18, 50, 16, 9, true, ms);
  drawSnowHouse(d, 82, 48, 13, 8, false, ms);
  static const int8_t TX[4] = { 46, 56, 68, 112 };
  static const int8_t TH[4] = { 12, 16, 11, 14 };
  for (int i = 0; i < 4; i++) {                    // dunkle Tannen mit Schnee
    int x = TX[i], yb = (int)lroundf(snowGround(x)) + 2, h = TH[i];
    d.setDrawColor(0);
    d.drawTriangle(x - h / 2 + 1, yb - 2, x + h / 2 - 1, yb - 2, x, yb - h - 2);
    d.drawVLine(x, yb - 2, 3);
    d.setDrawColor(1);
    d.drawLine(x - h / 2 + 1, yb - 2, x, yb - h - 2);
    d.drawLine(x + h / 2 - 1, yb - 2, x, yb - h - 2);
    for (int k = 1; k < 3; k++) {                  // Schnee auf den Ästen
      int yy = yb - 2 - k * h / 3;
      d.drawHLine(x - (h / 2 - 1) * (3 - k) / 3, yy, (h / 2 - 1) * (3 - k) / 3 + 1);
    }
  }
  for (int i = 0; i < 34; i++) {                   // Schneefall in zwei Ebenen
    uint32_t h   = hash32(i, 41);
    bool     big = i < 10;
    int      sp  = big ? 16 + h % 6 : 8 + h % 5;
    int      y   = 7 + (int)((ms * sp / 1000 + h % 57) % 57);
    int      x   = (int)(h % 128) + (int)lroundf(2.0f * sinf(ms / 700.0f + i));
    x = ((x % DISP_W) + DISP_W) % DISP_W;
    if (y < snowGround(x) - 1) {
      px(d, x, y);
      if (big) {
        px(d, x + 1, y); px(d, x, y + 1); px(d, x + 1, y + 1);
      }
    }
  }
}

// ---------- 21: Wohnzimmer mit Kamin ----------
static void surpriseLivingRoom(U8G2 &d, uint32_t ms) {
  const float t = ms / 1000.0f;
  // Kamin links
  d.drawBox(2, 22, 52, 3);                         // Sims
  d.drawFrame(5, 25, 46, 39);
  d.drawFrame(12, 32, 32, 32);                     // Öffnung
  for (int y = 29; y < 64; y += 4) {               // Ziegel an den Seiten
    d.drawHLine(6, y, 6);
    d.drawHLine(44, y, 6);
    px(d, ((y / 4) % 2) ? 8 : 10, y + 2);
    px(d, ((y / 4) % 2) ? 46 : 48, y + 2);
  }
  static const int8_t FX[3] = { 22, 28, 34 };
  static const int8_t FH[3] = { 13, 18, 12 };
  int h[3], lean[3];
  for (int i = 0; i < 3; i++) {
    h[i]    = (int)lroundf(FH[i] * (0.8f + 0.14f * sinf(t * 6.3f + i * 1.9f) + 0.06f * sinf(t * 15.7f + i)));
    lean[i] = (int)lroundf(2.0f * sinf(t * 3.9f + i * 2.1f));
    drawFlame(d, FX[i], 59, 3 + (i == 1), h[i], lean[i]);
  }
  d.setDrawColor(0);
  for (int i = 0; i < 3; i++) {
    drawFlame(d, FX[i], 59, 1 + (i == 1), h[i] / 2, lean[i] / 2);
  }
  d.drawRBox(15, 59, 26, 4, 1);
  d.setDrawColor(1);
  d.drawRFrame(15, 59, 26, 4, 1);                  // Holzscheit
  // Strümpfe am Sims: Bund, Bein, Fuß nach rechts, ein dunkler Ringel
  for (int s = 0; s < 2; s++) {
    int x = 14 + s * 22;
    d.drawBox(x, 25, 7, 2);
    d.drawBox(x + 1, 27, 5, 6);
    d.drawRBox(x + 1, 31, 9, 4, 1);
    d.setDrawColor(0);
    d.drawHLine(x + 1, 29, 5);
    d.drawHLine(x, 27, 7);
    d.setDrawColor(1);
  }
  d.drawBox(25, 16, 3, 6);                         // Kerze auf dem Sims
  drawFlame(d, 26, 15, 1, 5 + (int)lroundf(sinf(t * 9.0f)), 0);
  // Fenster rechts oben mit Schneefall
  const int WX = 82, WY = 9, WW = 36, WH = 22;
  d.drawFrame(WX, WY, WW, WH);
  d.drawVLine(WX + WW / 2, WY, WH);
  d.drawHLine(WX, WY + WH / 2, WW);
  for (int i = 0; i < 9; i++) {
    uint32_t hh = hash32(i, 23);
    int y = WY + 1 + (int)((ms * (8 + hh % 6) / 1000 + hh % WH) % (WH - 2));
    int x = WX + 1 + (int)(hh % (WW - 2));
    px(d, x, y);
  }
  d.drawHLine(WX - 3, WY + WH, WW + 6);            // Fensterbank
  // Sessel rechts
  d.drawRFrame(86, 34, 30, 22, 5);                 // Lehne
  d.drawRFrame(80, 44, 9, 16, 3);                  // Armlehnen
  d.drawRFrame(113, 44, 9, 16, 3);
  d.setDrawColor(0);
  d.drawBox(89, 46, 24, 12);
  d.setDrawColor(1);
  d.drawRFrame(88, 47, 26, 9, 3);                  // Sitzkissen
  d.drawVLine(83, 60, 3);
  d.drawVLine(118, 60, 3);
  checker(d, 90, 37, 22, 8);                       // Stoff
  // Beistelltisch mit dampfender Tasse
  d.drawHLine(59, 49, 16);
  d.drawHLine(60, 50, 14);
  d.drawVLine(66, 51, 12);
  d.drawVLine(67, 51, 12);
  d.drawHLine(62, 63, 10);
  d.drawRBox(62, 41, 8, 8, 2);                     // Tasse
  d.drawCircle(71, 44, 2);                         // Henkel
  d.setDrawColor(0);
  d.drawHLine(63, 42, 6);
  d.setDrawColor(1);
  drawSteam(d, 64, 39, 12, 0.4f, ms);
  drawSteam(d, 68, 39, 10, 2.2f, ms);
  // Teppich
  for (int x = 54; x < 80; x += 2) {
    px(d, x, 63);
  }
}

// ---------- 22: Ihr Zimmer (nach einem Foto) ----------
static const uint8_t ROOM_W = 128, ROOM_H = 57;   // ab y = 7
static const uint8_t ROOM_BITS[] U8X8_PROGMEM = {
  0xff, 0xff, 0xff, 0x0f, 0x20, 0x00, 0x00, 0x40, 0x00, 0xc0, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0xaa, 0xaa, 0x0a, 0x60, 0x55, 0x55, 0x55, 0x00, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xff, 0xff, 0xff, 0x0f, 0x40, 0x00, 0x00, 0x40, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
  0xaa, 0xaa, 0xaa, 0x0e, 0xc0, 0x55, 0x55, 0x75, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xff, 0xff, 0xff, 0x07, 0x80, 0x00, 0x00, 0x20, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0xaa, 0xaa, 0x03, 0x80, 0x55, 0x55, 0x35, 0x00, 0xf0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
  0xff, 0xff, 0xff, 0x01, 0x80, 0x00, 0x00, 0x1e, 0x00, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0xaa, 0x7e, 0x00, 0x80, 0x55, 0xd5, 0x03, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xff, 0xff, 0x07, 0x00, 0xc0, 0x00, 0x80, 0x00, 0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
  0xaa, 0x0f, 0x00, 0x00, 0x40, 0x55, 0xd5, 0x00, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xff, 0x01, 0x00, 0x00, 0x60, 0x00, 0x80, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x60, 0x55, 0xd5, 0x01, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
  0x07, 0x00, 0x00, 0x00, 0x30, 0x00, 0x00, 0x01, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xfd, 0x00, 0x00, 0x00, 0x50, 0x55, 0x55, 0x03, 0x00, 0x00, 0x0e, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0x03, 0x00, 0x00, 0x10, 0x00, 0x00, 0x02, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff, 0xff,
  0x55, 0x0f, 0x00, 0x00, 0x70, 0x55, 0x55, 0x07, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0x1a, 0x00, 0x00, 0x20, 0x00, 0x00, 0x04, 0x00, 0x00, 0x80, 0x0f, 0x00, 0x00, 0x00, 0x00,
  0x55, 0x15, 0x00, 0x00, 0x60, 0x55, 0x55, 0x05, 0x00, 0x00, 0x00, 0xf8, 0xff, 0xff, 0xff, 0xff,
  0xaa, 0x3a, 0x00, 0x00, 0xc0, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x80, 0x0f, 0x00, 0x00, 0x00,
  0x55, 0x35, 0x00, 0x00, 0x84, 0x55, 0x55, 0x05, 0x00, 0x00, 0x00, 0x00, 0xf8, 0x00, 0x00, 0x00,
  0xaa, 0x6a, 0x00, 0x00, 0x08, 0x03, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00, 0x80, 0xff, 0xff, 0xff,
  0x55, 0x55, 0x00, 0x00, 0x00, 0x56, 0x55, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf0, 0xff, 0xff,
  0xaa, 0x6a, 0x00, 0x00, 0x00, 0x0c, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x55, 0x55, 0x00, 0x00, 0x10, 0x58, 0xd5, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0xaa, 0x6a, 0x00, 0x00, 0x00, 0x30, 0x70, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
  0x55, 0x35, 0x00, 0x00, 0x00, 0xe0, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xe0,
  0xaa, 0x1a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf8, 0x3f, 0x00, 0x00, 0x00, 0xf8,
  0x55, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0x03, 0xae, 0x6a, 0x00, 0x00, 0x00, 0xac,
  0xaa, 0x06, 0x00, 0x00, 0x00, 0xc0, 0xff, 0x0f, 0xf0, 0x0f, 0xff, 0xff, 0x01, 0x00, 0x60, 0xfc,
  0x55, 0x05, 0x00, 0x00, 0xc0, 0x7f, 0xc7, 0x79, 0xbc, 0xfa, 0xab, 0xaa, 0x7f, 0x00, 0xfc, 0xae,
  0xaa, 0x06, 0x00, 0x00, 0x78, 0x1c, 0xc7, 0xf1, 0xfc, 0xff, 0xff, 0xff, 0xff, 0x81, 0x8f, 0xfc,
  0x00, 0x00, 0x00, 0x00, 0x7c, 0x1c, 0xc7, 0xf1, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf8, 0xc7, 0x01,
  0xff, 0x3f, 0xc0, 0xfb, 0x8d, 0xe3, 0x38, 0x8e, 0xfd, 0xff, 0xff, 0xff, 0x1f, 0x8f, 0xe3, 0xfd,
  0x00, 0x80, 0x7f, 0x02, 0x8c, 0xe3, 0x38, 0x8e, 0x00, 0x00, 0x00, 0x00, 0xc0, 0xc7, 0x71, 0x01,
  0x02, 0xff, 0x00, 0x26, 0x8c, 0xe3, 0x38, 0x8e, 0x22, 0x22, 0x22, 0x22, 0x82, 0xe3, 0x38, 0x23,
  0xf0, 0x01, 0x20, 0x04, 0x7c, 0x1c, 0xc7, 0xf1, 0x00, 0x00, 0x00, 0x00, 0x80, 0x71, 0x1c, 0x03,
  0x32, 0x80, 0x50, 0x24, 0x78, 0x1c, 0xc7, 0xf1, 0x22, 0x22, 0x22, 0x22, 0xa2, 0x39, 0x8e, 0x27,
  0x20, 0x42, 0x21, 0x04, 0x78, 0x1c, 0xc7, 0xf1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1d, 0xc7, 0x05,
  0x22, 0x85, 0x00, 0x2c, 0x8a, 0xe3, 0x38, 0x4e, 0x22, 0x22, 0x22, 0x22, 0x22, 0x8f, 0xe3, 0x24,
  0x20, 0x02, 0x00, 0x08, 0x88, 0xe3, 0x38, 0x4e, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc6, 0x71, 0x0c,
  0x22, 0x00, 0x00, 0x29, 0x8a, 0xe3, 0x38, 0x4e, 0x22, 0x22, 0x22, 0x22, 0x22, 0xe2, 0x38, 0x0e,
  0x60, 0x00, 0x84, 0x0a, 0x78, 0x1c, 0xc7, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00, 0x76, 0x1c, 0x1f,
  0x42, 0x10, 0x0a, 0x19, 0x72, 0x1c, 0xc7, 0x71, 0x22, 0x22, 0x22, 0x22, 0x22, 0x3c, 0x8e, 0x13,
  0x40, 0x28, 0x04, 0x10, 0x70, 0x1c, 0xc7, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1c, 0xc7, 0x11,
  0x42, 0x10, 0x00, 0x1e, 0x92, 0xe3, 0x38, 0x4e, 0x22, 0x22, 0x22, 0x22, 0x22, 0x88, 0xe3, 0x38,
  0xc0, 0x00, 0xfc, 0x03, 0x90, 0xe3, 0x38, 0x4e, 0x00, 0x00, 0x00, 0x00, 0x00, 0xd8, 0x71, 0x1f,
  0x9f, 0xf8, 0x07, 0xf8, 0xb7, 0xe3, 0x38, 0x4e, 0xff, 0xff, 0xff, 0xff, 0xff, 0xf3, 0xf8, 0xc1,
  0xbf, 0x0f, 0xf0, 0xff, 0x67, 0x1c, 0xc7, 0x71, 0xff, 0xff, 0xff, 0xff, 0xff, 0x77, 0x3c, 0xfc,
  0x00, 0x00, 0x00, 0x00, 0x60, 0x1c, 0xc7, 0x31, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf0, 0x07, 0x00,
  0x49, 0x92, 0x24, 0x49, 0x42, 0x1c, 0xc7, 0xb1, 0x24, 0x49, 0x92, 0x24, 0x49, 0x62, 0x20, 0x49,
  0x49, 0x92, 0x24, 0x49, 0xd2, 0xe3, 0x38, 0x9e, 0x24, 0x49, 0x92, 0x24, 0x49, 0x02, 0x24, 0x49,
  0x49, 0x92, 0x24, 0x49, 0x12, 0xff, 0xf8, 0x87, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49,
  0x49, 0x92, 0x24, 0x49, 0x12, 0xc0, 0x1f, 0x90, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49,
  0x49, 0x92, 0x24, 0x49, 0x92, 0x04, 0x40, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49,
  0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49,
  0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49,
  0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49,
};
static const char *const IMG_HEART_3[3] = {
  "#.#",
  "###",
  ".#.",
};
static const char *const IMG_HENRY_S[19] = {   // Henry aus Türchen 6, verkleinert
  "......#######.....................",
  ".....###########..................",
  "...###############................",
  "...#############.##...............",
  "...#.###########.##...............",
  "...#.###########.####.............",
  ".....###.####.##.####.............",
  ".....###########.#####............",
  "......##########.#####............",
  "......####..####.##########.......",
  "......####..####.############.....",
  "......##########.#############....",
  ".......#########.##############...",
  "........########################..",
  "........#########################.",
  "........#########################.",
  ".......###########################",
  "......############################",
  ".....#############################",
};

static void surpriseRoom(U8G2 &d, uint32_t ms) {
  d.setBitmapMode(1);
  d.drawXBMP(0, 7, ROOM_W, ROOM_H, ROOM_BITS);
  d.setBitmapMode(0);
  d.setFont(u8g2_font_4x6_tf);                     // Worte an der Wand
  d.drawStr(17, 24, "FUCK");
  d.drawStr(31, 37, "IT");
  d.drawStr(108, 36, "YOU");
  static const int8_t HX[8] = { 66, 65, 63, 62, 66, 71, 77, 83 };   // Herzchen entlang der Kanten
  static const int8_t HY[8] = { 9, 15, 21, 27, 31, 30, 30, 29 };
  for (int i = 0; i < 8; i++) {
    if (((ms / 250) + 8 - i) % 8 != 0) {           // eines nach dem anderen blinkt
      drawAscii(d, HX[i] - 1, HY[i] - 1, IMG_HEART_3, 3, 1);
    }
  }
  // Henry auf dem Sofa, kaut auf einem Stock
  const int DX = 66, DY = 40;
  d.setDrawColor(0);
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      drawAscii(d, DX + dx, DY + dy, IMG_HENRY_S, 19, 1);
    }
  }
  d.setDrawColor(1);
  drawAscii(d, DX, DY, IMG_HENRY_S, 19, 1);
  if (ms % 3800 < 150) {                           // blinzeln
    px(d, DX + 8, DY + 6);
    px(d, DX + 13, DY + 6);
  }
  int chew = ((ms / 260) % 2) ? 1 : 0;             // Stock wippt beim Kauen
  d.setDrawColor(0);
  d.drawLine(DX + 2, DY + 13 + chew, DX + 16, DY + 11);
  d.drawLine(DX + 2, DY + 15 + chew, DX + 16, DY + 13);
  d.setDrawColor(1);
  d.drawLine(DX + 3, DY + 14 + chew, DX + 15, DY + 12);
}

// ---------- 23: Sternenhimmel mit Sternbildern ----------
// Positionen aus Rektaszension und Deklination, je Sternbild auf eine Ebene projiziert;
// Osten links wie beim Blick nach oben
static const StarPt STARS_UMA[7] = {               // Großer Wagen: Dubhe, Merak, Phecda, Megrez, Alioth, Mizar, Alkaid
  { 46, 10, 2 }, { 47, 19, 2 }, { 35, 23, 1 }, { 30, 18, 1 }, { 21, 19, 2 }, { 15, 21, 2 }, { 9, 30, 2 },
};
static const int8_t LINES_UMA[7 * 2] = { 6, 5, 5, 4, 4, 3, 3, 0, 0, 1, 1, 2, 2, 3 };
static const StarPt STARS_CAS[5] = {               // Kassiopeia: Caph, Schedar, Navi, Ruchbah, Segin
  { 117, 19, 2 }, { 109, 24, 2 }, { 104, 15, 2 }, { 97, 16, 1 }, { 89, 9, 1 },
};
static const int8_t LINES_CAS[4 * 2] = { 0, 1, 1, 2, 2, 3, 3, 4 };
static const StarPt STARS_ORI[8] = {               // Orion: Beteigeuze, Bellatrix, Alnitak, Alnilam, Mintaka, Saiph, Rigel, Meissa
  { 65, 26, 2 }, { 78, 28, 2 }, { 71, 43, 1 }, { 73, 41, 1 }, { 75, 40, 1 }, { 68, 57, 1 }, { 83, 54, 2 }, { 74, 21, 1 },
};
static const int8_t LINES_ORI[9 * 2] = { 7, 0, 7, 1, 0, 2, 1, 4, 2, 3, 3, 4, 2, 5, 4, 6, 0, 1 };

static void drawStarPt(U8G2 &d, const StarPt &s, bool tw) {
  px(d, s.x, s.y);
  if (s.mag >= 2 && tw) {
    px(d, s.x - 1, s.y); px(d, s.x + 1, s.y); px(d, s.x, s.y - 1); px(d, s.x, s.y + 1);
  }
}

// Linie von a nach b, aber nur der Anteil f (0..1): so "zeichnet" sich das Sternbild
static void drawPartLine(U8G2 &d, const StarPt &a, const StarPt &b, float f) {
  if (f <= 0.0f) {
    return;
  }
  f = f > 1.0f ? 1.0f : f;
  int n = abs(b.x - a.x) > abs(b.y - a.y) ? abs(b.x - a.x) : abs(b.y - a.y);
  for (int i = 2; i <= n - 2; i++) {               // Abstand zu den Sternen lassen
    if (i > f * n) {
      break;
    }
    if (i % 2 == 0) {
      px(d, a.x + (b.x - a.x) * i / n, a.y + (b.y - a.y) * i / n);
    }
  }
}

// ln: Linien als Paare von Sternnummern, nl: Anzahl der Linien, prog: 0..1 gezeichneter Anteil
static void drawConstellation(U8G2 &d, const StarPt *st, int ns, const int8_t *ln, int nl,
                              float prog, const char *name, int lx, int ly, uint32_t ms) {
  for (int i = 0; i < nl; i++) {
    drawPartLine(d, st[ln[2 * i]], st[ln[2 * i + 1]], prog * nl - i);
  }
  for (int i = 0; i < ns; i++) {
    drawStarPt(d, st[i], ((ms / 350) + i) % 5 != 0);
  }
  if (prog >= 1.0f) {
    d.setFont(u8g2_font_4x6_tf);
    d.drawUTF8(lx, ly, name);
  }
}

static void surpriseStars(U8G2 &d, uint32_t ms) {
  for (int i = 0; i < 40; i++) {                   // schwache Sterne
    uint32_t h = hash32(i, 7);
    int x = h % 128, y = 8 + (h >> 8) % 50;
    if (hash32(i, ms / 400) % 7 != 0) {
      px(d, x, y);
    }
  }
  const uint32_t PER = 12000;                      // Sternbilder zeichnen sich nacheinander
  float p = (ms % PER) / 1000.0f;
  float a = p / 1.6f, b = (p - 1.8f) / 1.2f, c = (p - 3.2f) / 1.8f;
  if (p > 10.5f) {                                 // kurz alles weg, dann von vorn
    a = b = c = 0.0f;
  }
  drawConstellation(d, STARS_UMA, 7, LINES_UMA, 7, a, "Großer Wagen", 6, 38, ms);
  drawConstellation(d, STARS_CAS, 5, LINES_CAS, 4, b, "Kassiopeia", 88, 32, ms);
  drawConstellation(d, STARS_ORI, 8, LINES_ORI, 9, c, "Orion", 88, 46, ms);
  for (int x = 0; x < DISP_W; x++) {               // Horizont mit Bäumen
    int y = 61 + (int)lroundf(1.5f * sinf(x * 0.08f));
    px(d, x, y);
  }
  drawPine(d, 12, 62);
  drawPine(d, 22, 63);
  drawPine(d, 118, 62);
  uint32_t sh = ms % 7000;                         // ab und zu eine Sternschnuppe
  if (sh < 500) {
    int x = 40 + (int)(sh / 8), y = 10 + (int)(sh / 30);
    d.drawLine(x - 6, y - 2, x, y);
    px(d, x + 1, y);
  }
}

// ---------- 24: Henry mit Weihnachtsmütze und Geschenk ----------
static void henryHatShape(U8G2 &d, int bx, int by) {
  d.drawTriangle(bx + 3, by - 5, bx + 26, by - 5, bx + 18, by - 15);
  d.drawTriangle(bx + 14, by - 12, bx + 19, by - 16, bx + 36, by - 9);
  d.drawTriangle(bx + 17, by - 7, bx + 24, by - 12, bx + 36, by - 9);
  d.drawRBox(bx, by - 5, 30, 6, 2);
  d.drawDisc(bx + 38, by - 8, 3);
}

static void drawHenryHat(U8G2 &d, int bx, int by) {
  d.setDrawColor(0);
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      if (dx || dy) {
        henryHatShape(d, bx + dx, by + dy);
      }
    }
  }
  d.setDrawColor(1);
  henryHatShape(d, bx, by);
  checker(d, bx + 1, by - 4, 28, 4);
  checker(d, bx + 36, by - 10, 5, 5);
}

static void drawGiftBox(U8G2 &d, int x, int y, uint32_t ms) {   // x, y: links oben vom Deckel
  int hop = ((ms % 2400) < 200) ? 1 : 0;           // Deckel hüpft ab und zu
  d.drawFrame(x + 1, y + 6, 20, 15);               // Paket
  d.drawBox(x, y + 2 - hop, 22, 5);                // Deckel
  d.setDrawColor(0);
  d.drawVLine(x + 10, y + 2 - hop, 5);
  d.drawVLine(x + 11, y + 2 - hop, 5);
  d.setDrawColor(1);
  d.drawVLine(x + 10, y + 7, 14);                  // Band
  d.drawVLine(x + 11, y + 7, 14);
  d.drawHLine(x + 1, y + 13, 20);
  checker(d, x + 2, y + 7, 8, 6);
  checker(d, x + 12, y + 14, 8, 6);
  d.drawCircle(x + 7, y - 1 - hop, 3);             // Schleife
  d.drawCircle(x + 15, y - 1 - hop, 3);
  d.drawBox(x + 10, y - 1 - hop, 2, 3);
}

static void surpriseChristmas(U8G2 &d, uint32_t ms) {
  for (int i = 0; i < 14; i++) {                   // Schneeflocken
    uint32_t h = hash32(i, 13);
    int y = 7 + (int)((ms * (9 + h % 6) / 1000 + h % 57) % 57);
    int x = (int)(h % 128);
    px(d, x, y);
  }
  drawHenry(d, 0, 19, ms);
  drawHenryHat(d, 13, 24);
  drawGiftBox(d, 104, 42, ms);
  d.setFont(u8g2_font_helvB10_tf);
  int w1 = d.getUTF8Width("Frohe");
  d.drawUTF8(92 - w1 / 2, 20, "Frohe");
  d.setFont(u8g2_font_helvB08_tf);
  int w2 = d.getUTF8Width("Weihnachten");
  d.drawUTF8(92 - w2 / 2, 32, "Weihnachten");
}

// Inhalt hinter Türchen "door". Zeichenfläche: x 0..127, y 7..63
// (darüber liegt die Kästchenleiste). ms läuft weiter, damit sind auch
// Animationen möglich; die Seite wird ca. 20-mal pro Sekunde neu gezeichnet.
// play: Zustand der Türchen zum Mitmachen (Spiel, Lichterkette).
static void drawSurprise(U8G2 &d, int door, uint32_t ms, const DoorPlay &play) {
  switch (door) {
    case 1:  surpriseFuck(d, ms);         break;
    case 2:  surpriseLangos(d, ms);       break;
    case 3:  surpriseMug(d, ms);          break;
    case 4:  surpriseSnowman(d, ms);      break;
    case 5:  surpriseBottle(d, ms);       break;
    case 6:  surpriseHenry(d, ms);        break;
    case 7:  surpriseSnowflake(d, ms);    break;
    case 8:  surpriseMikado(d, ms);       break;
    case 9:  surpriseBouquet(d, ms);      break;
    case 10: surpriseShootingStar(d, ms); break;
    case 11: surpriseKiss(d, ms);         break;
    case 12: drawGame(d, play.game, ms);  break;
    case 13: surpriseGingerbread(d, ms);  break;
    case 14: surpriseLights(d, play, ms); break;
    case 15: surpriseSledRide(d, ms);     break;
    case 16: surpriseCoffee(d, ms);       break;
    case 17: surprisePaw(d, ms);          break;
    case 18: surpriseCandle(d, ms);       break;
    case 19: drawSlope(d, play.slope, ms); break;
    case 20: surpriseSnowScape(d, ms);    break;
    case 21: surpriseLivingRoom(d, ms);   break;
    case 22: surpriseRoom(d, ms);         break;
    case 23: surpriseStars(d, ms);        break;
    case 24: surpriseChristmas(d, ms);    break;
    //   drawAscii(d, 40, 10, MEIN_BILD, 16, 3);   // Pixelgrafik wie IMG_GIFT, 3-fach vergrößert
    //   break;
    default:
      drawSurprisePlaceholder(d, door, ms);
      break;
  }
}

// ---------- Temperatur ----------

static void histPush(ClimateHist &h, float tempC, float pressHpa) {
  h.t10[h.head] = (int16_t)lroundf(tempC * 10.0f);
  h.p10[h.head] = (uint16_t)lroundf(pressHpa * 10.0f);
  h.head = (uint8_t)((h.head + 1) % HIST_LEN);
  if (h.count < HIST_LEN) {
    h.count++;
  }
}

// i = 0: ältester Wert, i = count - 1: neuester
static int histIndex(const ClimateHist &h, int i) {
  return (h.head + HIST_LEN - h.count + i) % HIST_LEN;
}

// +1 steigt, -1 fällt, 0 gleichbleibend (Änderung in 3 h unter 1 hPa), 2 = noch keine 3 h Daten
static int pressureTrend(const ClimateHist &h, float &delta) {
  const int BACK = 12;                             // 12 x 15 min = 3 h
  delta = 0.0f;
  if (h.count <= BACK) {
    return 2;
  }
  int now = histIndex(h, h.count - 1);
  int old = histIndex(h, h.count - 1 - BACK);
  delta = ((int)h.p10[now] - (int)h.p10[old]) / 10.0f;
  return (delta >= 1.0f) ? 1 : (delta <= -1.0f) ? -1 : 0;
}

static const char *comfortText(const Climate &c) {
  if (!c.valid) {
    return "Messung läuft ...";
  }
  if (c.hasHum && c.humPct > 65.0f) {
    return "Feucht: lüften";
  }
  if (c.hasHum && c.humPct < 30.0f) {
    return "Luft sehr trocken";
  }
  if (c.tempC < 16.0f) return "Kalt";
  if (c.tempC < 19.0f) return "Etwas kühl";
  if (c.tempC < 24.0f) return "Wohlfühlklima";
  if (c.tempC < 27.0f) return "Warm";
  return "Sehr warm";
}

// Thermometer 9x24 px, Füllstand zwischen 10 und 30 °C
static void drawThermometer(U8G2 &d, int x, int y, float tempC, bool valid) {
  d.drawRFrame(x + 2, y, 5, 18, 2);
  d.drawDisc(x + 4, y + 19, 4);
  int lvl = valid ? clampi((int)lroundf((tempC - 10.0f) * 14.0f / 20.0f), 1, 14) : 1;
  d.drawVLine(x + 4, y + 16 - lvl, lvl + 1);
  for (int i = 0; i < 3; i++) {                   // Skalenstriche
    d.drawHLine(x + 7, y + 4 + i * 4, 2);
  }
}

// Pfeil 7x7: +1 hoch, -1 runter, 0 waagrecht
static void drawTrendArrow(U8G2 &d, int x, int y, int trend) {
  if (trend == 1) {
    d.drawLine(x, y + 6, x + 6, y);
    d.drawHLine(x + 3, y, 4);
    d.drawVLine(x + 6, y, 4);
  } else if (trend == -1) {
    d.drawLine(x, y, x + 6, y + 6);
    d.drawHLine(x + 3, y + 6, 4);
    d.drawVLine(x + 6, y + 3, 4);
  } else if (trend == 0) {
    d.drawHLine(x, y + 3, 7);
    d.drawLine(x + 4, y + 1, x + 6, y + 3);
    d.drawLine(x + 4, y + 5, x + 6, y + 3);
  }
}

static void drawClimateOverview(U8G2 &d, const Climate &c, const ClimateHist &h) {
  char buf[32];
  drawTitle(d, "Raumklima");
  drawDots(d, 3, 0);

  if (!c.present) {
    d.setFont(u8g2_font_helvR08_tf);
    drawCentered(d, 30, "Kein Sensor gefunden.");
    drawCentered(d, 42, "BMP280/BME280 an I2C");
    drawCentered(d, 54, "(0x76 oder 0x77) prüfen");
    return;
  }

  // Temperatur groß mit Thermometer, Gradzeichen als Kreis
  d.setFont(u8g2_font_logisoso22_tn);
  if (c.valid) {
    fmtTenths(buf, sizeof buf, c.tempC);
  } else {
    snprintf(buf, sizeof buf, "--");
  }
  int wT = d.getStrWidth(buf);
  d.setFont(u8g2_font_helvB12_tf);
  int wC = d.getStrWidth("C");
  int x  = (DISP_W - (9 + 6 + wT + 8 + wC)) / 2;
  drawThermometer(d, x, 16, c.tempC, c.valid);
  x += 9 + 6;
  d.setFont(u8g2_font_logisoso22_tn);
  d.drawStr(x, 39, buf);
  d.drawCircle(x + wT + 4, 20, 2);
  d.setFont(u8g2_font_helvB12_tf);
  d.drawStr(x + wT + 8, 30, "C");

  // Feuchte und Druck
  float delta;
  int   trend = pressureTrend(h, delta);
  char  pbuf[16];
  if (c.valid) {
    snprintf(pbuf, sizeof pbuf, "%ld hPa", lroundf(c.pressHpa));
  } else {
    snprintf(pbuf, sizeof pbuf, "-- hPa");
  }
  d.setFont(u8g2_font_helvR08_tf);
  if (c.hasHum) {
    if (c.valid) {
      snprintf(buf, sizeof buf, "Feuchte %ld %%", lroundf(c.humPct));
    } else {
      snprintf(buf, sizeof buf, "Feuchte --");
    }
    d.drawUTF8(0, 51, buf);
    int wp = (int)d.getUTF8Width(pbuf);
    int xp = DISP_W - wp - (trend == 2 ? 0 : 9);
    d.drawUTF8(xp, 51, pbuf);
    drawTrendArrow(d, DISP_W - 7, 44, trend);
  } else {
    snprintf(buf, sizeof buf, "Luftdruck %s", pbuf);
    int w  = (int)d.getUTF8Width(buf) + (trend == 2 ? 0 : 9);
    int xs = (DISP_W - w) / 2;
    d.drawUTF8(xs, 51, buf);
    drawTrendArrow(d, xs + w - 7, 44, trend);
  }

  d.setFont(u8g2_font_helvB08_tf);
  drawCentered(d, 63, comfortText(c));
}

static void drawClimateGraph(U8G2 &d, const ClimateHist &h, bool pressure, int view) {
  char buf[12];
  drawTitle(d, pressure ? "Luftdruck" : "Temperatur");
  drawDots(d, 3, view);

  if (h.count < 2) {
    d.setFont(u8g2_font_helvR08_tf);
    drawCentered(d, 34, "Noch zu wenig Daten.");
    drawCentered(d, 46, "Alle 15 min ein Messwert.");
    return;
  }

  int lo = 32767, hi = -32768;
  for (int i = 0; i < h.count; i++) {
    int k = histIndex(h, i);
    int v = pressure ? (int)h.p10[k] : (int)h.t10[k];
    lo = v < lo ? v : lo;
    hi = v > hi ? v : hi;
  }
  const int MIN_SPAN = pressure ? 40 : 10;         // mindestens 4 hPa bzw. 1 °C, sonst wird Rauschen zur Kurve
  if (hi - lo < MIN_SPAN) {
    int mid = (hi + lo) / 2;
    lo = mid - MIN_SPAN / 2;
    hi = lo + MIN_SPAN;
  }

  const int GX0 = 24, GX1 = DISP_W - 1, GY0 = 17, GY1 = 55;
  d.setFont(u8g2_font_4x6_tf);
  if (pressure) {
    snprintf(buf, sizeof buf, "%d", (hi + 5) / 10);
  } else {
    fmtTenths(buf, sizeof buf, hi / 10.0f);
  }
  d.drawStr(0, GY0 + 5, buf);
  if (pressure) {
    snprintf(buf, sizeof buf, "%d", (lo + 5) / 10);
  } else {
    fmtTenths(buf, sizeof buf, lo / 10.0f);
  }
  d.drawStr(0, GY1, buf);
  for (int x = GX0; x <= GX1; x += 3) {
    d.drawPixel(x, GY0);
    d.drawPixel(x, GY1);
  }
  d.drawStr(GX0, 63, "-24h");
  d.drawStr((GX0 + GX1) / 2 - 8, 63, "-12h");
  d.drawStr(GX1 - (int)d.getStrWidth("jetzt") + 1, 63, "jetzt");

  const float step = (float)(GX1 - GX0) / (HIST_LEN - 1);
  int px0 = 0, py0 = 0;
  for (int i = 0; i < h.count; i++) {
    int k  = histIndex(h, i);
    int v  = pressure ? (int)h.p10[k] : (int)h.t10[k];
    int xx = GX1 - (int)lroundf((h.count - 1 - i) * step);
    int yy = GY1 - (v - lo) * (GY1 - GY0) / (hi - lo);
    if (i == 0) {
      d.drawPixel(xx, yy);
    } else {
      d.drawLine(px0, py0, xx, yy);
    }
    px0 = xx;
    py0 = yy;
  }
}

// ---------- Menü und Einstellungen ----------

static const uint8_t MENU_COUNT = 5;
static const char *const MENU_LABEL[MENU_COUNT] = { "Adventskalender", "Weihnachtsuhr", "Kleiner Planet", "Temperatur", "Einstellungen" };
static const char *const *const MENU_ICON[MENU_COUNT] = { ICON_CAL, ICON_CLOCK, ICON_PLANET, ICON_THERMO, ICON_GEAR };

static const uint8_t MENU_WORLD = 2;               // Zeile des kleinen Planeten

// Fünf Zeilen füllen das Display, deshalb ohne Überschrift.
// lockText: der Planet ist noch gesperrt, rechts stehen Datum und Schloss (sonst nullptr)
static void drawMenu(U8G2 &d, int sel, const char *lockText) {
  d.setFont(u8g2_font_helvR08_tf);
  for (int i = 0; i < MENU_COUNT; i++) {
    int  y  = 2 + i * 12;
    bool on = (i == sel);
    if (on) {
      d.drawRBox(0, y, DISP_W, 12, 2);
      d.setDrawColor(0);
    }
    drawAscii(d, 3, y + 2, MENU_ICON[i], 9, 1);
    d.drawUTF8(17, y + 10, MENU_LABEL[i]);
    if (lockText && i == MENU_WORLD) {
      d.drawUTF8(DISP_W - 13 - (int)d.getUTF8Width(lockText), y + 10, lockText);
      drawAscii(d, DISP_W - 10, y + 1, ICON_LOCK, 9, 1);
    }
    d.setDrawColor(1);
  }
}

// Text so kürzen, dass er in maxW Pixel passt; gekürzt endet er auf ".."
static void fitText(U8G2 &d, const char *src, char *dst, size_t n, int maxW) {
  strncpy(dst, src, n - 1);
  dst[n - 1] = '\0';
  if ((int)d.getUTF8Width(dst) <= maxW) {
    return;
  }
  size_t len = strlen(dst);
  while (len > 0) {
    do {                                           // ganzes UTF-8-Zeichen entfernen
      len--;
    } while (len > 0 && (dst[len] & 0xC0) == 0x80);
    dst[len] = '\0';
    char tmp[48];
    snprintf(tmp, sizeof tmp, "%s..", dst);
    if ((int)d.getUTF8Width(tmp) <= maxW) {
      strncpy(dst, tmp, n - 1);
      dst[n - 1] = '\0';
      return;
    }
  }
}

static const char *const SET_LABEL[SET_COUNT] = {
  "Datum & Uhrzeit", "Zeitquelle", "WLAN", "Kalender zurücksetzen", "Info", "Update suchen", "Zurück"
};

static const char *settingValue(int item, const UiState &s) {
  if (item == SET_SOURCE) {
    return s.timeManual ? "Manuell" : "Internet";
  }
  if (item == SET_WIFI) {
    return s.netState == NET_NO_CONFIG ? "fehlt" : s.ssid;
  }
  if (item == SET_UPDATE) {
    switch (s.chkState) {
      case CHK_RUNNING: return "läuft ...";
      case CHK_LATEST:  return "aktuell";
      case CHK_FAILED:  return "Fehler";
      case CHK_NO_WIFI: return "kein WLAN";
      default:          return "";
    }
  }
  return "";
}

static void drawSettings(U8G2 &d, int sel, int top, const UiState &s) {
  drawTitle(d, "Einstellungen");
  d.setFont(u8g2_font_helvR08_tf);
  for (int r = 0; r < SET_VISIBLE && top + r < SET_COUNT; r++) {
    int  i  = top + r;
    int  y  = 15 + r * 12;
    bool on = (i == sel);
    if (on) {
      d.drawRBox(0, y, DISP_W - 5, 12, 2);
      d.setDrawColor(0);
    }
    d.drawUTF8(3, y + 10, SET_LABEL[i]);
    const char *val = settingValue(i, s);
    if (*val) {
      char fit[40];
      int  maxW = DISP_W - 8 - (3 + (int)d.getUTF8Width(SET_LABEL[i]) + 6);
      fitText(d, val, fit, sizeof fit, maxW);
      d.drawUTF8(DISP_W - 8 - (int)d.getUTF8Width(fit), y + 10, fit);
    }
    d.setDrawColor(1);
  }
  // Rollbalken
  const int TY = 15, TH = 48;
  for (int y = TY; y < TY + TH; y += 2) {
    d.drawPixel(DISP_W - 2, y);
  }
  int th = TH * SET_VISIBLE / SET_COUNT;
  int ty = TY + (TH - th) * top / (SET_COUNT - SET_VISIBLE);
  d.drawBox(DISP_W - 3, ty, 3, th);
}

// Feld mit optionaler Markierung; liefert die Breite
static int drawEditField(U8G2 &d, int x, int y, const char *s, bool on) {
  int w = d.getStrWidth(s);
  if (on) {
    d.drawRBox(x - 2, y - 18, w + 4, 21, 2);
    d.setDrawColor(0);
  }
  d.drawStr(x, y, s);
  d.setDrawColor(1);
  return w;
}

static void drawDateEdit(U8G2 &d, const DateEdit &e) {
  char f[5][8];
  snprintf(f[0], sizeof f[0], "%02d", e.v[0]);
  snprintf(f[1], sizeof f[1], "%02d", e.v[1]);
  snprintf(f[2], sizeof f[2], "%04d", e.v[2]);
  snprintf(f[3], sizeof f[3], "%02d", e.v[3]);
  snprintf(f[4], sizeof f[4], "%02d", e.v[4]);
  drawTitle(d, "Datum & Uhrzeit");

  d.setFont(u8g2_font_logisoso16_tn);
  const int SP = 2;
  int wDot = d.getStrWidth(".");
  int wCol = d.getStrWidth(":");
  int w1 = d.getStrWidth(f[0]) + d.getStrWidth(f[1]) + d.getStrWidth(f[2]) + 2 * wDot + 4 * SP;
  int x  = (DISP_W - w1) / 2;
  const int Y1 = 33, Y2 = 52;
  x += drawEditField(d, x, Y1, f[0], e.field == 0) + SP;
  d.drawStr(x, Y1, ".");
  x += wDot + SP;
  x += drawEditField(d, x, Y1, f[1], e.field == 1) + SP;
  d.drawStr(x, Y1, ".");
  x += wDot + SP;
  drawEditField(d, x, Y1, f[2], e.field == 2);

  int w2 = d.getStrWidth(f[3]) + d.getStrWidth(f[4]) + wCol + 2 * SP;
  x = (DISP_W - w2) / 2;
  x += drawEditField(d, x, Y2, f[3], e.field == 3) + SP;
  d.drawStr(x, Y2, ":");
  x += wCol + SP;
  drawEditField(d, x, Y2, f[4], e.field == 4);

  d.setFont(u8g2_font_helvR08_tf);
  drawCentered(d, 64, e.field < 4 ? "Drücken: weiter" : "Drücken: speichern");
}

static void drawConfirm(U8G2 &d, int sel) {
  drawTitle(d, "Zurücksetzen");
  d.setFont(u8g2_font_helvR08_tf);
  drawCentered(d, 27, "Alle 24 Türchen wieder");
  drawCentered(d, 38, "schließen?");
  static const char *const BTN[2] = { "Nein", "Ja" };
  for (int i = 0; i < 2; i++) {
    int x = 14 + i * 56;
    if (i == sel) {
      d.drawRBox(x, 45, 44, 16, 3);
      d.setDrawColor(0);
    } else {
      d.drawRFrame(x, 45, 44, 16, 3);
    }
    d.setFont(u8g2_font_helvB08_tf);
    d.drawUTF8(x + (44 - (int)d.getUTF8Width(BTN[i])) / 2, 57, BTN[i]);
    d.setDrawColor(1);
  }
}

static void drawInfo(U8G2 &d, const UiState &s) {
  char v[40];
  drawTitle(d, "Info");
  drawWifiIcon(d, DISP_W - 12, 1, s.netState, s.rssi);
  d.setFont(u8g2_font_helvR08_tf);
  const int X = 47;

  d.drawUTF8(0, 24, "WLAN");
  switch (s.netState) {
    case NET_NO_CONFIG:  snprintf(v, sizeof v, "nicht eingerichtet"); break;
    case NET_CONNECTING: snprintf(v, sizeof v, "verbindet ...");      break;
    case NET_CONNECTED:  snprintf(v, sizeof v, "ok, %d dBm", s.rssi); break;
    default:             snprintf(v, sizeof v, "getrennt");           break;
  }
  d.drawUTF8(X, 24, v);

  d.drawUTF8(0, 34, "Netz");
  if (s.netState == NET_NO_CONFIG) {
    snprintf(v, sizeof v, "Einstellungen > WLAN");
  } else {
    snprintf(v, sizeof v, "%.16s", s.ssid);
  }
  d.drawUTF8(X, 34, v);

  d.drawUTF8(0, 44, "IP");
  if (s.netState == NET_CONNECTED) {
    snprintf(v, sizeof v, "%u.%u.%u.%u", s.ip[0], s.ip[1], s.ip[2], s.ip[3]);
  } else {
    snprintf(v, sizeof v, "-");
  }
  d.drawUTF8(X, 44, v);

  d.drawUTF8(0, 54, "Uhrzeit");
  d.drawUTF8(X, 54, s.timeManual ? "von Hand gestellt" : s.ntpOk ? "Internet, NTP ok" : "NTP wartet ...");

  d.drawUTF8(0, 64, "Firmware");
  if (!s.fsOk) {
    snprintf(v, sizeof v, "v%lu, KEIN SPEICHER", (unsigned long)s.fwVersion);
  } else {
    snprintf(v, sizeof v, "v%lu", (unsigned long)s.fwVersion);
  }
  d.drawUTF8(X, 64, v);
}

static void drawToast(U8G2 &d, const char *msg) {
  d.setFont(u8g2_font_helvB08_tf);
  int w = (int)d.getUTF8Width(msg) + 14;
  w = w > DISP_W - 4 ? DISP_W - 4 : w;
  int x = (DISP_W - w) / 2;
  d.setDrawColor(0);
  d.drawRBox(x, 22, w, 20, 3);
  d.setDrawColor(1);
  d.drawRFrame(x, 22, w, 20, 3);
  drawCentered(d, 35, msg);
}

static void drawUpdateScreen(U8G2 &d, const UiState &s) {
  char buf[32];
  drawTitle(d, s.updInternet ? "Update (Web)" : "Update (LAN)");
  drawWifiIcon(d, DISP_W - 12, 1, s.netState, s.rssi);
  d.setFont(u8g2_font_helvR08_tf);

  switch (s.updState) {
    case UPD_RUNNING: {
      d.drawFrame(0, 22, DISP_W, 12);
      d.drawBox(2, 24, (DISP_W - 4) * s.updPercent / 100, 8);
      snprintf(buf, sizeof buf, "%u %%", s.updPercent);
      drawCentered(d, 46, buf);
      d.drawUTF8(0, 60, "Nicht ausschalten");
      break;
    }
    case UPD_DONE:
      d.drawUTF8(0, 32, "Erfolgreich.");
      d.drawUTF8(0, 46, "Neustart ...");
      break;
    default:
      d.drawUTF8(0, 30, "Fehlgeschlagen");
      snprintf(buf, sizeof buf, "Fehlercode %d", s.updError);
      d.drawUTF8(0, 43, buf);
      d.drawUTF8(0, 56, "Details: Serial");
      break;
  }
}

// Wartungsmodus: Core 1 ist mehrfach abgestürzt. Nur Text, keine Animation,
// damit möglichst wenig Code läuft, bis ein Update die Ursache behebt.
static void drawSafeMode(U8G2 &d, const UiState &s) {
  drawTitle(d, "Wartung");
  drawWifiIcon(d, DISP_W - 12, 1, s.netState, s.rssi);
  d.setFont(u8g2_font_helvR08_tf);
  d.drawUTF8(0, 25, "Anzeige abgestürzt,");
  d.drawUTF8(0, 35, "warte auf ein Update.");
  const char *st;
  if (s.netState == NET_NO_CONFIG) {
    st = "WLAN nicht eingerichtet";
  } else if (s.netState != NET_CONNECTED) {
    st = "WLAN: verbinde ...";
  } else {
    switch (s.chkState) {
      case CHK_RUNNING: st = "Suche Update ...";       break;
      case CHK_LATEST:  st = "Noch kein neues Update"; break;
      case CHK_FAILED:  st = "Suche fehlgeschlagen";   break;
      default:          st = "WLAN verbunden";         break;
    }
  }
  d.drawUTF8(0, 47, st);
  d.drawHLine(0, 51, DISP_W);
  d.drawUTF8(0, 62, "Lang drücken: Neustart");
}

// ---------- Datumseditor (Logik) ----------

static void editStep(DateEdit &e, int det) {
  switch (e.field) {
    case 0: e.v[0] = (int16_t)wrapRange(e.v[0] + det, 1, daysInMonth(e.v[1], e.v[2])); break;
    case 1: e.v[1] = (int16_t)wrapRange(e.v[1] + det, 1, 12);                          break;
    case 2: e.v[2] = (int16_t)clampi(e.v[2] + det, 2024, 2099);                        break;
    case 3: e.v[3] = (int16_t)wrapRange(e.v[3] + det, 0, 23);                          break;
    default: e.v[4] = (int16_t)wrapRange(e.v[4] + det, 0, 59);                         break;
  }
  int dim = daysInMonth(e.v[1], e.v[2]);          // 31.01. -> Februar: auf 28./29. kürzen
  if (e.v[0] > dim) {
    e.v[0] = (int16_t)dim;
  }
}

// ---------- WLAN-Menü ----------

static const char *const IMG_LOCK[7] = {
  ".###.",
  "#...#",
  "#...#",
  "#####",
  "##.##",
  "##.##",
  "#####",
};

static const char *const WIFI_ITEMS[3] = { "Netz suchen", "Name eingeben", "Zurück" };

// Zeile wie in den Einstellungen, ausgewählt = weißer Balken
static void drawListRow(U8G2 &d, int y, int w, const char *label, bool on) {
  if (on) {
    d.drawRBox(0, y, w, 12, 2);
    d.setDrawColor(0);
  }
  d.drawUTF8(3, y + 10, label);
  d.setDrawColor(1);
}

static void drawScrollbar(U8G2 &d, int top, int items, int visible) {
  if (items <= visible) {
    return;
  }
  const int TY = 15, TH = 48;
  for (int y = TY; y < TY + TH; y += 2) {
    d.drawPixel(DISP_W - 2, y);
  }
  int th = TH * visible / items;
  int ty = TY + (TH - th) * top / (items - visible);
  d.drawBox(DISP_W - 3, ty, 3, th);
}

static void drawWifiMenu(U8G2 &d, int sel, const UiState &s) {
  char buf[48], fit[48];
  drawTitle(d, "WLAN");
  drawWifiIcon(d, DISP_W - 12, 1, s.netState, s.rssi);
  d.setFont(u8g2_font_helvR08_tf);
  switch (s.netState) {
    case NET_NO_CONFIG:  snprintf(buf, sizeof buf, "Noch kein Netz eingerichtet"); break;
    case NET_CONNECTED:  snprintf(buf, sizeof buf, "Verbunden: %s", s.ssid);      break;
    case NET_CONNECTING: snprintf(buf, sizeof buf, "Verbinde: %s", s.ssid);       break;
    default:             snprintf(buf, sizeof buf, "Getrennt: %s", s.ssid);       break;
  }
  fitText(d, buf, fit, sizeof fit, DISP_W - 2);
  d.drawUTF8(0, 24, fit);
  for (int i = 0; i < 3; i++) {
    drawListRow(d, 27 + i * 12, DISP_W, WIFI_ITEMS[i], i == sel);
  }
}

// Liste der gefundenen Netze, danach "Neu suchen" und "Zurück"
static void drawWifiList(U8G2 &d, const WifiScan &sc, int sel, int top, bool scanning, int pass, uint32_t ms) {
  static const char *const DOTS[4] = { "", ".", "..", "..." };
  char buf[48], fit[48];
  drawTitle(d, "Netze");
  d.setFont(u8g2_font_helvR08_tf);
  if (scanning) {
    snprintf(buf, sizeof buf, "Suche Netze%s", DOTS[(ms / 400) % 4]);
    drawCentered(d, 34, buf);
    snprintf(buf, sizeof buf, "Durchgang %d von %d", pass < 1 ? 1 : pass, SCAN_PASSES);
    drawCentered(d, 48, buf);
    return;
  }
  if (sc.count == 0) {
    drawCentered(d, 27, "Keine Netze gefunden.");
    drawListRow(d, 37, DISP_W, "Neu suchen", sel == 0);
    drawListRow(d, 50, DISP_W, "Zurück", sel == 1);
    return;
  }
  const int items = sc.count + 2;
  for (int r = 0; r < SET_VISIBLE && top + r < items; r++) {
    int  i  = top + r;
    int  y  = 15 + r * 12;
    bool on = (i == sel);
    if (i >= sc.count) {
      drawListRow(d, y, DISP_W - 5, i == sc.count ? "Neu suchen" : "Zurück", on);
      continue;
    }
    if (on) {
      d.drawRBox(0, y, DISP_W - 5, 12, 2);
      d.setDrawColor(0);
    }
    fitText(d, sc.ssid[i], fit, sizeof fit, 94);
    d.drawUTF8(3, y + 10, fit);
    if (!sc.open[i]) {
      drawAscii(d, 101, y + 3, IMG_LOCK, 7, 1);
    }
    drawWifiIcon(d, 109, y + 2, NET_CONNECTED, sc.rssi[i]);
    d.setDrawColor(1);
  }
  drawScrollbar(d, top, items, SET_VISIBLE);
}

// Zwei Knöpfe nebeneinander, sel = 0 links, 1 rechts
static void drawTwoButtons(U8G2 &d, int y, const char *left, const char *right, int sel) {
  const char *lab[2] = { left, right };
  d.setFont(u8g2_font_helvB08_tf);
  for (int i = 0; i < 2; i++) {
    int x = 4 + i * 62;
    if (i == sel) {
      d.drawRBox(x, y, 58, 15, 3);
      d.setDrawColor(0);
    } else {
      d.drawRFrame(x, y, 58, 15, 3);
    }
    d.drawUTF8(x + (58 - (int)d.getUTF8Width(lab[i])) / 2, y + 11, lab[i]);
    d.setDrawColor(1);
  }
}

static void drawWifiConnect(U8G2 &d, const UiState &s, const char *ssid, bool fromScan, int sel, uint32_t ms) {
  static const char *const DOTS[4] = { "", ".", "..", "..." };
  char buf[48], fit[48];
  drawTitle(d, "WLAN");
  if (s.wifiOp == WOP_FAILED) {
    d.setFont(u8g2_font_helvB08_tf);
    drawCentered(d, 24, "Keine Verbindung");
    d.setFont(u8g2_font_helvR08_tf);
    const char *why;
    switch (s.wifiFail) {
      case WF_AUTH:  why = "Passwort falsch";        break;
      case WF_NONET: why = "Netz nicht gefunden";    break;
      case WF_NOIP:  why = "Keine IP vom Router";    break;
      default:       why = fromScan ? "Passwort falsch?" : "Name oder Passwort falsch?"; break;
    }
    drawCentered(d, 34, why);
    drawCentered(d, 44, "Das alte WLAN bleibt.");
    drawTwoButtons(d, 48, "Nochmal", "Abbrechen", sel);
    return;
  }
  d.setFont(u8g2_font_helvR08_tf);
  drawCentered(d, 27, "Verbinde mit");
  d.setFont(u8g2_font_helvB08_tf);
  fitText(d, ssid, fit, sizeof fit, DISP_W - 4);
  drawCentered(d, 40, fit);
  d.setFont(u8g2_font_helvR08_tf);
  snprintf(buf, sizeof buf, "Versuch %u von 2%s", (unsigned)(s.wifiAttempt ? s.wifiAttempt : 1), DOTS[(ms / 400) % 4]);
  drawCentered(d, 55, buf);
}

// ---------- Texteingabe mit dem Drehknopf ----------
// Drehen wandert durch die Zeichen des aktuellen Satzes und danach durch
// sechs Felder: die vier Zeichensätze, Löschen und OK. Am Anfang einen
// Schritt zurückdrehen führt direkt zu OK. Kurz drücken übernimmt.

static const char *const TXT_SET[4] = {
  "abcdefghijklmnopqrstuvwxyz",
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
  "0123456789",
  " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~",
};
static const char *const TXT_SET_LABEL[4] = { "abc", "ABC", "123", "#+!" };
static const int TXT_CTRL = 6;                     // 4 Sätze, Löschen, OK
static const int TXT_COLS = 13;

static int textSetLen(uint8_t set) {
  return (int)strlen(TXT_SET[set]);
}

static void textBegin(TextEdit &t, uint8_t purpose) {
  memset(&t, 0, sizeof t);
  t.purpose = purpose;
  t.maxLen  = (purpose == TXT_SSID) ? 32 : 63;
}

static void textStep(TextEdit &t, int det) {
  t.sel = (uint8_t)wrapRange(t.sel + det, 0, textSetLen(t.set) + TXT_CTRL - 1);
}

static uint8_t textPress(TextEdit &t) {
  int n = textSetLen(t.set);
  if (t.sel < n) {                                 // Zeichen anhängen, Auswahl bleibt stehen (für doppelte Buchstaben)
    if (t.len < t.maxLen) {
      t.buf[t.len++] = TXT_SET[t.set][t.sel];
      t.buf[t.len]   = '\0';
    }
    return TXT_NONE;
  }
  int c = t.sel - n;
  if (c < 4) {                                     // Zeichensatz wechseln, Auswahl bleibt auf dem Feld
    t.set = (uint8_t)c;
    t.sel = (uint8_t)(textSetLen(t.set) + c);
    return TXT_NONE;
  }
  if (c == 4) {                                    // Löschen
    if (t.len > 0) {
      t.buf[--t.len] = '\0';
    }
    return TXT_NONE;
  }
  return TXT_DONE;
}

static void drawTextEdit(U8G2 &d, const TextEdit &t, uint32_t ms) {
  char buf[24];
  drawTitle(d, t.purpose == TXT_SSID ? "Netzname" : "Passwort");
  d.setFont(u8g2_font_4x6_tf);
  snprintf(buf, sizeof buf, "%u/%u", t.len, t.maxLen);
  d.drawStr(DISP_W - (int)d.getStrWidth(buf), 9, buf);

  // Eingabezeile: die letzten Zeichen, davor "<", wenn es mehr sind
  d.drawRFrame(0, 15, DISP_W, 12, 2);
  d.setFont(u8g2_font_6x10_tf);
  const int VIS = 19;
  int x = 3;
  const char *p = t.buf;
  if (t.len > VIS) {
    d.drawStr(x, 24, "<");
    x += 6;
    p = t.buf + t.len - (VIS - 1);
  }
  d.drawStr(x, 24, p);
  if ((ms / 500) % 2 == 0) {                       // blinkender Cursor
    d.drawHLine(x + (int)strlen(p) * 6, 24, 5);
  }

  // Zeichentabelle
  const int   n  = textSetLen(t.set);
  const char *cs = TXT_SET[t.set];
  for (int i = 0; i < n; i++) {
    int  cx = 5 + (i % TXT_COLS) * 9;
    int  cy = 28 + (i / TXT_COLS) * 9;
    bool on = (i == t.sel);
    if (on) {
      d.drawBox(cx, cy, 9, 9);
      d.setDrawColor(0);
    }
    if (cs[i] == ' ') {                            // Leerzeichen als kleine Wanne
      d.drawHLine(cx + 2, cy + 7, 5);
      d.drawVLine(cx + 2, cy + 5, 2);
      d.drawVLine(cx + 6, cy + 5, 2);
    } else {
      char c[2] = { cs[i], '\0' };
      d.drawStr(cx + 2, cy + 8, c);
    }
    d.setDrawColor(1);
  }

  // Steuerzeile: Zeichensätze, Löschen, OK
  d.setFont(u8g2_font_5x8_tf);
  for (int k = 0; k < TXT_CTRL; k++) {
    int  cx = 4 + k * 20;
    bool on = (t.sel == n + k);
    if (on) {
      d.drawRBox(cx, 55, 20, 9, 2);
      d.setDrawColor(0);
    }
    if (k < 4) {
      int w = d.getStrWidth(TXT_SET_LABEL[k]);
      d.drawStr(cx + (20 - w) / 2, 62, TXT_SET_LABEL[k]);
      if (k == t.set && !on) {
        d.drawHLine(cx + 3, 63, 14);               // aktueller Satz unterstrichen
      }
    } else if (k == 4) {                           // Löschen: Pfeil nach links mit Kreuz
      d.drawTriangle(cx + 3, 59, cx + 7, 56, cx + 7, 62);
      d.drawBox(cx + 7, 56, 9, 7);
      d.setDrawColor(on ? 1 : 0);
      d.drawLine(cx + 9, 57, cx + 13, 61);
      d.drawLine(cx + 13, 57, cx + 9, 61);
      d.setDrawColor(on ? 0 : 1);
    } else {
      d.drawStr(cx + 5, 62, "OK");
    }
    d.setDrawColor(1);
  }
}

// ==== RENDER END ====

// ======================= Gemeinsamer Zustand ==========================

auto_init_mutex(g_uiMutex);
static UiState   g_ui   = {};
static UiRequest g_req  = {};
static WifiScan  g_scan = {};

// RAII-Sperre für g_ui und g_req. Bewusst kein Template: Der Prototyp-Generator
// der Arduino IDE 1.8 erzeugt für Templates in .ino-Dateien kaputte Prototypen.
struct UiLock {
  UiLock()  { mutex_enter_blocking(&g_uiMutex); }
  ~UiLock() { mutex_exit(&g_uiMutex); }
};

// Kleiner Planet: Core 1 rechnet, Core 0 liest und schreibt die Datei. Der Puffer
// gehört immer genau einem Kern, g_worldIo (unter g_uiMutex) sagt, welchem.
enum WorldIo : uint8_t { WIO_BOOT, WIO_LOADED, WIO_FREE, WIO_SAVE };   // Core 0 liest, Core 1 übernimmt, Core 1 darf füllen, Core 0 schreibt
static uint8_t  g_worldBuf[PLANET_SAVE_MAX];
static size_t   g_worldLen = 0;
static uint8_t  g_worldIo  = WIO_BOOT;

static uint8_t worldIo() {
  UiLock lock;
  return g_worldIo;
}

static void setWorldIo(uint8_t io) {
  UiLock lock;
  g_worldIo = io;
}

static UiState uiSnapshot() {
  mutex_enter_blocking(&g_uiMutex);
  UiState s = g_ui;
  mutex_exit(&g_uiMutex);
  return s;
}

// ==================== Watchdog und Wartungsmodus ======================
// Warum: Ein hängender Kern verhindert sonst jedes Notfall-Update.
//  - Core 0 kann im Core hängen bleiben (WLAN-Anmeldung, die nie fertig wird;
//    LAN-Upload, dessen PC mitten im Upload verschwindet).
//  - Stürzt Core 1 ab, blockiert Core 0 beim nächsten Schreiben ins LittleFS
//    für immer: Jeder Flash-Zugriff wartet, bis Core 1 "angehalten" meldet.
//    Ein OTA-Download schreibt ins LittleFS -> ohne Neustart kein Update.
// Beide Kerne füttern den Hardware-Watchdog, aber nur, solange beide
// Herzschläge frisch sind. Die Scratch-Register des Watchdogs überleben dessen
// Neustart (nicht aber Strom aus): scratch[0] zählt Abstürze von Core 1 in
// Folge, scratch[1] hält fest, welcher Kern zuletzt hing.

static const uint32_t CRASH_MAGIC = 0xADC70000u;
static const uint32_t CAUSE_MAGIC = 0xADC60000u;

static volatile uint32_t g_hb0        = 0;       // letzter Herzschlag Core 0 (millis)
static volatile uint32_t g_hb1        = 0;       // letzter Herzschlag Core 1
static volatile bool     g_wdtOn      = false;
static volatile bool     g_safeMode   = false;   // Wartungsmodus für diesen Start
static bool              g_bootChecked = false;  // unter g_uiMutex
static uint8_t           g_crashCount = 0;       // Abstürze von Core 1 in Folge
static uint8_t           g_bootCause  = WDT_CAUSE_NONE;
static volatile bool     g_testHang1  = false;   // Befehl "hang1": Core 1 absichtlich aufhängen

// Ruft jeder Kern als Erstes auf; wer zuerst kommt, wertet den Neustart aus.
static void bootCheck() {
  UiLock lock;
  if (g_bootChecked) {
    return;
  }
  g_bootChecked = true;
  uint32_t c0 = watchdog_hw->scratch[0];
  uint32_t c1 = watchdog_hw->scratch[1];
  watchdog_hw->scratch[1] = 0;
  uint32_t count = ((c0 & 0xFFFF0000u) == CRASH_MAGIC) ? (c0 & 0xFFu) : 0;
  if (watchdog_enable_caused_reboot()) {           // Watchdog hat zugeschlagen (nicht rp2040.reboot())
    uint8_t cause = ((c1 & 0xFFFF0000u) == CAUSE_MAGIC) ? (uint8_t)(c1 & 0xFFu) : (uint8_t)WDT_CAUSE_HW;
    g_bootCause   = cause;
    if (cause != WDT_CAUSE_CORE0 && count < 250) {
      count++;                                     // Core 1 tot (oder beide): zählt für den Wartungsmodus
    }
  } else {
    g_bootCause = WDT_CAUSE_NONE;                  // Einschalten, Reset-Taste, Neustart per Software
    count       = 0;
  }
  watchdog_hw->scratch[0] = CRASH_MAGIC | count;
  g_crashCount = (uint8_t)count;
  g_safeMode   = count >= SAFE_MODE_AFTER;
  g_hb0 = g_hb1 = millis();
}

// Füttert den Watchdog, solange beide Herzschläge frisch sind. Vorzeichen-
// behaftet verglichen: Schreibt der andere Kern gerade einen neueren Wert als
// "now", gilt das als frisch.
static void wdtService() {
  if (!g_wdtOn) {
    return;
  }
  uint32_t now = millis();
  bool ok0 = (int32_t)(now - g_hb0) < (int32_t)WDT_CORE0_MS;
  bool ok1 = (int32_t)(now - g_hb1) < (int32_t)WDT_CORE1_MS;
  if (ok0 && ok1) {
    rp2040.wdt_reset();
    if (watchdog_hw->scratch[1] != 0) {
      watchdog_hw->scratch[1] = 0;
    }
  } else {
    watchdog_hw->scratch[1] = CAUSE_MAGIC | (ok0 ? WDT_CAUSE_CORE1 : WDT_CAUSE_CORE0);
  }
}

static void beat0() {
  g_hb0 = millis();
  wdtService();
}

static void beat1() {
  g_hb1 = millis();
  wdtService();
}

static void wdtStart() {
  g_hb0 = g_hb1 = millis();
  rp2040.wdt_begin(WDT_HW_MS);
  g_wdtOn = true;
}

static const char *wdtCauseText(uint8_t cause) {
  switch (cause) {
    case WDT_CAUSE_CORE0: return "Watchdog: Core 0 (WLAN/OTA) hing";
    case WDT_CAUSE_CORE1: return "Watchdog: Core 1 (Anzeige) hing";
    case WDT_CAUSE_HW:    return "Watchdog: Pico blockiert";
    default:              return "normal";
  }
}

// ===================== Core 0: Konfiguration ==========================

struct Config {
  String ssid;
  String pass;
  String otaPw;
};

static Config   g_cfg;
static bool     g_fsOk             = false;
static uint32_t g_blockedVersion   = 0;      // Release, das nach dem Update nicht die erwartete Version lieferte
static uint32_t g_dlFailVersion    = 0;      // Version, deren Download zuletzt scheiterte
static uint8_t  g_dlFails          = 0;      // ... wie oft in Folge (Rückzug, schont den Flash)
static uint32_t g_attempts         = 0;
static bool     g_forceReconnect   = false;
static bool     g_wasConnected     = false;  // false -> handleNetwork richtet die Verbindung neu ein
static bool     g_lanOtaActive     = false;
static bool     g_updCheckArmed    = false;
static uint32_t g_updCheckAt       = 0;
static uint32_t g_updFailedUntil   = 0;
static bool     g_manualTime       = false;  // Zeit von Hand gestellt: SNTP bleibt aus

// Display vor Neustarts anhalten: Ein Reset mitten in einer I2C-Übertragung
// kann das Display hängen lassen (es hält SDA auf Low). Dann zeigt es nach dem
// Neustart weiter das alte Bild, obwohl die neue Firmware längst läuft.
static volatile bool g_displayHold = false;   // Core 0 -> Core 1: nichts mehr senden
static volatile bool g_displayHeld = false;   // Core 1 -> Core 0: Bus ist frei

static void holdDisplay() {
  g_displayHold = true;
  uint32_t t0 = millis();
  while (!g_displayHeld && millis() - t0 < 1000) {
    delay(1);
  }
}

static void safeReboot() {
  holdDisplay();                                   // Core 1 hält an: danach keine neuen Aufträge mehr
  flushPendingSave();
  LittleFS.end();
  rp2040.reboot();
}

// Firmware bis 19 schrieb erst eine .tmp-Datei und benannte sie dann um. Bis 17
// wurde dabei vorher die Datei gelöscht; fiel genau dann der Strom aus, gibt es
// nur noch die (vollständige) .tmp: Sie wird zur Datei. Sonst ist eine .tmp ein
// Rest und wird gelöscht.
static void recoverTmp(const char *path, const char *tmp) {
  if (!LittleFS.exists(tmp)) {
    return;
  }
  if (!LittleFS.exists(path) && LittleFS.rename(tmp, path)) {
    Serial.printf("[FS]   %s aus %s wiederhergestellt\n", path, tmp);
  } else {
    LittleFS.remove(tmp);
  }
}

// Speichern: Datei direkt überschreiben. littlefs übernimmt den neuen Inhalt
// erst beim Schließen in einem einzigen Commit; bis dahin gilt der alte. Ein
// Stromausfall hinterlässt also immer die alte oder die neue Fassung (am PC mit
// Abbruch an jeder Flash-Operation geprüft, docs/firmware.md). Schlägt write()
// fehl, markiert littlefs die Datei als fehlerhaft und übernimmt beim Schließen
// nichts. Gegenüber .tmp + rename etwa ein Drittel der Flash-Schreibzugriffe.
static bool writeFileAtomic(const char *path, const uint8_t *data, size_t len) {
  File f = LittleFS.open(path, "w");
  if (!f) {
    return false;
  }
  size_t n = f.write(data, len);
  f.close();
  return n == len;
}

static bool loadConfig() {
  g_cfg = Config();
  recoverTmp(CONFIG_PATH, CONFIG_TMP);
  File f = LittleFS.open(CONFIG_PATH, "r");
  if (!f) {
    return false;
  }
  while (f.available()) {
    String line = f.readStringUntil('\n');
    if (line.endsWith("\r")) {
      line.remove(line.length() - 1);
    }
    int eq = line.indexOf('=');
    if (eq <= 0) {
      continue;
    }
    String key = line.substring(0, eq);
    String val = line.substring(eq + 1);          // nicht trimmen: Leerzeichen im Passwort sind erlaubt
    if (key == "ssid")       g_cfg.ssid  = val;
    else if (key == "pass")  g_cfg.pass  = val;
    else if (key == "otapw") g_cfg.otaPw = val;
  }
  f.close();
  return g_cfg.ssid.length() > 0;
}

static bool saveConfig() {
  String body = "ssid=" + g_cfg.ssid + "\npass=" + g_cfg.pass + "\notapw=" + g_cfg.otaPw + "\n";
  return writeFileAtomic(CONFIG_PATH, (const uint8_t *)body.c_str(), body.length());
}

static void publishConfig() {
  UiLock lock;
  strncpy(g_ui.ssid, g_cfg.ssid.c_str(), sizeof g_ui.ssid - 1);
  g_ui.ssid[sizeof g_ui.ssid - 1] = '\0';
  if (g_cfg.ssid.length() == 0) {
    g_ui.netState = NET_NO_CONFIG;
  }
}

// Kalenderstand: welche Türchen offen sind (Bit 0 = Türchen 1) und in welchem Jahr
static void loadAdvent(uint32_t &mask, uint16_t &season, uint16_t &best, uint16_t &best2,
                       uint8_t &face) {
  mask   = 0;
  season = 0;
  best   = 0;
  best2  = 0;
  face   = FACE_SNOW;
  recoverTmp(ADVENT_PATH, ADVENT_TMP);
  File f = LittleFS.open(ADVENT_PATH, "r");
  if (!f) {
    return;
  }
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.startsWith("mask=")) {
      mask = (uint32_t)strtoul(line.c_str() + 5, nullptr, 10) & 0xFFFFFFu;
    } else if (line.startsWith("season=")) {
      season = (uint16_t)line.substring(7).toInt();
    } else if (line.startsWith("best=")) {
      best = (uint16_t)line.substring(5).toInt();
    } else if (line.startsWith("best2=")) {
      best2 = (uint16_t)line.substring(6).toInt();
    } else if (line.startsWith("face=")) {
      int v = line.substring(5).toInt();
      face  = (v >= 0 && v < FACE_COUNT) ? (uint8_t)v : (uint8_t)FACE_SNOW;
    }
  }
  f.close();
}

static bool saveAdvent(uint32_t mask, uint16_t season, uint16_t best, uint16_t best2, uint8_t face) {
  char body[96];
  int  len = snprintf(body, sizeof body, "season=%u\nmask=%lu\nbest=%u\nbest2=%u\nface=%u\n", (unsigned)season,
                      (unsigned long)mask, (unsigned)best, (unsigned)best2, (unsigned)face);
  return writeFileAtomic(ADVENT_PATH, (const uint8_t *)body, (size_t)len);
}

// Vor einem gewollten Neustart (Update, Befehl reboot): einen Speicherauftrag
// erledigen, den Core 0 noch nicht abgeholt hat. Sonst ginge ein Türchen
// verloren, das geöffnet wurde, während Core 0 gerade nach einem Update fragte.
// Zuletzt geladener bzw. gespeicherter Kalenderstand. Ein unveränderter Stand
// (z. B. "zurücksetzen" bei schon leerem Kalender) wird nicht noch einmal geschrieben.
static bool     g_advSavedValid  = false;
static uint32_t g_advSavedMask   = 0;
static uint16_t g_advSavedSeason = 0;
static uint16_t g_advSavedBest   = 0;
static uint16_t g_advSavedBest2  = 0;
static uint8_t  g_advSavedFace   = 0;

static void rememberAdvent(uint32_t mask, uint16_t season, uint16_t best, uint16_t best2, uint8_t face) {
  g_advSavedValid  = true;
  g_advSavedMask   = mask;
  g_advSavedSeason = season;
  g_advSavedBest   = best;
  g_advSavedBest2  = best2;
  g_advSavedFace   = face;
}

static void storeAdvent(const UiRequest &r, const char *why) {
  if (!g_fsOk) {
    Serial.println("[ADV]  FEHLER beim Speichern: kein LittleFS");
    return;
  }
  if (g_advSavedValid && r.advMask == g_advSavedMask && r.advSeason == g_advSavedSeason &&
      r.gameBest == g_advSavedBest && r.slopeBest == g_advSavedBest2 && r.clockFace == g_advSavedFace) {
    return;                                        // nichts geändert: kein Schreibzugriff
  }
  if (saveAdvent(r.advMask, r.advSeason, r.gameBest, r.slopeBest, r.clockFace)) {
    rememberAdvent(r.advMask, r.advSeason, r.gameBest, r.slopeBest, r.clockFace);
    Serial.printf("[ADV]  gespeichert%s: %d Tuerchen offen\n", why, __builtin_popcount(r.advMask));
  } else {
    Serial.println("[ADV]  FEHLER beim Speichern");
  }
}

// Kleiner Planet beim Start lesen. Hat die Anzeige zweimal in Folge versagt, könnte
// die gespeicherte Welt schuld sein: Dann wird sie gelöscht, bevor der dritte
// Absturz in den Wartungsmodus führt.
static void loadWorld() {
  size_t n = 0;
  if (g_fsOk && !g_safeMode && LittleFS.exists(WORLD_PATH)) {
    if (g_crashCount >= 2) {
      LittleFS.remove(WORLD_PATH);
    } else {
      File f = LittleFS.open(WORLD_PATH, "r");
      if (f) {
        if (f.size() <= sizeof g_worldBuf) {
          n = f.read(g_worldBuf, f.size());
        }
        f.close();
      }
    }
  }
  g_worldLen = n;
  setWorldIo(WIO_LOADED);
}

static void handleWorldSave() {
  if (worldIo() != WIO_SAVE) {
    return;
  }
  if (g_worldLen == 0) {                           // Auftrag "Welt löschen"
    if (g_fsOk) {
      LittleFS.remove(WORLD_PATH);
    }
    Serial.println("[WELT] Testwelt von vor dem 24.12. geloescht");
    setWorldIo(WIO_FREE);
    return;
  }
  bool ok = g_fsOk && writeFileAtomic(WORLD_PATH, g_worldBuf, g_worldLen);
  Serial.printf("[WELT] %s (%u Bytes)\n", ok ? "gespeichert" : "FEHLER beim Speichern", (unsigned)g_worldLen);
  setWorldIo(WIO_FREE);
}

static void flushPendingSave() {
  handleWorldSave();
  UiRequest r;
  {
    UiLock lock;
    r                = g_req;
    g_req.saveAdvent = false;
  }
  if (r.saveAdvent) {
    storeAdvent(r, " vor dem Neustart");
  }
}

// Schutz gegen Update-Schleifen: Wurde auf Version N aktualisiert, die neue
// Firmware meldet aber eine kleinere FW_VERSION (Version im Sketch nicht
// erhöht), wird N nicht erneut installiert.
static void checkOtaMark() {
  File f = LittleFS.open(OTA_MARK_PATH, "r");
  if (!f) {
    return;
  }
  uint32_t target = f.readString().toInt();
  f.close();
  if (target > FW_VERSION) {
    g_blockedVersion = target;
    Serial.printf("[OTA]  WARNUNG: Update auf v%lu geladen, laufende Firmware meldet aber v%d.\n"
                  "       FW_VERSION im Release nicht erhoeht? v%lu wird nicht erneut geladen.\n",
                  (unsigned long)target, FW_VERSION, (unsigned long)target);
  } else {
    LittleFS.remove(OTA_MARK_PATH);
    Serial.printf("[OTA]  Update auf v%d erfolgreich\n", FW_VERSION);
  }
}

static void writeOtaMark(uint32_t version) {
  File f = LittleFS.open(OTA_MARK_PATH, "w");
  if (f) {
    f.printf("%lu\n", (unsigned long)version);
    f.close();
  }
}

// ======================== Core 0: Netzwerk ============================

static void startSntp() {
  sntp_stop();
  sntp_setoperatingmode(SNTP_OPMODE_POLL);
  sntp_setservername(0, NTP_SERVER_1);
  sntp_setservername(1, NTP_SERVER_2);
  sntp_init();
}

static void startLanOta() {
  if (g_lanOtaActive) {
    ArduinoOTA.end();                              // nach Reconnect mDNS neu anmelden
  }
  ArduinoOTA.setHostname(HOSTNAME);                // wirkt nur beim ersten Aufruf
  if (g_cfg.otaPw.length()) {
    ArduinoOTA.setPassword(g_cfg.otaPw.c_str());   // wirkt nur beim ersten Aufruf -> nach Änderung Neustart
  }
  ArduinoOTA.begin();
  g_lanOtaActive = true;
  Serial.printf("[OTA]  LAN-Upload bereit: %s.local, Port 2040, %s\n",
                HOSTNAME, g_cfg.otaPw.length() ? "mit Passwort" : "ohne Passwort");
}

// Meldet sich am Netz an und wartet auf die IP-Adresse. true = verbunden.
// Wichtig: setup() ruft WiFi.mode() auf. Danach verhält sich der Core wie
// beim ESP8266 und WiFi.begin() kehrt schon nach dem Anmelden am Router
// zurück (Status 6, noch ohne IP), statt auf DHCP zu warten. Wer den Status
// dann sofort als Fehlschlag wertet, trennt eine gerade entstehende
// Verbindung. Deshalb wartet diese Funktion selbst auf die IP.
static bool wifiJoin(const char *ssid, const char *pass, uint8_t &fail) {
  fail = WF_UNKNOWN;
  int st = *pass ? WiFi.begin(ssid, pass) : WiFi.begin(ssid);
  if (st == WL_CONNECTED) {
    return true;
  }
  int link = cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA);
  if (link != CYW43_LINK_JOIN) {                   // Anmelden gescheitert
    fail = (link == CYW43_LINK_BADAUTH) ? WF_AUTH : (link == CYW43_LINK_NONET) ? WF_NONET : WF_UNKNOWN;
    return false;
  }
  uint32_t t0 = millis();                          // angemeldet, jetzt auf DHCP warten
  while (millis() - t0 < DHCP_TIMEOUT_MS) {
    if (WiFi.status() == WL_CONNECTED) {
      return true;
    }
    wdtService();
    delay(50);
  }
  fail = WF_NOIP;
  return false;
}

static const char *wifiFailText(uint8_t fail) {
  switch (fail) {
    case WF_AUTH:  return "Passwort falsch";
    case WF_NONET: return "Netz nicht gefunden";
    case WF_NOIP:  return "angemeldet, aber keine IP vom Router";
    default:       return "Anmeldung gescheitert";
  }
}

// true = verbunden. nextMs nur für die Meldung: wann der nächste Versuch kommt.
static bool connectWifi(uint32_t nextMs) {
  g_attempts++;
  {
    UiLock lock;
    g_ui.netState = NET_CONNECTING;
    g_ui.attempts = g_attempts;
  }
  Serial.printf("[WLAN] Verbinde mit \"%s\" (Versuch %lu)\n", g_cfg.ssid.c_str(), (unsigned long)g_attempts);

  uint8_t fail;
  if (!wifiJoin(g_cfg.ssid.c_str(), g_cfg.pass.c_str(), fail)) {   // blockiert bis zu 25 s
    { UiLock lock; g_ui.netState = NET_DISCONNECTED; }
    Serial.printf("[WLAN] fehlgeschlagen: %s, neuer Versuch in %lu s\n",
                  wifiFailText(fail), (unsigned long)(nextMs / 1000));
    return false;
  }
  return true;
}

static void handleNetwork() {
  static bool     triedOnce    = false;
  static uint32_t lastAttempt  = 0;
  static uint32_t lastStats    = 0;
  static uint8_t  failStreak   = 0;               // Fehlversuche in Folge

  if (g_cfg.ssid.length() == 0) {
    return;
  }

  bool connected = (WiFi.status() == WL_CONNECTED);

  if (connected && !g_wasConnected) {
    IPAddress ip = WiFi.localIP();
    Serial.printf("[WLAN] verbunden, IP %s, RSSI %ld dBm\n", ip.toString().c_str(), (long)WiFi.RSSI());
    if (!g_manualTime) {
      startSntp();
    }
    startLanOta();
    failStreak      = 0;
    g_updCheckArmed = true;
    g_updCheckAt    = millis() + (g_safeMode ? SAFE_CHECK_DELAY_MS : UPDATE_FIRST_DELAY_MS);
    {
      UiLock lock;
      g_ui.netState = NET_CONNECTED;
      for (int i = 0; i < 4; i++) {
        g_ui.ip[i] = ip[i];
      }
    }
  } else if (!connected && g_wasConnected) {
    Serial.println("[WLAN] Verbindung verloren");
    {
      UiLock lock;
      g_ui.netState = NET_DISCONNECTED;
      g_ui.ntpOk    = false;
    }
    lastAttempt = millis();
  }
  g_wasConnected = connected;

  if (connected) {
    if (millis() - lastStats >= 1000) {
      lastStats = millis();
      int8_t rssi = (int8_t)WiFi.RSSI();
      bool   ntp  = !g_manualTime && ((sntp_getreachability(0) | sntp_getreachability(1)) & 0x01) != 0;
      {
        UiLock lock;
        g_ui.rssi  = rssi;
        g_ui.ntpOk = ntp;
      }
    }
  } else {
    // Jeder Versuch blockiert Core 0 bis zu 25 s. Ist das Netz länger weg,
    // seltener versuchen, damit Aufträge aus dem WLAN-Menü (Suche, neues Netz)
    // nicht ständig warten müssen.
    uint32_t wait = (failStreak >= 3) ? WIFI_RETRY_SLOW_MS : WIFI_RETRY_MS;
    if (g_forceReconnect || !triedOnce || (millis() - lastAttempt >= wait)) {
      triedOnce        = true;
      g_forceReconnect = false;
      uint32_t next = (failStreak + 1 >= 3) ? WIFI_RETRY_SLOW_MS : WIFI_RETRY_MS;
      if (!connectWifi(next) && failStreak < 255) {
        failStreak++;
      }
      lastAttempt = millis();
    }
  }
}

// ===================== Core 0: Internet-Update ========================

static void setCheckState(uint8_t st) {
  UiLock lock;
  g_ui.chkState = st;
}

// Liefert die Versionsnummer aus dem Tag des neuesten Releases
// ("v2" -> 2, "v2.1" -> 2), <= 0 bei Fehler oder ohne Release.
static long fetchRemoteVersion() {
  // TLS ohne Zertifikatsprüfung ist hier vertretbar: Ob die Firmware echt
  // ist, entscheidet die RSA-Signatur, nicht die Transportverschlüsselung.
  // Ein Angreifer im Netz kann höchstens ein Update verhindern oder eine
  // ältere, von dir signierte Firmware unterschieben.
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);   // Repo umbenannt/übertragen: API antwortet mit 301
  http.setTimeout(15000);
  http.setUserAgent(HOSTNAME);                     // GitHub-API lehnt Anfragen ohne User-Agent ab
  if (!http.begin(client, RELEASE_API_URL)) {
    return -1;
  }
  http.addHeader("Accept", "application/vnd.github+json");

  long version = -1;
  int  code    = http.GET();
  if (code == HTTP_CODE_OK) {
    String json = http.getString();
    int key = json.indexOf("\"tag_name\"");
    int q1  = (key >= 0) ? json.indexOf('"', json.indexOf(':', key) + 1) : -1;
    int q2  = (q1 >= 0) ? json.indexOf('"', q1 + 1) : -1;
    if (q2 > q1 && q1 >= 0) {
      String tag = json.substring(q1 + 1, q2);
      Serial.printf("[OTA]  neuestes Release: Tag \"%s\"\n", tag.c_str());
      if (tag.startsWith("v") || tag.startsWith("V")) {
        tag.remove(0, 1);
      }
      version = tag.toInt();
    } else {
      Serial.println("[OTA]  Antwort ohne tag_name");
    }
  } else if (code == HTTP_CODE_NOT_FOUND) {
    Serial.println("[OTA]  kein Release gefunden (noch keins veroeffentlicht oder Repo privat)");
  } else {
    Serial.printf("[OTA]  GitHub-API: HTTP %d %s\n", code, code < 0 ? http.errorToString(code).c_str() : "");
  }
  http.end();
  return version;
}

static void markUpdateFailed(int err) {
  {
    UiLock lock;
    g_ui.updState = UPD_FAILED;
    g_ui.updError = err;
  }
  g_updFailedUntil = millis() + 15000;
}

// Lädt firmware.bin und legt sie für den OTA-Bootloader im LittleFS ab.
// Bewusst ohne HTTPUpdate: Die TLS-Verbindung wird VOR der Signaturprüfung
// geschlossen, und jeder Schritt landet im seriellen Monitor.
// transient = true: Netzfehler, bald noch einmal versuchen. false: Das Release
// selbst ist das Problem (Datei fehlt, Signatur falsch) -> erst nach 6 h wieder.
// wrote = true: Es wurde schon ins LittleFS geschrieben (Flash-Verschleiß).
static bool downloadFirmware(int &err, bool &transient, bool &wrote) {
  err       = 0;
  transient = true;
  wrote     = false;
  WiFiClientSecure client;
  client.setInsecure();                            // Echtheit prüft die Signatur, siehe fetchRemoteVersion()
  HTTPClient http;
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);   // GitHub leitet auf das CDN um
  http.setTimeout(15000);
  http.setUserAgent(HOSTNAME);
  if (!http.begin(client, FIRMWARE_URL)) {
    err = -1;
    return false;
  }
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[OTA]  firmware.bin: HTTP %d %s\n", code, code < 0 ? http.errorToString(code).c_str() : "");
    http.end();
    err       = code;
    transient = (code < 0 || code >= 500);         // 404: keine firmware.bin im neuesten Release
    return false;
  }
  int len = http.getSize();
  Serial.printf("[OTA]  firmware.bin: %d Bytes\n", len);
  if (len <= 0) {
    http.end();
    err = -2;
    return false;
  }

  Update.onProgress([](size_t done, size_t total) {
    uint8_t pct = total ? (uint8_t)((uint64_t)done * 100 / total) : 0;
    beat0();                                       // Download kommt voran
    UiLock lock;
    g_ui.updPercent = pct;
  });
  if (!Update.begin(len)) {
    err       = Update.getError();
    transient = false;
    Serial.printf("[OTA]  Update.begin fehlgeschlagen, Fehler %d\n", err);
    http.end();
    Update.onProgress(nullptr);
    return false;
  }
  wrote = true;

  size_t written = Update.writeStream(*http.getStreamPtr());
  http.end();
  client.stop();
  Update.onProgress(nullptr);
  Serial.printf("[OTA]  %u von %d Bytes gespeichert, Verbindung geschlossen\n", (unsigned)written, len);
  Serial.printf("[OTA]  Thunk-Stack bisher max. %lu von 6400 Bytes\n", (unsigned long)stack_thunk_get_max_usage());
  if (written != (size_t)len) {
    err = Update.getError() ? Update.getError() : -3;
    Update.end();                                  // aufräumen, Datei schließen
    return false;
  }

  Serial.println("[OTA]  pruefe Signatur ...");
  Serial.flush();
  bool ok = Update.end();
  err       = Update.getError();
  transient = false;                               // Signatur/Prüfsumme: erneutes Laden ändert nichts
  Serial.printf("[OTA]  Signaturpruefung %s (Fehler %d)\n", ok ? "ok, Update bereitgestellt" : "FEHLGESCHLAGEN", err);
  Serial.flush();
  return ok;
}

// Prüft auf ein neues Release und installiert es. Startet bei Erfolg neu;
// sonst Rückgabe: in wie vielen ms die nächste Prüfung fällig ist.
static uint32_t checkInternetUpdate() {
  const uint32_t normal = g_safeMode ? SAFE_CHECK_INTERVAL_MS : UPDATE_INTERVAL_MS;
  const uint32_t retry  = g_safeMode ? SAFE_CHECK_INTERVAL_MS : UPDATE_RETRY_MS;
  setCheckState(CHK_RUNNING);
  Serial.printf("[OTA]  Pruefe %s\n", RELEASE_API_URL);
  long remote = fetchRemoteVersion();
  if (remote <= 0) {
    Serial.printf("[OTA]  keine gueltige Versionsnummer erhalten, neuer Versuch in %lu min\n",
                  (unsigned long)(retry / 60000));
    setCheckState(CHK_FAILED);
    return retry;
  }
  Serial.printf("[OTA]  installiert v%d, verfuegbar v%ld\n", FW_VERSION, remote);
  if (remote <= FW_VERSION) {
    setCheckState(CHK_LATEST);
    return normal;
  }
  if ((uint32_t)remote == g_blockedVersion) {
    Serial.printf("[OTA]  v%ld uebersprungen (lieferte nach letztem Update falsche FW_VERSION)\n", remote);
    setCheckState(CHK_FAILED);
    return normal;
  }

  Serial.printf("[OTA]  Lade %s\n", FIRMWARE_URL);
  {
    UiLock lock;
    g_ui.updState    = UPD_RUNNING;
    g_ui.updInternet = true;
    g_ui.updPercent  = 0;
  }

  int  err       = 0;
  bool transient = true;
  bool wrote     = false;
  if (downloadFirmware(err, transient, wrote)) {
    Serial.println("[OTA]  Neustart, der Bootloader kopiert jetzt die neue Firmware (ca. 10 s)");
    Serial.flush();
    writeOtaMark((uint32_t)remote);                // erst jetzt: Stromausfall beim Download blockiert nichts
    { UiLock lock; g_ui.updState = UPD_DONE; }
    delay(1500);                                   // Display zeigt "Neustart..."
    safeReboot();
  }

  uint32_t next = transient ? retry : normal;
  if (wrote) {
    // Ein Download löscht bis zu 145 Flash-Blöcke. Scheitert er wiederholt,
    // immer seltener versuchen: Netzfehler 30 min, 1 h, 2 h, 4 h, dann 6 h
    // (Wartungsmodus ab 10 min); verworfenes Image (Signatur) gleich 6 h, auch
    // im Wartungsmodus. "Update suchen" startet trotzdem jederzeit sofort.
    if ((uint32_t)remote != g_dlFailVersion) {
      g_dlFailVersion = (uint32_t)remote;
      g_dlFails       = 0;
    }
    if (g_dlFails < 16) {
      g_dlFails++;
    }
    if (!transient) {
      next = UPDATE_INTERVAL_MS;
    } else {
      for (uint8_t i = 1; i < g_dlFails && next < UPDATE_INTERVAL_MS; i++) {
        next *= 2;
      }
      if (next > UPDATE_INTERVAL_MS) {
        next = UPDATE_INTERVAL_MS;
      }
    }
  }
  Serial.printf("[OTA]  Update fehlgeschlagen, Fehler %d, neuer Versuch in %lu min\n", err,
                (unsigned long)(next / 60000));
  setCheckState(CHK_FAILED);
  markUpdateFailed(err);
  return next;
}

static void handleUpdateCheck() {
  if (g_updFailedUntil && (int32_t)(millis() - g_updFailedUntil) >= 0) {
    g_updFailedUntil = 0;
    { UiLock lock; g_ui.updState = UPD_NONE; }
  }
  if (!INTERNET_UPDATE || !g_updCheckArmed || (int32_t)(millis() - g_updCheckAt) < 0) {
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    // Wird beim nächsten Verbinden neu angesetzt. Wartet die Anzeige auf eine
    // von Hand gestartete Suche, nicht ewig "läuft" zeigen.
    UiLock lock;
    if (g_ui.chkState == CHK_RUNNING) {
      g_ui.chkState = CHK_NO_WIFI;
    }
    return;
  }
  uint32_t next = checkInternetUpdate();           // kehrt nach einem erfolgreichen Update nicht zurück
  g_updCheckAt  = millis() + next;
}

// ================ Core 0: Aufträge aus der Bedienung ==================

// Ergebnis eines Verbindungsauftrags melden. wifiOp und connDone ändern sich
// gemeinsam unter der Sperre: Core 1 erkennt so, zu welchem Auftrag es gehört.
static void finishWifiOp(uint8_t op, uint8_t id, uint8_t fail) {
  UiLock lock;
  g_ui.wifiOp   = op;
  g_ui.wifiFail = fail;
  g_ui.connDone = id;
}

// Suchergebnisse sammeln: gleiche Namen zusammenfassen (stärkster Zugangspunkt
// zählt), versteckte Netze überspringen, bei voller Liste das schwächste ersetzen.
static WifiScan g_scanAcc;                         // nur Core 0 und der Funk-Callback

static void scanAdd(const char *name, size_t len, int rssi, bool open) {
  if (len == 0 || len > 32 || name[0] == '\0') {
    return;                                        // verstecktes Netz
  }
  char n[33];
  memcpy(n, name, len);
  n[len] = '\0';
  int8_t r = (int8_t)constrain(rssi, -127, 0);
  int    j = 0;
  while (j < g_scanAcc.count && strcmp(g_scanAcc.ssid[j], n) != 0) {
    j++;
  }
  if (j < g_scanAcc.count) {
    if (r > g_scanAcc.rssi[j]) {
      g_scanAcc.rssi[j] = r;
    }
    return;
  }
  if (g_scanAcc.count < SCAN_MAX) {
    j = g_scanAcc.count++;
  } else {
    int w = 0;
    for (int k = 1; k < g_scanAcc.count; k++) {
      if (g_scanAcc.rssi[k] < g_scanAcc.rssi[w]) {
        w = k;
      }
    }
    if (r <= g_scanAcc.rssi[w]) {
      return;
    }
    j = w;
  }
  memcpy(g_scanAcc.ssid[j], n, len + 1);
  g_scanAcc.rssi[j] = r;
  g_scanAcc.open[j] = open;
}

static int scanCallback(void *env, const cyw43_ev_scan_result_t *res) {
  (void)env;
  if (res) {
    scanAdd((const char *)res->ssid, res->ssid_len, res->rssi, res->auth_mode == 0);
  }
  return 0;
}

static void setScanPass(uint8_t pass) {
  UiLock lock;
  g_ui.scanPass = pass;
}

// Ein einzelner Suchlauf des Funkchips verpasst viele Netze: Er bleibt nur
// kurz auf jedem Kanal. Deshalb drei Durchgänge, deren Ergebnisse
// zusammengeführt werden: aktiv (fragt die Router), passiv (hört ihre
// Kennungen ab) und noch einmal aktiv.
static void wifiScan() {
  Serial.println("[WLAN] Suche Netze ...");
  g_scanAcc = WifiScan();

  // Durchgang 1 über den Core: schaltet den Funkchip bei Bedarf erst ein
  setScanPass(1);
  WiFi.scanNetworks();                             // blockiert bis zu 10 s
  for (int i = 0; i < 255; i++) {
    const char *name = WiFi.SSID(i);               // nullptr hinter dem letzten Eintrag
    if (!name) {
      break;
    }
    scanAdd(name, strnlen(name, 32), WiFi.RSSI(i), WiFi.encryptionType(i) == ENC_TYPE_NONE);
  }
  WiFi.scanDelete();

  // Durchgänge 2 und 3 direkt beim Treiber: passiv, dann wieder aktiv
  for (uint8_t pass = 2; pass <= SCAN_PASSES; pass++) {
    setScanPass(pass);
    cyw43_wifi_scan_options_t opt;
    memset(&opt, 0, sizeof opt);
    opt.scan_type = (pass == 2) ? 1 : 0;
    if (cyw43_wifi_scan(&cyw43_state, &opt, nullptr, scanCallback) != 0) {
      break;
    }
    uint32_t t0 = millis();
    while (cyw43_wifi_scan_active(&cyw43_state) && millis() - t0 < 10000) {
      wdtService();
      delay(10);
    }
  }

  WifiScan &res = g_scanAcc;
  for (int a = 1; a < res.count; a++) {            // nach Signalstärke sortieren
    for (int b = a; b > 0 && res.rssi[b] > res.rssi[b - 1]; b--) {
      char   ts[33];
      int8_t tr = res.rssi[b];
      bool   to = res.open[b];
      memcpy(ts, res.ssid[b], sizeof ts);
      memcpy(res.ssid[b], res.ssid[b - 1], sizeof ts);
      res.rssi[b] = res.rssi[b - 1];
      res.open[b] = res.open[b - 1];
      memcpy(res.ssid[b - 1], ts, sizeof ts);
      res.rssi[b - 1] = tr;
      res.open[b - 1] = to;
    }
  }
  Serial.printf("[WLAN] %d Netze gefunden\n", res.count);
  UiLock lock;
  g_scan        = res;
  g_ui.scanBusy = false;
  g_ui.scanSeq++;
}

// Wechselt das WLAN. Gespeichert wird nur, wenn die Verbindung klappt;
// sonst bleiben die alten Zugangsdaten und der Pico verbindet sich wieder damit.
static void wifiSwitch(const char *ssid, const char *pass, uint8_t id) {
  Config  old  = g_cfg;
  bool    ok   = false;
  uint8_t fail = WF_UNKNOWN;
  Serial.printf("[WLAN] Wechsel zu \"%s\" ...\n", ssid);
  for (uint8_t attempt = 1; attempt <= 2 && !ok; attempt++) {
    {
      UiLock lock;
      g_ui.wifiAttempt = attempt;
      g_ui.netState    = NET_CONNECTING;
    }
    ok = wifiJoin(ssid, pass, fail);               // WiFi.begin() trennt die alte Verbindung selbst
    if (!ok) {
      Serial.printf("[WLAN] Versuch %u: %s\n", attempt, wifiFailText(fail));
      if (fail == WF_AUTH || fail == WF_NONET) {
        break;                                     // eindeutig: ein zweiter Versuch ändert nichts
      }
    }
  }
  g_wasConnected = false;                          // handleNetwork: SNTP, LAN-Upload, IP neu einrichten
  if (ok) {
    g_cfg.ssid = ssid;
    g_cfg.pass = pass;
    bool saved = g_fsOk && saveConfig();
    publishConfig();
    Serial.printf("[WLAN] verbunden mit \"%s\", IP %s%s\n", ssid, WiFi.localIP().toString().c_str(),
                  saved ? ", gespeichert" : ", NICHT gespeichert (kein LittleFS)");
    finishWifiOp(saved ? WOP_OK : WOP_OK_NOSAVE, id, WF_UNKNOWN);
  } else {
    WiFi.disconnect();
    g_cfg = old;
    publishConfig();
    {
      UiLock lock;
      g_ui.netState = g_cfg.ssid.length() ? NET_DISCONNECTED : NET_NO_CONFIG;
    }
    g_forceReconnect = true;                       // sofort zurück ins alte Netz
    Serial.printf("[WLAN] keine Verbindung mit \"%s\" (%s), bleibe bei \"%s\"\n",
                  ssid, wifiFailText(fail), g_cfg.ssid.c_str());
    finishWifiOp(WOP_FAILED, id, fail);
  }
}

static void setTimeSource(bool manual) {
  g_manualTime = manual;
  if (manual) {
    sntp_stop();
  } else if (WiFi.status() == WL_CONNECTED) {
    startSntp();
  }
  UiLock lock;
  g_ui.timeManual = manual;
  g_ui.ntpOk      = false;
}

static void handleUiRequests() {
  UiRequest r;
  {
    UiLock lock;
    r     = g_req;
    g_req = UiRequest();
  }

  if (r.setTime) {
    setTimeSource(true);
    struct timeval tv;
    tv.tv_sec  = r.epoch;
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
    struct tm t;
    char      buf[32];
    localtime_r(&r.epoch, &t);
    strftime(buf, sizeof buf, "%d.%m.%Y %H:%M", &t);
    Serial.printf("[ZEIT] von Hand gestellt: %s, NTP aus\n", buf);
  }
  if (r.setSource) {
    setTimeSource(r.manual);
    Serial.printf("[ZEIT] Zeitquelle: %s\n", r.manual ? "manuell (NTP aus)" : "Internet (NTP)");
  }
  if (r.saveAdvent) {
    storeAdvent(r, "");
  }
  if (r.wifiScan) {
    wifiScan();
  }
  if (r.wifiConnect) {
    wifiSwitch(r.wSsid, r.wPass, r.connId);
  }
  if (r.checkUpdate) {
    if (!INTERNET_UPDATE) {
      setCheckState(CHK_FAILED);
    } else if (WiFi.status() != WL_CONNECTED) {
      setCheckState(CHK_NO_WIFI);
    } else {
      setCheckState(CHK_RUNNING);
      g_updCheckArmed = true;
      g_updCheckAt    = millis();
    }
  }
  if (r.reboot) {
    Serial.println("[WDT]  Neustart aus dem Wartungsmodus");
    safeReboot();
  }
}

// ===================== Core 0: serielle Befehle =======================

enum InputMode : uint8_t { IN_CMD, IN_SSID, IN_PASS, IN_OTAPW };
static InputMode g_inMode = IN_CMD;
static String    g_newSsid;

static void printHelp() {
  Serial.println(F("Befehle:\n"
                   "  wifi    WLAN-Zugangsdaten setzen\n"
                   "  otapw   Passwort fuer LAN-Upload aus der IDE setzen (leer = keins)\n"
                   "  update  sofort nach Internet-Update suchen\n"
                   "  info    Status anzeigen\n"
                   "  reboot  Neustart\n"
                   "  hang0   Watchdog testen: Core 0 haengt (Neustart nach ca. 3 min)\n"
                   "  hang1   Watchdog testen: Anzeige haengt (ca. 2 min; 3x in Folge = Wartungsmodus)"));
}

static void printInfo() {
  FSInfo fs = {};
  if (g_fsOk) {
    LittleFS.info(fs);
  }
  extern uint8_t __flash_binary_end;
  uint32_t imageSize = (uint32_t)&__flash_binary_end - XIP_BASE;

  Serial.printf("Firmware   Adventskalender v%d, gebaut %s %s\n", FW_VERSION, __DATE__, __TIME__);
  Serial.printf("Signatur   %s\n", ARDUINO_SIGNING ? "aktiv (nur signierte Updates)"
                                                   : "AUS - jedes Image wird akzeptiert!");
  Serial.printf("Image      %lu KB, LittleFS %lu KB (belegt %lu KB)\n",
                (unsigned long)(imageSize / 1024), (unsigned long)(fs.totalBytes / 1024),
                (unsigned long)(fs.usedBytes / 1024));
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WLAN       \"%s\", IP %s, RSSI %ld dBm\n", g_cfg.ssid.c_str(),
                  WiFi.localIP().toString().c_str(), (long)WiFi.RSSI());
  } else {
    Serial.printf("WLAN       %s\n", g_cfg.ssid.length() ? "nicht verbunden" : "nicht eingerichtet");
  }
  time_t now = time(nullptr);
  if (now >= VALID_EPOCH) {
    struct tm t;
    char buf[40];
    localtime_r(&now, &t);
    strftime(buf, sizeof buf, "%d.%m.%Y %H:%M:%S %Z", &t);
    Serial.printf("Zeit       %s (%s)\n", buf, g_manualTime ? "von Hand gestellt" : "NTP");
  } else {
    Serial.printf("Zeit       noch nicht gesetzt (%s)\n", g_manualTime ? "manuell" : "NTP");
  }
  {
    UiState s = uiSnapshot();
    Serial.printf("Advent     %d von 24 Tuerchen offen (Saison %u)\n",
                  __builtin_popcount(s.advMask), (unsigned)s.advSeason);
  }
  Serial.printf("LAN-OTA    %s.local:2040, %s\n", HOSTNAME, g_cfg.otaPw.length() ? "mit Passwort" : "ohne Passwort");
  Serial.printf("Watchdog   aktiv, letzter Neustart: %s%s\n", wdtCauseText(g_bootCause),
                g_safeMode ? ", WARTUNGSMODUS" : "");
  if (INTERNET_UPDATE) {
    if (g_updCheckArmed) {
      Serial.printf("Web-OTA    %s, naechste Pruefung in %ld min\n", UPDATE_REPO,
                    (long)((int32_t)(g_updCheckAt - millis()) / 60000));
    } else {
      Serial.printf("Web-OTA    %s, Pruefung nach WLAN-Verbindung\n", UPDATE_REPO);
    }
  } else {
    Serial.println("Web-OTA    aus");
  }
}

static void processLine(const char *line) {
  switch (g_inMode) {
    case IN_SSID:
      if (!*line) {
        Serial.println("Abgebrochen.");
        g_inMode = IN_CMD;
      } else if (strlen(line) > 32) {
        Serial.print("SSID ist laenger als 32 Zeichen. SSID: ");
      } else {
        g_newSsid = line;
        Serial.println(g_newSsid);
        Serial.print("Passwort (leer = offenes Netz): ");
        g_inMode = IN_PASS;
      }
      return;

    case IN_PASS: {
      size_t n = strlen(line);
      if (n > 0 && (n < 8 || n > 63)) {
        Serial.print("\nWPA-Passwoerter haben 8 bis 63 Zeichen. Passwort: ");
        return;
      }
      g_cfg.ssid = g_newSsid;
      g_cfg.pass = line;
      g_inMode   = IN_CMD;
      Serial.println(n ? "********" : "(keins)");
      Serial.println(saveConfig() ? "Gespeichert. Verbinde neu ..." : "FEHLER beim Speichern!");
      publishConfig();
      WiFi.disconnect();
      g_forceReconnect = true;
      return;
    }

    case IN_OTAPW:
      g_cfg.otaPw = line;
      g_inMode    = IN_CMD;
      Serial.println(saveConfig() ? "Gespeichert. Neustart, damit es wirkt ..." : "FEHLER beim Speichern!");
      delay(300);
      safeReboot();
      return;

    case IN_CMD:
      break;
  }

  String cmd = line;
  cmd.trim();
  cmd.toLowerCase();
  if (cmd.length() == 0) {
    return;
  }
  if ((cmd == "wifi" || cmd == "otapw") && !g_fsOk) {
    Serial.println("Kein LittleFS: Werkzeuge -> Flash Size -> 4MB (Sketch: 2MB, FS: 2MB) und per USB neu flashen.");
  } else if (cmd == "wifi") {
    Serial.print("SSID: ");
    g_inMode = IN_SSID;
  } else if (cmd == "otapw") {
    Serial.print("OTA-Passwort (leer = keins): ");
    g_inMode = IN_OTAPW;
  } else if (cmd == "update") {
    if (!INTERNET_UPDATE) {
      Serial.println("Internet-Update ist aus (UPDATE_REPO leer).");
    } else {
      g_updCheckArmed = true;
      g_updCheckAt    = millis();
    }
  } else if (cmd == "info") {
    printInfo();
  } else if (cmd == "reboot") {
    safeReboot();
  } else if (cmd == "hang0") {
    Serial.println("[WDT]  Test: Core 0 haengt ab jetzt. Erwartet: Neustart nach ca. 3 min,\n"
                   "       danach \"letzter Neustart: Watchdog: Core 0 (WLAN/OTA) hing\".");
    Serial.flush();
    while (true) {
      delay(100);                                  // kein Herzschlag mehr
    }
  } else if (cmd == "hang1") {
    Serial.println("[WDT]  Test: Anzeige haengt ab jetzt. Erwartet: Neustart nach ca. 2 min,\n"
                   "       danach \"Watchdog: Core 1 (Anzeige) hing\". Dreimal in Folge -> Wartungsmodus.");
    g_testHang1 = true;
  } else {
    printHelp();
  }
}

static void handleSerial() {
  static char   line[100];
  static size_t len    = 0;
  static bool   prevCR = false;

  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' && prevCR) {                     // CRLF als ein Zeilenende
      prevCR = false;
      continue;
    }
    prevCR = (c == '\r');
    if (c == '\r' || c == '\n') {
      line[len] = '\0';
      len = 0;
      processLine(line);
    } else if (len < sizeof line - 1) {
      line[len++] = c;
    }
  }
}

// =========================== Core 0: Ablauf ===========================

void setup() {
  bootCheck();                                     // Watchdog-Neustart? Wartungsmodus?
  Serial.begin(115200);
  {
    UiLock lock;
    g_ui.fwVersion = FW_VERSION;
    g_ui.netState  = NET_NO_CONFIG;
  }

  // Ohne Zeit-Callback schreibt littlefs keine Erstellungs-/Änderungszeit als
  // eigene Einträge: ein Commit pro Speichern statt drei (die Zeiten nutzt hier nichts).
  LittleFS.setTimeCallback(nullptr);
  g_fsOk = LittleFS.begin();                       // formatiert beim allerersten Start automatisch
  uint32_t advMask   = 0;
  uint16_t advSeason = 0;
  uint16_t gameBest  = 0;
  uint16_t slopeBest = 0;
  uint8_t  clockFace = FACE_SNOW;
  if (g_fsOk) {
    loadConfig();
    checkOtaMark();
    loadAdvent(advMask, advSeason, gameBest, slopeBest, clockFace);
    rememberAdvent(advMask, advSeason, gameBest, slopeBest, clockFace);
  }
  loadWorld();
  publishConfig();
  {
    UiLock lock;
    g_ui.fsOk      = g_fsOk;
    g_ui.advMask   = advMask;
    g_ui.advSeason = advSeason;
    g_ui.gameBest  = gameBest;
    g_ui.slopeBest = slopeBest;
    g_ui.clockFace = clockFace;
    g_ui.advLoaded = true;
    if (g_cfg.ssid.length()) {
      g_ui.netState = NET_CONNECTING;
    }
  }

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setTimeout(WIFI_TIMEOUT_MS);

  // LAN-Upload aus der Arduino IDE
  ArduinoOTA.onStart([]() {
    Serial.println("[OTA]  LAN-Upload gestartet");
    {
      UiLock lock;
      g_ui.updState    = UPD_RUNNING;
      g_ui.updInternet = false;
      g_ui.updPercent  = 0;
    }
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    uint8_t pct = total ? (uint8_t)((uint64_t)done * 100 / total) : 0;
    beat0();                                       // Upload kommt voran; bricht der PC ab, schlägt der Watchdog zu
    { UiLock lock; g_ui.updPercent = pct; }
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("[OTA]  LAN-Upload fertig, Neustart");
    { UiLock lock; g_ui.updState = UPD_DONE; }
    delay(1000);
    holdDisplay();                                 // ArduinoOTA startet danach selbst neu
    flushPendingSave();
  });
  ArduinoOTA.onError([](ota_error_t e) {
    // OTA_END_ERROR bei aktiver Signatur meist: Image unsigniert oder mit anderem Schlüssel signiert
    Serial.printf("[OTA]  LAN-Upload fehlgeschlagen, Fehler %d%s\n", (int)e,
                  (e == OTA_END_ERROR && ARDUINO_SIGNING) ? " (Signatur?)" : "");
    markUpdateFailed((int)e);
  });

  delay(1500);                                     // Zeit, den seriellen Monitor zu öffnen
  Serial.printf("\nAdventskalender v%d, Signatur %s\n", FW_VERSION, ARDUINO_SIGNING ? "aktiv" : "AUS");
  if (!g_fsOk) {
    Serial.println("FEHLER: kein LittleFS. Werkzeuge -> Flash Size -> 4MB (Sketch: 2MB, FS: 2MB)");
  } else if (g_cfg.ssid.length() == 0) {
    Serial.println("Keine WLAN-Daten gespeichert. Am Geraet: Einstellungen -> WLAN, oder hier: wifi");
  }
  Serial.printf("[ADV]  %d Tuerchen offen (Saison %u)\n", __builtin_popcount(advMask), (unsigned)advSeason);
  Serial.printf("[WDT]  letzter Neustart: %s", wdtCauseText(g_bootCause));
  if (g_crashCount) {
    Serial.printf(", Abstuerze der Anzeige in Folge: %u", (unsigned)g_crashCount);
  }
  Serial.println();
  if (g_safeMode) {
    Serial.println("[WDT]  WARTUNGSMODUS: nur Textanzeige, Update-Suche 5 s nach WLAN und dann alle 10 min.\n"
                   "       Verlassen: Knopf lang druecken (Neustart) oder Strom kurz trennen.");
  }
  printHelp();
  wdtStart();                                      // ab hier muss jeder Kern regelmäßig schlagen
}

void loop() {
  beat0();
  if (!g_safeMode && g_crashCount && millis() > CRASH_CLEAR_MS) {
    g_crashCount            = 0;                   // läuft stabil: frühere Abstürze vergessen
    watchdog_hw->scratch[0] = CRASH_MAGIC;
  }
  handleSerial();
  handleUiRequests();
  handleWorldSave();
  handleNetwork();
  if (g_lanOtaActive) {
    ArduinoOTA.handle();                           // blockiert während eines LAN-Uploads
  }
  handleUpdateCheck();                             // blockiert während eines Internet-Updates
  delay(10);
}

// ============================ Core 1 ==================================

static void scanI2C(bool &found3C, bool &found3D) {
  found3C = found3D = false;
  Wire.begin();
  for (uint8_t a = 0x08; a < 0x78; a++) {
    beat1();                                       // hängt der Bus, dauert jede Adresse bis zu 1 s
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("[I2C]  Geraet auf 0x%02X\n", a);
      if (a == 0x3C) found3C = true;
      if (a == 0x3D) found3D = true;
    }
  }
}

// Gibt den Bus frei, falls das Display nach einem Reset mitten in einer
// Übertragung SDA noch auf Low hält: bis zu 9 Takte auf SCL, dann ein STOP.
// Open-Drain nachgebildet: Low = als Ausgang treiben, High = loslassen (Pull-up).
static void i2cBusRecover() {
  pinMode(PIN_SDA, INPUT_PULLUP);
  pinMode(PIN_SCL, INPUT_PULLUP);
  delayMicroseconds(10);
  if (digitalRead(PIN_SDA) == LOW) {
    Serial.println("[I2C]  SDA haengt auf Low, gebe Bus frei");
  }
  for (int i = 0; i < 9 && digitalRead(PIN_SDA) == LOW; i++) {
    pinMode(PIN_SCL, OUTPUT);
    digitalWrite(PIN_SCL, LOW);
    delayMicroseconds(5);
    pinMode(PIN_SCL, INPUT_PULLUP);
    delayMicroseconds(5);
  }
  pinMode(PIN_SDA, OUTPUT);                         // STOP: SDA Low -> High bei SCL High
  digitalWrite(PIN_SDA, LOW);
  delayMicroseconds(5);
  pinMode(PIN_SDA, INPUT_PULLUP);
  delayMicroseconds(5);
}

// ===================== Core 1: BMP280 / BME280 ========================
// Eigener Treiber statt Bibliothek: Er erkennt beide Chips an der ID und
// nutzt dieselben Kompensationsformeln wie das Bosch-Datenblatt.

// ==== BME MATH BEGIN ====  (Kompensationsformeln aus dem Bosch-Datenblatt, Integer-Variante)

struct BmeCalib {
  uint16_t T1;
  int16_t  T2, T3;
  uint16_t P1;
  int16_t  P2, P3, P4, P5, P6, P7, P8, P9;
  uint8_t  H1, H3;
  int16_t  H2, H4, H5;
  int8_t   H6;
};

static BmeCalib g_cal;
static int32_t  g_tFine;

// Temperatur in 0,01 °C
static int32_t bmeCompT(int32_t adc) {
  int32_t var1 = ((((adc >> 3) - ((int32_t)g_cal.T1 << 1))) * ((int32_t)g_cal.T2)) >> 11;
  int32_t var2 = (((((adc >> 4) - ((int32_t)g_cal.T1)) * ((adc >> 4) - ((int32_t)g_cal.T1))) >> 12) *
                  ((int32_t)g_cal.T3)) >> 14;
  g_tFine = var1 + var2;
  return (g_tFine * 5 + 128) >> 8;
}

// Druck in Pa * 256 (Q24.8), 0 bei ungültiger Kalibrierung
static uint32_t bmeCompP(int32_t adc) {
  int64_t var1 = ((int64_t)g_tFine) - 128000;
  int64_t var2 = var1 * var1 * (int64_t)g_cal.P6;
  var2 = var2 + ((var1 * (int64_t)g_cal.P5) << 17);
  var2 = var2 + (((int64_t)g_cal.P4) << 35);
  var1 = ((var1 * var1 * (int64_t)g_cal.P3) >> 8) + ((var1 * (int64_t)g_cal.P2) << 12);
  var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)g_cal.P1) >> 33;
  if (var1 == 0) {
    return 0;
  }
  int64_t p = 1048576 - adc;
  p = (((p << 31) - var2) * 3125) / var1;
  var1 = (((int64_t)g_cal.P9) * (p >> 13) * (p >> 13)) >> 25;
  var2 = (((int64_t)g_cal.P8) * p) >> 19;
  p = ((p + var1 + var2) >> 8) + (((int64_t)g_cal.P7) << 4);
  return (uint32_t)p;
}

// Relative Feuchte in %RH * 1024 (Q22.10), nur BME280
static uint32_t bmeCompH(int32_t adc) {
  int32_t v = g_tFine - ((int32_t)76800);
  v = (((((adc << 14) - (((int32_t)g_cal.H4) << 20) - (((int32_t)g_cal.H5) * v)) + ((int32_t)16384)) >> 15) *
       (((((((v * ((int32_t)g_cal.H6)) >> 10) * (((v * ((int32_t)g_cal.H3)) >> 11) + ((int32_t)32768))) >> 10) +
          ((int32_t)2097152)) * ((int32_t)g_cal.H2) + 8192) >> 14));
  v = v - (((((v >> 15) * (v >> 15)) >> 7) * ((int32_t)g_cal.H1)) >> 4);
  v = (v < 0) ? 0 : v;
  v = (v > 419430400) ? 419430400 : v;
  return (uint32_t)(v >> 12);
}

// Rohdaten-Bytes ab Register 0xF7 (6 bzw. 8 Bytes) in Werte umrechnen
static void bmeConvert(const uint8_t *b, bool withHum, float &tempC, float &pressPa, float &humPct) {
  int32_t adcP = ((int32_t)b[0] << 12) | ((int32_t)b[1] << 4) | (b[2] >> 4);
  int32_t adcT = ((int32_t)b[3] << 12) | ((int32_t)b[4] << 4) | (b[5] >> 4);
  tempC   = bmeCompT(adcT) / 100.0f;
  pressPa = bmeCompP(adcP) / 256.0f;
  humPct  = -1.0f;
  if (withHum) {
    int32_t adcH = ((int32_t)b[6] << 8) | b[7];
    humPct = bmeCompH(adcH) / 1024.0f;
  }
}

// ==== BME MATH END ====

static const uint8_t CHIP_ID_BMP280 = 0x58;
static const uint8_t CHIP_ID_BME280 = 0x60;
static uint8_t g_bmeAddr = 0;                      // 0 = kein Sensor
static bool    g_bmeHum  = false;

static bool bmeWriteReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(g_bmeAddr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

static bool bmeReadRegs(uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(g_bmeAddr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom(g_bmeAddr, n) != n) {
    return false;
  }
  for (size_t i = 0; i < n; i++) {
    buf[i] = (uint8_t)Wire.read();
  }
  return true;
}

static uint16_t le16(const uint8_t *p) {
  return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

// Sucht den Sensor auf 0x76 und 0x77, liest die Kalibrierung und startet den Messbetrieb.
static bool bmeBegin(bool verbose) {
  static const uint8_t ADDRS[2] = { 0x76, 0x77 };
  for (uint8_t addr : ADDRS) {
    g_bmeAddr = addr;
    uint8_t id = 0;
    if (!bmeReadRegs(0xD0, &id, 1)) {
      continue;
    }
    if (id != CHIP_ID_BMP280 && id != CHIP_ID_BME280) {
      if (verbose) {
        Serial.printf("[SENS] 0x%02X: unbekannte Chip-ID 0x%02X\n", addr, id);
      }
      continue;
    }
    g_bmeHum = (id == CHIP_ID_BME280);

    bmeWriteReg(0xE0, 0xB6);                       // Soft-Reset
    delay(5);
    for (int i = 0; i < 20; i++) {                 // warten, bis die Kalibrierung geladen ist
      uint8_t st = 1;
      if (bmeReadRegs(0xF3, &st, 1) && !(st & 0x01)) {
        break;
      }
      delay(2);
    }

    uint8_t c[24];
    if (!bmeReadRegs(0x88, c, sizeof c)) {
      continue;
    }
    g_cal.T1 = le16(c + 0);
    g_cal.T2 = (int16_t)le16(c + 2);
    g_cal.T3 = (int16_t)le16(c + 4);
    g_cal.P1 = le16(c + 6);
    g_cal.P2 = (int16_t)le16(c + 8);
    g_cal.P3 = (int16_t)le16(c + 10);
    g_cal.P4 = (int16_t)le16(c + 12);
    g_cal.P5 = (int16_t)le16(c + 14);
    g_cal.P6 = (int16_t)le16(c + 16);
    g_cal.P7 = (int16_t)le16(c + 18);
    g_cal.P8 = (int16_t)le16(c + 20);
    g_cal.P9 = (int16_t)le16(c + 22);

    if (g_bmeHum) {
      uint8_t h1 = 0;
      uint8_t h[7];
      if (!bmeReadRegs(0xA1, &h1, 1) || !bmeReadRegs(0xE1, h, sizeof h)) {
        continue;
      }
      g_cal.H1 = h1;
      g_cal.H2 = (int16_t)le16(h + 0);
      g_cal.H3 = h[2];
      g_cal.H4 = (int16_t)((int16_t)(int8_t)h[3] * 16 | (h[4] & 0x0F));
      g_cal.H5 = (int16_t)((int16_t)(int8_t)h[5] * 16 | (h[4] >> 4));
      g_cal.H6 = (int8_t)h[6];
      bmeWriteReg(0xF2, 0x01);                     // Feuchte 1x (wirkt erst mit ctrl_meas)
    }
    bmeWriteReg(0xF5, 0x90);                       // Standby 500 ms, IIR-Filter 16
    bmeWriteReg(0xF4, 0x57);                       // Temperatur 2x, Druck 16x, Normalbetrieb
    Serial.printf("[SENS] %s auf 0x%02X gefunden\n", g_bmeHum ? "BME280 (mit Feuchte)" : "BMP280 (ohne Feuchte)", addr);
    return true;
  }
  g_bmeAddr = 0;
  if (verbose) {
    Serial.println("[SENS] kein BMP280/BME280 auf 0x76/0x77");
  }
  return false;
}

static void bmeMeasure(Climate &c) {
  uint8_t b[8];
  if (!bmeReadRegs(0xF7, b, g_bmeHum ? 8 : 6)) {
    c.present = false;                             // Sensor weg: später neu suchen
    c.valid   = false;
    g_bmeAddr = 0;
    return;
  }
  if (b[0] == 0x80 && b[1] == 0x00 && (b[2] >> 4) == 0) {
    c.valid = false;                               // Rücksetzwert: noch keine Messung fertig
    return;
  }
  float t, p, h;
  bmeConvert(b, g_bmeHum, t, p, h);
  if (ALTITUDE_M > 0.0f) {
    p = p / powf(1.0f - ALTITUDE_M / 44330.0f, 5.255f);
  }
  c.present  = true;
  c.valid    = true;
  c.hasHum   = g_bmeHum;
  c.tempC    = t + TEMP_OFFSET_C;
  c.pressHpa = p / 100.0f;
  c.humPct   = h;
}

// ======================== Core 1: Drehgeber ===========================
// Quadratur-Auswertung per Interrupt. Die Tabelle lässt nur gültige
// Gray-Code-Übergänge zählen; Prellen erzeugt +1/-1-Paare, die sich aufheben.

static volatile int32_t g_encCount = 0;
static volatile uint8_t g_encState = 0;

static void encIsr() {
  static const int8_t STEP[16] = { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };
  uint32_t in = gpio_get_all();
  uint8_t  s  = (uint8_t)((((in >> ENC_CLK) & 1u) << 1) | ((in >> ENC_DT) & 1u));
  g_encCount = g_encCount + STEP[(g_encState << 2) | s];
  g_encState = s;
}

static void encBegin() {
  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT,  INPUT_PULLUP);
  pinMode(ENC_SW,  INPUT_PULLUP);
  g_encState = (uint8_t)((digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT));
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), encIsr, CHANGE);   // Interrupt läuft auf Core 1
  attachInterrupt(digitalPinToInterrupt(ENC_DT),  encIsr, CHANGE);
}

// Liefert die Rasten seit dem letzten Aufruf. Erst eine volle Raste zählt,
// kleines Zittern um die Rastposition nicht.
static int encTakeDetents() {
  static int32_t ref = 0;
  int32_t c = ENC_REVERSE ? -g_encCount : g_encCount;
  int detents = 0;
  while (c - ref >= ENC_STEPS_PER_DETENT) {
    ref += ENC_STEPS_PER_DETENT;
    detents++;
  }
  while (ref - c >= ENC_STEPS_PER_DETENT) {
    ref -= ENC_STEPS_PER_DETENT;
    detents--;
  }
  return detents;
}

// Taster entprellen und kurz/lang unterscheiden. "lang" kommt schon beim
// Halten (nach LONG_PRESS_MS), das spätere Loslassen zählt dann nicht mehr.
static void buttonPoll(uint32_t ms, bool &shortPress, bool &longPress) {
  static bool     raw       = false;
  static bool     stable    = false;
  static bool     longFired = false;
  static uint32_t changedMs = 0;
  static uint32_t downMs    = 0;

  shortPress = false;
  longPress  = false;
  bool r = (digitalRead(ENC_SW) == LOW);
  if (r != raw) {
    raw       = r;
    changedMs = ms;
  }
  if (raw != stable && ms - changedMs >= DEBOUNCE_MS) {
    stable = raw;
    if (stable) {
      downMs    = ms;
      longFired = false;
    } else if (!longFired) {
      shortPress = true;
    }
  }
  if (stable && !longFired && ms - downMs >= LONG_PRESS_MS) {
    longFired = true;
    longPress = true;
  }
}

// ======================== Core 1: Bedienung ===========================

static const uint32_t DOOR_OPEN_MS  = 700;
static const uint32_t DOOR_SHAKE_MS = 350;
static const Scr MENU_TARGET[MENU_COUNT] = { SCR_ADVENT, SCR_XCLOCK, SCR_WORLD, SCR_CLIMATE, SCR_SETTINGS };

static Scr      g_scr          = SCR_XCLOCK;
static Scr      g_lastContent  = SCR_XCLOCK;   // dorthin führt "Menü schließen"
static uint8_t  g_menuSel      = 1;
static uint8_t  g_setSel       = 0;
static uint8_t  g_setTop       = 0;
static uint8_t  g_confirmSel   = 0;
static DateEdit g_edit         = {};
static uint8_t  g_door         = 1;
static uint8_t  g_anim         = ANIM_NONE;
static uint32_t g_animStart    = 0;
static uint8_t  g_clockFace    = FACE_SNOW;      // Ansicht der Weihnachtsuhr
static uint8_t  g_savedFace    = FACE_SNOW;      // zuletzt gespeicherte Ansicht
static uint32_t g_faceToggleMs = 0;
static uint8_t  g_climView     = 0;
static char     g_toast[40]    = "";
static uint32_t g_toastUntil   = 0;
static uint32_t g_lastInputMs  = 0;

static uint8_t  g_wifiSel      = 0;
static uint8_t  g_listSel      = 0;
static uint8_t  g_listTop      = 0;
static TextEdit g_text         = {};
static char     g_pickSsid[33]  = "";
static bool     g_newFromScan  = false;       // Netz stammt aus der Suche (existiert also)
static bool     g_newOpen      = false;       // Netz ohne Passwort
static WifiScan g_scanView     = {};
static uint8_t  g_scanSeqSeen  = 0;
static uint8_t  g_connSel      = 0;
static bool     g_connBusy     = false;       // Verbindungsaufbau läuft, Ergebnis steht aus
static uint8_t  g_connId       = 0;           // Nummer des laufenden Verbindungsauftrags
static uint8_t  g_connResult   = WOP_IDLE;    // Ergebnis des letzten eigenen Auftrags (für die Anzeige)

static bool     g_advReady  = false;           // Kalenderstand von Core 0 übernommen
static uint32_t g_advMask   = 0;               // Bit 0 = Türchen 1 offen
static uint16_t g_advSeason = 0;               // Jahr, in dem die Türchen geöffnet wurden
static DoorPlay g_play      = {};              // Spiel (Türchen 12) und Lichterkette (Türchen 14)
static int      g_savedBest = 0;               // zuletzt gespeicherte Rekorde
static int      g_savedSlope = 0;

static Climate     g_climate = {};
static ClimateHist g_hist    = {};
static Snow        g_snow    = {};
static uint32_t    g_fireRng = 1;
static NewYear     g_newYear = {};
static uint8_t     g_surface[DISP_W];

static bool     g_worldReady   = false;        // Datei von Core 0 übernommen
static bool     g_worldOpen    = false;        // Bildschirm gerade betreten
static uint32_t g_worldSavedMs = 0;

static void showToast(const char *msg) {
  strncpy(g_toast, msg, sizeof g_toast - 1);
  g_toast[sizeof g_toast - 1] = '\0';
  g_toastUntil = millis() + 1800;
}

static void requestAdventSave() {
  UiLock lock;
  g_req.saveAdvent = true;
  g_req.advMask    = g_advMask;
  g_req.advSeason  = g_advSeason;
  g_req.gameBest   = (uint16_t)g_play.game.best;
  g_req.slopeBest  = (uint16_t)g_play.slope.best;
  g_req.clockFace  = g_clockFace;
}

static void enterAdvent(const struct tm *t) {
  int today = adventToday(t);
  g_door        = (uint8_t)(today > 0 ? today : 1);
  g_anim        = ANIM_NONE;
  g_scr         = SCR_ADVENT;
  g_lastContent = SCR_ADVENT;
}

static void enterScreen(Scr scr, const struct tm *t) {
  if (scr == SCR_ADVENT) {
    enterAdvent(t);
  } else if (scr == SCR_SETTINGS) {
    g_setSel = 0;
    g_setTop = 0;
    g_scr    = SCR_SETTINGS;
  } else {
    g_scr         = scr;
    g_lastContent = scr;
    g_worldOpen   = (scr == SCR_WORLD);
  }
}

static void openMenu() {
  g_menuSel = MENU_COUNT - 1;                      // aus Einstellungen & Co.: "Einstellungen" vorwählen
  for (uint8_t i = 0; i < MENU_COUNT; i++) {
    if (MENU_TARGET[i] == g_scr) {
      g_menuSel = i;
    }
  }
  g_anim = ANIM_NONE;
  g_scr  = SCR_MENU;
}

// Zurück zu dem Bildschirm, von dem aus das Menü geöffnet wurde
static void closeMenu() {
  g_scr       = g_lastContent;
  g_worldOpen = (g_scr == SCR_WORLD);
}

static void editBegin(const struct tm *t) {
  if (t) {
    g_edit.v[0] = (int16_t)t->tm_mday;
    g_edit.v[1] = (int16_t)(t->tm_mon + 1);
    g_edit.v[2] = (int16_t)(t->tm_year + 1900);
    g_edit.v[3] = (int16_t)t->tm_hour;
    g_edit.v[4] = (int16_t)t->tm_min;
  } else {                                         // Zeit unbekannt: 1. Dezember im Baujahr der Firmware
    g_edit.v[0] = 1;
    g_edit.v[1] = 12;
    g_edit.v[2] = (int16_t)clampi(atoi(__DATE__ + 7), 2024, 2099);
    g_edit.v[3] = 12;
    g_edit.v[4] = 0;
  }
  g_edit.field = 0;
}

static void editSave() {
  struct tm t = {};
  t.tm_mday  = g_edit.v[0];
  t.tm_mon   = g_edit.v[1] - 1;
  t.tm_year  = g_edit.v[2] - 1900;
  t.tm_hour  = g_edit.v[3];
  t.tm_min   = g_edit.v[4];
  t.tm_isdst = -1;                                 // Sommer-/Winterzeit selbst bestimmen
  time_t epoch = mktime(&t);
  {
    UiLock lock;
    g_req.setTime = true;
    g_req.epoch   = epoch;
  }
  showToast("Uhrzeit gestellt");
}

static void wifiStartScan() {
  {
    UiLock lock;
    g_req.wifiScan = true;
    g_ui.scanBusy  = true;                         // sofort "Suche" zeigen; Core 0 löscht es am Ende
    g_ui.scanPass  = 1;
  }
  g_listSel = 0;
  g_listTop = 0;
  g_scr     = SCR_WIFI_LIST;
}

static void wifiStartConnect(const char *pass) {
  g_connId++;                                      // neue Nummer: alte Ergebnisse gelten nicht mehr
  {
    UiLock lock;
    g_req.wifiConnect = true;
    g_req.connId      = g_connId;
    strncpy(g_req.wSsid, g_pickSsid, sizeof g_req.wSsid - 1);
    g_req.wSsid[sizeof g_req.wSsid - 1] = '\0';
    strncpy(g_req.wPass, pass, sizeof g_req.wPass - 1);
    g_req.wPass[sizeof g_req.wPass - 1] = '\0';
    g_ui.wifiOp      = WOP_CONNECTING;
    g_ui.wifiAttempt = 1;
  }
  g_connSel    = 0;
  g_connBusy   = true;
  g_connResult = WOP_CONNECTING;
  g_scr      = SCR_WIFI_CONN;
}

// OK in der Texteingabe
static void textDone() {
  if (g_text.purpose == TXT_SSID) {
    if (g_text.len == 0) {
      showToast("Name fehlt");
      return;
    }
    strncpy(g_pickSsid, g_text.buf, sizeof g_pickSsid - 1);
    g_pickSsid[sizeof g_pickSsid - 1] = '\0';
    g_newFromScan = false;
    g_newOpen     = false;
    textBegin(g_text, TXT_PASS);                   // weiter zum Passwort (leer = offenes Netz)
    return;
  }
  if (g_text.len == 0 && g_newFromScan && !g_newOpen) {
    showToast("Passwort fehlt");
    return;
  }
  if (g_text.len > 0 && g_text.len < 8) {
    showToast("Mind. 8 Zeichen");                  // WPA2 verlangt 8 bis 63 Zeichen
    return;
  }
  wifiStartConnect(g_text.buf);
}

static void settingsSelect(const struct tm *t) {
  switch (g_setSel) {
    case SET_DATETIME:
      editBegin(t);
      g_scr = SCR_DATEEDIT;
      break;
    case SET_SOURCE: {
      bool manual = !uiSnapshot().timeManual;
      {
        UiLock lock;
        g_req.setSource = true;
        g_req.manual    = manual;
      }
      showToast(manual ? "Zeit: von Hand" : "Zeit: Internet");
      break;
    }
    case SET_WIFI:
      g_wifiSel = 0;
      g_scr     = SCR_WIFI;
      break;
    case SET_RESET:
      g_confirmSel = 0;
      g_scr        = SCR_CONFIRM;
      break;
    case SET_INFO:
      g_scr = SCR_INFO;
      break;
    case SET_UPDATE: {
      UiLock lock;
      g_req.checkUpdate = true;
      g_ui.chkState     = CHK_RUNNING;             // sofort "läuft" zeigen
      break;
    }
    default:
      openMenu();
      break;
  }
}

static void adventPress(const struct tm *t, uint32_t ms) {
  int today = adventToday(t);
  if (!g_advReady || g_door > today) {             // noch nicht dran: Tür wackelt
    g_anim      = ANIM_SHAKE;
    g_animStart = ms;
    return;
  }
  uint32_t bit = 1u << (g_door - 1);
  if (g_advMask & bit) {
    return;                                        // schon offen, Überraschung ist zu sehen
  }
  g_advMask  |= bit;
  g_advSeason = (uint16_t)(t->tm_year + 1900);     // today > 0 -> t gültig
  requestAdventSave();
  g_anim      = ANIM_OPEN;
  g_animStart = ms;
}

// Eine neue Welt entsteht in ein paar Sekunden am Stück. Währenddessen ruft sie
// diese Funktion auf: Fortschritt zeigen und dem Watchdog melden, dass es weitergeht.
static void worldWait() {
  beat1();
  g_worldSavedMs = millis() - WORLD_SAVE_DIRTY_MS; // neue Welt: gleich danach sichern
  if (g_displayHold) {                             // Neustart steht bevor: Bus frei lassen
    g_displayHeld = true;
    return;
  }
  planetBild(u8g2.getBufferPtr());
  u8g2.sendBuffer();
}

// Zeitsperre: Der Planet geht erst ab WORLD_UNLOCK. Ohne Uhrzeit bleibt er zu,
// außer es gibt schon eine Welt: Dann war er bereits freigeschaltet.
static bool worldLocked(const struct tm *t) {
  if (!t) {
    return WORLD_UNLOCK != 0 && !planetVorhanden();
  }
  return dayNumber(*t) < WORLD_UNLOCK;
}

// Gesperrt: niemand kommt auf den Bildschirm, es wird nichts gerechnet. Eine Welt,
// die es trotzdem gibt, stammt vom Testen (Firmware 21, vorgestelltes Datum). Sie
// wird gelöscht, damit am 24.12. alles bei 100 v. Chr. beginnt. Aber nur, wenn die
// Uhrzeit aus dem Internet kommt: Ein von Hand falsch gestelltes Datum darf später
// keine echte Welt kosten.
static void worldHold(uint32_t ms) {
  static uint32_t sureMs = 0;                      // seit wann beides feststeht, 0 = noch nicht
  if (g_lastContent == SCR_WORLD) {
    g_lastContent = SCR_XCLOCK;
  }
  if (g_scr == SCR_WORLD) {
    g_scr = SCR_XCLOCK;
  }
  g_worldOpen = false;
  UiState s = uiSnapshot();
  if (!planetVorhanden() || !s.ntpOk || s.timeManual) {
    sureMs = 0;
    return;
  }
  if (sureMs == 0) {
    sureMs = ms | 1u;
  } else if (ms - sureMs >= WORLD_FORGET_MS && worldIo() == WIO_FREE) {
    planetVergessen();
    g_worldLen = 0;
    setWorldIo(WIO_SAVE);
  }
}

// Welt übernehmen, öffnen, weiterrechnen, sichern. Läuft in jedem Durchlauf von
// loop1(), auch wenn ein anderer Bildschirm zu sehen ist.
static PlanetEin worldService(const struct tm *t, time_t now, uint32_t ms) {
  PlanetEin e;
  e.ms     = ms;
  e.now    = t ? (double)now : 0;                  // 0: Uhrzeit unbekannt
  e.sensor = g_climate.valid;
  e.hPa    = g_climate.pressHpa;
  e.tempC  = g_climate.tempC;

  uint8_t io = worldIo();
  if (!g_worldReady) {
    if (io != WIO_LOADED) {
      return e;                                    // Core 0 liest noch
    }
    if (g_worldLen > 0) {
      planetLaden(g_worldBuf, g_worldLen);         // unbrauchbar: beim Öffnen entsteht eine neue Welt
    }
    setWorldIo(WIO_FREE);
    g_worldReady   = true;
    g_worldSavedMs = ms;
    io             = WIO_FREE;
  }
  if (worldLocked(t)) {
    worldHold(ms);
    return e;
  }
  if (g_worldOpen && g_scr == SCR_WORLD) {
    g_worldOpen = false;
    planetOeffnen(e, rp2040.hwrand32(), worldWait);
    e.ms = millis();
  }
  planetRechnen(e, g_scr == SCR_WORLD);

  uint32_t age   = e.ms - g_worldSavedMs;
  uint32_t dirty = (g_scr == SCR_WORLD) ? WORLD_SAVE_DIRTY_MS : WORLD_SAVE_LEAVE_MS;
  bool     due   = age >= WORLD_SAVE_MS || (planetGeaendert() && age >= dirty);
  if (io == WIO_FREE && due && planetVorhanden()) {
    g_worldLen = planetSave(g_worldBuf, sizeof g_worldBuf);
    if (g_worldLen > 0) {
      setWorldIo(WIO_SAVE);
    }
    g_worldSavedMs = e.ms;
  }
  return e;
}

static void uiInput(int det, bool shortPress, bool longPress, const struct tm *t, uint32_t ms) {
  g_lastInputMs = ms;
  if (longPress) {
    if (g_scr == SCR_MENU) {
      closeMenu();
    } else {
      openMenu();
    }
    return;
  }

  switch (g_scr) {
    case SCR_XCLOCK:
      if (det != 0 && ms - g_faceToggleMs > 400) { // eine Drehung = ein Wechsel, auch bei schnellem Drehen
        g_clockFace    = (uint8_t)((g_clockFace + (det > 0 ? 1 : FACE_COUNT - 1)) % FACE_COUNT);
        g_faceToggleMs = ms;
      }
      if (shortPress && g_clockFace == FACE_NEWYEAR && nyCanPress(t)) {
        nyPress(g_newYear, ms);
      } else if (shortPress) {
        enterAdvent(t);
      }
      break;

    case SCR_ADVENT: {
      if (g_anim == ANIM_OPEN) {
        break;                                     // Tür geht gerade auf
      }
      bool shown = doorOpen(g_advMask, g_door, adventToday(t));
      if (shown && g_door == 12) {                 // Spiel: Drehen lenkt, Drücken startet
        if (g_play.game.state == GAME_RUN) {
          gameStep(g_play.game, ms, det, false);
          break;                                   // während des Spiels kein Türchenwechsel
        }
        if (shortPress) {
          gameStep(g_play.game, ms, 0, true);
          break;
        }
      }
      if (shown && g_door == 19) {                 // Abfahrt: wie das Spiel hinter Türchen 12
        if (g_play.slope.state == GAME_RUN) {
          slopeStep(g_play.slope, ms, det, false);
          break;
        }
        if (shortPress) {
          slopeStep(g_play.slope, ms, 0, true);
          break;
        }
      }
      if (shown && g_door == 14 && shortPress) {   // Lichterkette: Drücken = nächstes Muster
        g_play.lightPat  = (uint8_t)((lightPattern(g_play, ms) + 1) % LIGHT_PATTERNS);
        g_play.lightBase = ms;
        break;
      }
      if (det != 0) {
        g_door = (uint8_t)clampi(g_door + det, 1, 24);
        g_anim = ANIM_NONE;
      }
      if (shortPress) {
        adventPress(t, ms);
      }
      break;
    }

    case SCR_CLIMATE:
      if (det != 0) {
        g_climView = (uint8_t)wrapRange(g_climView + det, 0, 2);
      }
      if (shortPress) {
        g_climView = (uint8_t)((g_climView + 1) % 3);
      }
      break;

    case SCR_WORLD:
      if (!g_worldReady || g_worldOpen) {
        break;                                     // Welt ist noch nicht da
      }
      if (det != 0) {
        planetDrehen(det);
      }
      if (shortPress) {
        planetDruecken(worldWait);
      }
      break;

    case SCR_MENU:
      if (det != 0) {
        g_menuSel = (uint8_t)clampi(g_menuSel + det, 0, MENU_COUNT - 1);
      }
      if (shortPress && g_menuSel == MENU_WORLD && worldLocked(t)) {
        char msg[32];
        int  days = t ? daysUntil(*t, WORLD_UNLOCK) : 0;
        if (t) {
          snprintf(msg, sizeof msg, "Noch %d %s", days, days == 1 ? "Tag" : "Tage");
        } else {
          snprintf(msg, sizeof msg, "Uhrzeit fehlt");
        }
        showToast(msg);
      } else if (shortPress) {
        enterScreen(MENU_TARGET[g_menuSel], t);
      }
      break;

    case SCR_SETTINGS:
      if (det != 0) {
        g_setSel = (uint8_t)clampi(g_setSel + det, 0, SET_COUNT - 1);
        if (g_setSel < g_setTop) {
          g_setTop = g_setSel;
        } else if (g_setSel >= g_setTop + SET_VISIBLE) {
          g_setTop = (uint8_t)(g_setSel - SET_VISIBLE + 1);
        }
      }
      if (shortPress) {
        settingsSelect(t);
      }
      break;

    case SCR_DATEEDIT:
      if (det != 0) {
        editStep(g_edit, det);
      }
      if (shortPress) {
        if (g_edit.field < 4) {
          g_edit.field++;
        } else {
          editSave();
          g_scr = SCR_SETTINGS;
        }
      }
      break;

    case SCR_CONFIRM:
      if (det != 0) {
        g_confirmSel = det > 0 ? 1 : 0;
      }
      if (shortPress) {
        if (g_confirmSel == 1) {
          g_advMask         = 0;
          g_advSeason       = 0;
          g_play.game.best  = 0;                   // Rekorde in den Spielen gehören zum Kalender
          g_play.slope.best = 0;
          g_savedBest       = 0;
          g_savedSlope      = 0;
          requestAdventSave();
          showToast("Alle Türchen zu");
        }
        g_scr = SCR_SETTINGS;
      }
      break;

    case SCR_INFO:
      if (shortPress) {
        g_scr = SCR_SETTINGS;
      }
      break;

    case SCR_WIFI:
      if (det != 0) {
        g_wifiSel = (uint8_t)clampi(g_wifiSel + det, 0, 2);
      }
      if (shortPress) {
        if (g_wifiSel == 0) {
          wifiStartScan();
        } else if (g_wifiSel == 1) {
          textBegin(g_text, TXT_SSID);
          g_scr = SCR_TEXT;
        } else {
          g_scr = SCR_SETTINGS;
        }
      }
      break;

    case SCR_WIFI_LIST: {
      if (uiSnapshot().scanBusy) {
        break;                                     // Suche läuft noch
      }
      int count   = g_scanView.count;
      int items   = count + 2;
      int visible = (count == 0) ? items : SET_VISIBLE;
      if (det != 0) {
        g_listSel = (uint8_t)clampi(g_listSel + det, 0, items - 1);
        if (g_listSel < g_listTop) {
          g_listTop = g_listSel;
        } else if (g_listSel >= g_listTop + visible) {
          g_listTop = (uint8_t)(g_listSel - visible + 1);
        }
      }
      if (shortPress) {
        if (g_listSel < count) {
          strncpy(g_pickSsid, g_scanView.ssid[g_listSel], sizeof g_pickSsid - 1);
          g_pickSsid[sizeof g_pickSsid - 1] = '\0';
          g_newFromScan = true;
          g_newOpen     = g_scanView.open[g_listSel];
          if (g_newOpen) {
            wifiStartConnect("");
          } else {
            textBegin(g_text, TXT_PASS);
            g_scr = SCR_TEXT;
          }
        } else if (g_listSel == count) {
          wifiStartScan();
        } else {
          g_scr = SCR_WIFI;
        }
      }
      break;
    }

    case SCR_TEXT:
      if (det != 0) {
        textStep(g_text, det);
      }
      if (shortPress && textPress(g_text) == TXT_DONE) {
        textDone();
      }
      break;

    case SCR_WIFI_CONN:
      if (g_connBusy) {
        break;                                     // Verbindungsaufbau läuft
      }
      if (det != 0) {
        g_connSel = det > 0 ? 1 : 0;
      }
      if (shortPress) {
        if (g_connSel == 1) {
          g_scr = SCR_WIFI;
        } else if (g_newFromScan && g_newOpen) {
          wifiStartConnect("");
        } else {
          g_scr = SCR_TEXT;                        // Passwort steht noch drin und lässt sich korrigieren
        }
      }
      break;
  }
}

// Ergebnisse von Core 0 aus dem WLAN-Menü übernehmen. Ein Verbindungsergebnis
// zählt nur, wenn es die Nummer des laufenden Auftrags trägt: Ein älteres
// Ergebnis (z. B. "fehlgeschlagen" vom ersten Versuch) gilt so nie als Antwort
// auf den neuen Versuch, auch nicht mit einem Schnappschuss von vor der Eingabe.
static void uiTakeResults(const UiState &s, uint32_t ms) {
  if (s.scanSeq != g_scanSeqSeen) {
    {
      UiLock lock;
      g_scanView = g_scan;
    }
    g_scanSeqSeen = s.scanSeq;
    g_listSel     = 0;                             // neue Liste: oben anfangen
    g_listTop     = 0;
    g_lastInputMs = ms;                            // Zeit zum Auswählen, auch nach langer Suche
  }
  if (g_connBusy && s.connDone == g_connId &&
      (s.wifiOp == WOP_OK || s.wifiOp == WOP_OK_NOSAVE || s.wifiOp == WOP_FAILED)) {
    g_connBusy    = false;
    g_connResult  = s.wifiOp;
    g_lastInputMs = ms;
    if (s.wifiOp == WOP_FAILED) {
      g_connSel = 0;
      if (g_scr != SCR_WIFI_CONN) {
        showToast("WLAN: keine Verbindung");
      }
    } else {
      showToast(s.wifiOp == WOP_OK ? "WLAN gespeichert" : "Nicht gespeichert!");
      if (g_scr == SCR_WIFI_CONN) {
        g_scr = SCR_SETTINGS;
      }
    }
  }
}

// Menüs schließen sich ohne Bedienung von selbst, aber nicht, solange ein
// Ergebnis aussteht (Verbinden, Suche).
static void uiTimeout(const UiState &s, uint32_t ms) {
  uint32_t timeout = (g_scr == SCR_TEXT) ? TEXT_TIMEOUT_MS : MENU_TIMEOUT_MS;
  if (g_scr >= SCR_MENU && !g_connBusy && !s.scanBusy && ms - g_lastInputMs > timeout) {
    if (g_lastContent != SCR_WORLD) {              // wer vom Planeten kam, kehrt dorthin zurück
      g_lastContent = SCR_XCLOCK;
    }
    closeMenu();
  }
}

// Kurz vor Neujahr wechselt die Weihnachtsuhr von selbst auf die Silvesteransicht,
// einmal pro Jahr: Wer danach weiterdreht, behält seine Wahl. Von einer anderen
// Ansicht aus nur, wenn sie 5 min niemand bedient hat. Menüs schließen sich vorher.
static void newYearSwitch(const struct tm *t, uint32_t ms) {
  int year = nySwitchYear(t);
  if (year == 0) {
    g_newYear.switchedYear = 0;                    // Fenster vorbei, auch nach einem Test mit gestelltem Datum
    return;
  }
  if (!g_advReady || g_newYear.switchedYear == year || g_scr >= SCR_MENU) {
    return;
  }
  if (g_scr != SCR_XCLOCK && ms - g_lastInputMs < NEWYEAR_IDLE_MS) {
    return;
  }
  g_newYear.switchedYear = year;
  g_scr          = SCR_XCLOCK;
  g_lastContent  = SCR_XCLOCK;
  g_anim         = ANIM_NONE;
  g_clockFace    = FACE_NEWYEAR;
  g_faceToggleMs = ms;
}

// Im Dezember eines späteren Jahres schließen sich alle Türchen, die Rekorde
// beginnen neu. Nur vorwärts: Wird das Datum versehentlich auf ein früheres
// Jahr gestellt, bleibt der Kalender, wie er ist.
static void adventRollover(const struct tm *t) {
  if (!g_advReady || !t || t->tm_mon != 11 || g_advMask == 0 || t->tm_year + 1900 <= (int)g_advSeason) {
    return;
  }
  g_advMask         = 0;
  g_advSeason       = (uint16_t)(t->tm_year + 1900);
  g_play.game.best  = 0;
  g_savedBest       = 0;
  g_play.slope.best = 0;
  g_savedSlope      = 0;
  requestAdventSave();
}

// Wie oft der Bildschirm neu gezeichnet wird (bei Bedienung sofort)
static uint32_t frameInterval(Scr scr) {
  switch (scr) {
    case SCR_XCLOCK:
    case SCR_ADVENT:
    case SCR_WORLD:   return 50;                   // Animationen, ca. 20 Bilder/s
    case SCR_CLIMATE: return 500;
    default:          return 200;
  }
}

// ============================ Core 1: Ablauf ==========================

void setup1() {
  bootCheck();
  beat1();
  setenv("TZ", TZ_INFO, 1);
  tzset();

  i2cBusRecover();
  Wire.setSDA(PIN_SDA);
  Wire.setSCL(PIN_SCL);
  Wire.setClock(I2C_CLOCK_HZ);
  // Core 0 hält diesen Kern bei jedem Flash-Schreibvorgang an (OTA-Download,
  // LittleFS). Ein Sektor-Löschen dauert bis zu einige 100 ms. Der Standard-
  // Timeout von 25 ms bricht dabei laufende Übertragungen ab und lässt den Bus
  // ohne Reset hängen -> eingefrorenes Display. Daher: länger warten und bei
  // einem Timeout den Bus zurücksetzen.
  Wire.setTimeout(1000, true);

  bool found3C, found3D;
  scanI2C(found3C, found3D);
  if (!found3C && found3D) {
    u8g2.setI2CAddress(0x3D << 1);
  }

  u8g2.setBusClock(I2C_CLOCK_HZ);
  u8g2.begin();
  u8g2.setContrast(160);
  u8g2.setFontMode(1);                             // Schrift transparent: nötig für schwarze Schrift auf weiß
  if (g_safeMode) {
    pinMode(ENC_SW, INPUT_PULLUP);                 // nur der Taster: lang drücken = Neustart
    return;                                        // kein Startbild, kein Sensor, kein Drehgeber
  }
  u8g2.clearBuffer();
  startScreen(u8g2);
  u8g2.sendBuffer();

  bmeBegin(true);                                  // I2C gehört Core 1: Sensor und Display hier
  encBegin();
  g_snow.rng = micros() | 1u;
  g_fireRng  = (micros() * 2654435761u) | 1u;
  delay(1500);                                     // Startbild stehen lassen
  encTakeDetents();                                // Drehungen während des Startbilds verwerfen
}

// Wartungsmodus: so wenig Code wie möglich. Zeigt den Stand der Update-Suche
// (bzw. den Fortschritt eines Updates); lang drücken startet normal neu.
static void safeLoop1() {
  static uint32_t lastFrameMs = 0;
  uint32_t ms = millis();
  bool shortPress, longPress;
  buttonPoll(ms, shortPress, longPress);
  UiState s = uiSnapshot();
  if (longPress && s.updState == UPD_NONE) {
    UiLock lock;
    g_req.reboot = true;
  }
  if (ms - lastFrameMs < 250) {
    delay(5);
    return;
  }
  lastFrameMs = ms;
  u8g2.clearBuffer();
  if (s.updState != UPD_NONE) {
    drawUpdateScreen(u8g2, s);
  } else {
    drawSafeMode(u8g2, s);
  }
  u8g2.sendBuffer();
}

void loop1() {
  static uint32_t lastFrameMs  = 0;
  static uint32_t lastAnimMs   = 0;
  static uint32_t lastSensorMs = 0;
  static uint32_t sensorTicks  = 0;
  static uint32_t lastHistMs   = 0;
  static bool     histStarted  = false;

  while (g_testHang1) {                            // Befehl "hang1": wie ein Fehler in der Anzeige
    delay(100);
  }
  beat1();                                         // Core 1 lebt (Watchdog)
  if (g_displayHold) {                             // Neustart steht bevor: Bus frei lassen
    g_displayHeld = true;
    delay(50);
    return;
  }
  if (g_safeMode) {
    safeLoop1();
    return;
  }

  // Zwei Lesungen schließen einen halb aktualisierten 64-Bit-Zeitwert aus,
  // falls Core 0 genau jetzt die Uhr stellt.
  time_t a   = time(nullptr);
  time_t now = time(nullptr);
  if (now < a || now - a > 1) {
    delay(2);
    return;
  }
  uint32_t  ms = millis();
  struct tm tmNow;
  const struct tm *t = nullptr;
  if (now >= VALID_EPOCH) {
    localtime_r(&now, &tmNow);
    t = &tmNow;
  }

  UiState s = uiSnapshot();

  // Kalenderstand einmal übernehmen; im Dezember eines neuen Jahres alle Türchen schließen
  if (!g_advReady && s.advLoaded) {
    g_advMask        = s.advMask;
    g_advSeason      = s.advSeason;
    g_play.game.best  = s.gameBest;
    g_savedBest       = s.gameBest;
    g_play.slope.best = s.slopeBest;
    g_savedSlope      = s.slopeBest;
    g_clockFace       = s.clockFace < FACE_COUNT ? s.clockFace : (uint8_t)FACE_SNOW;
    g_savedFace       = g_clockFace;
    g_advReady        = true;
  }
  adventRollover(t);

  // Bedienung
  int  det = encTakeDetents();
  bool shortPress, longPress;
  buttonPoll(ms, shortPress, longPress);
  bool updating = (s.updState != UPD_NONE);
  bool input    = !updating && (det != 0 || shortPress || longPress);
  if (input) {
    uiInput(det, shortPress, longPress, t, ms);
    s = uiSnapshot();                              // die Eingabe kann g_ui geändert haben (Suche, Verbinden)
  }
  uiTakeResults(s, ms);                            // Ergebnisse aus dem WLAN-Menü
  uiTimeout(s, ms);                                // Menüs schließen sich von selbst
  nyUpdate(g_newYear, t, ms);
  newYearSwitch(t, ms);                            // Silvester, kurz vor Mitternacht
  if (g_anim == ANIM_OPEN && ms - g_animStart >= DOOR_OPEN_MS) {
    g_anim = ANIM_NONE;
  }
  if (g_anim == ANIM_SHAKE && ms - g_animStart >= DOOR_SHAKE_MS) {
    g_anim = ANIM_NONE;
  }

  // Spiele hinter Türchen 12 und 19: laufen nur, solange sie zu sehen sind; neue Rekorde werden gespeichert
  bool onDoor = g_scr == SCR_ADVENT && g_anim != ANIM_OPEN && doorOpen(g_advMask, g_door, adventToday(t));
  if (onDoor && g_door == 12) {
    gameStep(g_play.game, ms, 0, false);
  } else if (g_play.game.state != GAME_START) {
    g_play.game.state = GAME_START;                // weg vom Türchen: beim nächsten Mal Startbild
  }
  if (onDoor && g_door == 19) {
    slopeStep(g_play.slope, ms, 0, false);
  } else if (g_play.slope.state != GAME_START) {
    g_play.slope.state = GAME_START;
  }
  if (g_advReady && (g_play.game.best != g_savedBest || g_play.slope.best != g_savedSlope)) {
    g_savedBest  = g_play.game.best;
    g_savedSlope = g_play.slope.best;
    requestAdventSave();
  }
  // Ansicht der Uhr erst speichern, wenn sie 3 s nicht mehr gewechselt hat (spart Schreibzugriffe)
  if (g_advReady && g_clockFace != g_savedFace && ms - g_faceToggleMs > 3000) {
    g_savedFace = g_clockFace;
    requestAdventSave();
  }

  // Sensor einmal pro Sekunde lesen; fehlt er, alle 5 s neu suchen
  if (ms - lastSensorMs >= 1000) {
    lastSensorMs = ms;
    sensorTicks++;
    if (g_bmeAddr == 0 && sensorTicks % 5 == 0) {
      g_climate.present = bmeBegin(false);
    }
    if (g_bmeAddr != 0) {
      bmeMeasure(g_climate);
    }
    // Verlauf: erster Wert nach 10 s (Filter eingeschwungen), dann alle 15 min
    if (g_climate.valid && ms > 10000 && (!histStarted || ms - lastHistMs >= HIST_INTERVAL_MS)) {
      histPush(g_hist, g_climate.tempC, g_climate.pressHpa);
      lastHistMs  = ms;
      histStarted = true;
    }
  }

  PlanetEin world = {};
  if (!updating) {
    world = worldService(t, now, ms);              // Kleiner Planet: rechnet auch im Hintergrund weiter
  }

  uint32_t interval = updating ? 150 : frameInterval(g_scr);
  if (!input && ms - lastFrameMs < interval) {
    delay(2);
    return;
  }
  lastFrameMs = ms;

  u8g2.clearBuffer();
  if (updating) {
    drawUpdateScreen(u8g2, s);
  } else {
    int today = adventToday(t);
    switch (g_scr) {
      case SCR_XCLOCK: {
        float dt = (ms - lastAnimMs) / 1000.0f;
        dt = (dt > 0.1f) ? 0.1f : dt;
        lastAnimMs = ms;
        snowSurface(g_surface, t ? snowLevel(*t) : 0.0f);
        if (g_clockFace == FACE_SNOW || !t) {
          snowStep(g_snow, g_surface, dt);
        }
        int badge = (g_advReady && today > 0 && !doorOpen(g_advMask, today, today)) ? today : 0;
        drawXmasClock(u8g2, t, s, g_clockFace, g_snow, g_fireRng, g_surface, g_newYear, badge, ms);
        break;
      }
      case SCR_ADVENT:
        drawAdventMini(u8g2, g_door, today, g_advMask);
        if (g_anim == ANIM_OPEN) {
          drawDoorOpening(u8g2, (ms - g_animStart) / (float)DOOR_OPEN_MS);
        } else if (doorOpen(g_advMask, g_door, today)) {
          drawSurprise(u8g2, g_door, ms, g_play);
        } else {
          char hint[40];
          int  shake = 0;
          if (g_anim == ANIM_SHAKE) {
            float p = (ms - g_animStart) / (float)DOOR_SHAKE_MS;
            shake = (int)lroundf(3.0f * sinf(p * 4.0f * K_PI) * (1.0f - p));
          }
          adventHint(hint, sizeof hint, g_door, today, t);
          drawAdventDoor(u8g2, g_door, t && t->tm_mon == 11 && t->tm_mday == g_door, shake, hint);
        }
        break;
      case SCR_CLIMATE:
        if (g_climView == 0) {
          drawClimateOverview(u8g2, g_climate, g_hist);
        } else {
          drawClimateGraph(u8g2, g_hist, g_climView == 2, g_climView);
        }
        break;
      case SCR_WORLD:
        if (planetVorhanden()) {
          planetZeichnen(world);
          planetBild(u8g2.getBufferPtr());
        }
        break;
      case SCR_MENU:
        drawMenu(u8g2, g_menuSel, worldLocked(t) ? WORLD_UNLOCK_TEXT : nullptr);
        break;
      case SCR_SETTINGS:
        drawSettings(u8g2, g_setSel, g_setTop, s);
        break;
      case SCR_DATEEDIT:
        drawDateEdit(u8g2, g_edit);
        break;
      case SCR_CONFIRM:
        drawConfirm(u8g2, g_confirmSel);
        break;
      case SCR_INFO:
        drawInfo(u8g2, s);
        break;
      case SCR_WIFI:
        drawWifiMenu(u8g2, g_wifiSel, s);
        break;
      case SCR_WIFI_LIST:
        drawWifiList(u8g2, g_scanView, g_listSel, g_listTop, s.scanBusy, s.scanPass, ms);
        break;
      case SCR_TEXT:
        drawTextEdit(u8g2, g_text, ms);
        break;
      case SCR_WIFI_CONN: {
        UiState sv = s;                            // Anzeige nach dem eigenen Auftrag, nicht nach g_ui
        sv.wifiOp  = g_connBusy ? (uint8_t)WOP_CONNECTING : g_connResult;
        drawWifiConnect(u8g2, sv, g_pickSsid, g_newFromScan, g_connSel, ms);
        break;
      }
    }
    if ((int32_t)(g_toastUntil - ms) > 0) {
      drawToast(u8g2, g_toast);
    }
  }
  u8g2.sendBuffer();
}
