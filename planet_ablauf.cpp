// planet_ablauf.cpp
// -----------------
// Kleiner Planet: Bedienung, Zeit, Regie, Speichern.
// Ein Knopf: Drehen dreht den Planeten, Drücken öffnet die Kräfte. Lässt man ihn in
// Ruhe, reist der Blick von selbst dorthin, wo gerade etwas passiert.
// Kein Hardwarezugriff.
#pragma GCC optimize ("O2")
#include "planet.h"
#include "planet_kern.h"
#include <stdio.h>
#include <time.h>

// ---------- Zeit
// Tempo 0: echte Uhrzeit und Jahreszeit, die ganze Geschichte dauert 30 Tage, auch wenn das Gerät aus ist.
// Tempo 1-3: Zeitraffer, läuft nur, solange die Welt zu sehen ist.
struct Tempo { real f, T; };                                            // Zeitraffer der Natur, Dauer der Geschichte in Sekunden
static const Tempo TEMPO[NTEMPO] = { { 1, 2592000 }, { 131490, 3600 }, { 262980, 900 }, { 350640, 300 } };
static const double DAY = 86400, YEAR_S = 31557600, CATCHUP_MAX = 400 * DAY;

enum Ansicht : uint8_t { A_NAH, A_KRAEFTE, A_LAND, A_WIND, A_FERN, A_ZEIT, A_NEU };
struct Gang { int32_t id; real o, to, t, la, off; int8_t f; bool move, on, seen; };       // Schaf oder Bär schlendert herum
static struct {
  Ansicht mode; real rot, selx, msgT, idle, t, wind, tour, clk, dark, next, flyT, stay, rk; int sel, zeit, neu; char msg[24], pend[24]; const Ort *town;
  uint16_t seen; int8_t cue;
  Gang  walk[MAXS], bearW;
  real  whX, whUp, whT; int8_t whF; bool whOn;
  uint8_t stS, stTo; real stT, stU, stA, stZ; int8_t stF; bool stOn;    // Storch: 0 Nest, 1 hinaus, 2 zu Fuß, 3 zurück
  real  shX, shA0, shA1; int shLo;
} V;
static Bild B;
static bool     g_exist = false, g_dirty = false;
static uint8_t  g_spd = 0;
static real     g_pMean = 0, g_tBase = 0;                               // Mittelwerte des Sensors
static double   g_now = 0, g_back = 0;                                  // Uhrzeit, Rückstand beim Aufholen (für den Balken)
static double   g_noClock = 0; static uint32_t g_noClockMs = 0;
static uint32_t g_lastMs = 0, g_frameMs = 0;

static uint32_t g_zuf = 2463534242u;                                    // Zufall nur fürs Auge
static real zuf() { g_zuf ^= g_zuf << 13; g_zuf ^= g_zuf >> 17; g_zuf ^= g_zuf << 5; return (real)(g_zuf >> 8) * (real)5.9604644775390625e-8f; }
static bool running() { return P.year < TODAY - .02f; }
static int  here() { return mo(Rnd(V.rot)); }
static void say(const char *m, real s = 2.8f) { snprintf(V.msg, sizeof V.msg, "%s", m); V.msgT = *m ? s : 0; }
static const char *const LAND[5] = { "Meer", "Ebene", "Hügel", "Berg", "Gipfel" };
static const char *const MON[12] = { "Jan", "Feb", "Mär", "Apr", "Mai", "Jun", "Jul", "Aug", "Sep", "Okt", "Nov", "Dez" };
static const char *windName(real v) { v = Abs(v); return v < .2f ? "windstill" : v < .7f ? "schwach" : v < 1.2f ? "mäßig" : "stark"; }

static void bringToNow() {                                              // Zeitraffer -> echte Uhr: Kalenderjahr zurückdrehen, der Rest wird nachgerechnet
  while (P.t > g_now) P.t -= YEAR_S;
  while (P.t < g_now - YEAR_S) P.t += YEAR_S;
  P.wuT = 0; g_back = 0;
}
static void resetView() {
  const uint16_t seen = V.seen; memset(&V, 0, sizeof V); V.seen = seen; V.idle = 20; V.next = 2; V.flyT = 9; V.clk = 11; V.cue = -1; V.stF = V.whF = 1; V.shLo = -1; memset(&B, 0, sizeof B);
  V.rot = cam.rot = P.town[mainTown()].c; cam.r = R0; cam.cy = R0 + 47;
}
static PlanetWarten g_warten = nullptr; static const char *g_wartenText = "";
static void progress(int percent) { bildWarten(g_wartenText, percent); if (g_warten) g_warten(); }
static void neueWelt(uint32_t seed) {
  g_wartenText = "Eine Welt entsteht"; progress(0); setToday(g_now); born((int32_t)(seed & 0x7fffffff), g_now, progress);
  g_exist = g_dirty = true; g_back = 0; V.seen = 0; resetView(); V.stay = 0;
}

