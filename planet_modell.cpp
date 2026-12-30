// planet_modell.cpp
// -----------------
// Kleiner Planet: das Rechenmodell. Natur (80 Felder im Kreis, ein geschlossener
// Wasserkreislauf) und Geschichte (vier Orte, die von ihren Feldern leben).
// Reine Rechenfunktionen, kein Hardwarezugriff. Gegen den Simulator geprüft.
#pragma GCC optimize ("O2")
#include "planet_kern.h"
#include <stdio.h>
#include <time.h>

Welt P;
real TODAY = 2026.97f;
static const real CAP = 12;                                             // Meer: 12 Einheiten je Feld bei vollem Stand
static const int8_t LEVEL[4] = { 0, 6, 14, 28 };
static const int Y0 = -100;

static real rnd() { uint32_t r = (uint32_t)P.rs; r = (r ^ (r >> 15)) * 0x2c1b3c6du + 0x9e3779b9u; P.rs = (int32_t)r; return hash((int32_t)r); }
static int  pick(int n) { int i = (int)(rnd() * n); return i < n ? i : n - 1; }          // 0..n-1
static bool shore(int i) { return !sea(i) && (sea(i - 1) || sea(i + 1)); }
static int  seaN() { int n = 0; for (int i = 0; i < N; i++) n += P.lev[i] < 0; return n; }
static real dist(int a, int b) { int d = mod(a - b, N); return d > N / 2 ? N - d : d; }

static void localOf(double t, struct tm &d) { time_t s = (time_t)t; localtime_r(&s, &d); }
int doy(double t) { struct tm d; localOf(t, d); return d.tm_yday + 1; }
void setToday(double now) { struct tm d; localOf(now, d); TODAY = d.tm_year + 1900 + (d.tm_yday + d.tm_hour / (real)24) / (real)365.25f; }

// ---------- Himmel: Sonnenstand, Mond (NOAA-Näherung für 48,6° N, 9,0° O)
static real dec(real q) { return .006918f - .399912f * Cos(q) + .070257f * Sin(q) - .006758f * Cos(2 * q) + .000907f * Sin(2 * q); }
static Gestirn stand(real de, real h) {
  static const real LAT = 48.6f * PI_ / 180; const real sl = Sin(LAT), cl = Cos(LAT), se = clamp(sl * Sin(de) + cl * Cos(de) * Cos(h), -1, 1), el = std::asin(se);
  real az = std::acos(clamp((Sin(de) - se * sl) / (Cos(el) * cl + 1e-9f), -1, 1)); if (Sin(h) > 0) az = 2 * PI_ - az;
  return { el * 180 / PI_, az * 180 / PI_ };
}
Himmel heaven(double t) {
  struct tm d; time_t s = (time_t)t; gmtime_r(&s, &d);
  const real uh = d.tm_hour + d.tm_min / (real)60 + d.tm_sec / (real)3600, g = 2 * PI_ / 365 * (d.tm_yday + (uh - 12) / 24);
  const real eq = 229.18f * (.000075f + .001868f * Cos(g) - .032077f * Sin(g) - .014615f * Cos(2 * g) - .040849f * Sin(2 * g)), ha = ((uh * 60 + eq + 4 * 9.0f) / 4 - 180) * PI_ / 180;
  const double days = t / 86400 - (double)109571 / 10; const double lun = days / ((double)29530588853LL / 1000000000);     // Neumond: 6.1.2000
  const real ph = (real)(lun - floor(lun));
  return { stand(dec(g), ha), stand(dec(g + ph * 2 * PI_), ha - ph * 2 * PI_), ph, Sin(ha) < 0 ? -1 : 1 };
}

// =====================================================================================
// Natur: Sonne verdunstet Meer und Boden -> feuchte Luft -> Wolken -> der Wind trägt sie
// im Kreis -> am Berg regnen sie ab -> Boden -> Meer. Wasser geht nie verloren.
// Pflanzen und Tiere kommen von selbst, wo das Klima passt.
// =====================================================================================
static real curve(const P2 *t, int n, real y, bool lg = false) {
  if (y <= t[0].a) return t[0].b;
  for (int i = 1; i < n; i++) if (y <= t[i].a) { const real q = (y - t[i - 1].a) / (t[i].a - t[i - 1].a), a = t[i - 1].b, b = t[i].b; return lg ? a * Pow(b / a, q) : mix(a, b, q); }
  return t[n - 1].b;
}
#define CURVE(tab, ...) curve(tab, (int)(sizeof(tab) / sizeof(tab[0])), __VA_ARGS__)
// Abweichung der Temperatur vom langen Mittel in °C, grob vereinfacht
static const P2 WARM[] = { { -100, .2f }, { 200, .2f }, { 400, -.2f }, { 530, -.3f }, { 536, -1.8f }, { 546, -1 }, { 560, -.4f }, { 800, 0 }, { 950, .3f }, { 1200, .3f }, { 1400, -.3f }, { 1600, -.9f }, { 1700, -.9f }, { 1814, -.7f }, { 1816, -2.2f }, { 1819, -.7f }, { 1880, -.4f }, { 1940, 0 }, { 1980, .2f }, { 2000, .8f }, { 2026, 1.7f } };

static Wolke *nearCloud(real a, real r) { for (int j = 0; j < P.nc; j++) if (Abs(ringd(P.cl[j].a, a)) < r) return &P.cl[j]; return nullptr; }
static real satOf(int i, real pf) { static const real K[4] = { 1, .93f, .82f, .7f }; return (.05f + .0095f * Max(0, P.T[i] + 8)) * pf * K[maxi(0, P.lev[i])]; }
static bool wild(int i) { i = mo(i); return P.lev[i] >= 0 && !P.b[i].k && !P.field[i] && !(P.tower.on && P.tower.i == i); }
static bool roomFor(int i) { i = mo(i); return wild(i) && P.lev[i] < 3 && !P.wood[i].k; }
static bool alive(const Baum &w) { return w.k && !(w.stump > 0); }
static int  woods() { int n = 0; for (int i = 0; i < N; i++) n += P.wood[i].k != 0; return n; }
static uint8_t kindFor(int i) {
  if (P.wet[i] < .13f) return W_CACTUS; if (P.lev[i] >= 2) return W_FIR; if (P.wet[i] < .2f) return W_BUSH; if (rnd() < .2f) return W_BUSH;
  return P.lev[i] == 1 && rnd() < .5f ? W_FIR : W_LEAF;
}
static Baum plant(uint8_t k, real s = 0) { Baum w; memset(&w, 0, sizeof w); w.k = k; w.s = s; w.hp = 1; w.age = s * 2; w.life = 6 + rnd() * 6; return w; }

