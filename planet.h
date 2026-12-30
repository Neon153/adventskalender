// planet.h
// --------
// Kleiner Planet: eine Welt, die von allein lebt. Vier Orte wachsen von 100 v. Chr.
// bis heute, dazu Wetter, Jahreszeiten, Pflanzen und Tiere.
//
// Schnittstelle zum Sketch. Alles hier gehört Core 1 (Anzeige); das Speichern
// übernimmt Core 0 mit dem Abzug aus planetSave(). Kein Hardwarezugriff.
#pragma once
#include <stdint.h>
#include <stddef.h>

static const size_t PLANET_SAVE_MAX = 12288;                 // Platz für einen Abzug

struct PlanetEin {                           // was die Welt von außen erfährt
  uint32_t ms;                               // millis()
  double   now;                              // Uhrzeit in Sekunden seit 1970, 0 = unbekannt
  bool     sensor;                           // Messwerte gültig
  float    hPa, tempC;                       // Luftdruck und Temperatur
};

typedef void (*PlanetWarten)(void);          // zeigt das Bild und meldet dem Watchdog, dass es weitergeht

bool   planetVorhanden();                    // gibt es schon eine Welt?
bool   planetLaden(const uint8_t *buf, size_t n);            // false: unbrauchbar oder andere Version
size_t planetSave(uint8_t *buf, size_t max);                 // Abzug schreiben, liefert die Länge
void   planetVergessen();                    // Welt verwerfen, beim nächsten Öffnen entsteht eine neue
bool   planetGeaendert();                    // seit dem letzten Abzug hat jemand eingegriffen
void   planetOeffnen(const PlanetEin &e, uint32_t seed, PlanetWarten warten);    // Bildschirm betreten, erschafft beim ersten Mal die Welt
void   planetDrehen(int det);
void   planetDruecken(PlanetWarten warten);
void   planetRechnen(const PlanetEin &e, bool sichtbar);     // in jedem Durchlauf aufrufen, auch im Hintergrund
void   planetZeichnen(const PlanetEin &e);   // ein Bild rechnen
void   planetBild(uint8_t *tiles);           // fertiges Bild in den U8g2-Puffer (128 x 64, 8 Seiten)
