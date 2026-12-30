// planet_kern.h
// -------------
// Kleiner Planet: gemeinsame Typen und Rechenhilfen der planet_*.cpp.
// Kein Hardwarezugriff, läuft genauso am PC (Test gegen den Simulator).
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <initializer_list>

#ifdef PLANET_DOUBLE                         // nur für den Vergleich mit dem Simulator am PC
typedef double real;
#else
typedef float real;
#endif

static const int  SW = 128, SH = 64;         // Display
static const int  N  = 80;                   // Felder rund um den Planeten, 20 Rasten = eine Knopfumdrehung = 20 Felder
static const real PI_  = (real)3.14159265358979f;
static const real STEP = 2 * PI_ / N;        // Winkel je Feld
static const real R0   = 288;                // Radius in Pixeln
static const real ARC  = R0 * STEP;          // Breite eines Felds in Pixeln (22,6)
static const real CX   = 64;

static inline real Sqrt(real x) { return std::sqrt(x); }
#ifdef PLANET_DOUBLE
static inline real Sin(real x) { return std::sin(x); }
static inline real Cos(real x) { return std::cos(x); }
static inline real Pow(real a, real b) { return std::pow(a, b); }
static inline real Exp(real x) { return std::exp(x); }
static inline real Atan2(real a, real b) { return std::atan2(a, b); }
#else
// Eigene Näherungen, auf rund sechs Stellen genau: Die Bibliothek rechnet intern mit 64 Bit
// und braucht dafür auf dem Pico ein Vielfaches der Zeit.
static inline real Sin(real x) {
  const real q = x * 0.318309886f; const int k = (int)(q + (q < 0 ? -0.5f : 0.5f)); const real r = (x - k * 3.140625f) - k * 9.67653589793e-4f, s = r * r;
  const real p = r + r * s * (-1.6666666e-1f + s * (8.3333310e-3f + s * (-1.9840874e-4f + s * 2.7525562e-6f))); return k & 1 ? -p : p;
}
static inline real Cos(real x) { return Sin(x + 1.570796327f); }
static inline real Exp2(real x) {
  if (x < -120) return 0; int k = (int)x; k -= (real)k > x; const real f = x - k; union { real f; uint32_t i; } u; u.i = (uint32_t)(k + 127) << 23;
  return u.f * (1 + f * (6.9315169e-1f + f * (2.4014077e-1f + f * (5.5863279e-2f + f * (8.9462137e-3f + f * 1.8942619e-3f)))));
}
static inline real Log2(real x) {
  union { real f; uint32_t i; } u; u.f = x; int e = (int)(u.i >> 23) - 127; u.i = (u.i & 0x7fffff) | 0x3f800000; if (u.f > 1.41421356f) { u.f *= 0.5f; e++; }
  const real t = (u.f - 1) / (u.f + 1), s = t * t; return e + t * (2.8853900818f + s * (9.6177023e-1f + s * (5.7780e-1f + s * 4.342e-1f)));
}
static inline real Pow(real a, real b) { return a <= 0 ? 0 : Exp2(b * Log2(a)); }
static inline real Exp(real x) { return Exp2(x * 1.442695041f); }
static inline real Atan2(real y, real x) {
  const real ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax; if (hi <= 0) return 0;
  const real t = lo / hi, s = t * t; real r = t * (9.9997726e-1f + s * (-3.3262347e-1f + s * (1.9354346e-1f + s * (-1.1642941e-1f + s * (5.2647351e-2f - s * 1.1719135e-2f)))));
  if (ay > ax) r = 1.570796327f - r; if (x < 0) r = 3.141592654f - r; return y < 0 ? -r : r;
}
#endif
#ifdef PLANET_DOUBLE
#define LOG2 std::log2
#else
#define LOG2 Log2
#endif
static inline real Abs(real x) { return std::fabs(x); }
static inline int  Flo(real x) { int i = (int)x; return i - ((real)i > x); }          // abrunden
static inline int  Cei(real x) { return -Flo(-x); }
static inline int  Rnd(real x) { return Flo(x + (real)0.5f); }                         // runden wie Math.round
static inline real Max(real a, real b) { return a > b ? a : b; }
static inline real Min(real a, real b) { return a < b ? a : b; }
static inline int  maxi(int a, int b) { return a > b ? a : b; }
static inline int  mini(int a, int b) { return a < b ? a : b; }
static inline real clamp(real v, real a, real b) { return v < a ? a : v > b ? b : v; }
static inline real mix(real a, real b, real t) { return a + (b - a) * t; }
static inline real smooth(real t) { return t * t * (3 - 2 * t); }
static inline real Sgn(real x) { return x > 0 ? 1 : x < 0 ? -1 : 0; }
static inline int  mod(int a, int n) { a %= n; return a < 0 ? a + n : a; }
static inline int  mo(int i) { return mod(i, N); }                                    // Feldnummer 0..79
static inline real modr(real a, real n) { real q = a - n * Flo(a / n); return q < 0 ? q + n : q >= n ? q - n : q; }
static inline real wrapN(real a) { return modr(a, N); }
// kürzester Abstand auf dem Ring in Feldern, -40..40
static inline real ringd(real a, real b) { real d = a - b; while (d > N / 2) d -= N; while (d <= -(N / 2)) d += N; return d; }