static void toSea(int i) {
  P.lev[i] = -1; P.wood[i].k = W_NONE; P.field[i] = 0; P.grass[i] = 0; P.bloom[i] = 0;
  if (P.stork.on && P.stork.i == i) P.stork.on = false;
  if (P.bear.on && mo(Rnd(P.bear.a)) == i) P.bear.sleep = false;
}
static void coast(real dt) {                                            // die Küste verschiebt sich mit dem Wasserstand
  uint8_t c[N]; int n = 0;
  if (P.level > 1.18f && rnd() < dt * .5f) {
    for (int i = 0; i < N; i++) if (shore(i) && P.lev[i] == 0 && !P.b[i].k && !(P.tower.on && P.tower.i == i)) c[n++] = (uint8_t)i;
    if (n) toSea(c[pick(n)]);
  }
  n = 0;
  if (P.level < .5f && seaN() > 2 && rnd() < dt * .3f) {
    for (int i = 0; i < N; i++) if (sea(i) && (!sea(i - 1) || !sea(i + 1))) c[n++] = (uint8_t)i;
    if (n) { const int i = c[pick(n)]; P.lev[i] = 0; P.grass[i] = 0; P.soil[i] = 0; }
  }
}
static void plants(real dt, int dy) {
  for (int i = 0; i < N; i++) {
    P.bloom[i] = 0;
    if (P.lev[i] < 0 || P.lev[i] > 2 || P.b[i].k || P.field[i]) { P.grass[i] = 0; P.wood[i].k = W_NONE; continue; }
    Baum &w = P.wood[i]; const real so = P.soil[i], tm = P.tm[i];
    const real g = P.lev[i] > 1 ? 0 : clamp((so - .07f) / .2f, 0, 1) * (alive(w) && w.k != W_CACTUS ? .75f : 1);
    if (g < P.grass[i]) P.grass[i] = Max(g, P.grass[i] - .03f * dt); else if (tm > 5) P.grass[i] = Min(g, P.grass[i] + .035f * dt * clamp((tm - 4) / 8, 0, 1.3f));
    if (P.grass[i] > .4f && !w.k && tm > 7.5f && dy > 85 && dy < 285 && hash(i * 7 + P.jahr) < .62f && !(P.tower.on && P.tower.i == i)) P.bloom[i] = clamp((tm - 7) / 4, .3f, 1);
    if (!w.k) continue;
    if (w.stump > 0) { w.stump += dt; if (w.stump > 110) w.k = W_NONE; continue; }
    if (w.burn > 0) {
      w.burn -= dt * 4; w.leaf = Max(0, w.leaf - dt * 6);
      for (int o = -1; o <= 1; o += 2) { const int j = mo(i + o); Baum &v = P.wood[j]; if (alive(v) && v.burn <= 0 && v.k != W_CACTUS && P.soil[j] < .2f && rnd() < dt * 2) v.burn = 1; }
      if (w.burn <= 0) { w.burn = 0; w.stump = .01f; }
      continue;
    }
    w.age += dt / 365;
    const real warm = clamp((tm - 5) / 10, 0, 1), moist = w.k == W_CACTUS ? 1 : clamp((so - .06f) / .2f, 0, 1);
    if (w.s < .02f && (tm < 6 || (w.k != W_CACTUS && so < .1f))) continue;           // Samen ruht
    w.s = Min(1, w.s + .0062f * dt * warm * moist * (w.k == W_CACTUS ? .6f : 1));
    w.hp = clamp(w.hp + (w.k == W_CACTUS ? (P.wet[i] > .4f ? -.012f : .01f) : so < .06f && tm > 6 ? -.022f : .012f) * dt, 0, 1);
    if (w.hp <= 0 || w.age > w.life) { if (w.s < .25f) w.k = W_NONE; else w.stump = .01f; continue; }
    if (w.k == W_LEAF || w.k == W_BUSH) {
      const bool up = tm > 6.5f && !(dy > 262 || dy < 40); w.fall = !up;
      w.leaf = clamp(w.leaf + (up ? (w.leaf < .6f ? 1 / (real)26 : 1 / (real)10) : tm < 12 || dy > 274 ? -1 / (real)34 * (1 + Abs(P.wind) * .5f) : 0) * dt, 0, 1);
      w.bloss = up && w.k == W_LEAF && w.s > .4f ? clamp(1.25f - Abs(w.leaf - .3f) / .22f, 0, 1) : 0;
      w.fruit = clamp(w.fruit + (up && w.leaf > .95f && w.s > .5f && tm > 13 ? moist / 40 : w.fall ? -.03f : 0) * dt, 0, 1);
    } else if (w.k == W_CACTUS) w.bloss = so > .1f && tm > 14 ? Min(1, w.bloss + dt / 4) : Max(0, w.bloss - dt / 8);
    else w.leaf = 1;
    if (w.s > .7f && dy > 90 && dy < 130 && rnd() < dt * .022f) {                       // Aussaat in der Nähe
      const int d = rnd() < .5f ? -1 : 1, j = mo(i + d * (rnd() < .5f ? 1 : 2));
      if (roomFor(j) && P.soil[j] > .12f && !(P.wood[mo(j - 1)].k && P.wood[mo(j + 1)].k) && woods() < P.wmax) P.wood[j] = plant(P.wet[j] < .13f ? (uint8_t)W_CACTUS : w.k == W_CACTUS ? (uint8_t)W_BUSH : w.k);
    }
  }
}
static void birds(real dt, int dy) {                                    // Vögel bringen ab und zu Samen
  if (dy < 85 || dy > 140 || woods() > P.wmax * .7f || rnd() > dt * .035f) return;
  const int i = pick(N); if (!roomFor(i) || P.wood[mo(i - 1)].k || P.wood[mo(i + 1)].k) return;
  P.wood[i] = plant(kindFor(i));
}
static int closest(const uint8_t *l, int n, real a, int def) { int b = n ? l[0] : def; for (int j = 1; j < n; j++) if (Abs(ringd(l[j], a)) < Abs(ringd(b, a))) b = l[j]; return b; }
static void dropSheep(int j) { for (int k = j + 1; k < P.nsh; k++) P.sh[k - 1] = P.sh[k]; P.nsh--; }
static void newSheep(real a, real age, real wool, int f) { if (P.nsh >= MAXS) return; Schaf &s = P.sh[P.nsh++]; memset(&s, 0, sizeof s); s.id = P.sid++; s.a = wrapN(a); s.e = .8f; s.age = age; s.wool = wool; s.f = (int8_t)f; }

static void beasts(real h, real dt, int dy, real hr) {
  uint8_t land[N], trees[N]; int nl = 0, nt = 0; real gsum = 0, tmL = 0;
  for (int i = 0; i < N; i++) { gsum += P.grass[i]; if (P.lev[i] >= 0 && P.lev[i] < 2) { land[nl++] = (uint8_t)i; tmL += P.tm[i]; } }
  tmL /= maxi(1, nl);
  // Schafe
  if (P.nsh < 2 && gsum > 5 && tmL > 8 && rnd() < dt * .04f) {
    int i = land[0]; for (int j = 0; j < nl; j++) if (P.grass[land[j]] > P.grass[i]) i = land[j];
    newSheep(i - .25f, 1.5f, .6f, 1); newSheep(i + .3f, 1.5f, .6f, -1);
  }
  const bool day = hr > 7 && hr < 20;
  for (int k = 0; k < P.nsh; k++) {
    Schaf &s = P.sh[k]; const int j = mo(Rnd(s.a)); const real cover = clamp(1 - P.snow[j] * 5, .32f, 1), bite = Min(P.grass[j], .0011f * h * (day ? 1 : .2f) * cover);
    P.grass[j] -= bite; s.e = clamp(s.e + bite * 16 - .0052f * h, -1, 1); s.age += dt / 365; s.wool = Min(1, s.wool + dt / 230);
    if (tmL < 6 && s.e < .45f) s.e += .006f * h;                          // im Winter geben die Leute Heu
    s.eat = day && P.grass[j] > .08f;
    Baum &w = P.wood[j]; if (alive(w) && w.s < .16f && w.k != W_CACTUS && rnd() < dt * .05f) w.k = W_NONE;
    if (P.grass[j] < .16f || sea(j) || P.lev[j] > 1 || rnd() < dt * .7f) {
      int best = -1; real bv = -1;
      for (int o = -4; o <= 4; o++) {
        const int q = mo(j + o), d = o > 0 ? 1 : -1; bool ok = !sea(q) && P.lev[q] < 2 && !P.b[q].k && !P.field[q];
        for (int x = d; ok && o != 0 && x != o; x += d) if (sea(j + x) || P.b[mo(j + x)].k) ok = false;
        int near = 0; for (int z = 0; z < P.nsh; z++) if (z != k && Abs(ringd(P.sh[z].a, q)) < .6f) near++;
        const real v = P.grass[q] - (o < 0 ? -o : o) * .04f - near * .3f + rnd() * .1f; if (ok && v > bv) { bv = v; best = q; }
      }
      s.go = true; s.to = best < 0 ? j : wrapN(best + (rnd() - .5f) * .7f);
    }
    if (s.go) { const real q = ringd(s.to, s.a); if (Abs(q) < .05f) s.go = false; else { const real m = Sgn(q) * Min(Abs(q), .22f * h); s.a = wrapN(s.a + m); s.f = (int8_t)Sgn(q); s.eat = false; } }
    if (sea(Rnd(s.a))) s.a = closest(land, nl, s.a, 0);
  }
  for (int k = P.nsh - 1; k >= 0; k--) if (!(P.sh[k].e > -.4f && P.sh[k].age < 8)) dropSheep(k);
  if (dy > 72 && dy < 118 && P.nsh > 1 && P.nsh < 9) { const int n0 = P.nsh; for (int k = 0; k < n0; k++) { const Schaf s = P.sh[k]; if (s.age > 1 && s.e > .35f && P.nsh < 9 && rnd() < dt * .016f) newSheep(s.a + .5f, 0, .5f, -s.f); } }
  if (dy >= 152 && dy < 156) { bool any = false; for (int k = 0; k < P.nsh; k++) any |= P.sh[k].wool > .5f; if (any) for (int k = 0; k < P.nsh; k++) P.sh[k].wool = .05f; }     // Schafschur
  // Bär
  for (int i = 0; i < N; i++) if (alive(P.wood[i]) && P.wood[i].s > .5f && P.wood[i].k != W_CACTUS) trees[nt++] = (uint8_t)i;
  Baer &b = P.bear;
  if (!b.on) { if (P.year < 1800 && nt >= 5 && tmL > 8 && rnd() < dt * .025f) { memset(&b, 0, sizeof b); b.on = true; b.a = wrapN(trees[pick(nt)] + .5f); b.e = .7f; b.f = 1; } }
  else if (b.sleep) { b.e -= .0002f * h; if (tmL > 5 && dy > 55 && dy < 300) b.sleep = false; }
  else {
    const int j = mo(Rnd(b.a)); Baum &w = P.wood[j];
    b.e = clamp(b.e - .0035f * h, -1, 1); b.eat = false;
    if (w.k && w.fruit > .1f) { const real q = Min(w.fruit, .012f * h); w.fruit -= q; b.e = Min(1, b.e + q * 1.6f); b.eat = true; }
    else if (shore(j) && P.ice < .5f) { b.e = Min(1, b.e + .008f * h); b.eat = true; }
    else if (P.grass[j] > .3f) b.e = Min(1, b.e + .0022f * h);
    if (!b.go && rnd() < h * (b.e < .6f && !b.eat ? .5f : .08f)) {
      uint8_t pool[N]; int n = 0;
      if (b.e < .6f) { for (int k = 0; k < nt; k++) if (P.wood[trees[k]].fruit > .2f) pool[n++] = trees[k]; if (!n) for (int k = 0; k < nl; k++) if (shore(land[k])) pool[n++] = land[k]; }
      else { memcpy(pool, trees, nt); n = nt; }
      if (n) { const int q = pool[pick(n)]; b.to = wrapN(q + (rnd() - .5f) * .8f); b.go = true; }
    }
    if (b.go) { const real q = ringd(b.to, b.a), nx = wrapN(b.a + Sgn(q) * Min(Abs(q), .3f * h)); b.f = q < 0 ? -1 : 1; if (Abs(q) < .06f || sea(Rnd(nx)) || P.b[mo(Rnd(nx + b.f * .4f))].k) b.go = false; else b.a = nx; }
    int prey = -1; for (int k = 0; k < P.nsh && prey < 0; k++) if (Abs(ringd(P.sh[k].a, b.a)) < .8f) prey = k;
    if (b.e < .15f && prey >= 0 && P.nsh > 2 && rnd() < h * .02f) { dropSheep(prey); b.e = 1; }
    if (tmL < 4 && (dy > 295 || dy < 50)) {
      uint8_t sp[N]; int n = 0; for (int k = 0; k < nl; k++) { const int i = land[k]; if (!P.wood[i].k && wild(i) && !shore(i)) sp[n++] = (uint8_t)i; }
      b.a = n ? closest(sp, n, b.a, 0) : closest(land, nl, b.a, 0); b.sleep = true; b.go = false;
    }
    if (sea(Rnd(b.a)) || P.b[mo(Rnd(b.a))].k) { int q = nl ? land[0] : 0; const uint8_t *l = nt ? trees : land; for (int k = 0, n = nt ? nt : nl; k < n; k++) if (Abs(ringd(l[k], b.a)) < Abs(ringd(q, b.a))) q = l[k]; b.a = q; }
    b.lone = nt < 2 ? b.lone + dt : 0;
    if (b.lone > 20 || b.e < -.8f) b.on = false;
  }
  // Storch
  Storch &s = P.stork;
  if (!s.on) {
    uint8_t c[N]; int n = 0; for (int i = 0; i < N; i++) if (P.wood[i].k == W_LEAF && !(P.wood[i].stump > 0) && P.wood[i].s > .6f) c[n++] = (uint8_t)i;
    if (dy > 72 && dy < 130 && tmL > 5.5f && n && rnd() < dt * .12f) { memset(&s, 0, sizeof s); s.on = true; s.i = c[pick(n)]; s.f = 1; }
  } else {
    const Baum &w = P.wood[s.i];
    if (!alive(w) || w.burn > 0) s.on = false;
    else if (dy > 138 && dy < 150 && !s.bred) { s.bred = true; s.chicks = (uint8_t)(1 + Flo(rnd() * 2.5f)); }
    else if (s.chicks && dy > 212) s.chicks = 0;
    else if (dy > 236 || dy < 60) s.on = false;
  }
  // Wal: braucht ein zusammenhängendes Meer
  int run = 0, best = 0, end = 0; for (int i = 0; i < 2 * N; i++) { run = sea(i) ? run + 1 : 0; if (run > best && run <= N) { best = run; end = i; } }
  if (!P.whale.on) { if (best >= 4 && P.level > .55f && P.ice < .3f && rnd() < dt * .04f) P.whale.on = true; }
  else if (best < 3 || P.level < .4f) P.whale.on = false;
  P.whale.lo = (int16_t)(end - best + 1); P.whale.hi = (int16_t)end;
}