// ---------- Speichern: die Welt, wie sie im Speicher steht, mit Kopf und Prüfsumme
struct Kopf { char magic[4]; uint16_t ver, spd; uint32_t size, crc; real pMean; uint32_t pad; };
static const uint16_t SAVE_VER = 1;
#ifndef PLANET_DOUBLE
static_assert(sizeof(Kopf) + sizeof(Welt) <= PLANET_SAVE_MAX, "Abzug passt nicht in den Puffer");
#endif
static uint32_t crc32(const uint8_t *p, size_t n) { uint32_t c = 0xffffffffu; while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1))); } return ~c; }
size_t planetSave(uint8_t *buf, size_t max) {
  const size_t n = sizeof(Kopf) + sizeof(Welt); if (!g_exist || max < n) return 0;
  Kopf k = { { 'K', 'P', 'L', 'A' }, SAVE_VER, g_spd, (uint32_t)sizeof(Welt), 0, g_pMean, 0 }; memcpy(buf + sizeof k, &P, sizeof P);
  k.crc = crc32(buf + sizeof k, sizeof P); memcpy(buf, &k, sizeof k); g_dirty = false; return n;
}
bool planetLaden(const uint8_t *buf, size_t n) {
  Kopf k; if (n != sizeof(Kopf) + sizeof(Welt)) return false; memcpy(&k, buf, sizeof k);
  if (memcmp(k.magic, "KPLA", 4) || k.ver != SAVE_VER || k.size != sizeof(Welt) || k.crc != crc32(buf + sizeof k, sizeof(Welt))) return false;
  memcpy(&P, buf + sizeof k, sizeof P); if (P.nt < 1 || P.nt > 4 || P.nc > MAXC || P.nsh > MAXS || P.nr > MAXR || P.nev > MAXE) return false;
  g_spd = k.spd < NTEMPO ? (uint8_t)k.spd : 0; g_pMean = k.pMean; g_exist = true; g_dirty = false; g_back = 0; V.seen = P.chid; resetView(); return true;
}
bool planetVorhanden() { return g_exist; }
void planetVergessen() { g_exist = g_dirty = false; g_spd = 0; g_back = 0; }
bool planetGeaendert() { return g_dirty; }

// ---------- Bedienung
void planetDrehen(int d) {
  V.idle = 0; V.tour = 0;
  switch (V.mode) {
    case A_KRAEFTE: V.sel += d; break;
    case A_LAND: { const char *m = actLand(here(), d > 0 ? 1 : -1); if (*m) say(m, 1.8f); else V.msgT = 0; g_dirty = true; break; }
    case A_WIND: V.wind = clamp(V.wind + d * .5f, -1.5f, 1.5f); actWind(V.wind); P.wind = mix(P.wind, V.wind, .7f); g_dirty = true; break;
    case A_ZEIT: V.zeit = V.zeit + d < 0 ? 0 : V.zeit + d >= NTEMPO ? NTEMPO - 1 : V.zeit + d; break;
    case A_NEU: V.neu = d > 0; break;
    default: V.rot += d; break;
  }
}
void planetDruecken(PlanetWarten warten) {
  V.idle = 0; V.tour = 0; const int i = here(); g_warten = warten;
  switch (V.mode) {
    case A_NAH: V.mode = A_KRAEFTE; V.sel = mod(V.sel, NKRAFT); V.selx = V.sel; return;
    case A_FERN: V.rot = Rnd(V.rot); V.mode = A_NAH; return;
    case A_LAND: case A_WIND: V.mode = A_NAH; return;
    case A_ZEIT:
      V.mode = A_NAH; if (V.zeit == g_spd) return;
      if (V.zeit == 0) bringToNow(); else if (g_spd == 0) { struct tm d; time_t s = (time_t)P.t; localtime_r(&s, &d); V.clk = d.tm_hour + d.tm_min / (real)60; }
      g_spd = (uint8_t)V.zeit; g_dirty = true; return;
    case A_NEU: V.mode = A_NAH; if (V.neu) neueWelt(hash32p((uint32_t)P.rs ^ g_zuf ^ (uint32_t)g_lastMs)); return;
    case A_KRAEFTE: break;
  }
  V.mode = A_NAH;
  switch (mod(V.sel, NKRAFT)) {
    case 0: say(actRain(i)); g_dirty = true; break;
    case 1: say(actSun(i)); g_dirty = true; break;
    case 2: V.mode = A_LAND; V.msgT = 0; break;
    case 3: { bool ok; const char *m = actSeed(i, ok); if (ok) { g_dirty = true; if (B.nbit < 32) B.bit[B.nbit++] = { T_SEED, (real)i, 44, -13, 0 }; } say(m, ok ? 4 : 2.8f); break; }
    case 4: V.mode = A_WIND; V.wind = clamp(Rnd(P.wind * 2) / (real)2, -1.5f, 1.5f); break;
    case 5: { const uint16_t id = P.chid; say(actIdea(i)); if (P.chid != id) { V.seen = P.chid; g_dirty = true; } break; }
    case 6: V.mode = A_FERN; break;
    case 7: V.mode = A_ZEIT; V.zeit = g_spd; break;
    default: V.mode = A_NEU; V.neu = 0; break;
  }
}