// Pseudozufall aus einer Zahl, 0 <= x < 1
static inline uint32_t hash32p(uint32_t n) { n = ((n ^ (n >> 15)) + 0x9e3779b9u) * 0x85ebca6bu; n = (n ^ (n >> 13)) * 0xc2b2ae35u; return n ^ (n >> 16); }
static inline real hash(int32_t n) {
#ifdef PLANET_DOUBLE
  return hash32p((uint32_t)n) / 4294967296.0f;
#else
  return (real)(hash32p((uint32_t)n) >> 8) * (real)5.9604644775390625e-8f;            // 24 Bit: wird nie zu 1 gerundet
#endif
}

struct P2 { real a, b; };
struct P3 { real a, b, c; };
typedef std::initializer_list<real> L1;
typedef std::initializer_list<P2>   L2;
typedef std::initializer_list<P3>   L3;

// ---------- Was auf einem Feld stehen kann. Bis K_MODERN sind es Wohnhäuser.
enum Kind : uint8_t {
  K_NONE, K_RUNDHUETTE, K_VILLA, K_LANGHAUS, K_FACHWERK, K_BUERGER, K_MIETSHAUS, K_SIEDLUNG, K_BLOCK, K_TRUEMMER, K_MODERN,
  K_STEINKREIS, K_RINGWALL, K_TEMPEL, K_TEMPELRUINE, K_AQUAEDUKT, K_KIRCHE, K_BURG, K_RUINE, K_MUEHLE, K_DOM, K_BRUNNEN,
  K_SCHLOSS, K_PARK, K_FABRIK, K_FERNSEHTURM, K_HOCHHAUS, K_GLASTURM, K_WINDRAD, K_SOLAR, K_MAST, K_RAKETE, K_COUNT
};
enum Pflanze : uint8_t { W_NONE, W_LEAF, W_FIR, W_CACTUS, W_BUSH };
enum Fund : uint8_t { R_SAURIER, R_AMPHORE, R_SCHWERT, R_TRUHE };
enum Fahrt : uint8_t { F_KARREN, F_REITER, F_KUTSCHE, F_DAMPFZUG, F_OLDTIMER, F_AUTO, F_ELOK, F_ICE, F_RAD,
                       F_GALEERE, F_LANGSCHIFF, F_KOGGE, F_KARAVELLE, F_DAMPFER, F_CONTAINER,
                       F_BALLON, F_ZEPPELIN, F_DOPPELDECKER, F_JET, F_NONE };

struct Bau {                                 // Haus oder Bauwerk
  uint8_t k;                                 // Kind, 0 = nichts
  bool    old, smoke;
  int8_t  f;                                 // gespiegelt
  int16_t v;                                 // Variante 0..996
  real    y, c;                              // Baujahr, Fertigstellung 0..1
};
struct Baum {
  uint8_t k;                                 // Pflanze, 0 = nichts
  bool    fall;
  real    s, leaf, bloss, fruit, hp, burn, stump, age, life;
};
struct Wolke  { int32_t id; real a, m, bolt; bool rain, snow; };
struct Schaf  { int32_t id; real a, e, age, wool, to; int8_t f; bool eat, go; };
struct Baer   { bool on, sleep, eat, go; int8_t f; real a, e, to, lone; };
struct Storch { bool on, bred; int8_t f; uint8_t i, chicks; };
struct Wal    { bool on; int16_t lo, hi; };
struct Turm   { bool on; uint8_t i; real built; };
struct Rest   { uint8_t k; int8_t f; real a; };              // Fund in der Erde
struct Ort {
  uint8_t id, name;                          // Name: Nummer in der Namensliste
  uint8_t c, nz, ns;                         // Mitte, Zahl der Felder in zone und slots
  uint8_t zone[12], slots[12];
  int16_t city;                              // Jahr des Stadtrechts
  real    pop, from, lead, luck, harv;
};
struct Ereignis { uint16_t id; int8_t i; uint8_t big; real y; char s[20]; };   // i = -1: kein Ort

static const int MAXC = 20, MAXS = 12, MAXR = 12, MAXE = 24;