void natur(real h) {                                                    // h Stunden
  P.t += (double)h * 3600;
  struct tm d; localOf(P.t, d); P.jahr = d.tm_year + 1900;
  const real dt = h / 24, hr = d.tm_hour + d.tm_min / (real)60, n0 = Sqrt(dt); const int dy = d.tm_yday + 1
#ifdef PLANET_VERGLEICH
    - ([&] { struct tm m = d; m.tm_hour = 12; m.tm_min = m.tm_sec = 0; m.tm_isdst = -1; mktime(&m); return m.tm_isdst > 0; }())                                                  // der Simulator zählt in der Sommerzeit einen Tag zu wenig
#endif
    ;
  const Himmel sky = heaven(P.t); const real light = clamp(sky.sun.el / 45, 0, 1);
  // Luftdruck und Wind
  if (P.pAuto) P.p += (1013 - P.p) * dt / 2.2f + (rnd() - .5f) * 17 * n0;
  P.p = clamp(P.p, 975, 1045); const real pf = clamp(1 + (P.p - 1013) / 45, .55f, 1.5f);
  P.wn += (.35f - P.wn) * dt / 4 + (rnd() - .5f) * 1.6f * n0; P.wn = clamp(P.wn, -1.2f, 1.4f);
  if (P.wuT > 0 && P.t > P.wuT) P.wuT = 0;
  P.wind += ((P.wuT > 0 ? P.wuV : P.wn) - P.wind) * Min(1, h / 2);
  P.an += -P.an * dt / 5 + (rnd() - .5f) * 5 * n0; P.warm = Max(0, P.warm - h * 1.2f);
  // Temperatur je Feld
  const real base = 9 + 12.5f * Sin(2 * PI_ * (dy - 112) / 365) + P.an + (2.5f + 2.5f * Sin(2 * PI_ * (dy - 80) / 365) + 1.5f) * Cos(2 * PI_ * (hr - 15) / 24) + P.warm + CURVE(WARM, P.year);
  static const real COLD[4] = { 0, 1.5f, 5, 10 }, CAPL[4] = { .85f, .85f * .9f, .85f * .72f, .85f * .55f };
  for (int i = 0; i < N; i++) {
    P.heat[i] = Max(0, P.heat[i] - h * .35f);
    P.T[i] = base - COLD[maxi(0, P.lev[i])] + P.heat[i] - (nearCloud(i, 1.2f) ? 4 * light : 0);
    if (sea(i)) P.T[i] = mix(P.T[i], P.tm[i], .5f);
    P.tm[i] += (P.T[i] - P.tm[i]) * Min(1, dt / 8);
  }
  // Verdunstung
  const int nS = seaN();
  for (int i = 0; i < N; i++) {
    const real warm = clamp((P.T[i] + 4) / 22, .04f, 1.4f), dry = clamp(1.15f - P.hum[i] / satOf(i, pf), 0, 1);
    if (sea(i)) { const real e = Min(P.sea * .02f, .055f * clamp((P.T[i] + 10) / 28, .15f, 1.3f) * (.35f + .65f * light) * (1 - P.ice * .85f) * dry * h); P.sea -= e; P.hum[i] += e; }
    else { const real e = Min(P.soil[i], .0075f * warm * (.2f + .8f * light) * P.soil[i] * (.6f + .5f * P.grass[i] + (P.wood[i].k ? .3f : 0)) * dry * h); P.soil[i] -= e; P.hum[i] += e; }
  }
  // Der Wind trägt feuchte Luft weiter
  static real old[N]; const real f = clamp(Abs(P.wind) * .6f * h, 0, .9f), mx = Min(.3f, .05f * h); const int sg = P.wind < 0 ? -1 : 1;
  for (int k = 0; k < 2; k++) { memcpy(old, P.hum, sizeof old); for (int i = 0; i < N; i++) P.hum[i] = old[i] * (1 - f) + old[mo(i - sg)] * f; }
  memcpy(old, P.hum, sizeof old); for (int i = 0; i < N; i++) P.hum[i] += mx * (old[mo(i - 1)] + old[mo(i + 1)] - 2 * old[i]);
  // Wolken: entstehen, ziehen, regnen
  for (int i = 0; i < N; i++) {
    const real ex = P.hum[i] - satOf(i, pf); if (ex <= 0) continue;
    const real q = ex * Min(1, h * .5f); Wolke *c = nearCloud(i, 1.6f);
    if (!c && P.nc < 14) { c = &P.cl[P.nc++]; memset(c, 0, sizeof *c); c->id = P.cid++; c->a = i; }
    if (!c) { c = &P.cl[0]; for (int j = 1; j < P.nc; j++) if (Abs(ringd(P.cl[j].a, i)) < Abs(ringd(c->a, i))) c = &P.cl[j]; }
    c->m += q; P.hum[i] -= q;
  }
  for (int k = 0; k < P.nc; k++) {
    Wolke &c = P.cl[k]; c.a = wrapN(c.a + P.wind * .8f * h);
    const int i = mo(Rnd(c.a)), lv = maxi(0, P.lev[i]);
    if (c.m > CAPL[lv] * pf) c.rain = true;
    c.snow = P.T[i] < .8f;
    if (c.rain) {
      static const real W5[5] = { .13f, .22f, .3f, .22f, .13f };
      const real q = Min(c.m, .24f * h * (1 + lv * .25f)); c.m -= q;
      for (int o = -2; o <= 2; o++) { const int j = mo(i + o); const real a = q * W5[o + 2]; if (sea(j)) P.sea += a; else if (P.T[j] < .8f) P.snow[j] += a; else P.soil[j] += a; }
      if (c.m < .1f) c.rain = false;
      if (!c.snow && P.T[i] > 17 && c.m > .3f && pf < 1 && rnd() < .035f * h) {             // Blitz
        c.bolt = .5f; Baum &w = P.wood[i]; if (alive(w) && w.k != W_CACTUS) { if (P.soil[i] < .35f) w.burn = 1; else w.hp -= .3f; }
      }
    } else if (P.hum[i] < satOf(i, pf) * .75f) { const real q = Min(c.m, .02f * h); c.m -= q; P.hum[i] += q; }
  }
  int n = 0; for (int k = 0; k < P.nc; k++) { if (P.cl[k].m > .06f || P.cl[k].rain) P.cl[n++] = P.cl[k]; else P.hum[mo(Rnd(P.cl[k].a))] += P.cl[k].m; } P.nc = (uint8_t)n;
  // Schneeschmelze, Abfluss, Eis
  real ts = 0;
  for (int i = 0; i < N; i++) {
    if (sea(i)) { P.sea += P.snow[i] + P.soil[i]; P.snow[i] = P.soil[i] = 0; ts += P.tm[i]; continue; }
    if (P.snow[i] > 0 && P.T[i] > 0) { const real q = Min(P.snow[i], .0045f * P.T[i] * h + .0005f * h); P.snow[i] -= q; P.soil[i] += q; }
    if (P.snow[i] > .55f) { P.sea += P.snow[i] - .55f; P.snow[i] = .55f; }                  // Schnee rutscht ab
    if (P.soil[i] > .85f) { const real q = (P.soil[i] - .85f) * Min(1, h * .3f); P.soil[i] -= q; P.sea += q; }
    const real q = P.soil[i] * .0003f * h; P.sea += q; P.soil[i] -= q;                    // langsames Versickern zum Meer
    P.wet[i] += (P.soil[i] - P.wet[i]) * Min(1, dt / 40);
  }
  ts /= maxi(1, nS);
  P.ice = clamp(P.ice + (ts < 0 ? -ts * .045f : -ts * .06f) * dt, 0, 1);
  P.level = P.sea / (CAP * maxi(1, nS));
  coast(dt); plants(dt, dy); birds(dt, dy); beasts(h, dt, dy, hr);
  for (int i = 0; i < N; i++) { const real z = P.lev[i] < 0 ? -15 : LEVEL[P.lev[i]]; P.hpx[i] += clamp(z - P.hpx[i], -40 * h, 40 * h); }
}