// ---------- Kleine Bewegungen fürs Auge, ohne Einfluss auf das Rechenmodell
static void wander(Gang &w, real dt, real range, real speed, bool still) {
  if (!w.on) { w.on = true; w.f = 1; w.t = 1 + zuf() * 3; w.o = w.to = w.off = 0; w.move = false; }
  w.t -= dt;
  if (w.move) { const real q = w.to - w.o; w.o += Sgn(q) * Min(Abs(q), speed * dt); if (Abs(q) < .01f) { w.move = false; w.t = 2.5f + zuf() * 5; } }
  else if (w.t < 0) { if (still) w.t = 3; else { w.to = (zuf() * 2 - 1) * range; w.f = w.to < w.o ? -1 : 1; w.move = true; } }
}
static bool steep(real a) { return P.lev[mo(Rnd(a))] > 1 || P.lev[mo(Flo(a))] > 1 || P.lev[mo(Cei(a))] > 1; }
static real gapOf(int k) { return k == F_KARREN ? 1.5f : k == F_DAMPFZUG ? 1.02f : k == F_ELOK ? 1.06f : k == F_ICE ? 1.05f : 1; }
// Was es im Jahr y auf der Straße, auf der Schiene, auf dem Wasser und in der Luft gab
static void setCar(Wagen &c, uint8_t k, real v, uint8_t n) { c.k = k; c.v = v; c.n = n; }
static void roadKind(Wagen &c, real y) {
  if (y > 375 && y < 480) return setCar(c, F_KARREN, .3f, 2);
  uint8_t k[8]; int n = 0; if (y < 1905) k[n++] = F_KARREN; if (y > -60 && y < 1900) k[n++] = F_REITER; if (y > 1650 && y < 1905) { k[n++] = F_KUTSCHE; k[n++] = F_KUTSCHE; }
  if (y > 1888) k[n++] = F_RAD; if (y > 1890 && y < 1955) { k[n++] = F_OLDTIMER; k[n++] = F_OLDTIMER; } if (y >= 1950) { k[n++] = F_AUTO; k[n++] = F_AUTO; k[n++] = F_AUTO; }
  const uint8_t q = k[(int)(zuf() * n)]; setCar(c, q, q == F_KARREN ? .3f : q == F_REITER ? .7f : q == F_KUTSCHE ? .75f : q == F_RAD ? .5f : q == F_OLDTIMER ? .9f : 1.4f, 0);
}
static void railKind(Wagen &c, real y) {
  if (y < 1935 || (y < 1958 && zuf() < .5f)) setCar(c, F_DAMPFZUG, 1.1f, 2); else if (y < 1958) setCar(c, F_ELOK, 1.5f, 2);
  else if (y < 1991 || zuf() >= .6f) setCar(c, F_ELOK, 1.7f, 3); else setCar(c, F_ICE, 2.6f, 4);
}
static uint8_t shipKind(real y) { return y > -50 && y < 420 ? F_GALEERE : y > 690 && y < 1100 ? F_LANGSCHIFF : y >= 1150 && y < 1480 ? F_KOGGE : y >= 1480 && y < 1845 ? F_KARAVELLE : y >= 1845 && y < 1966 ? F_DAMPFER : y >= 1966 ? F_CONTAINER : F_NONE; }
static uint8_t airKind(real y) {
  uint8_t k[8]; int n = 0; if (y >= 1783) k[n++] = F_BALLON; if (y > 1900 && y < 1938) { k[n++] = F_ZEPPELIN; k[n++] = F_ZEPPELIN; } if (y >= 1903 && y < 1950) { k[n++] = F_DOPPELDECKER; k[n++] = F_DOPPELDECKER; } if (y > 1952) { k[n++] = F_JET; k[n++] = F_JET; k[n++] = F_JET; }
  return n ? k[(int)(zuf() * n)] : (uint8_t)F_NONE;
}
static real airSpeed(int k) { return k == F_BALLON ? .22f : k == F_ZEPPELIN ? .4f : k == F_DOPPELDECKER ? .9f : 2; }

