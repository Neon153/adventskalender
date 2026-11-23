/*
  adventskalender.ino
  -------------------
  Digitaler Adventskalender mit Weihnachtsuhr auf dem Raspberry Pi Pico 2 W.
  1,3"-OLED (SH1106, 128x64, I2C), BMP280/BME280, Drehgeber KY-040 mit Taster.
  Uhrzeit per NTP aus dem Internet oder von Hand gestellt, Updates per OTA.

  Bedienung (Drehgeber):
    lang drücken (0,6 s)  Menü öffnen. Im Menü: Menü wieder schließen.
    Menü                  drehen: auswählen, kurz drücken: öffnen
    Weihnachtsuhr         drehen: Schneefall <-> Kaminfeuer
                          kurz drücken: zum heutigen Türchen
    Adventskalender       drehen: Türchen wählen, kurz drücken: Türchen öffnen
    Temperatur            drehen oder drücken: Übersicht, Verlauf Temperatur,
                          Verlauf Luftdruck
    Einstellungen         Datum & Uhrzeit, Zeitquelle, Kalender zurücksetzen,
                          Info, Update suchen
  Nach dem Einschalten läuft die Weihnachtsuhr. Menü und Einstellungen kehren
  nach 60 s ohne Bedienung zur Weihnachtsuhr zurück.

  Adventskalender:
    Im Dezember ist Türchen N ab dem N. verfügbar (ab dem 24. alle). Geöffnete
    Türchen stehen im LittleFS (/advent.txt) und überleben Neustarts und
    Updates. Beginnt ein neuer Dezember, schließen sich alle Türchen von
    selbst. Die Überraschungen kommen in drawSurprise().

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
    Sketch per USB hochladen, seriellen Monitor öffnen (115200, "Neue Zeile"),
    "wifi" eingeben, SSID und Passwort eingeben. Befehle: "help".

  Verdrahtung (alle Module an 3V3, nicht an 5 V):
    OLED SH1106:      VCC->3V3(OUT) Pin 36, GND->Pin 38, SDA->GP4 Pin 6, SCL->GP5 Pin 7
    BMP280/BME280:    am selben I2C-Bus: VCC->3V3, GND, SDA->GP4, SCL->GP5
                      SDO an GND = Adresse 0x76, an 3V3 = 0x77 (wird automatisch erkannt)
    Drehgeber KY-040: +->3V3, GND, CLK->GP28 Pin 34, DT->GP27 Pin 32, SW->GP26 Pin 31

  Aufteilung auf die Kerne:
    Core 0: WLAN, SNTP, OTA, Dateisystem, serielle Befehle   (darf blockieren)
    Core 1: Display, Sensor, Drehgeber, Bedienung, I2C-Bus    (tickt immer weiter)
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

// ============================ Konfiguration ============================

// Vor JEDEM Release um 1 erhöhen. Der Release-Tag muss v<FW_VERSION> heißen.
// Muss größer sein als das neueste GitHub-Release, sonst holt sich der Pico
// nach 30 s das (ältere) Release zurück.
#define FW_VERSION 10

static const char *HOSTNAME = "pico2w-uhr";           // mDNS-Name, erscheint als Netzwerkport in der IDE

// GitHub-Repository für Internet-Updates ("" = Internet-Updates aus).
// Muss öffentlich sein: Release-Assets privater Repos brauchen einen Token,
// und der gehört nicht in eine Firmware.
#define UPDATE_REPO "Neon153/Pico2W-NTP-Uhr"
static const uint32_t UPDATE_INTERVAL_MS    = 6UL * 60UL * 60UL * 1000UL;   // alle 6 h
static const uint32_t UPDATE_FIRST_DELAY_MS = 30UL * 1000UL;                // 30 s nach WLAN-Verbindung

static const char *NTP_SERVER_1 = "de.pool.ntp.org";
static const char *NTP_SERVER_2 = "ptbtime1.ptb.de";
static const char *TZ_INFO      = "CET-1CEST,M3.5.0,M10.5.0/3";   // MEZ/MESZ

static const uint8_t  PIN_SDA = 4;
static const uint8_t  PIN_SCL = 5;
static const uint32_t I2C_CLOCK_HZ = 400000;
#define OLED_SSD1306 0                                    // 0 = SH1106 (1,3"), 1 = SSD1306

// Drehgeber (KY-040). Die Pins an deine Verdrahtung anpassen.
static const uint8_t  ENC_CLK = 28;
static const uint8_t  ENC_DT  = 27;
static const uint8_t  ENC_SW  = 26;                       // Taster: kurz = auswählen, lang = Menü
static const int      ENC_STEPS_PER_DETENT = 4;           // Flanken pro Raste; braucht es 2 Rasten pro Schritt: auf 2 setzen
static const bool     ENC_REVERSE = false;                // Drehrichtung umkehren
static const uint32_t LONG_PRESS_MS  = 600;               // ab hier gilt der Druck als lang
static const uint32_t DEBOUNCE_MS    = 25;
static const uint32_t MENU_TIMEOUT_MS = 60000;            // Menüs -> Weihnachtsuhr ohne Bedienung

// Höhe über Meeresspiegel in m. 0 = absoluter Luftdruck am Standort.
// Wetterberichte zeigen den auf Meereshöhe umgerechneten Druck; mit deiner
// Höhe hier sind die Werte vergleichbar (pro 100 m etwa 12 hPa Unterschied).
static const float    ALTITUDE_M = 0.0f;
// Korrektur der Temperatur in °C. Liegt der Sensor im Gehäuse nah am Pico,
// misst er zu warm: Wert mit einem Thermometer vergleichen, z. B. -1.5f.
static const float    TEMP_OFFSET_C = 0.0f;
static const uint32_t HIST_INTERVAL_MS = 15UL * 60UL * 1000UL;   // Verlauf: ein Wert alle 15 min, 96 Werte = 24 h

static const uint32_t WIFI_TIMEOUT_MS = 10000;
static const uint32_t WIFI_RETRY_MS   = 15000;
static const time_t   VALID_EPOCH     = 1700000000;      // ab hier gilt die Uhrzeit als gesetzt

// ======================================================================

static const bool  INTERNET_UPDATE = sizeof(UPDATE_REPO) > 1;
static const char *RELEASE_API_URL = "https://api.github.com/repos/" UPDATE_REPO "/releases/latest";
static const char *FIRMWARE_URL    = "https://github.com/" UPDATE_REPO "/releases/latest/download/firmware.bin";

static const char *CONFIG_PATH   = "/config.txt";
static const char *CONFIG_TMP    = "/config.tmp";
static const char *OTA_MARK_PATH = "/ota_target.txt";
static const char *ADVENT_PATH   = "/advent.txt";
static const char *ADVENT_TMP    = "/advent.tmp";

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

enum Scr : uint8_t { SCR_XCLOCK, SCR_ADVENT, SCR_CLIMATE, SCR_MENU, SCR_SETTINGS, SCR_DATEEDIT, SCR_CONFIRM, SCR_INFO };
enum SetItem : uint8_t { SET_DATETIME, SET_SOURCE, SET_RESET, SET_INFO, SET_UPDATE, SET_BACK, SET_COUNT };
enum Anim : uint8_t { ANIM_NONE, ANIM_OPEN, ANIM_SHAKE };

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
  bool     checkUpdate;    // sofort nach Update suchen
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

static void drawXmasClock(U8G2 &d, const struct tm *t, const UiState &s, bool fireMode,
                          const Snow &snow, uint32_t &fireRng, const uint8_t *surf,
                          int badgeDoor, uint32_t ms) {
  static const char *const DOTS[4] = { "", ".", "..", "..." };
  char buf[40];
  if (fireMode && t) {                             // ohne Uhrzeit braucht der Hinweistext den Platz
    drawFireplace(d, ms, fireRng);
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
      l1 = "WLAN einrichten (USB)";
      l2 = "oder Zeit von Hand";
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
  const uint8_t *fontHM = fireMode ? u8g2_font_logisoso20_tn : u8g2_font_logisoso26_tn;
  const uint8_t *fontS  = fireMode ? u8g2_font_helvB08_tf   : u8g2_font_logisoso16_tn;
  const int      BASE   = fireMode ? 31 : 40;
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

// Inhalt hinter Türchen "door". Zeichenfläche: x 0..127, y 7..63
// (darüber liegt die Kästchenleiste). ms läuft weiter, damit sind auch
// Animationen möglich; die Seite wird ca. 20-mal pro Sekunde neu gezeichnet.
static void drawSurprise(U8G2 &d, int door, uint32_t ms) {
  switch (door) {
    // Eigene Überraschungen hier einsetzen, z. B.:
    // case 1:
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

static const char *const MENU_LABEL[4] = { "Adventskalender", "Weihnachtsuhr", "Temperatur", "Einstellungen" };
static const char *const *const MENU_ICON[4] = { ICON_CAL, ICON_CLOCK, ICON_THERMO, ICON_GEAR };

static void drawMenu(U8G2 &d, int sel) {
  drawTitle(d, "Menü");
  d.setFont(u8g2_font_helvR08_tf);
  for (int i = 0; i < 4; i++) {
    int  y  = 15 + i * 12;
    bool on = (i == sel);
    if (on) {
      d.drawRBox(0, y, DISP_W, 12, 2);
      d.setDrawColor(0);
    }
    drawAscii(d, 3, y + 2, MENU_ICON[i], 9, 1);
    d.drawUTF8(17, y + 10, MENU_LABEL[i]);
    d.setDrawColor(1);
  }
}

static const char *const SET_LABEL[SET_COUNT] = {
  "Datum & Uhrzeit", "Zeitquelle", "Kalender zurücksetzen", "Info", "Update suchen", "Zurück"
};

static const char *settingValue(int item, const UiState &s) {
  if (item == SET_SOURCE) {
    return s.timeManual ? "Manuell" : "Internet";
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
      d.drawUTF8(DISP_W - 8 - (int)d.getUTF8Width(val), y + 10, val);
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
    snprintf(v, sizeof v, "USB-Befehl: wifi");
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

// ==== RENDER END ====

// ======================= Gemeinsamer Zustand ==========================

auto_init_mutex(g_uiMutex);
static UiState   g_ui  = {};
static UiRequest g_req = {};

// RAII-Sperre für g_ui und g_req. Bewusst kein Template: Der Prototyp-Generator
// der Arduino IDE 1.8 erzeugt für Templates in .ino-Dateien kaputte Prototypen.
struct UiLock {
  UiLock()  { mutex_enter_blocking(&g_uiMutex); }
  ~UiLock() { mutex_exit(&g_uiMutex); }
};

static UiState uiSnapshot() {
  mutex_enter_blocking(&g_uiMutex);
  UiState s = g_ui;
  mutex_exit(&g_uiMutex);
  return s;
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
static uint32_t g_attempts         = 0;
static bool     g_forceReconnect   = false;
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
  holdDisplay();
  LittleFS.end();
  rp2040.reboot();
}

static bool loadConfig() {
  g_cfg = Config();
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
  File f = LittleFS.open(CONFIG_TMP, "w");
  if (!f) {
    return false;
  }
  f.printf("ssid=%s\npass=%s\notapw=%s\n", g_cfg.ssid.c_str(), g_cfg.pass.c_str(), g_cfg.otaPw.c_str());
  f.close();
  LittleFS.remove(CONFIG_PATH);
  return LittleFS.rename(CONFIG_TMP, CONFIG_PATH);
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
static void loadAdvent(uint32_t &mask, uint16_t &season) {
  mask   = 0;
  season = 0;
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
    }
  }
  f.close();
}

static bool saveAdvent(uint32_t mask, uint16_t season) {
  File f = LittleFS.open(ADVENT_TMP, "w");
  if (!f) {
    return false;
  }
  f.printf("season=%u\nmask=%lu\n", (unsigned)season, (unsigned long)mask);
  f.close();
  LittleFS.remove(ADVENT_PATH);
  return LittleFS.rename(ADVENT_TMP, ADVENT_PATH);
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

static void connectWifi() {
  g_attempts++;
  {
    UiLock lock;
    g_ui.netState = NET_CONNECTING;
    g_ui.attempts = g_attempts;
  }
  Serial.printf("[WLAN] Verbinde mit \"%s\" (Versuch %lu)\n", g_cfg.ssid.c_str(), (unsigned long)g_attempts);

  if (g_cfg.pass.length()) {
    WiFi.begin(g_cfg.ssid.c_str(), g_cfg.pass.c_str());   // blockiert bis verbunden oder Timeout
  } else {
    WiFi.begin(g_cfg.ssid.c_str());                       // offenes Netz
  }

  if (WiFi.status() != WL_CONNECTED) {
    { UiLock lock; g_ui.netState = NET_DISCONNECTED; }
    Serial.printf("[WLAN] fehlgeschlagen (Status %d), neuer Versuch in %lu s\n",
                  WiFi.status(), (unsigned long)(WIFI_RETRY_MS / 1000));
  }
}

static void handleNetwork() {
  static bool     wasConnected = false;
  static bool     triedOnce    = false;
  static uint32_t lastAttempt  = 0;
  static uint32_t lastStats    = 0;

  if (g_cfg.ssid.length() == 0) {
    return;
  }

  bool connected = (WiFi.status() == WL_CONNECTED);

  if (connected && !wasConnected) {
    IPAddress ip = WiFi.localIP();
    Serial.printf("[WLAN] verbunden, IP %s, RSSI %ld dBm\n", ip.toString().c_str(), (long)WiFi.RSSI());
    if (!g_manualTime) {
      startSntp();
    }
    startLanOta();
    g_updCheckArmed = true;
    g_updCheckAt    = millis() + UPDATE_FIRST_DELAY_MS;
    {
      UiLock lock;
      g_ui.netState = NET_CONNECTED;
      for (int i = 0; i < 4; i++) {
        g_ui.ip[i] = ip[i];
      }
    }
  } else if (!connected && wasConnected) {
    Serial.println("[WLAN] Verbindung verloren");
    {
      UiLock lock;
      g_ui.netState = NET_DISCONNECTED;
      g_ui.ntpOk    = false;
    }
    lastAttempt = millis();
  }
  wasConnected = connected;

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
  } else if (g_forceReconnect || !triedOnce || (millis() - lastAttempt >= WIFI_RETRY_MS)) {
    triedOnce        = true;
    g_forceReconnect = false;
    connectWifi();
    lastAttempt = millis();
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
static bool downloadFirmware(int &err) {
  err = 0;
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
    err = code;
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
    UiLock lock;
    g_ui.updPercent = pct;
  });
  if (!Update.begin(len)) {
    err = Update.getError();
    Serial.printf("[OTA]  Update.begin fehlgeschlagen, Fehler %d\n", err);
    http.end();
    Update.onProgress(nullptr);
    return false;
  }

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
  err = Update.getError();
  Serial.printf("[OTA]  Signaturpruefung %s (Fehler %d)\n", ok ? "ok, Update bereitgestellt" : "FEHLGESCHLAGEN", err);
  Serial.flush();
  return ok;
}

static void checkInternetUpdate() {
  setCheckState(CHK_RUNNING);
  Serial.printf("[OTA]  Pruefe %s\n", RELEASE_API_URL);
  long remote = fetchRemoteVersion();
  if (remote <= 0) {
    Serial.println("[OTA]  keine gueltige Versionsnummer erhalten");
    setCheckState(CHK_FAILED);
    return;
  }
  Serial.printf("[OTA]  installiert v%d, verfuegbar v%ld\n", FW_VERSION, remote);
  if (remote <= FW_VERSION) {
    setCheckState(CHK_LATEST);
    return;
  }
  if ((uint32_t)remote == g_blockedVersion) {
    Serial.printf("[OTA]  v%ld uebersprungen (lieferte nach letztem Update falsche FW_VERSION)\n", remote);
    setCheckState(CHK_FAILED);
    return;
  }

  Serial.printf("[OTA]  Lade %s\n", FIRMWARE_URL);
  {
    UiLock lock;
    g_ui.updState    = UPD_RUNNING;
    g_ui.updInternet = true;
    g_ui.updPercent  = 0;
  }

  int err = 0;
  if (downloadFirmware(err)) {
    Serial.println("[OTA]  Neustart, der Bootloader kopiert jetzt die neue Firmware (ca. 10 s)");
    Serial.flush();
    writeOtaMark((uint32_t)remote);                // erst jetzt: Stromausfall beim Download blockiert nichts
    { UiLock lock; g_ui.updState = UPD_DONE; }
    delay(1500);                                   // Display zeigt "Neustart..."
    safeReboot();
  }

  Serial.printf("[OTA]  Update fehlgeschlagen, Fehler %d\n", err);
  setCheckState(CHK_FAILED);
  markUpdateFailed(err);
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
    return;                                        // wird beim nächsten Verbinden neu angesetzt
  }
  g_updCheckAt = millis() + UPDATE_INTERVAL_MS;
  checkInternetUpdate();
}

// ================ Core 0: Aufträge aus der Bedienung ==================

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
    if (g_fsOk && saveAdvent(r.advMask, r.advSeason)) {
      Serial.printf("[ADV]  gespeichert: %d Tuerchen offen\n", __builtin_popcount(r.advMask));
    } else {
      Serial.println("[ADV]  FEHLER beim Speichern");
    }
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
                   "  reboot  Neustart"));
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
  Serial.begin(115200);
  {
    UiLock lock;
    g_ui.fwVersion = FW_VERSION;
    g_ui.netState  = NET_NO_CONFIG;
  }

  g_fsOk = LittleFS.begin();                       // formatiert beim allerersten Start automatisch
  uint32_t advMask   = 0;
  uint16_t advSeason = 0;
  if (g_fsOk) {
    loadConfig();
    checkOtaMark();
    loadAdvent(advMask, advSeason);
  }
  publishConfig();
  {
    UiLock lock;
    g_ui.fsOk      = g_fsOk;
    g_ui.advMask   = advMask;
    g_ui.advSeason = advSeason;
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
    { UiLock lock; g_ui.updPercent = pct; }
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("[OTA]  LAN-Upload fertig, Neustart");
    { UiLock lock; g_ui.updState = UPD_DONE; }
    delay(1000);
    holdDisplay();                                 // ArduinoOTA startet danach selbst neu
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
    Serial.println("Keine WLAN-Daten gespeichert. Eingabe: wifi");
  }
  Serial.printf("[ADV]  %d Tuerchen offen (Saison %u)\n", __builtin_popcount(advMask), (unsigned)advSeason);
  printHelp();
}

void loop() {
  handleSerial();
  handleUiRequests();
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
static const Scr MENU_TARGET[4] = { SCR_ADVENT, SCR_XCLOCK, SCR_CLIMATE, SCR_SETTINGS };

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
static bool     g_fireMode     = false;
static uint32_t g_fireToggleMs = 0;
static uint8_t  g_climView     = 0;
static char     g_toast[40]    = "";
static uint32_t g_toastUntil   = 0;
static uint32_t g_lastInputMs  = 0;

static bool     g_advReady  = false;           // Kalenderstand von Core 0 übernommen
static uint32_t g_advMask   = 0;               // Bit 0 = Türchen 1 offen
static uint16_t g_advSeason = 0;               // Jahr, in dem die Türchen geöffnet wurden

static Climate     g_climate = {};
static ClimateHist g_hist    = {};
static Snow        g_snow    = {};
static uint32_t    g_fireRng = 1;
static uint8_t     g_surface[DISP_W];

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
  }
}

static void openMenu() {
  g_menuSel = 3;                                   // aus Einstellungen & Co.: "Einstellungen" vorwählen
  for (uint8_t i = 0; i < 4; i++) {
    if (MENU_TARGET[i] == g_scr) {
      g_menuSel = i;
    }
  }
  g_anim = ANIM_NONE;
  g_scr  = SCR_MENU;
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

static void uiInput(int det, bool shortPress, bool longPress, const struct tm *t, uint32_t ms) {
  g_lastInputMs = ms;
  if (longPress) {
    if (g_scr == SCR_MENU) {
      g_scr = g_lastContent;
    } else {
      openMenu();
    }
    return;
  }

  switch (g_scr) {
    case SCR_XCLOCK:
      if (det != 0 && ms - g_fireToggleMs > 400) { // eine Drehung = ein Wechsel, auch bei schnellem Drehen
        g_fireMode     = !g_fireMode;
        g_fireToggleMs = ms;
      }
      if (shortPress) {
        enterAdvent(t);
      }
      break;

    case SCR_ADVENT:
      if (g_anim == ANIM_OPEN) {
        break;                                     // Tür geht gerade auf
      }
      if (det != 0) {
        g_door = (uint8_t)clampi(g_door + det, 1, 24);
        g_anim = ANIM_NONE;
      }
      if (shortPress) {
        adventPress(t, ms);
      }
      break;

    case SCR_CLIMATE:
      if (det != 0) {
        g_climView = (uint8_t)wrapRange(g_climView + det, 0, 2);
      }
      if (shortPress) {
        g_climView = (uint8_t)((g_climView + 1) % 3);
      }
      break;

    case SCR_MENU:
      if (det != 0) {
        g_menuSel = (uint8_t)clampi(g_menuSel + det, 0, 3);
      }
      if (shortPress) {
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
          g_advMask   = 0;
          g_advSeason = 0;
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
  }
}

// Wie oft der Bildschirm neu gezeichnet wird (bei Bedienung sofort)
static uint32_t frameInterval(Scr scr) {
  switch (scr) {
    case SCR_XCLOCK:
    case SCR_ADVENT:  return 50;                   // Animationen, ca. 20 Bilder/s
    case SCR_CLIMATE: return 500;
    default:          return 200;
  }
}

// ============================ Core 1: Ablauf ==========================

void setup1() {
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

void loop1() {
  static uint32_t lastFrameMs  = 0;
  static uint32_t lastAnimMs   = 0;
  static uint32_t lastSensorMs = 0;
  static uint32_t sensorTicks  = 0;
  static uint32_t lastHistMs   = 0;
  static bool     histStarted  = false;

  if (g_displayHold) {                             // Neustart steht bevor: Bus frei lassen
    g_displayHeld = true;
    delay(50);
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
    g_advMask   = s.advMask;
    g_advSeason = s.advSeason;
    g_advReady  = true;
  }
  if (g_advReady && t && t->tm_mon == 11 && g_advMask != 0 && g_advSeason != t->tm_year + 1900) {
    g_advMask   = 0;
    g_advSeason = (uint16_t)(t->tm_year + 1900);
    requestAdventSave();
  }

  // Bedienung
  int  det = encTakeDetents();
  bool shortPress, longPress;
  buttonPoll(ms, shortPress, longPress);
  bool updating = (s.updState != UPD_NONE);
  bool input    = !updating && (det != 0 || shortPress || longPress);
  if (input) {
    uiInput(det, shortPress, longPress, t, ms);
  }
  if (g_scr >= SCR_MENU && ms - g_lastInputMs > MENU_TIMEOUT_MS) {
    g_scr = SCR_XCLOCK;                            // Menüs schließen sich von selbst
    g_lastContent = SCR_XCLOCK;
  }
  if (g_anim == ANIM_OPEN && ms - g_animStart >= DOOR_OPEN_MS) {
    g_anim = ANIM_NONE;
  }
  if (g_anim == ANIM_SHAKE && ms - g_animStart >= DOOR_SHAKE_MS) {
    g_anim = ANIM_NONE;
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
        if (!g_fireMode || !t) {
          snowStep(g_snow, g_surface, dt);
        }
        int badge = (g_advReady && today > 0 && !doorOpen(g_advMask, today, today)) ? today : 0;
        drawXmasClock(u8g2, t, s, g_fireMode, g_snow, g_fireRng, g_surface, badge, ms);
        break;
      }
      case SCR_ADVENT:
        drawAdventMini(u8g2, g_door, today, g_advMask);
        if (g_anim == ANIM_OPEN) {
          drawDoorOpening(u8g2, (ms - g_animStart) / (float)DOOR_OPEN_MS);
        } else if (doorOpen(g_advMask, g_door, today)) {
          drawSurprise(u8g2, g_door, ms);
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
      case SCR_MENU:
        drawMenu(u8g2, g_menuSel);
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
    }
    if ((int32_t)(g_toastUntil - ms) > 0) {
      drawToast(u8g2, g_toast);
    }
  }
  u8g2.sendBuffer();
}