// =====================================================================================
// Geschichte: Ernte -> Menschen -> Häuser -> Bauten. Das Jahr bestimmt, was es schon
// geben KANN. Ob ein Ort es bekommt, hängt davon ab, wie viele Menschen dort leben, und
// das hängt an Boden, Regen, Klima und Zufall.
// =====================================================================================
// Ruhige Jahrhunderte laufen schneller, dichte langsamer: von, bis, Tempo
static const P3 PACE[] = { { -100, 0, .8f }, { 0, 260, 1 }, { 260, 950, 2.2f }, { 950, 1500, 1.1f }, { 1500, 1800, .9f }, { 1800, 1900, .45f }, { 1900, 2200, .28f } };
real yearRate(real y) {
  real span = 0, r = PACE[6].c; for (auto &p : PACE) span += (Min(p.b, TODAY) - p.a) / p.c;
  for (auto &p : PACE) if (y < p.b) { r = p.c; break; }
  return r * span;
}
void yearName(char *s, size_t n, real y) { const int j = Flo(y); if (j < 0) snprintf(s, n, "%d v. Chr.", -j); else snprintf(s, n, "%d", maxi(1, j)); }
static const struct { int16_t y; const char *n; } ERA[] = { { -100, "Eisenzeit" }, { -15, "Römerzeit" }, { 260, "Völkerwanderung" }, { 500, "Frühmittelalter" }, { 1000, "Hochmittelalter" }, { 1300, "Spätmittelalter" }, { 1500, "Frühe Neuzeit" }, { 1800, "Industriezeit" }, { 1914, "Weltkriege" }, { 1945, "Nachkriegszeit" }, { 1990, "Gegenwart" } };
static int eraOf(real y) { int k = 0; for (int i = 0; i < 11; i++) if (y >= ERA[i].y) k = i; return k; }
// Menschen, die ein Acker ernährt (spätere Werte: samt Handel und Industrie)
static const P2 FEED[] = { { -100, 75 }, { 0, 95 }, { 130, 230 }, { 250, 190 }, { 420, 75 }, { 600, 70 }, { 1000, 160 }, { 1300, 430 }, { 1500, 420 }, { 1700, 620 }, { 1800, 950 }, { 1850, 2100 }, { 1900, 7500 }, { 1950, 14000 }, { 1980, 21000 }, { 2026, 23000 } };
static const P2 WOODS[] = { { -100, .75f }, { 150, .6f }, { 500, .75f }, { 900, .6f }, { 1300, .42f }, { 1400, .52f }, { 1600, .5f }, { 1800, .42f }, { 1880, .6f }, { 1950, .7f }, { 2026, .8f } };
static const char *const NAMES[9][4] = { { "Brigona", "Brigonum", "Brigenau", "Brignau" }, { "Taruna", "Tarunum", "Taruheim", "Tarheim" }, { "Merona", "Meronum", "Merenstat", "Merstadt" }, { "Visona", "Visonum", "Wisenbach", "Wiesbach" }, { "Ulkana", "Ulcanum", "Ulkingen", "Ulkingen" }, { "Sarda", "Sardium", "Sardenowe", "Sardenau" },
  { "Neurode", "Neurode", "Neurode", "Neurode" }, { "Hohenrode", "Hohenrode", "Hohenrode", "Hohenrode" }, { "Neuenkirch", "Neuenkirch", "Neuenkirch", "Neukirch" } };
const char *nameOf(const Ort &t) { return NAMES[t.name % 9][P.year < -15 ? 0 : P.year < 450 ? 1 : P.year < 1500 ? 2 : 3]; }
// Wohnhäuser: Art, frühestens, spätestens
static const struct { uint8_t k; int16_t a, b; } STYLE[] = { { K_RUNDHUETTE, -200, 20 }, { K_VILLA, 10, 270 }, { K_LANGHAUS, 255, 1130 }, { K_FACHWERK, 1120, 1660 }, { K_BUERGER, 1520, 1860 }, { K_MIETSHAUS, 1855, 1925 }, { K_SIEDLUNG, 1920, 2000 }, { K_BLOCK, 1957, 1979 }, { K_MODERN, 1999, 3000 } };
static const struct { int16_t y; const char *n; } IDEAS[] = { { -50, "Wassermühle" }, { 80, "Glasfenster" }, { 700, "Räderpflug" }, { 950, "Kummet" }, { 1180, "Windmühle" }, { 1290, "Brille" }, { 1450, "Buchdruck" }, { 1608, "Fernrohr" }, { 1712, "Dampfmaschine" }, { 1796, "Impfung" }, { 1876, "Telefon" }, { 1886, "Auto" }, { 1923, "Radio" }, { 1941, "Computer" }, { 1991, "Internet" }, { 2007, "Smartphone" }, { 2020, "Impfstoff" } };