static void traffic(real dt, real dark) {
  const real y = P.year, cen = cam.rot, quiet = war(y) || (y > 2020.2f && y < 2021) ? 2.5f : 1; V.next -= dt;
  if (V.next < 0 && B.ncar < 2) {
    const int s = zuf() < .5f ? 1 : -1; const real a = wrapN(cen - s * 4.3f); const int i = mo(Rnd(a)); Wagen c; memset(&c, 0, sizeof c);
    c.rail = P.rail[i] && P.rail[mo(Rnd(cen))] && zuf() < .5f; if (c.rail) railKind(c, y); else roadKind(c, y);
    bool open = true; for (int q = 0; q < 5; q++) if (sea(i + s * q)) open = false; for (int j = 0; j < B.ncar; j++) if (B.car[j].f == s && Abs(ringd(B.car[j].a, a)) < 4) open = false;
    if (open) { c.a = a; c.f = (int8_t)s; c.move = true; B.car[B.ncar++] = c; }
    V.next = (y < 1000 ? 9 : y < 1850 ? 7 : y < 1950 ? 5 : 3.5f) * (.6f + zuf() * .9f) * quiet * (dark > .5f ? 1.6f : 1);
  }
  int n = 0;
  for (int j = 0; j < B.ncar; j++) {
    Wagen c = B.car[j]; const real nx = c.a + c.f * c.v * dt;
    if (sea(Rnd(nx + c.f * .8f)) || (c.rail && !P.rail[mo(Rnd(nx + c.f * .5f))])) { c.f = -c.f; c.turned++; if (c.n) c.a = wrapN(c.a + c.f * c.n * gapOf(c.k)); } else c.a = wrapN(nx);
    c.hid = steep(c.a) || (c.n > 0 && steep(c.a - c.f * c.n * gapOf(c.k)));
    if (Abs(ringd(c.a, cen)) < 5 + c.n * 1.1f && c.turned < 3 && !sea(Rnd(c.a))) B.car[n++] = c;
  }
  B.ncar = (uint8_t)n;
  // Menschen: gehen in ihrem Ort spazieren oder arbeiten auf dem Feld
  Leute f[10]; n = 0;
  for (int o = -4; o <= 4; o++) {
    const int i = mo(Rnd(cen) + o); const bool hoe = P.field[i] && dark < .4f && y < 1900 && P.tm[i] > 5;
    if (!hoe && !(isHouse(P.b[i]) && (dark < .5f || hash(i) < .3f) && hash(i * 3 + 1) < .8f)) continue;
    Leute w; bool old = false; for (int j = 0; j < B.nfolk; j++) if (B.folk[j].home == i && B.folk[j].hoe == hoe) { w = B.folk[j]; old = true; }
    if (!old) { memset(&w, 0, sizeof w); w.home = (uint8_t)i; w.hoe = hoe; w.id = (int16_t)(hash(i * 7 + 5) * 97); w.a = wrapN(i + (hash(i + 2) < .5f ? -.5f : .5f)); w.f = 1; w.t = 1 + zuf() * 3; }
    w.t -= dt;
    if (w.move) { const real q = ringd(w.to, w.a); w.f = q < 0 ? -1 : 1; w.a = wrapN(w.a + w.f * Min(Abs(q), dt * .24f)); if (Abs(q) < .02f) { w.move = false; w.t = 2 + zuf() * 5; } }
    else if (w.t < 0) { const real to = i + (zuf() * 2 - 1) * (w.hoe ? .4f : 1.1f); if (!sea(Rnd(to)) && P.lev[mo(Rnd(to))] < 2) { w.to = wrapN(to); w.move = true; } else w.t = 2; }
    f[n++] = w;
  }
  memcpy(B.folk, f, sizeof f); B.nfolk = (uint8_t)n;
  // Schiff: fährt auf dem Meer hin und her
  static const int8_t LOOK[7] = { 0, 1, -1, 2, -2, 3, -3 }; int at0 = -1; for (int j = 0; j < 7 && at0 < 0; j++) if (sea(Rnd(cen) + LOOK[j])) at0 = mo(Rnd(cen) + LOOK[j]);
  if (at0 >= 0 && P.ice < .4f) {
    int lo = at0, hi = at0; while (sea(lo - 1) && at0 - lo < N) lo--; while (sea(hi + 1) && hi - at0 < N) hi++;
    if (hi - lo >= 4 && (!B.shipOn || V.shLo != mo(lo))) { const uint8_t k = shipKind(y); B.shipOn = k != F_NONE; B.shipK = k; V.shX = mix(lo + 1, hi - 1, zuf()); V.shLo = mo(lo); V.shA0 = lo + 1; V.shA1 = hi - 1; B.shipF = zuf() < .5f ? 1 : -1; }
  }
  if (B.shipOn) {
    V.shX += B.shipF * dt * .3f; if (V.shX > V.shA1 || V.shX < V.shA0) { B.shipF = V.shX > V.shA1 ? -1 : 1; const uint8_t k = shipKind(y); if (k != F_NONE) B.shipK = k; else B.shipOn = false; }
    B.shipA = wrapN(V.shX); if (!sea(Rnd(V.shX)) || Abs(ringd(B.shipA, cen)) > 14) B.shipOn = false;
  }
  // Luft
  V.flyT -= dt;
  if (!B.airOn && V.flyT < 0) { const uint8_t k = airKind(y); const int s = zuf() < .5f ? 1 : -1; V.flyT = 12 + zuf() * 16; if (k != F_NONE && !(k == F_BALLON && dark > .3f)) { B.airOn = true; B.airK = k; B.airF = (int8_t)s; B.airA = wrapN(cen - s * 4.2f); B.airZ = 34 + zuf() * 6; } }
  if (B.airOn) { B.airA = wrapN(B.airA + B.airF * airSpeed(B.airK) * dt); if (Abs(ringd(B.airA, cen)) > 4.6f) B.airOn = false; }
}
static void addBit(uint8_t k, real a, real z, real vz, real r = 0) { if (B.nbit < 32) B.bit[B.nbit++] = { k, wrapN(a), z, vz, r }; }