// ---------- Die Welt. Wird so, wie sie ist, gespeichert: keine Zeiger, feste Größen.
struct Welt {
  int32_t  seed, rs;                         // Startwert, laufender Zufall
  double   t;                                // Uhrzeit der Welt, Sekunden seit 1970
  int32_t  jahr;                             // Kalenderjahr dazu, wechselt die Blumen
  int8_t   lev[N];                           // -1 Meer, 0 Ebene, 1 Hügel, 2 Berg, 3 Gipfel
  uint8_t  wald[N], field[N], rail[N];
  real     hpx[N], soil[N], snow[N], hum[N], heat[N], tm[N], T[N], grass[N], wet[N], bloom[N];
  Baum     wood[N];
  Bau      b[N];
  real     sea, level, ice;
  real     p, wind, wn, wuV, an, warm;       // Luftdruck, Wind, vom Benutzer gestellter Wind, Laune, Wärme der Hand
  double   wuT;                              // ... gilt bis (0 = aus)
  bool     pAuto, forst, clean, loft;
  Wolke    cl[MAXC];  uint8_t nc;
  Schaf    sh[MAXS];  uint8_t nsh;
  Baer     bear;
  Storch   stork;
  Wal      whale;
  Turm     tower;
  int32_t  cid, sid;
  // Geschichte
  real     year, ya;
  uint8_t  done, nt;
  int16_t  wmax;
  Ort      town[4];
  Rest     relic[MAXR]; uint8_t nr;
  Ereignis ev[MAXE];  uint8_t nev;           // ev[0] ist das neueste
  uint16_t chid;
};
extern Welt P;

// ---------- Was sich nur fürs Auge bewegt
struct Wagen { uint8_t k, n, turned; bool rail, hid, move; int8_t f; real a, v; };
struct Leute { uint8_t home; bool hoe, move; int16_t id; int8_t f; real a, to, t; };
struct Teil  { uint8_t k; real a, z, vz, r; };               // Blatt, Blüte, Apfel, Samen
enum { T_LEAF, T_PETAL, T_APPLE, T_SEED };
struct Tier  { real a; int8_t f; bool move, eat; };
struct Bild {                                // alles, was near() neben P braucht
  real  veil, fly;                           // Schleier vor den Sternen, Höhe der Rakete
  int   dy;                                  // Tag im Jahr
  bool  xmas, fire;
  Wagen car[3];  uint8_t ncar;
  Leute folk[10]; uint8_t nfolk;
  bool  shipOn;  uint8_t shipK; int8_t shipF; real shipA;
  bool  airOn;   uint8_t airK;  int8_t airF;  real airA, airZ;
  Tier  sheep[MAXS], bear;
  real  whaleA, whaleUp; int8_t whaleF;
  bool  sHome, sFly, sWalk; int8_t sF; real sA, sZ;          // Storch
  Teil  bit[32]; uint8_t nbit;
};
struct Gestirn { real el, az; };
struct Himmel  { Gestirn sun, moon; real ph; int noon; };

// ---------- planet_modell.cpp
void    born(int32_t seed, double now, void (*progress)(int));
void    natur(real h);                       // h Stunden
void    geschichte(real d);                  // d Jahre
real    yearRate(real y);                    // Jahre je Durchlauf der ganzen Geschichte
extern real TODAY;                           // heutiges Jahr mit Nachkommastellen
void    setToday(double now);
int     doy(double t);
Himmel  heaven(double t);
const char *nameOf(const Ort &t);
Ort    *townAt(real i, real r);
int     mainTown();
real    folkSum();
bool    war(real y);
void    yearName(char *s, size_t n, real y);
const char *actRain(int i);
const char *actSun(int i);
const char *actLand(int i, int d);
const char *actSeed(int i, bool &ok);
const char *actIdea(int i);
void    actWind(real v);
static inline bool sea(int i) { return P.lev[mo(i)] < 0; }
static inline bool isHouse(const Bau &b) { return b.k != K_NONE && b.k <= K_MODERN; }

// ---------- planet_bild.cpp
struct Kamera { real rot, cy, r; };
extern Kamera   cam;
extern uint8_t  fb[SW * SH];                 // ein Byte je Pixel
void    bildNah(const Bild &q, const Himmel &sky, real tv);
void    bildFern(const Himmel &sky, real tv, const char *year, const char *folk, const char *season, const char *temp);
void    bildKraefte(real sel, real tv, const Himmel &sky);
void    bildZeit(int sel, real tv);
void    bildNeu(int sel);
void    bildWarten(const char *title, int percent);
void    windLinien(real wind, real tv);
void    schild(const char *s);               // schwarze Schrift auf weißem Schild
void    pfeile(const char *s, int mode, real wind);    // mode 0 Land (tiefer/höher), 1 Wind
void    jahreszahl(const char *s);
real    solid(real a);                       // Höhe des Bodens in Pixeln
real    groundZ(real a);                     // ... mit Schnee
real    tall(real rot);                      // so weit rückt die Kamera für hohe Dinge nach oben
extern const char *const KRAFT[];
static const int NKRAFT = 9;
static const int NTEMPO = 4;