static void chron(const char *s, int i, bool big = false) {             // Ereignis fürs Display merken, das neueste steht vorn
  if (P.nev < MAXE) P.nev++;
  for (int k = P.nev - 1; k > 0; k--) P.ev[k] = P.ev[k - 1];
  Ereignis &e = P.ev[0]; e.id = ++P.chid; e.i = (int8_t)i; e.big = big; e.y = P.year; strncpy(e.s, s, sizeof e.s - 1); e.s[sizeof e.s - 1] = 0;
}
static Bau house(uint8_t k, real y, real c = 1) { Bau b; memset(&b, 0, sizeof b); b.k = k; b.v = (int16_t)pick(997); b.y = y; b.c = c; b.f = rnd() < .5f ? -1 : 1; return b; }
static void bury(uint8_t k, int i) {
  int n = 0; for (int j = 0; j < P.nr; j++) { if (P.relic[j].k == k) n++; if (Abs(ringd(P.relic[j].a, i)) < .9f) n = 99; }
  if (n >= 3 || P.nr >= MAXR) return;
  Rest &r = P.relic[P.nr++]; r.k = k; r.a = wrapN(i + (rnd() - .5f) * .5f); r.f = rnd() < .5f ? 1 : -1;
}
static void clear(int i) { P.wood[i].k = W_NONE; P.field[i] = 0; P.grass[i] = 0; P.bloom[i] = 0; if (P.stork.on && P.stork.i == i) P.stork.on = false; }
static void raise(uint8_t k, int i, real c = .02f) { clear(i); P.b[i] = house(k, P.year, c); P.b[i].f = 1; P.b[i].smoke = k == K_FABRIK; }
static uint8_t styleAt(real y) { uint8_t c[4]; int n = 0; for (auto &s : STYLE) if (y >= s.a && y < s.b && n < 4) c[n++] = s.k; return n ? c[pick(n)] : (uint8_t)K_MODERN; }
real folkSum() { real s = 0; for (int k = 0; k < P.nt; k++) s += P.town[k].pop; return s; }
int  mainTown() { int b = 0; for (int k = 1; k < P.nt; k++) if (P.town[k].pop > P.town[b].pop) b = k; return b; }
Ort *townAt(real i, real r) {
  Ort *b = nullptr; real d = r + .01f;
  for (int k = 0; k < P.nt; k++) { Ort &t = P.town[k]; real q = Abs(ringd(i, t.c)); for (int j = 0; j < t.ns; j++) if (P.b[t.slots[j]].k) q = Min(q, Abs(ringd(i, t.slots[j]))); if (q < d) { d = q; b = &t; } }
  return b;
}
static bool inZone(const Ort &t, int i) { for (int j = 0; j < t.nz; j++) if (t.zone[j] == i) return true; return false; }
static int  have(uint8_t k, const Ort *t = nullptr) { int n = 0; for (int i = 0; i < N; i++) if (P.b[i].k == k && (!t || inZone(*t, i))) n++; return n; }
static int  findB(uint8_t k) { for (int i = 0; i < N; i++) if (P.b[i].k == k) return i; return -1; }
bool war(real y) { return (y >= 1618 && y < 1648) || (y >= 1914 && y < 1918.9f) || (y >= 1939 && y < 1945.4f); }
static real fertile(int i) { const real w = P.wet[i]; return clamp(w < .3f ? w / .3f : w > .72f ? 1 - (w - .72f) * 1.6f : 1, .15f, 1) * (P.lev[i] == 1 ? .8f : 1); }
static void hit(real q, real spread) { for (int k = 0; k < P.nt; k++) P.town[k].pop *= clamp(q + (rnd() - .5f) * spread * 2, .2f, 1); }

// ---------- Chronik: feste Ereignisse, grob nach der Geschichte Mitteleuropas
enum Wirkung : uint8_t { E_NIX, E_HIT, E_NOT, E_BOMBEN };
static const struct { int16_t y; const char *s; uint8_t w; real q, spread; } EVENTS[] = {
  { -15, "Die Römer", E_NIX, 1, 0 }, { 166, "Seuche", E_HIT, .85f, .1f }, { 260, "Rom geht", E_NIX, 1, 0 }, { 378, "Völkerwanderung", E_HIT, .75f, .15f }, { 536, "Kein Sommer", E_HIT, .85f, .1f },
  { 1315, "Hungersnot", E_HIT, .88f, .1f }, { 1349, "Die Pest", E_HIT, .64f, .1f }, { 1618, "Krieg", E_NIX, 1, 0 }, { 1635, "Not", E_NOT, .66f, .12f }, { 1648, "Frieden", E_NIX, 1, 0 },
  { 1783, "Erster Ballon", E_NIX, 1, 0 }, { 1816, "Kein Sommer", E_HIT, .94f, .03f }, { 1886, "Erstes Auto", E_NIX, 1, 0 }, { 1903, "Flugzeug", E_NIX, 1, 0 }, { 1914, "Weltkrieg", E_HIT, .95f, .02f },
  { 1918, "Kriegsende", E_NIX, 1, 0 }, { 1939, "Weltkrieg", E_HIT, .95f, .02f }, { 1944, "Zerstörung", E_BOMBEN, .86f, .05f }, { 1945, "Kriegsende", E_NIX, 1, 0 }, { 1957, "Satellit", E_NIX, 1, 0 },
  { 1969, "Zum Mond!", E_NIX, 1, 0 }, { 1991, "Internet", E_NIX, 1, 0 }, { 2020, "Pandemie", E_NIX, 1, 0 } };
static const int NEV = sizeof(EVENTS) / sizeof(EVENTS[0]);
static void wirkung(int k) {
  const auto &e = EVENTS[k]; if (e.w == E_NIX) return; hit(e.q, e.spread);
  if (e.w == E_NOT) { for (int j = 0; j < P.nt; j++) { const int q = P.town[j].slots[pick(3)]; bury(R_TRUHE, q); } const int c = findB(K_BURG); if (c >= 0) { P.b[c].k = K_RUINE; chron("Burg zerstört", c); } }
  if (e.w == E_BOMBEN) {
    int o[4] = { 0, 1, 2, 3 }; for (int a = 1; a < P.nt; a++) for (int b = a; b > 0 && P.town[o[b]].pop > P.town[o[b - 1]].pop; b--) { int t = o[b]; o[b] = o[b - 1]; o[b - 1] = t; }
    for (int a = 0; a < 2 && a < P.nt; a++) { const Ort &t = P.town[o[a]]; for (int j = 0; j < t.ns; j++) if (isHouse(P.b[t.slots[j]]) && rnd() < .55f) P.b[t.slots[j]] = house(K_TRUEMMER, 1944); }
  }
}

static void fields(Ort &t, real d, real y) {
  uint8_t F[12]; int n = 0; for (int j = 0; j < t.nz; j++) if (P.field[t.zone[j]] == t.id + 1) F[n++] = t.zone[j];
  const int want = (int)clamp(Rnd(t.pop / CURVE(FEED, y, true) + .55f), 1, y < 1000 ? 3 : 4);
  if (n < want && rnd() < d * .12f) {
    int best = -1; real bv = -99;
#ifdef PLANET_VERGLEICH                                                 // bei Gleichstand entscheidet im Simulator der Rundungsfehler
    auto f = [&](int i, int b) { return fertile(i) - dist(i, t.c) * .06f - (P.wood[i].k ? .25f : 0) - fertile(b) + dist(b, t.c) * .06f + (P.wood[b].k ? .25f : 0); }; uint8_t c[12]; int m = 0; (void)bv;
    for (int j = 0; j < t.nz; j++) { const int i = t.zone[j]; if (!wild(i) || P.lev[i] >= 2 || dist(i, t.c) >= 7) continue; int lo = 0, hi = m; while (lo < hi) { const int q = lo + (hi - lo) / 2; if (f(c[q], i) < 0) hi = q; else lo = q + 1; } for (int k = m; k > lo; k--) c[k] = c[k - 1]; c[lo] = (uint8_t)i; m++; }
    if (m) best = c[0];
#else
    for (int j = 0; j < t.nz; j++) { const int i = t.zone[j]; if (!wild(i) || P.lev[i] >= 2 || dist(i, t.c) >= 7) continue; const real v = fertile(i) - dist(i, t.c) * .06f - (P.wood[i].k ? .25f : 0); if (v > bv) { bv = v; best = i; } }
#endif
    if (best >= 0) { clear(best); P.field[best] = t.id + 1; }
  } else if (n > want + 1 && rnd() < d * .05f) P.field[F[n - 1]] = 0;
}
// Platz für ein Bauwerk im Ort: lieber frei, sonst wird ein Haus abgerissen
enum Lageplan : uint8_t { EDGE, MID, CITY };
static bool wide(uint8_t k) { return k == K_BURG || k == K_RUINE || k == K_SCHLOSS || k == K_MUEHLE || k == K_AQUAEDUKT || k == K_FABRIK || k == K_PARK || k == K_WINDRAD; }
static int plot(const Ort &t, Lageplan order) {
  uint8_t s[12]; int n = 0; for (int j = 0; j < t.ns; j++) if (P.lev[t.slots[j]] >= 0 && P.lev[t.slots[j]] < 2) s[n++] = t.slots[j];
  auto ok = [&](int i) { const Bau &b = P.b[i]; return !b.k || isHouse(b) || b.k == K_MAST; };
  auto near1 = [&](int i) { return wide(P.b[mo(i - 1)].k) || wide(P.b[mo(i + 1)].k); };
  if (order == CITY) for (int j = 2; j < n; j++) if (ok(s[j])) return s[j];
  if (order != EDGE) { for (int j = 0; j < n; j++) if (ok(s[j])) return s[j]; return -1; }     // Kirche, Dom, Markt: mitten im Ort
  for (int j = 3; j < n; j++) if (!P.b[s[j]].k && !near1(s[j])) return s[j];
  for (int j = 3; j < n; j++) if (ok(s[j]) && !near1(s[j])) return s[j];
  for (int j = 3; j < n; j++) if (!P.b[s[j]].k) return s[j];
  for (int j = 0; j < n; j++) if (!P.b[s[j]].k) return s[j];
  for (int j = n - 1; j >= 0; j--) if (ok(s[j])) return s[j];
  return -1;
}
static real g_d;                                                        // Schrittweite für chance()
static bool chance(real q) { return rnd() < g_d / q; }                  // im Mittel alle q Jahre
static void add(const Ort &t, uint8_t k, Lageplan order, const char *shrt, real c = .02f) {
  const int i = plot(t, order); if (i < 0) return;
  raise(k, i, c); chron(shrt, i, k != K_MUEHLE && k != K_BRUNNEN && k != K_KIRCHE && have(k) < 2);
}
static int hillLot(const Ort &t) { for (int j = 0; j < t.nz; j++) { const int i = t.zone[j]; if (P.lev[i] == 1 && (!P.b[i].k || isHouse(P.b[i]))) return i; } return -1; }