static void picture(real dt, real dark) {                               // Bewegung für das nächste Bild
  B.dy = doy(P.t); traffic(dt, dark);
  int rk = -1; for (int i = 0; i < N; i++) if (P.b[i].k == K_RAKETE) rk = i;
  if (rk >= 0 && P.year > 1969.5f) V.rk = Min(V.rk + dt, 60); else V.rk = 0;
  B.fly = V.rk * V.rk * 5; B.xmas = P.year > 1840 && B.dy > 334;
  real veil = 0; for (int j = 0; j < P.nc; j++) { if (Abs(ringd(P.cl[j].a, cam.rot)) < 3) veil += P.cl[j].m; if (P.cl[j].bolt > 0) P.cl[j].bolt -= dt; } B.veil = clamp(veil / 2.4f, 0, 1);
  // Tiere halten Abstand voneinander und von Stämmen, damit nichts übereinander steht
  for (int j = 0; j < MAXS; j++) V.walk[j].seen = false;
  static Gang *who[MAXS]; for (int j = 0; j < P.nsh; j++) { Gang *g = nullptr; for (auto &w : V.walk) if (w.on && w.id == P.sh[j].id) g = &w; if (g) g->seen = true; who[j] = g; }
  for (auto &w : V.walk) if (!w.seen) w.on = false;
  for (int j = 0; j < P.nsh; j++) if (!who[j]) for (auto &w : V.walk) if (!w.on && !w.seen) { w.seen = true; w.id = P.sh[j].id; w.la = P.sh[j].a; who[j] = &w; break; }
  Gang *all[MAXS + 1]; real rad[MAXS + 1]; int na = 0; for (int j = 0; j < P.nsh; j++) if (who[j] && who[j]->on) { all[na] = who[j]; rad[na++] = .5f; }
  const bool bearUp = P.bear.on && !P.bear.sleep; if (!bearUp) V.bearW.on = false; else if (V.bearW.on) { all[na] = &V.bearW; rad[na++] = .75f; }
  for (int j = 0; j < na; j++) {
    Gang &w = *all[j]; const real me = w.la + w.o + w.off, r = rad[j]; real push = 0; if (Abs(ringd(me, cam.rot)) > 8) continue;
    auto avoid = [&](real q, real d) { const real g = ringd(me, q), n = r + d; if (Abs(g) < n) push += (g >= 0 ? 1 : -1) * (n - Abs(g)); };
    for (int o = -2; o <= 2; o++) { const int i = mo(Rnd(me) + o); if (P.wood[i].k && P.wood[i].s > .15f) avoid(i, .25f); if (P.tower.on && P.tower.i == i) avoid(i, .35f); if (P.b[i].k) avoid(i, .45f); }
    if (P.bear.on && P.bear.sleep) avoid(P.bear.a, .5f);
    for (int k = 0; k < na; k++) if (k != j) avoid(all[k]->la + all[k]->o + all[k]->off, rad[k] * .85f);
    w.off = clamp(w.off + clamp(push, -.6f, .6f) * dt * 1.6f, -1.3f, 1.3f); if (push == 0) w.off *= 1 - dt * .1f;
  }
  for (int j = 0; j < P.nsh; j++) {
    const Schaf &s = P.sh[j]; Tier &q = B.sheep[j]; Gang *w = who[j]; if (!w) { q = { s.a, s.f, false, false }; continue; }
    wander(*w, dt, .42f, .1f, dark > .9f); w->la = wrapN(w->la + ringd(s.a, w->la) * Min(1, dt * 3));
    const real a = wrapN(w->la + w->o + w->off); q.a = sea(Rnd(a)) ? s.a : a; q.f = s.go ? s.f : w->f; q.move = w->move; q.eat = !w->move && !s.go && s.eat && Sin(V.t * .5f + s.id) > -.3f;
  }
  if (bearUp) {
    Gang &w = V.bearW; if (!w.on) w.la = P.bear.a; wander(w, dt, .5f, .13f, dark > .9f); w.la = wrapN(w.la + ringd(P.bear.a, w.la) * Min(1, dt * 3));
    const real a = wrapN(w.la + w.o + w.off); B.bear.a = sea(Rnd(a)) ? P.bear.a : a; B.bear.f = P.bear.go ? P.bear.f : w.f; B.bear.move = w.move; B.bear.eat = !w.move && !P.bear.go && P.bear.eat;
  }
  if (P.whale.on) {
    const real lo = P.whale.lo + .4f, hi = P.whale.hi - .4f; if (!V.whOn || V.whX < lo - 1 || V.whX > hi + 1) { if (!V.whOn) { V.whOn = true; V.whF = 1; V.whUp = 0; V.whT = 5; } V.whX = (lo + hi) / 2; }
    V.whT -= dt; if (V.whT < -4.5f) V.whT = 6 + zuf() * 7;
    V.whUp += ((V.whT < 0 && P.ice < .35f ? 1 : 0) - V.whUp) * Min(1, dt * 2.2f);
    V.whX += V.whF * dt * .16f * (1 - V.whUp * .6f); if (V.whX > hi) V.whF = -1; if (V.whX < lo) V.whF = 1;
    B.whaleA = wrapN(V.whX); B.whaleF = V.whF; B.whaleUp = V.whUp;
  } else V.whOn = false;
  if (P.stork.on) {
    const int i = P.stork.i; const real top = solid(i) + 38; if (!V.stOn) { V.stOn = true; V.stS = 0; V.stT = 5; V.stA = i; V.stF = 1; } V.stT -= dt;
    if (V.stS == 0 && V.stT < 0) {
      if (dark < .1f) { static const int8_t O[4] = { -3, -2, 2, 3 }; uint8_t c[4]; int n = 0; for (int o : O) { const int j = mo(i + o); if (!sea(j) && P.lev[j] < 2 && !P.b[j].k) c[n++] = (uint8_t)j; } if (n) { V.stTo = c[(int)(zuf() * n)]; V.stS = 1; V.stU = 0; } else V.stT = 5; }
    }
    if (V.stS == 1 || V.stS == 3) { V.stU += dt / 4; const real u = Min(1, V.stU), k = V.stS == 1 ? u : 1 - u, q = ringd(V.stTo, i); V.stA = wrapN(i + q * k); V.stZ = mix(top, groundZ(V.stTo) + 2, smooth(k)) + Sin(k * PI_) * 8; V.stF = (q < 0) == (V.stS == 1) ? -1 : 1; if (u >= 1) { V.stT = 5 + zuf() * 5; V.stS = V.stS == 1 ? 2 : 0; } }
    else if (V.stS == 2 && V.stT < 0) { V.stS = 3; V.stU = 0; }
    B.sHome = V.stS == 0; B.sFly = V.stS == 1 || V.stS == 3; B.sWalk = V.stS == 2; B.sA = V.stA; B.sZ = V.stZ; B.sF = V.stF;
  } else { V.stOn = false; B.sHome = B.sFly = B.sWalk = false; }
  // Blätter, Blüten, Äpfel, Samen
  for (int o = -2; o <= 2; o++) {
    const int i = mo(Rnd(cam.rot) + o); const Baum &w = P.wood[i]; if (w.k != W_LEAF || w.stump > 0 || B.nbit > 26) continue;
    const real z = groundZ(i) + 24 * (.36f + .74f * w.s), a = i + (zuf() - .5f) * .7f;
    if (w.fall && w.leaf > .04f && w.leaf < .97f && zuf() < dt * 1.3f) addBit(T_LEAF, a, z, -6 - zuf() * 4, zuf() * 3);
    if (w.bloss > .4f && zuf() < dt * .5f) addBit(T_PETAL, a, z, -4);
    if (w.fall && w.fruit > .15f && zuf() < dt * .12f) addBit(T_APPLE, a, z, -26);
  }
  int n = 0;
  for (int j = 0; j < B.nbit; j++) {
    Teil b = B.bit[j]; b.z += b.vz * dt; if (b.k != T_APPLE) b.a = wrapN(b.a + (P.wind * .09f + (b.k == T_SEED ? 0 : Sin(V.t * 2 + b.z) * .06f)) * dt * (b.k == T_SEED ? .2f : 1)); if (b.k == T_LEAF) b.r += dt * 3;
    if (b.z > (sea(Rnd(b.a)) ? -2 : groundZ(b.a) + (b.k == T_APPLE ? 1 : 0))) B.bit[n++] = b;
  }
  B.nbit = (uint8_t)n;
}