static void town(Ort &t, real d, real y, real yt, bool first) {
  for (int j = 0; j < t.nz; j++) {                                      // Baustellen wachsen
    const int i = t.zone[j]; Bau &b = P.b[i]; if (!b.k || b.c >= 1) continue;
    const real slow = b.k == K_DOM ? 190 : b.k == K_KIRCHE || b.k == K_BURG || b.k == K_SCHLOSS ? 12 : y > 1850 ? 1.6f : 3;
    b.c = Min(1, b.c + d / slow * (b.k == K_DOM && (war(y) || (y > 1349 && y < 1380)) ? .2f : 1)); if (b.c >= 1 && b.k == K_DOM) chron("Dom fertig", i, true);
  }
  // Wohnhäuser: Zahl nach Einwohnern, Bauart nach der Zeit
  uint8_t H[12]; int nh = 0; for (int j = 0; j < t.ns; j++) if (isHouse(P.b[t.slots[j]])) H[nh++] = t.slots[j];
  const int n = (int)clamp(Rnd(1 + .85f * LOG2(Max(50, t.pop) / 50)), 1, first ? 7 : 4); const uint8_t st = styleAt(yt);
  if (nh < n) { if (chance(7)) { int i = -1; for (int j = 0; j < t.ns && i < 0; j++) if (!P.b[t.slots[j]].k) i = t.slots[j]; if (i >= 0) { clear(i); P.b[i] = house(st, y, .05f); } } }
  else if (nh > n && chance(14)) { const int i = H[nh - 1]; if (P.b[i].k == K_VILLA) bury(R_AMPHORE, i); P.b[i].k = K_NONE; }
  for (int j = 0; j < nh; j++) {
    const int i = H[j]; const Bau b = P.b[i]; if (!b.k || b.c < 1) continue;
    if (b.k == K_TRUEMMER) { if (y > 1947 && chance(6)) P.b[i] = house(st == K_MODERN ? (uint8_t)K_SIEDLUNG : st, y, .05f); continue; }
    int end = 3000; for (auto &s : STYLE) if (s.k == b.k) end = s.b;
    if (yt - end < 0) continue;
    const bool old = b.k == K_FACHWERK || b.k == K_BUERGER;
    if (chance(old && y > 1850 ? (dist(i, t.c) < 3 ? 900 : 160) : b.k == K_MIETSHAUS ? 260 : b.k == K_SIEDLUNG ? 150 : b.k == K_BLOCK ? 90 : 38)) { if (b.k == K_VILLA) bury(R_AMPHORE, i); P.b[i] = house(st, y, .05f); }
  }
  if (y > 1150 && y < 1800 && t.pop > 900 && chance(420)) {             // Stadtbrand
    int q = 0; for (int j = 0; j < nh; j++) if (P.b[H[j]].k == K_FACHWERK && q < 2 && rnd() < .6f) { P.b[H[j]] = house(st, y, .05f); q++; }
    if (q) chron("Großbrand", t.c);
  }
  // Wahrzeichen
  #define HAS(k) have(k, &t)
  if (y < -20 && first && t.pop > 120 && !have(K_RINGWALL) && chance(12)) add(t, K_RINGWALL, EDGE, "Ringwall");
  if (y > 0 && HAS(K_RINGWALL) && chance(25)) for (int j = 0; j < t.nz; j++) if (P.b[t.zone[j]].k == K_RINGWALL) { P.b[t.zone[j]].k = K_NONE; bury(R_SCHWERT, t.zone[j]); break; }
  if (y > 30 && y < 210 && t.pop > 230 && !HAS(K_TEMPEL) && have(K_TEMPEL) < 2 && chance(30)) add(t, K_TEMPEL, MID, "Tempel");
  if (y > 60 && y < 230 && first && t.pop > 200 && !have(K_AQUAEDUKT) && chance(25)) {
    int best = -1; for (int i = 0; i < N; i++) { if (!P.wald[i] || P.lev[i] >= 2 || dist(i, t.c) >= 14) continue; bool ok = true; for (int o = -1; o <= 1; o++) if (!wild(i + o) || P.lev[mo(i + o)] >= 2) ok = false; if (ok && (best < 0 || dist(i, t.c) < dist(best, t.c))) best = i; }
    if (best >= 0) { raise(K_AQUAEDUKT, best); chron("Aquädukt", best, true); }
  }
  if (y > 650 && t.pop > 60 && !HAS(K_KIRCHE) && !HAS(K_DOM) && chance(45)) add(t, K_KIRCHE, MID, "Kirche");
  if (y > 1050 && y < 1300 && t.pop > 160 && have(K_BURG) + have(K_RUINE) < 2 && !HAS(K_BURG) && chance(50)) { const int i = hillLot(t); if (i >= 0) { raise(K_BURG, i); chron("Eine Burg", i, true); } }
  if (y > 1150 && !t.city && t.pop > 480 && chance(20)) { t.city = (int16_t)Flo(y); chron("Stadtrecht", t.c, true); }
  if (yt > 1180 && y < 1830 && !HAS(K_MUEHLE) && chance(60)) add(t, K_MUEHLE, EDGE, "Windmühle");
  if (y > 1240 && y < 1420 && first && t.city && t.pop > 650 && !have(K_DOM) && chance(18)) add(t, K_DOM, MID, "Dombau", .12f);
  if (y > 1400 && y < 1900 && t.city && !HAS(K_BRUNNEN) && chance(40)) add(t, K_BRUNNEN, MID, "Marktplatz");
  if (y > 1695 && y < 1780 && first && !have(K_SCHLOSS) && t.pop > 380 && chance(16)) add(t, K_SCHLOSS, EDGE, "Das Schloss");
  else if (y > 1700 && HAS(K_SCHLOSS) && !HAS(K_PARK)) {
    int i = -1; for (int j = 0; j < t.nz && i < 0; j++) if (P.b[t.zone[j]].k == K_SCHLOSS) i = t.zone[j];
    for (int o = -1; o <= 1; o += 2) { const int j = mo(i + o); const Bau &b = P.b[j]; if (P.lev[j] >= 0 && P.lev[j] < 2 && (!b.k || isHouse(b) || b.k == K_MUEHLE || b.k == K_MAST)) raise(K_PARK, j, 1); }
  }
  if (yt > 1838 && y < 1950 && t.pop > 1400 && HAS(K_FABRIK) < (first ? 2 : 1) && chance(22)) add(t, K_FABRIK, EDGE, "Fabrik");
  if (y > 1956 && first && !have(K_FERNSEHTURM) && chance(6)) { int i = hillLot(t); if (i < 0) i = plot(t, EDGE); if (i >= 0) { raise(K_FERNSEHTURM, i); chron("Fernsehturm", i, true); } }
  if (yt > 1966 && t.pop > 6500 && HAS(K_HOCHHAUS) < (first ? 2 : 1) && chance(14)) add(t, K_HOCHHAUS, CITY, "Hochhaus");
  if (yt > 1998 && first && HAS(K_GLASTURM) < 1 && chance(8)) add(t, K_GLASTURM, CITY, "Glasturm");
  #undef HAS
}
static real townDist(int i) { real m = 99; for (int k = 0; k < P.nt; k++) m = Min(m, dist(i, P.town[k].c)); return m; }
template <class F> static int lots(uint8_t *c, F f) { int n = 0; for (int i = 0; i < N; i++) if (wild(i) && P.lev[i] < 3 && f(i)) c[n++] = (uint8_t)i; return n; }

static void country(real d, real y) {
  uint8_t c[N]; int n;
  for (int i = 0; i < N; i++) {
    Bau &b = P.b[i]; if (!b.k) continue;
    if (b.c < 1) { bool in = false; for (int k = 0; k < P.nt; k++) in |= inZone(P.town[k], i); if (!in) b.c = Min(1, b.c + d / (y > 1850 ? 1.4f : 6)); }
    if (b.k == K_TEMPEL) { if (y > 330 && chance(40)) { b.k = K_TEMPELRUINE; b.c = 1; chron("Tempelruine", i); } }
    else if (b.k == K_AQUAEDUKT) { if (!b.old && y > 400 && chance(40)) { b.old = true; b.c = 1; chron("Ruine", i); } }
    else if (b.k == K_BURG) { if (y > 1520 && chance(140)) { b.k = K_RUINE; chron("Burgruine", i); } }
    else if (b.k == K_MUEHLE) { if (y > 1895 && have(K_MUEHLE) > 1 && chance(25)) b.k = K_NONE; }
    else if (b.k == K_FABRIK) {
      if (y > 1985 && b.smoke) { b.smoke = false; if (!P.clean) { P.clean = true; chron("Saubere Luft", i); } }
      if (y > 1994 && have(K_FABRIK) > 1 && chance(14)) { b = house(K_MODERN, y, .05f); if (!P.loft) { P.loft = true; chron("Umbau", i); } }
    }
    else if (b.k == K_RAKETE && y > 1980) b.k = K_NONE;
  }
  if (!P.tower.on && y > 1690 && chance(30)) {                          // Leuchtturm
    int best = -1; for (int i = 0; i < N; i++) if (shore(i) && wild(i) && P.lev[i] < 2 && (best < 0 || townDist(i) < townDist(best))) best = i;
    if (best >= 0) { clear(best); P.tower.on = true; P.tower.i = (uint8_t)best; P.tower.built = .02f; chron("Leuchtturm", best, true); }
  }
  if (P.tower.on && P.tower.built < 1) P.tower.built = Min(1, P.tower.built + d / 3);
  // Eisenbahn: verbindet zwei Orte auf demselben Erdteil
  if (y > 1836) for (int a = 0; a < P.nt; a++) for (int b = a + 1; b < P.nt; b++) {
    const Ort &A = P.town[a], &B = P.town[b]; if (A.pop <= 0 || B.pop <= 0) continue;
    const int q = Rnd(ringd(B.c, A.c)), s = q < 0 ? -1 : 1, L = q < 0 ? -q : q; bool ok = true; for (int k = 0; k <= L; k++) if (sea(A.c + s * k)) ok = false;
    if (!ok || (P.rail[A.c] && P.rail[mo(A.c + s)] && P.rail[B.c])) continue;
    if (chance(9)) { for (int k = 0; k <= L; k++) P.rail[mo(A.c + s * k)] = 1; chron("Eisenbahn", mo(Rnd(A.c + q / (real)2)), true); }
  }
  if (y > 1905 && have(K_MAST) < 3 && chance(5)) {
    n = lots(c, [](int i) { if (P.lev[i] >= 2 || P.b[mo(i - 1)].k || P.b[mo(i + 1)].k) return false; for (int j = 0; j < N; j++) if (P.b[j].k == K_MAST && dist(i, j) < 4) return false; return true; });
    if (n) { const int i = c[pick(n)]; raise(K_MAST, i, 1); if (have(K_MAST) == 1) chron("Strom", i, true); }
  }
  if (y > 1960 && y < 1969 && !have(K_RAKETE) && chance(y > 1966 ? .4f : 3)) {
    n = lots(c, [](int i) { return P.lev[i] < 1; }); int i = n ? c[0] : -1; for (int j = 0; j < N && i < 0; j++) if (P.field[j] || P.b[j].k == K_MAST) i = j;
    if (i >= 0) { raise(K_RAKETE, i, 1); chron("Rakete", i, true); }
  }
  if (y > 1994 && have(K_WINDRAD) < clamp((y - 1990) / 8, 1, 4) && chance(2.5f)) {
    n = lots(c, [](int i) { return P.lev[i] > 1 || (P.lev[i] > 0 && !P.wood[i].k); }); if (!n) n = lots(c, [](int) { return true; });
    if (n) { const int i = c[pick(n)]; raise(K_WINDRAD, i); if (have(K_WINDRAD) < 2) chron("Windrad", i, true); }
  }
  if (y > 2008 && have(K_SOLAR) < 2 && chance(6)) {
    n = lots(c, [](int i) { return P.lev[i] < 1 && !P.wood[i].k; }); int i = n ? c[0] : -1; for (int j = 0; j < N && i < 0; j++) if (P.field[j]) i = j;
    if (i >= 0) { raise(K_SOLAR, i, 1); if (have(K_SOLAR) < 2) chron("Solarstrom", i); }
  }
  // Wald: gerodet, nachgewachsen, aufgeforstet
  for (int i = 0; i < N; i++) if (P.wood[i].k && P.wood[i].stump > 0 && chance(1.2f)) P.wood[i].k = W_NONE;
  const int open = lots(c, [](int) { return true; }); P.wmax = (int16_t)Rnd(open * CURVE(WOODS, y));
  int nt = 0, cut = -1; for (int j = 0; j < open; j++) if (alive(P.wood[c[j]])) { nt++; if (cut < 0 || townDist(c[j]) < townDist(cut)) cut = c[j]; }
  if (nt > P.wmax + 1) { if (chance(5)) P.wood[cut].stump = .01f; }
  else if (nt < P.wmax - 1 && chance(4)) {
    uint8_t f[N], u[N]; int nf = 0, nu = 0; for (int j = 0; j < open; j++) if (!P.wood[c[j]].k && P.wet[c[j]] > .08f) { f[nf++] = c[j]; if (P.lev[c[j]] > 0) u[nu++] = c[j]; }
    const bool up = nu && rnd() < .7f; n = up ? nu : nf;
    if (n) { const int i = (up ? u : f)[pick(n)]; const uint8_t k = kindFor(i); const real s = .35f + rnd() * .4f; P.wood[i] = plant(k, s); if (y > 1820 && !P.forst) { P.forst = true; chron("Aufforstung", i); } }
  }
  if (y > 1830 && P.bear.on) { P.bear.on = false; chron("Letzter Bär", -1); }
}
static void civYear(real d) {
  g_d = d; const int e0 = eraOf(P.year); P.year = Min(P.year + d, TODAY); const real y = P.year; const int e1 = eraOf(y);
  if (e1 != e0) chron(ERA[e1].n, -1, true);
  while (P.done < NEV && y >= EVENTS[P.done].y) { const int k = P.done++; chron(EVENTS[k].s, EVENTS[k].y == 1969 ? findB(K_RAKETE) : EVENTS[k].w == E_BOMBEN ? P.town[mainTown()].c : -1, true); wirkung(k); }
  const real cold = Min(0, CURVE(WARM, y) + .3f); const int top = folkSum() > 0 ? mainTown() : -1;
  for (int k = 0; k < P.nt; k++) {
    Ort &t = P.town[k];
    if (t.pop <= 0) {
      if (y >= t.from) { t.pop = 45; t.from = 9999; int i = -1; for (int j = 0; j < t.ns && i < 0; j++) if (!P.b[t.slots[j]].k) i = t.slots[j]; if (i < 0) i = t.c; clear(i); const uint8_t st = styleAt(y); P.b[i] = house(st, y, .1f); chron(nameOf(t), i); }
      continue;
    }
    const real yt = y + t.lead; t.lead = Max(0, t.lead - d * .12f);
    // Ernte: jedes Feld nach Feuchte, Höhe und Klima
    real h = 0; int nf = 0, f0 = 0; bool port = false; for (int j = 0; j < t.nz; j++) { const int i = t.zone[j]; port |= shore(i); if (P.field[i] == t.id + 1) { if (!nf++) f0 = i; h += fertile(i); } }
    t.harv = nf ? h / nf : .5f;
    const real food = Max(.6f, h) * CURVE(FEED, yt, true) * t.luck * (1 + cold * .13f) * (war(y) ? .82f : 1);
    const real K = Max(30, food * (port && y > 1150 ? 1.25f : 1) * (k == top && y > 1100 ? 1.5f : 1)), r = (y < 1800 ? .011f : .024f) + (t.lead > 1 ? .01f : 0);
    t.pop += t.pop * clamp(r * (1 - t.pop / K), -.05f, .05f) * d; t.pop *= 1 + (rnd() - .5f) * .012f * Sqrt(d);
    if (nf && t.harv < .42f && y < 1880 && rnd() < d * .05f) { t.pop *= .93f; chron("Dürre", f0); }
    fields(t, d, yt); town(t, d, y, yt, k == top);
    if (t.pop < 25) { chron("Verlassen", t.c); for (int j = 0; j < t.nz; j++) { const int i = t.zone[j]; if (isHouse(P.b[i])) P.b[i].k = K_NONE; if (P.field[i] == t.id + 1) P.field[i] = 0; } t.pop = 0; t.from = y + 60 + rnd() * 120; }
  }
  country(d, y);
}
void geschichte(real d) { P.ya += d; while (P.ya >= .2f) { const real q = Min(1, P.ya); P.ya -= q; civYear(q); } }