// ---------- Regie: der Blick reist zu den Ereignissen
static void director(real dt) {
  V.stay -= dt; if (!P.nev || P.ev[0].id == V.seen) return;
  int hot = -1, fresh = 0; for (int k = 0; k < P.nev && P.ev[k].id != V.seen; k++) { fresh++; if (hot < 0 && P.ev[k].big) hot = k; } if (hot < 0) hot = 0;
  const Ereignis e = P.ev[hot]; if (V.stay > 0 && !e.big && fresh < 4) return;
  V.seen = P.ev[0].id; if (V.mode != A_NAH) return;
  const bool watching = V.idle > 10;
  if (watching) { const int i = e.i >= 0 ? e.i : townAt(V.rot, 3) ? -1 : P.town[mainTown()].c; if (i >= 0) V.rot += Rnd(ringd(i, V.rot)); V.stay = 5; V.tour = 0; }
  if (watching || e.i < 0 || Abs(ringd(e.i, V.rot)) < 4) {
    memcpy(V.pend, e.s, sizeof e.s); V.town = townAt(V.rot, 3); const int y = Flo(e.y + .5f);
    V.cue = !strcmp(e.s, "Erstes Auto") ? F_OLDTIMER : !strcmp(e.s, "Erster Ballon") ? F_BALLON : !strcmp(e.s, "Flugzeug") ? F_DOPPELDECKER : !strcmp(e.s, "Völkerwanderung") && y > 370 ? F_KARREN : -1;
  }
}
static void scene(real dt) {                                            // Kamera, Meldungen, Rundgang
  V.t += dt; if (V.t > 7200) V.t -= 7200;                               // klein halten, sonst ruckeln die Bewegungen
  V.idle += dt; if (V.msgT > 0) V.msgT -= dt;
  if (V.mode != A_NAH && V.mode != A_FERN && V.idle > 25) V.mode = A_NAH;
  director(dt);
  if (V.mode == A_NAH && V.idle > 25 && V.stay < 0) {                   // wandert von selbst weiter, schont das OLED
    V.tour += dt; if (V.tour > (g_spd ? 9 : 14)) {
      V.tour = 0; V.rot += 1; if (zuf() < .3f) { uint8_t c[4]; int n = 0; for (int k = 0; k < P.nt; k++) if (P.town[k].pop > 0 && Abs(ringd(P.town[k].c, V.rot)) > 5) c[n++] = P.town[k].c; if (n) V.rot += Rnd(ringd(c[(int)(zuf() * n)], V.rot)); }
    }
  }
  if (V.mode == A_FERN) V.rot += dt * .5f;
  cam.rot += clamp((V.rot - cam.rot) * (1 - Exp(-dt * 9)), -dt * 22, dt * 22);
  if (V.rot >= N && cam.rot >= N) { V.rot -= N; cam.rot -= N; } else if (V.rot < 0 && cam.rot < 0) { V.rot += N; cam.rot += N; }
  if (V.pend[0] && Abs(V.rot - cam.rot) < .5f) {
    say(V.pend, 3.4f); V.pend[0] = 0; if (!strcmp(V.msg, "Zum Mond!")) { B.ncar = 0; V.next = 7; }
    if (V.cue >= 0) {
      const int k = V.cue, s = zuf() < .5f ? 1 : -1; V.cue = -1;
      if (k == F_BALLON || k == F_DOPPELDECKER) { B.airOn = true; B.airK = (uint8_t)k; B.airF = (int8_t)s; B.airA = wrapN(cam.rot - s * 3.4f); B.airZ = 36; }
      else { bool open = true; for (int q = 0; q < 4; q++) if (sea(Rnd(cam.rot) - s * q)) open = false; if (open) { Wagen &c = B.car[0]; memset(&c, 0, sizeof c); setCar(c, (uint8_t)k, k == F_KARREN ? .35f : .8f, k == F_KARREN ? 2 : 0); c.a = wrapN(cam.rot - s * 3.6f); c.f = (int8_t)s; c.move = true; B.ncar = 1; } }
    }
  }
  if (V.mode == A_NAH && V.idle > .5f && Abs(V.rot - cam.rot) < .1f) {    // wer selbst in einen Ort dreht, sieht dessen Namen
    const Ort *t = nullptr; for (int k = 0; k < P.nt && !t; k++) if (P.town[k].pop > 0 && Abs(ringd(V.rot, P.town[k].c)) < 3) t = &P.town[k];
    if (t != V.town) { V.town = t; if (t && V.msgT <= 0 && V.idle < 8) say(nameOf(*t), 2.4f); }
  }
  const real up = tall(V.rot); cam.cy += (R0 + 47 + (V.mode == A_LAND ? Max(4, up) : up) - cam.cy) * (1 - Exp(-dt * 6));
  V.selx += (V.sel - V.selx) * (1 - Exp(-dt * 11));
}

// ---------- Rechnen: hält die Welt auf dem Stand der Uhr
static void clockIn(const PlanetEin &e) {
  if (e.now > 0) { g_now = e.now; g_noClock = 0; }
  else { if (g_noClock == 0) { g_noClock = g_exist ? P.t : g_now > 0 ? g_now : (double)1798369200; g_noClockMs = e.ms; } g_now = g_noClock + (uint32_t)(e.ms - g_noClockMs) / 1000; }   // ohne Uhrzeit geht es ab dem letzten Stand weiter
  static double last = 0; if (g_now - last > 600 || g_now < last) { last = g_now; setToday(g_now); }
}
static void sensorIn(const PlanetEin &e, real dt) {                     // das echte Wetter: tiefer Luftdruck bringt Regen, hoher Sonne
  if (!e.sensor || g_spd) { P.pAuto = true; return; }
  if (g_pMean < 800) g_pMean = e.hPa; else g_pMean += (e.hPa - g_pMean) * Min(1, dt / 864000);                 // Mittel über 10 Tage, so spielt die Höhe des Orts keine Rolle
  P.pAuto = false; P.p = clamp(1013 + (e.hPa - g_pMean) * 1.5f, 975, 1045);
  if (g_tBase == 0) g_tBase = e.tempC; g_tBase += (e.tempC - g_tBase) * Min(1, dt / 1800);
  const real d = e.tempC - g_tBase; if (d > 1.2f) P.warm = Max(P.warm, Min(14, d * 4));                         // Sensor in der Hand: dem Planeten wird warm
}
void planetRechnen(const PlanetEin &e, bool sichtbar) {
  if (!g_exist) return;
  clockIn(e); const real dt = Min(.15f, (uint32_t)(e.ms - g_lastMs) / (real)1000), dts = Min(60, (uint32_t)(e.ms - g_lastMs) / (real)1000); g_lastMs = e.ms;
  sensorIn(e, dts);
  if (g_spd) {                                                          // Zeitraffer
    if (!sichtbar || V.mode == A_ZEIT || V.mode == A_NEU) return;
    if (!running()) { g_spd = 0; bringToNow(); g_dirty = true; return; }                      // in der Gegenwart angekommen: ab jetzt echte Zeit
    static real rest = 0; rest += dt * TEMPO[g_spd].f / 3600; const real H = 2; for (int k = 0; k < 6 && rest >= H; k++) { natur(H); rest -= H; } if (rest > 12) rest = 0;
    geschichte(dt * yearRate(P.year) / TEMPO[g_spd].T); g_dirty = true; return;
  }
  double back = g_now - P.t; if (back < 0) { if (back < -5) P.t = g_now; g_back = 0; return; }
  if (back > CATCHUP_MAX) { P.t = g_now - CATCHUP_MAX; back = CATCHUP_MAX; }
  const double slice = back > 86400 ? 10800 : back > 7200 ? 7200 : sichtbar ? 60 : 600; if (back < slice) { g_back = 0; return; }
  if (back > 21600) g_back = back > g_back ? back : g_back;             // mehr als 6 h Rückstand: Balken zeigen
  for (int k = 0, n = back > 21600 ? (sichtbar ? 12 : 3) : 1; k < n && back >= slice; k++, back -= slice) {
    natur((real)(slice / 3600)); geschichte(running() ? (real)slice * yearRate(P.year) / TEMPO[0].T : (real)(slice / YEAR_S));
  }
}