// ---------- Anfang: zwei Erdteile, zwei Gebirge, zwei Meere, eine Insel
static void terrain() {
  int8_t l[N + 24]; int n = 0; auto put = [&](int v) { if (n < N + 24) l[n++] = (int8_t)v; };
  auto plain = [&](int len, int hill) { for (int i = 0; i < len; i++) put(i == hill ? 1 : 0); }; auto wood = [&](int len) { for (int i = 0; i < len; i++) put(rnd() < .55f ? 11 : 10); };
  static const int8_t M1[2][6] = { { 11, 2, 3, 2, 3, 2 }, { 2, 3, 2, 3, 2, 11 } }, M2[2][5] = { { 11, 2, 3, 2, 11 }, { 2, 3, 2, 2, 11 } };
  const int a = 9 + pick(2), b = 8 + pick(2), c = 9 + pick(2), w1 = 4 + pick(2), w2 = 3 + pick(2), m1 = pick(2), m2 = pick(2), o = N - a - b - c - 9 - w1 - w2 - 3 - 6 - 5 - 5 - 2, o1 = o / 2 + pick(3) - 1;
  for (int i = 0; i < o1; i++) put(-1);
  put(10); put(11); for (int i = o1; i < o; i++) put(-1);
  plain(a, a - 2); wood(w1); for (int v : M1[m1]) put(v); plain(b, 1); for (int i = 0; i < 5; i++) put(-1); plain(c, pick(2) ? 1 : c - 2); wood(w2); for (int v : M2[m2]) put(v); wood(3); plain(9, 7);
  const bool turn = pick(2); for (int i = 0; i < N; i++) { const int v = l[turn ? N - 1 - i : i]; P.lev[i] = (int8_t)(v > 9 ? v - 10 : v); P.wald[i] = v > 9; }
}
static void settle() {                                                  // Orte entstehen in den ebenen Landstrichen
  uint8_t run[8][12], len[8] = { 0 }; int nr = 0, start = 0; while (!(sea(start) && !sea(start + 1))) start++;
  for (int k = 1; k <= N; k++) { const int i = mo(start + k); if (P.lev[i] >= 0 && P.lev[i] < 2 && !P.wald[i]) { if (nr < 8 && len[nr] < 12) run[nr][len[nr]++] = (uint8_t)i; } else if (nr < 8) { if (len[nr] >= 6) nr++; else len[nr] = 0; } }
  uint8_t o[8] = { 0, 1, 2, 3, 4, 5, 6, 7 }, nm[6] = { 0, 1, 2, 3, 4, 5 };
  for (int a = 1; a < nr; a++) for (int b = a; b > 0 && len[o[b]] > len[o[b - 1]]; b--) { uint8_t t = o[b]; o[b] = o[b - 1]; o[b - 1] = t; }
  for (int a = 5; a > 0; a--) { const int b = pick(a + 1); uint8_t t = nm[a]; nm[a] = nm[b]; nm[b] = t; }
  P.nt = (uint8_t)mini(4, nr);
  for (int k = 0; k < P.nt; k++) {
    Ort &t = P.town[k]; const uint8_t *r = run[o[k]]; t.nz = len[o[k]]; memcpy(t.zone, r, t.nz); t.id = (uint8_t)k; t.name = k < 3 ? nm[k] : (uint8_t)(6 + pick(3));
    int ci = -1; for (int j = 1; j < t.nz - 1; j++) if (P.lev[r[j]] == 0 && (ci < 0 || Abs(j - t.nz / (real)2) < Abs(ci - t.nz / (real)2))) ci = j;
    t.c = r[ci]; t.pop = k < 3 ? 90 + rnd() * 60 : 0; t.from = k < 3 ? Y0 : 1020 + pick(130); t.luck = .85f + rnd() * .3f; t.harv = 1;
    for (int d = 0; d < 12; d++) for (int s = 1; s >= -1; s -= 2) { if (d == 0 && s < 0) continue; const int i = mo(t.c + s * d); if (inZone(t, i) && (P.lev[i] == 0 || d < 2)) t.slots[t.ns++] = (uint8_t)i; }
    if (t.pop > 0) { P.b[t.c] = house(K_RUNDHUETTE, Y0); P.b[t.slots[1]] = house(K_RUNDHUETTE, Y0); }
  }
  uint8_t c[N]; int n = 0, st = -1; for (int i = 0; i < N; i++) if (wild(i) && P.lev[i] < 2 && townDist(i) >= 3) { c[n++] = (uint8_t)i; if (P.lev[i] == 0) st = i; }
  if (st >= 0) { P.b[st] = house(K_STEINKREIS, -2000); P.b[st].f = 1; }
  for (int k = 0; k < 2 && n; k++) { const int i = c[pick(n)]; if (!P.nr || Abs(ringd(P.relic[0].a, i)) >= 2) { Rest &r = P.relic[P.nr++]; r.k = R_SAURIER; r.a = i + .1f; r.f = rnd() < .5f ? 1 : -1; } }
}
void born(int32_t seed, double now, void (*progress)(int)) {
  memset(&P, 0, sizeof P); P.seed = P.rs = seed; terrain(); int nS = seaN();
  for (int i = 0; i < N; i++) { const int l = P.lev[i]; P.hpx[i] = l < 0 ? -15 : LEVEL[l]; P.soil[i] = l < 0 ? 0 : .4f; P.hum[i] = .12f; P.tm[i] = 8; P.grass[i] = l == 0 || l == 1 ? .5f : 0; P.wet[i] = .4f; }
  P.sea = nS * CAP - 20; P.level = 1; P.p = 1013; P.pAuto = true; P.wind = P.wn = .5f; P.cid = P.sid = 1; P.year = Y0; P.wmax = 20; settle();
  for (int i = 0; i < N; i++) if (wild(i) && P.lev[i] < 3 && rnd() < (P.lev[i] || P.wald[i] ? .85f : .45f)) { const uint8_t k = P.lev[i] ? W_FIR : rnd() < .2f ? W_BUSH : W_LEAF; const real s = .4f + rnd() * .5f; P.wood[i] = plant(k, s); }
  const int days = 240, H = 3, steps = days * 24 / H; P.t = now - (double)days * 86400;       // Klima einlaufen lassen
  for (int k = 0; k < steps; k++) { natur(H); if (progress && k % 16 == 0) progress(k * 100 / steps); }
  P.t = now; P.year = Y0; chron("Eisenzeit", P.town[0].c, true);
}

// ---------- Eingriffe. Rückgabe: Text fürs Display
const char *actRain(int i) {
  if (P.level < .35f) return "Zu wenig Meer";
  Wolke *c = nearCloud(i, 1.5f); if (!c) { if (P.nc >= MAXC) return "Himmel ist voll"; c = &P.cl[P.nc++]; memset(c, 0, sizeof *c); c->id = P.cid++; }
  const real q = Min(1.1f, P.sea * .1f); P.sea -= q; c->m += q; c->a = i; c->rain = true; c->snow = P.T[i] < .8f;
  return c->snow ? "Es schneit" : "Es regnet";
}
const char *actSun(int i) {
  int n = 0; for (int k = 0; k < P.nc; k++) { const Wolke c = P.cl[k]; if (Abs(ringd(c.a, i)) < 2.6f) for (int o = 3; o < 7; o++) { P.hum[mo(i + o)] += c.m / 8; P.hum[mo(i - o)] += c.m / 8; } else P.cl[n++] = c; } P.nc = (uint8_t)n;
  for (int o = -2; o <= 2; o++) { real &h = P.heat[mo(i + o)]; h = Min(16, h + 11 - (o < 0 ? -o : o) * 3); }
  return "Es wird warm";
}
const char *actLand(int i, int d) {
  const int l = P.lev[i], n = l + d < -1 ? -1 : l + d > 3 ? 3 : l + d; if (n == l) return d > 0 ? "Höher geht nicht" : "Tiefer geht nicht";
  if (P.tower.on && P.tower.i == i) return "Da steht der Turm";
  if (P.b[i].k) return isHouse(P.b[i]) ? "Hier wohnt jemand" : "Hier steht etwas";
  if (l < 0 && seaN() <= 4) return "Das Meer bleibt";
  if (n < 0 && seaN() >= 26) return "Genug Meer";
  if (n < 0) toSea(i); else { P.lev[i] = (int8_t)n; if (l < 0) { P.sea += P.soil[i]; P.soil[i] = 0; P.wet[i] = .4f; } if (n > 2) P.wood[i].k = W_NONE; if (n > 1) P.field[i] = 0; }
  P.level = P.sea / (CAP * seaN()); return "";
}
const char *actSeed(int i, bool &ok) {
  ok = false; if (sea(i)) return "Nicht im Meer"; if (P.lev[i] > 2) return "Hier ist nur Fels";
  if (P.tower.on && P.tower.i == i) return "Da steht der Turm";
  if (P.b[i].k) return "Hier steht etwas"; if (P.field[i]) return "Das ist ein Acker";
  if (alive(P.wood[i])) return "Hier wächst was";
  ok = true; P.wood[i] = plant(kindFor(i)); return P.tm[i] < 6 ? "Wartet auf Wärme" : "Gesät";
}
const char *actIdea(int i) {
  Ort *t = townAt(i, 5); if (!t || t->pop <= 0) return "Hier ist niemand";
  if (t->lead > 34) return "Erst mal umsetzen";
  const char *q = "Fusionskraft"; for (auto &e : IDEAS) if (e.y > P.year + t->lead * .5f) { q = e.n; break; }
  t->lead = Min(45, t->lead + 18); chron(q, t->c); return P.ev[0].s;
}
void actWind(real v) { P.wuV = v; P.wuT = P.t + 5 * 86400; }