// ---------- Bild
static void tausender(char *s, size_t n, real v) {                      // 12345 -> "12.000"
  int k = v < 100 ? Rnd(v / 5) * 5 : v < 1000 ? Rnd(v / 10) * 10 : 0; if (v >= 1000) { int q = 1; while (v / q >= 100) q *= 10; k = Rnd(v / q) * q; }
  if (k >= 1000) snprintf(s, n, "%d.%03d", k / 1000, k % 1000); else snprintf(s, n, "%d", k);
}
void planetZeichnen(const PlanetEin &e) {
  if (!g_exist) return;
  const real dt = Min(.15f, (uint32_t)(e.ms - g_frameMs) / (real)1000); g_frameMs = e.ms;
  if (g_back > 0) { const double back = g_now - P.t; bildWarten("Die Welt holt auf", (int)(100 - 100 * back / g_back)); return; }
  scene(dt);
  double t = g_spd ? P.t : g_now; struct tm d; time_t s = (time_t)t; localtime_r(&s, &d);
  if (g_spd) { V.clk = modr(V.clk + dt * 24 / 80 * (V.dark > .9f ? 3 : 1), 24); t += ((double)V.clk - d.tm_hour) * 3600 - d.tm_min * 60 - d.tm_sec; s = (time_t)t; localtime_r(&s, &d); }   // Zeitraffer: Tag und Nacht laufen langsamer
  const Himmel sky = heaven(t); const real dark = V.dark = clamp((1.5f - sky.sun.el) / 6, 0, 1); char a[24], b[28], c[24], f[16];
  switch (V.mode) {
    case A_KRAEFTE: bildKraefte(V.selx, V.t, sky); return;
    case A_ZEIT: bildZeit(V.zeit, V.t); return;
    case A_NEU: bildNeu(V.neu); return;
    case A_FERN: yearName(a, sizeof a, P.year); tausender(b, sizeof b, folkSum()); snprintf(c, sizeof c, "%d. %s", d.tm_mday, MON[d.tm_mon]); snprintf(f, sizeof f, "%d", Rnd(P.T[here()])); bildFern(sky, V.t, a, b, c, f); return;
    default: break;
  }
  picture(dt, dark);
  B.fire = P.year > 1700 && ((d.tm_mon == 11 && d.tm_mday == 31 && d.tm_hour == 23 && d.tm_min > 50) || (d.tm_mon == 0 && d.tm_mday == 1 && d.tm_hour == 0 && d.tm_min < 25));
  bildNah(B, sky, V.t);
  if (V.mode == A_LAND) { const char *m = V.msgT > 0 ? V.msg : LAND[P.lev[here()] + 1]; schild(m); pfeile(m, 0, 0); }
  else if (V.mode == A_WIND) { windLinien(V.wind, V.t); const char *m = windName(V.wind); schild(m); pfeile(m, 1, V.wind); }
  else if (V.msgT > 0) schild(V.msg);
  else if (running()) { bool find = false; for (int k = 0; k < P.nr; k++) find |= Abs(ringd(P.relic[k].a, cam.rot)) < 1.3f; if (!find) { yearName(a, sizeof a, P.year); jahreszahl(a); } }
}
void planetOeffnen(const PlanetEin &e, uint32_t seed, PlanetWarten warten) {
  clockIn(e); g_warten = warten; g_lastMs = g_frameMs = e.ms; g_zuf ^= seed | 1u;
  if (!g_exist) { neueWelt(seed); g_lastMs = g_frameMs = e.ms; return; }
  V.mode = A_NAH; V.idle = 20; V.msgT = 0; V.pend[0] = 0;               // was seit dem letzten Besuch passiert ist, zeigt die Regie
}
void planetBild(uint8_t *tiles) {                                       // ein Byte je Pixel -> 8 Pixel je Byte, oberstes Pixel in Bit 0
  for (int p = 0; p < SH / 8; p++) { const uint8_t *r = fb + p * 8 * SW; for (int x = 0; x < SW; x++, r++) { uint8_t v = 0; for (int k = 7; k >= 0; k--) v = (uint8_t)(v << 1 | (r[k * SW] & 1)); *tiles++ = v; } }
}
