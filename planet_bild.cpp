// planet_bild.cpp
// ---------------
// Kleiner Planet: alles, was gezeichnet wird. 128 x 64 Pixel, 1 Bit.
// Alles wird aus Formen gerechnet (Kreis, Ellipse, Vieleck, Strich), damit jedes
// Ding in jeder Schräglage auf dem runden Planeten sauber aussieht. Tags gefüllt
// mit schwarzem Rand, nachts nur der Umriss.
// Reine Rechenfunktionen, kein Hardwarezugriff.
#pragma GCC optimize ("O2")
#include "planet_kern.h"

uint8_t fb[SW * SH];                         // das Bild
Kamera  cam = { 0, R0 + 47, R0 };

// Die Form, die gerade entsteht. Zwei Pixel Rand mit -1 ersparen jede Randabfrage.
static const int MW = SW + 4;
static int8_t  mk[(SH + 4) * MW];
static int8_t *const mask = mk + 2 * MW + 2;
static int  bx0 = SW, by0 = SH, bx1 = -1, by1 = -1;       // ihr Rahmen
static int  nl = -1, nr = 999;                            // Nacht: Spalten links von nl und ab nr
static real LIT = 0;                                      // Anteil heller Fenster
static real YEAR = 0;
static int  HALO = 1;                                     // schwarzer Rand: 2 für alles, was vor Häusern steht
static bool holdOn = false;                               // Baustelle: nur bis zur Höhe holdV zeichnen
static real holdV = 0;
static const Bild *Q = nullptr;                           // das laufende Bild

static inline bool nt(int x) { return x < nl || x >= nr; }
static inline void dot(int x, int y, uint8_t v = 1) { if ((unsigned)x < (unsigned)SW && (unsigned)y < (unsigned)SH) fb[y * SW + x] = v; }
static inline void dotr(real x, real y, uint8_t v = 1) { dot(Rnd(x), Rnd(y), v); }
static void maskInit() { static bool done = false; if (!done) { memset(mk, -1, sizeof mk); for (int y = 0; y < SH; y++) memset(mask + y * MW, 0, SW); done = true; } }
static void frameReset() { bx0 = SW; by0 = SH; bx1 = -1; by1 = -1; }
static void maskClear() { for (int y = by0; y <= by1; y++) memset(mask + y * MW + bx0, 0, bx1 - bx0 + 1); frameReset(); }

// ---------- Formen im Koordinatensystem eines Dings: u nach rechts, v nach oben
struct Lage { real x, y, s, c, k, f, vmin; };
static Lage T = { 0, 0, 0, 1, 1, 1, -99 };
static void at(real a, real z = 0, real k = 1, real f = 1) {           // auf dem Planeten: Feld a, Höhe z
  real th = ringd(a, cam.rot) * STEP, s = Sin(th), c = Cos(th), r = cam.r + z;
  T = { CX + r * s, cam.cy - r * c, s, c, k, f, -99 };
}
static void flat(real x, real y) { T = { x, y, 0, 1, 1, 1, -99 }; }
static inline real toX(real u, real v) { return T.x + (u * T.f * T.c + v * T.s) * T.k; }
static inline real toY(real u, real v) { return T.y + (u * T.f * T.s - v * T.c) * T.k; }

// Werte: 0 Loch, 1 weiß, 2 schwarze Linie, 3 schwarze Linie, die nachts weiß wird, 4 leuchtet immer
static inline void cell(int8_t *m, int val) { if (val > 1 && val < 4 && !*m) return; *m = (int8_t)val; }   // Linien nur innerhalb der Form
static inline void grow(int x0, int x1, int y) { if (x0 < bx0) bx0 = x0; if (x1 > bx1) bx1 = x1; if (y < by0) by0 = y; if (y > by1) by1 = y; }
static inline bool cut() { return T.vmin > -90 || holdOn; }
static void span(int y, int x0, int x1, int val) {                      // eine Zeile füllen
  if ((unsigned)y >= (unsigned)SH) return;
  if (x0 < 0) x0 = 0;
  if (x1 > SW - 1) x1 = SW - 1;
  if (x0 > x1) return;
  if (cut()) {
    real lv = ((x0 - T.x) * T.s - (y - T.y) * T.c) / T.k, d = T.s / T.k;
    int a = x1 + 1, b = x0 - 1;
    for (int x = x0; x <= x1; x++, lv += d) if (lv >= T.vmin && !(holdOn && lv > holdV)) { cell(mask + y * MW + x, val); if (x < a) a = x; b = x; }
    if (a <= b) grow(a, b, y);
    return;
  }
  int8_t *m = mask + y * MW + x0, *e = mask + y * MW + x1;
  if (val > 1 && val < 4) { for (; m <= e; m++) if (*m) *m = (int8_t)val; }
  else for (; m <= e; m++) *m = (int8_t)val;
  grow(x0, x1, y);
}
template <class F> static void area(real u, real v, real r, int val, F fn) {   // allgemeine Form: fn(u, v) sagt, was drin ist
  real px = toX(u, v), py = toY(u, v), rr = r * T.k + 1.5f;
  int x0 = maxi(0, Flo(px - rr)), x1 = mini(SW - 1, Cei(px + rr)), y0 = maxi(0, Flo(py - rr)), y1 = mini(SH - 1, Cei(py + rr));
  real ik = 1 / T.k, du = T.c * ik * T.f, dv = T.s * ik; bool c = cut();
  for (int y = y0; y <= y1; y++) {
    real dx = x0 - T.x, dy = y - T.y, lu = (dx * T.c + dy * T.s) * ik * T.f, lv = (dx * T.s - dy * T.c) * ik;
    int8_t *m = mask + y * MW + x0; int a = SW, b = -1;
    for (int x = x0; x <= x1; x++, m++, lu += du, lv += dv) {
      if (c && (lv < T.vmin || (holdOn && lv > holdV))) continue;
      if (!fn(lu, lv)) continue;
      if (val > 1 && val < 4 && !*m) continue;
      *m = (int8_t)val; if (x < a) a = x; b = x;
    }
    if (a <= b) grow(a, b, y);
  }
}
static void disc(real u, real v, real r, int val = 1) {
  real px = toX(u, v), py = toY(u, v), q = r * T.k; if (q <= 0) return;
  int y0 = maxi(0, Cei(py - q)), y1 = mini(SH - 1, Flo(py + q));
  for (int y = y0; y <= y1; y++) { real d = q * q - (y - py) * (y - py); if (d < 0) continue; d = Sqrt(d); span(y, Cei(px - d), Flo(px + d), val); }
}
static void oval(real u, real v, real ru, real rv, real rot = 0, int val = 1) {
  real c = Cos(rot), s = Sin(rot), iu = 1 / (ru * ru), iv = 1 / (rv * rv);
  area(u, v, Max(ru, rv), val, [=](real a, real b) { real p = (a - u) * c + (b - v) * s, q = (b - v) * c - (a - u) * s; return p * p * iu + q * q * iv <= 1; });
}
static void stroke(real u0, real v0, real u1, real v1, real w = 1, int val = 1) {   // w in Bildpunkten
  real ax = toX(u0, v0), ay = toY(u0, v0), bx = toX(u1, v1), by = toY(u1, v1), dx = bx - ax, dy = by - ay, L = dx * dx + dy * dy, il = L > 0 ? 1 / L : 0;
  real h = w / 2 + .02f * T.k, h2 = h * h + .02f * T.k * T.k, e = Sqrt(h2) + (real).01f;
  int x0 = maxi(0, Flo(Min(ax, bx) - e)), x1 = mini(SW - 1, Cei(Max(ax, bx) + e)), y0 = maxi(0, Flo(Min(ay, by) - e)), y1 = mini(SH - 1, Cei(Max(ay, by) + e));
  for (int y = y0; y <= y1; y++) {
    int a = SW, b = -1; real q = y - ay, p = x0 - ax;
    for (int x = x0; x <= x1; x++, p += 1) {
      real t = clamp((p * dx + q * dy) * il, 0, 1), m = p - t * dx, n = q - t * dy;
      if (m * m + n * n <= h2) { if (x < a) a = x; b = x; } else if (b >= 0) break;        // eine Zeile ist immer ein Stück
    }
    if (a <= b) span(y, a, b, val);
  }
}
static void path(L2 pts, real w = 1, int val = 1) { const P2 *p = pts.begin(); for (size_t i = 1; i < pts.size(); i++) stroke(p[i - 1].a, p[i - 1].b, p[i].a, p[i].b, w, val); }
static void polyN(const P2 *p, int n, int val) {                         // Vieleck zeilenweise: Schnittpunkte suchen, dazwischen füllen
  real X[18], Y[18], lo = 1e9f, hi = -1e9f; if (n > 18) n = 18;
  for (int i = 0; i < n; i++) { X[i] = toX(p[i].a, p[i].b); Y[i] = toY(p[i].a, p[i].b); lo = Min(lo, Y[i]); hi = Max(hi, Y[i]); }
  int y0 = maxi(0, Cei(lo)), y1 = mini(SH - 1, Flo(hi));
  for (int y = y0; y <= y1; y++) {
    real c[18]; int m = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) if ((Y[i] > y) != (Y[j] > y)) {
      real x = (X[j] - X[i]) * (y - Y[i]) / (Y[j] - Y[i]) + X[i]; int k = m++; while (k > 0 && c[k - 1] > x) { c[k] = c[k - 1]; k--; } c[k] = x;
    }
    for (int i = 0; i + 1 < m; i += 2) span(y, Cei(c[i]), Cei(c[i + 1]) - 1, val);
  }
}
static void poly(L2 pts, int val = 1) { polyN(pts.begin(), (int)pts.size(), val); }
static void box(real u0, real v0, real u1, real v1, int val = 1) { P2 p[4] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } }; polyN(p, 4, val); }
// Pixelbild, Fuß der Figur bei v0, Mitte bei u0: '#' weiß, 'o' schwarz, 'x' schwarz, nachts weiß
static void art(const char *const *rows, int h, real u0 = 0, real v0 = 0) {
  int w = (int)strlen(rows[0]); real hw = w / (real)2 + .001f, r = Sqrt((real)(w * w + h * h)) / 2 + 1, px = toX(u0, v0 + h / (real)2), py = toY(u0, v0 + h / (real)2), rr = r * T.k + 1.5f, ik = 1 / T.k;
  int x0 = maxi(0, Flo(px - rr)), x1 = mini(SW - 1, Cei(px + rr)), y0 = maxi(0, Flo(py - rr)), y1 = mini(SH - 1, Cei(py + rr));
  for (int y = y0; y <= y1; y++) {
    int a = SW, b = -1;
    for (int x = x0; x <= x1; x++) {
      real dx = x - T.x, dy = y - T.y, u = (dx * T.c + dy * T.s) * ik * T.f, v = (dx * T.s - dy * T.c) * ik;
      int c = Flo(u - u0 + hw), q = h - 1 - Flo(v - v0 + .5f); if (c < 0 || q < 0 || c >= w || q >= h) continue;
      char z = rows[q][c]; if (z == '.') continue;
      mask[y * MW + x] = z == 'o' ? 2 : z == 'x' ? 3 : 1; if (x < a) a = x; b = x;
    }
    if (a <= b) grow(a, b, y);
  }
}
#define ART(rows, ...) art(rows, (int)(sizeof(rows) / sizeof(rows[0])), ##__VA_ARGS__)

// Form ins Bild: tags weiß mit schwarzem Rand, nachts nur der Umriss
enum Mode : uint8_t { AUTO, FILL, BARE };
static void put(Mode mode = AUTO) {
  if (bx1 < bx0) return;
  int Y0 = maxi(0, by0 - HALO), Y1 = mini(SH - 1, by1 + 1), X0 = maxi(0, bx0 - HALO), X1 = mini(SW - 1, bx1 + HALO);
  for (int y = Y0; y <= Y1; y++) {
    const int8_t *m = mask + y * MW + X0; uint8_t *o = fb + y * SW + X0;
    for (int x = X0; x <= X1; x++, m++, o++) {
      bool n = mode == AUTO && nt(x);
      if (*m == 0) {
        if (n) continue;
        bool side = m[-1] > 0 || m[1] > 0 || m[-MW] > 0 || m[MW] > 0;
        if (HALO > 1 && !side && (m[-2] > 0 || m[2] > 0 || m[-2 * MW] > 0)) *o = 0;
        if (mode != BARE && (side || m[-MW - 1] > 0 || m[-MW + 1] > 0 || m[MW - 1] > 0 || m[MW + 1] > 0)) *o = 0;
        continue;
      }
      if (*m == 4) *o = 1;
      else if (n) *o = *m == 3 || !m[-1] || !m[1] || !m[-MW] || !m[MW];
      else *o = *m == 1;
    }
  }
  maskClear();
}
static void wipe() { for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) if (mask[y * MW + x]) fb[y * SW + x] = 0; maskClear(); }   // Form ausstanzen

// ---------- Schrift (U8g2, Lucida Sans fett)
struct Glyph { uint8_t code, w, h; int8_t xo, yo; uint8_t dw; uint16_t off; };
struct Font { const Glyph *g; uint8_t n; const uint8_t *bits; };
#include "planet_schrift.h"
static const Glyph &glyph(const Font &f, uint8_t c) { for (int i = 0; i < f.n; i++) if (f.g[i].code == c) return f.g[i]; return f.g['?' - 32]; }
static uint8_t nextChar(const char *&s) {                                // UTF-8 -> Latin-1
  uint8_t c = (uint8_t)*s++; if (c < 0x80 || !*s) return c;
  uint8_t d = (uint8_t)*s++; return (uint8_t)((c << 6) | (d & 0x3F));
}
static int textW(const Font &f, const char *s) { int w = 0; while (*s) w += glyph(f, nextChar(s)).dw; return w; }
static void text(const Font &f, real xr, int y, const char *s, uint8_t v = 1) {
  int x = Rnd(xr);
  while (*s) {
    const Glyph &g = glyph(f, nextChar(s)); const uint8_t *b = f.bits + g.off; int nb = (g.w + 7) / 8;
    for (int r = 0; r < g.h; r++, b += nb) for (int c = 0; c < g.w; c++) if (b[c >> 3] >> (7 - (c & 7)) & 1) dot(x + g.xo + c, y - (g.yo + g.h - 1 - r), v);
    x += g.dw;
  }
}
void schild(const char *s) {
  const int y = 62, w = textW(FS, s), x = Rnd(CX - w / (real)2);
  for (int yy = y - 10; yy <= y + 1; yy++) for (int xx = x - 5; xx <= x + w + 4; xx++) if (!((yy == y - 10 || yy == y + 1) && (xx < x - 3 || xx > x + w + 2))) dot(xx, yy, 1);
  for (int xx = x - 6; xx <= x + w + 5; xx++) dot(xx, y - 11, 0);
  for (int yy = y - 10; yy <= y + 1; yy++) { dot(x - 6, yy, 0); dot(x + w + 5, yy, 0); }
  text(FS, x, y - 1, s, 0);
}

// ---------- Boden: Höhe über dem Feld a (in Pixeln), negativ = Meeresboden
static const real SEABED = 15;
real solid(real a) {
  int fl = Flo(a), i0 = mo(fl), i1 = i0 + 1 == N ? 0 : i0 + 1; real t = a - fl, h0 = P.hpx[i0], h1 = P.hpx[i1]; bool w0 = h0 < 0, w1 = h1 < 0;
  if (w0 && w1) return -SEABED + 1.5f * Sin(a * 5.1f);
  if (w0) { real q = t * 2; return t < .5f ? -SEABED * Sqrt(1 - q * q * q) : h1 * smooth((t - .5f) * 2); }
  if (w1) { real q = (1 - t) * 2; return t > .5f ? -SEABED * Sqrt(1 - q * q * q) : h0 * smooth(1 - t * 2); }
  bool up = h0 > h1; real d = up ? t : 1 - t, hi = up ? h0 : h1, lo = up ? h1 : h0, sharp = clamp((hi - 9) / 8, 0, 1);
  if (sharp <= 0) return mix(hi, lo, smooth(d));
  real h = mix(hi, lo, mix(smooth(d), d > 0 ? Pow(d, .8f) : 0, sharp)), rough = clamp((h - 8) / 8, 0, 1) * Min(1, d * 5) * sharp;
  return h + rough * (1.1f * Sin(a * 14.7f) + .8f * Sin(a * 31.3f + 1));
}
static real at1(const real *A, real a) { int fl = Flo(a), i = mo(fl); real t = smooth(a - fl); return mix(A[i], A[i + 1 == N ? 0 : i + 1], t); }
static real waterZ() { return -1.5f - (1 - clamp(P.level, 0, 1)) * 7; }
static real snowPx(real a) { real s = at1(P.snow, a); return s <= .02f ? 0 : Min(4.5f, 1 + s * 9); }
real groundZ(real a) { return solid(a) + snowPx(a); }

static real peakH(int i) { real h = P.hpx[mo(i)]; return h > 11 && h >= P.hpx[mo(i - 1)] && h > P.hpx[mo(i + 1)] ? h : 0; }
static inline real angle(real dx, real dy) { real t = dx / dy, q = t * t; return t * (1 - q * (real)(1.0f / 3) + q * q * .2f - q * q * q * (real)(1.0f / 7)) / STEP; }   // atan für flache Winkel
static void drawGround(real tv) {
  // Profil einmal je Bild ausrechnen, dann nur noch nachschlagen
  static const int M = 340; static real S[M + 1], Wn[M + 1], Gr[M + 1], So[M + 1];
  const real a0 = cam.rot - 3.4f, r2max = (cam.r + 34) * (cam.r + 34), wz = waterZ(), ice = P.ice;
  for (int j = 0; j <= M; j++) { real a = a0 + j * .02f; S[j] = solid(a); Wn[j] = S[j] < 0 ? 0 : snowPx(a); Gr[j] = at1(P.grass, a); So[j] = at1(P.soil, a); }
  real pk[12]; const int pc = Flo(cam.rot) - 5; for (int j = 0; j < 12; j++) pk[j] = peakH(pc + j);
  // drei Zeilen im Wechsel: Himmel 0, Land 1, Wasser 2, mit Rand
  static int8_t L3r[3][SW + 2]; static real Zr[2][SW]; static int16_t Jr[2][SW]; static real Ar[2][SW];
  auto row = [&](int y, int8_t *l, real *z, int16_t *jj, real *aa) {
    l[0] = l[SW + 1] = 9;
    if (y >= SH) { for (int x = 1; x <= SW; x++) l[x] = 1; return; }
    real dy = cam.cy - y;
    for (int x = 0; x < SW; x++) {
      real dx = x - CX, d = dx * dx + dy * dy; if (d > r2max) { l[x + 1] = 0; continue; }
      real q = Sqrt(d) - cam.r, a = cam.rot + angle(dx, dy); int j = Rnd((a - a0) * 50); j = j < 0 ? 0 : j > M ? M : j;
      z[x] = q; jj[x] = (int16_t)j; aa[x] = a; l[x + 1] = q < S[j] + Wn[j] ? 1 : S[j] < 0 && q < wz ? 2 : 0;
    }
  };
  int8_t *up = L3r[0], *me = L3r[1], *dn = L3r[2]; memset(up, 0, SW + 2); up[0] = up[SW + 1] = 9;
  row(0, me, Zr[0], Jr[0], Ar[0]);
  for (int y = 0; y < SH; y++) {
    row(y + 1, dn, Zr[(y + 1) & 1], Jr[(y + 1) & 1], Ar[(y + 1) & 1]);
    const real *z = Zr[y & 1], *aa = Ar[y & 1]; const int16_t *jj = Jr[y & 1]; uint8_t *o = fb + y * SW;
    for (int x = 0; x < SW; x++) {
      const int8_t l = me[x + 1], lf = me[x], ri = me[x + 2], u1 = up[x + 1], d1 = dn[x + 1]; const bool night = nt(x);
      if (!l) { if (o[x] && !night && (lf == 1 || lf == 2 || ri == 1 || ri == 2 || d1 == 1 || d1 == 2)) o[x] = 0; continue; }
      const real zz = z[x], a = aa[x]; const int J = jj[x]; const real s = S[J], w = Wn[J];
      if (l == 2) {                                                      // Wasser: Oberfläche als Linie, darunter wenige Wellen; Eis als Platte
        real dep = wz - zz;
        if (ice > .05f && dep < 1 + ice * 3) { o[x] = night ? dep < 1 || dep >= ice * 3 : 1; continue; }
        o[x] = dep < 1.1f + Sin(a * 4.2f + tv * 1.3f) * .3f;
        if (ice < .5f && dep > 3.5f && dep < 11.5f) for (int q = 0; q < 2; q++) { real dd = q ? 10 : 5, k = q ? 2.1f : 2.6f, off = q ? 2 : 0; if (Abs(dep - dd) < 1.4f && Abs(dep - dd - Sin(a * 6 + tv + off) * .8f) < .5f && Sin(a * k + off + tv * .25f) > .55f) o[x] = 1; }
        continue;
      }
      if (night) { o[x] = lf == 0 || lf == 2 || ri == 0 || ri == 2 || u1 == 0 || u1 == 2 || d1 == 0 || d1 == 2; continue; }
      uint8_t v = 1; const real depth = s - zz; const int c0 = Rnd(a), pj = c0 - pc;
      int pi = -999; real ph = 0; if (pj >= 1 && pj < 11) { if (pk[pj] > 0) { pi = c0; ph = pk[pj]; } else if (pk[pj - 1] > 0) { pi = c0 - 1; ph = pk[pj - 1]; } else if (pk[pj + 1] > 0) { pi = c0 + 1; ph = pk[pj + 1]; } }
      const real u = (a - pi) * ARC;
      if (ph > 0 && s > 5 && Abs(u) < 30) {                              // Gipfel: Schneekappe und Schattenseite
        real zig = Abs(modr(u / 4.5f + .5f, 2) - 1), cap = ph - (ph > 20 ? 10 : 4) - Min(9, w * 3) + zig * 5 - 2.5f;
        if (Abs(zz - cap) < .7f && Abs(u) < 20) v = 0;
        else if (w < .5f && zz < cap && u < 17 && depth > 1.8f && zz > 3 && u > (ph - zz) * .1f + 1.2f * Sin(zz * .5f) && modr(u * .7f + zz, 5) < 1.15f) v = 0;
      }
      else if (w > 0) { if (Abs(depth - .2f) < .5f) v = 0; }               // Schnee liegt als eigene Decke auf
      else if (s > -.5f && depth < 6) {
        real gr = Gr[J];
        if (P.rail[mo(c0)] && s < 12) { if (Abs(depth - 2.4f) < .8f && modr(a * ARC, 4.6f) < 2.6f) v = 0; }        // Schwellen
        else if (gr > .25f) { if (depth > 2 && Abs(depth - 3 - 1.7f * Abs(Sin(a * PI_ * 2))) < .55f) v = 0; }      // Grasnarbe
        else if (So[J] < .16f) { real q = a * ARC; int n = Flo(q / 9); if (depth > .5f && Abs(q - n * 9 - 4 - Sin(depth * 1.3f + n * 2)) < .5f) v = 0; }   // Trockenrisse
      }
      o[x] = v;
    }
    int8_t *q = up; up = me; me = dn; dn = q;
  }
  // Grasbüschel auf der Kante, im Wind geneigt
  for (int j = Flo((cam.rot - 2.6f) * 3); j < (cam.rot + 2.6f) * 3; j++) {
    int jj = mod(j, N * 3); real a = j / (real)3 + (hash(jj) - .5f) * .16f, gr = at1(P.grass, a); if (hash(jj + 77) > gr * .9f) continue;
    real s = solid(a); if (s < 0 || s > 8 || snowPx(a) > 1.5f) continue;
    real h = (2.4f + hash(jj + 999) * 2.6f) * (.4f + .6f * gr), lean = P.wind * .8f + Sin(tv * 1.6f + jj) * .4f;
    at(a, s); stroke(-1, -1, -2.4f + lean * .7f, h * .7f, 1); stroke(0, -1, lean, h, 1); stroke(1, -1, 2.4f + lean * .7f, h * .75f, 1); put(BARE);
  }
}

// ---------- Pflanzen
static void flames(real tv, real h) {
  for (int j = 0; j < 5; j++) { real u = -8 + j * 4, hh = h * (.55f + .35f * Sin(tv * 9 + j * 2.1f)); poly({ { u - 3, 4 }, { u + 3, 4 }, { u + Sin(tv * 7 + j) * 2, hh } }); poly({ { u - 1, 4 }, { u + 1.2f, 4 }, { u, hh * .5f } }, 2); }
  put();
}
static void swayPath(const P2 *p, int n, real su, real sv, real du, real dv, int val) { for (int i = 1; i < n; i++) stroke(p[i - 1].a + su * p[i - 1].b + du, p[i - 1].b + dv, p[i].a + su * p[i].b + du, p[i].b + dv, sv, val); }
static void tree(const Baum &w, int i, real tv) {
  static const P3 CROWN[8] = { { 0, 24, 7 }, { -7, 22, 5.4f }, { 7, 22.5f, 5.4f }, { -4.5f, 28.5f, 5 }, { 4.8f, 28.5f, 5 }, { 0, 31, 4.4f }, { -4, 18.5f, 4.6f }, { 4.5f, 18.5f, 4.6f } };
  static const P2 BR[] = { { 0, 11 }, { -3.5f, 17 }, { -9, 21 }, { -3.5f, 17 }, { -4.5f, 26 }, { 0, 13 }, { 3.5f, 18 }, { 9.5f, 22 }, { 3.5f, 18 }, { 4.5f, 27 }, { 0, 12 }, { 0, 31 }, { 0, 22 }, { -2.8f, 28 }, { -6.5f, 19 }, { -9, 25 }, { 7, 20 }, { 8, 26 } };
  static const uint8_t BL[8] = { 3, 2, 3, 2, 2, 2, 2, 2 };
  static const P2 SH1[6] = { { 1.6f, 16.4f }, { 5, 16.8f }, { 7.6f, 19 }, { 9.6f, 20.4f }, { 10.2f, 23.6f }, { 9, 26 } }, SH2[3] = { { -7.4f, 25.6f }, { -5.6f, 28.4f }, { -2.8f, 30.6f } };
  static const P2 BLO[9] = { { -8.5f, 20 }, { 8.6f, 21 }, { -3.4f, 24.6f }, { 3.6f, 25.4f }, { -9, 27.4f }, { 9.4f, 28.2f }, { 0, 31.4f }, { -4.6f, 32.6f }, { 5, 33.2f } };
  static const P2 FR[5] = { { -6.6f, 21.6f }, { 4.4f, 25.6f }, { -1, 26.6f }, { -1.6f, 18.6f }, { 3, 20.2f } };
  const real k = .36f + .74f * w.s, leaf = w.leaf, sway = Sin(tv * 1.1f + i) * .25f * Min(3, Abs(P.wind));
  at(i, groundZ(i) - .5f, k);
  if (w.stump > 0) { poly({ { -3.4f, 0 }, { 3.4f, 0 }, { 2.2f, 7 }, { .8f, 5.5f }, { -.6f, 8 }, { -2, 6 } }); put(); return; }
  poly({ { -4, 0 }, { -1.9f, 3.5f }, { -1.5f, 15 }, { 1.5f, 15 }, { 1.9f, 3.5f }, { 4, 0 } });
  if (leaf < .96f) { const P2 *b = BR; for (int j = 0; j < 8; b += BL[j++]) swayPath(b, BL[j], sway / 30, j == 4 ? 1.6f : 1.2f, 0, 0, 1); }
  if (P.snow[i] > .05f && leaf < .3f) { disc(0, 15.5f, 2); oval(-6.5f, 20.8f, 2.6f, 1.1f, -.4f); oval(7, 21.6f, 2.6f, 1.1f, .4f); }
  put();
  if (w.bloss > .15f) {                                                   // Blüten statt Blätter
    for (int j = 0; j < 9; j++) {
      if (j / (real)9 > w.bloss * 1.2f) break;
      for (int p = 0; p < 5; p++) disc(BLO[j].a + sway + Cos(p * 1.257f + j) * 2.3f, BLO[j].b + Sin(p * 1.257f + j) * 2.3f, 1.7f);
      disc(BLO[j].a + sway, BLO[j].b, 1.1f, 2); put();
    }
    return;
  }
  if (leaf > .04f) {
    const real f = Pow(leaf, .55f);
    for (int j = 0; j < 8; j++) { real rr = w.fall ? CROWN[j].c * clamp(leaf * 1.7f - j * .1f, 0, 1) : CROWN[j].c * f; if (rr > 1) disc(CROWN[j].a + sway, CROWN[j].b, rr); }
    if (leaf > .75f) { swayPath(SH1, 6, 0, 1, sway - .4f, .3f, 2); swayPath(SH2, 3, 0, 1, sway + 1.2f, -.6f, 2); }
    const int nf = Rnd(w.fruit * 5);
    for (int j = 0; j < nf; j++) disc(FR[j].a + sway, FR[j].b, 1.5f / Max(.6f, k), 2);
    put();
  }
  if (w.burn > 0) flames(tv, 26);
}
static void fir(const Baum &w, int i, real tv) {
  at(i, groundZ(i) - .5f, .38f + .72f * w.s);
  if (w.stump > 0) { poly({ { -2, 0 }, { 2, 0 }, { 1.2f, 10 }, { 0, 8 }, { -1.2f, 11 } }); put(); return; }
  box(-1.7f, 0, 1.7f, 5);
  poly({ { -10.5f, 3.5f }, { -4.6f, 12 }, { -8.2f, 12 }, { -3.4f, 20.5f }, { -6, 20.5f }, { 0, 33 }, { 6, 20.5f }, { 3.4f, 20.5f }, { 8.2f, 12 }, { 4.6f, 12 }, { 10.5f, 3.5f } });
  if (P.snow[i] > .05f) { path({ { -6.4f, 6.6f }, { -3.6f, 9 }, { -.6f, 6.8f }, { 2.4f, 9 }, { 5.6f, 6.6f } }, 1, 2); path({ { -4, 14.8f }, { -1.6f, 17 }, { 1, 14.8f }, { 3.4f, 17 } }, 1, 2); }
  else { path({ { 7, 5.2f }, { 2.6f, 11.4f } }, 1, 2); path({ { 5, 13.6f }, { 1.8f, 19.4f } }, 1, 2); }
  put();
  if (w.burn > 0) flames(tv, 26);
}
static void cactus(const Baum &w, int i) {
  const real k = .45f + .55f * w.s;
  at(i, groundZ(i) - .5f, k);
  path({ { 0, 0 }, { 0, 22 } }, 7.4f * k);
  if (w.s > .35f) path({ { 0, 8 }, { -8, 8 }, { -8, 15 } }, 4.6f * k);
  if (w.s > .6f) path({ { 0, 12 }, { 8.4f, 12 }, { 8.4f, 20 } }, 4.6f * k);
  if (P.snow[i] > .05f) oval(0, 25.6f, 4.6f, 1.8f);
  path({ { -1.3f, 1 }, { -1.3f, 22 } }, 1, 2); path({ { 1.5f, 3 }, { 1.5f, 23 } }, 1, 2);
  put();
  if (w.bloss > .2f) { for (int p = 0; p < 5; p++) disc(Cos(p * 1.257f) * 2.2f, 28 + Sin(p * 1.257f) * 2.2f, 1.5f); disc(0, 28, 1, 2); put(); }
}
static void bush(const Baum &w, int i) {
  at(i, groundZ(i) - .5f, .5f + .5f * w.s);
  if (w.leaf < .2f) { for (auto [u, v] : L2{ { -7, 8 }, { -3.5f, 11 }, { 0, 9 }, { 3.5f, 11.5f }, { 7, 8 } }) stroke(u * .2f, 0, u, v, 1.1f); put(); return; }
  const real f = .5f + .5f * w.leaf;
  disc(-5, 4 * f, 4.6f * f); disc(5, 4 * f, 4.6f * f); disc(0, 7 * f, 5.4f * f); T.vmin = 0;
  if (w.fruit > .4f) { for (auto [u, v] : L2{ { -5, 4 }, { 2.6f, 8.4f }, { 5.4f, 4 }, { -1, 5 } }) disc(u, v, 1.1f, 2); } else path({ { 2.4f, 1.8f }, { 6, 2.2f }, { 7.6f, 4.6f } }, 1, 2);
  put();
}
static void flower(real a, bool tulip, real size, real tv) {
  at(a, solid(a), size);
  const real sw = Sin(tv * 1.4f + a * 5) * .6f + P.wind * .5f, h = 8;
  path({ { 0, -1 }, { sw * .4f, h * .5f }, { sw, h } }, 1); stroke(0, 2, 2.6f, 4.4f, 1.2f); put();
  if (tulip) poly({ { sw - 2.8f, h + 4.6f }, { sw - 2.4f, h }, { sw, h - 1 }, { sw + 2.4f, h }, { sw + 2.8f, h + 4.6f }, { sw + 1.2f, h + 2.8f }, { sw, h + 4.8f }, { sw - 1.2f, h + 2.8f } });
  else { for (int p = 0; p < 5; p++) disc(sw + Cos(p * 1.257f + .3f) * 2.4f, h + 2 + Sin(p * 1.257f + .3f) * 2.4f, 1.5f); disc(sw, h + 2, 1.1f, 2); }
  put();
}

// ---------- Tiere und Leuchtturm
static const char *const WOOLLY[] = { "....###...####.....", "..######.#######...", ".################..", "####oo#####oo#####.", "###o##o###o##o#####", "###################", ".######oo#####oo###", ".#####o##o###o##o#.", "###################", "##################.", ".#######.########..", "...####...#####...." };
static const char *const SHORN[] = { "..############..", ".##############.", "################", "################", "################", ".##############.", "..############.." };
static const char *const EWE[] = { "..#####..", ".#######.", ".##xx####", ".##xx####", ".########", ".#######o", "..######.", "...####.." };
static const char *const EAR[] = { ".##", "###", "###", "###", ".#." };
static void sheep(const Schaf &s, const Tier &p, real tv) {
  const real k = s.age < .6f ? .62f + .38f * s.age / .6f : 1, step = p.move ? tv * 7 + s.id : 0; const int lift = p.move ? Rnd(Abs(Sin(step))) : 0;
  at(p.a, groundZ(p.a), k, p.f);
  const bool wl = s.wool > .35f; const real st = p.move ? Sin(step) * 1.6f : 0, hv = p.eat ? 1 : (wl ? 9 : 8) + lift;
  for (auto [u, d] : L2{ { -5.5f, st }, { -2.5f, -st }, { 2.5f, st }, { 5.5f, -st } }) stroke(u, 6, u + d, 0, 2);
  put();
  if (wl) ART(WOOLLY, 0, 4.5f + lift); else ART(SHORN, 0, 4.5f + lift);
  put(); ART(EWE, 11, hv); put(); ART(EAR, 7, hv + 2); put();
}
static void dot2(real u, real v, int val = 3) { int x = Rnd(toX(u, v)), y = Rnd(toY(u, v)); if (x >= 0 && y >= 0 && x < SW && y < SH && mask[y * MW + x]) mask[y * MW + x] = (int8_t)val; }
static void bear(const Tier &b, real tv) {
  at(b.a, groundZ(b.a), 1, b.f);
  const real st = b.move ? Sin(tv * 4) * 1.8f : 0;
  stroke(-7, 6, -7 + st, 1.8f, 5); stroke(6, 6, 6 - st, 1.8f, 5); put();
  oval(-2, 10.5f, 11, 6.8f, .06f); disc(4, 12.5f, 5.6f); disc(-12.4f, 10.5f, 1.8f);
  stroke(-9.5f, 7, -9.5f - st, 2, 5.4f); stroke(3, 7, 3 + st, 2, 5.4f);
  path({ { -6.4f, 1 }, { -6, 5.4f }, { -3, 6.6f }, { -.4f, 5.6f }, { 0, 1 } }, 1, 2); put();
  const real hv = b.eat ? 7.5f : 13.5f;
  disc(8.2f, hv + 5, 2.1f); disc(13.6f, hv + 5.2f, 2.1f); disc(11, hv, 5.6f); oval(16, hv - 1.4f, 3.5f, 2.7f);
  oval(18.3f, hv - .4f, 1.3f, 1.1f, 0, 3); dot2(12.4f, hv + 1.2f); dot2(13.4f, hv + 1.2f); dot2(12.4f, hv + 2.2f); path({ { 14.4f, hv - 3 }, { 17, hv - 3 } }, 1, 2);
  put();
}
static const char *const SNOOZE[] = { ".###.....###.", "#####...#####", "#############", ".###########.", "#############", "#oo#######oo#", "##ooo###ooo##", "#####ooo#####", "######o######", ".####o#o####.", "..#########.." };
static void den(real a, real tv) {                                       // Winterschlaf: Blick in die Höhle
  at(a, solid(a) - 10.5f); const bool n = nt((int)T.x);
  oval(0, 0, 19, 8.4f);
  for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) { const int8_t *m = mask + y * MW + x; if (*m) fb[y * SW + x] = n && (!m[-1] || !m[1] || !m[-MW] || !m[MW]); }
  maskClear();
  const real br = Sin(tv * 1.2f) * .4f; oval(-4.5f, -1.4f + br * .4f, 12, 5.4f + br); put(FILL);
  ART(SNOOZE, 8, -7.6f); put(FILL);
  const real p = modr(tv * .35f, 1); at(a, solid(a) + snowPx(a) + 3 + p * 10); path({ { 2 + p * 5, 4 }, { 6 + p * 5, 4 }, { 2 + p * 5, 0 }, { 6 + p * 5, 0 } }, 1); put();
}
static void stork(int legs) {                                            // steht im Koordinatensystem T
  oval(-1, 12.6f, 6, 3.7f, .35f); path({ { 3.4f, 14 }, { 5.4f, 18.6f }, { 5.2f, 20.4f } }, 2.4f); disc(5.8f, 21.2f, 2.2f);
  poly({ { 7, 22.6f }, { 14.5f, 19.4f }, { 7, 20 } }); oval(-3.4f, 11.4f, 2.8f, 1.3f, .35f, 2); dot2(6.4f, 21.6f);
  if (legs) { stroke(-1.4f, 10, -1.4f, 0, 1); path({ { .8f, 10 }, { 2.6f, 6.5f }, { .6f, 5 } }, 1); }
  put();
}
static const char *const FLY0[] = { "....##..................", "....####................", "....######..............", ".....######.............", "......######......##....", "......########..######..", "####..###############.##", "..##############........", ".......#######.........." };
static const char *const FLY1[] = { "..................##....", "......########..######..", "####..###############.##", "..##############........", "......#########.........", "......#######...........", ".....#####..............", "....####................", "....##.................." };
static void nest(int i, const Baum &w, real tv) {
  const real z = groundZ(i) + 33 * (.36f + .74f * w.s);
  at(i, z); poly({ { -7, 3 }, { 7, 3 }, { 4.8f, -1.6f }, { -4.8f, -1.6f } }); path({ { -5, 1.4f }, { -1, .2f } }, 1, 2); path({ { 1, 1.6f }, { 5, .4f } }, 1, 2); put();
  for (int c = 0; c < P.stork.chicks; c++) { at(i, z + 2); disc(-4 + c * 3.6f, 2.4f + Max(0, Sin(tv * 6 + c * 2)) * 1.2f, 1.7f); poly({ { -3 + c * 3.6f, 3.6f }, { -.8f + c * 3.6f, 5 }, { -2.6f + c * 3.6f, 2 } }); put(); }
  if (Q->sHome) { at(i, z - 6.5f, 1, Q->sF); stork(0); }
}
static void whale(real a, real up, int f, real tv) {
  const real wz = waterZ(), tl = Sin(tv * 2.2f) * 1.4f;
  at(a, wz + mix(-9.6f, -3.4f, up), 1, f);
  poly({ { -9, 4 }, { -16, 2.4f + tl }, { -22.4f, 7 + tl }, { -20.4f, 1.6f + tl }, { -23, -2.4f + tl }, { -16.4f, -.4f + tl }, { -9, -3.6f } });
  oval(0, 0, 15, 6); oval(6, .4f, 10, 6);
  path({ { 16, -1.6f }, { 11, -2.4f }, { 7.4f, -.6f } }, 1, 2); oval(.4f, -3.6f, 3.4f, 1.4f, -.5f, 2);
  dot2(8.4f, 2, 2); dot2(8.4f, 1, 2);
  put(FILL);
  if (up > .7f) { at(a, wz + 2, 1, f); const real h = 9 + Sin(tv * 7) * 1.4f; path({ { 5, 1 }, { 5, h } }, 2); path({ { 5, h - 1 }, { 2.4f, h + 2.6f }, { -1, h + .4f } }, 1.6f); path({ { 5, h - 1 }, { 7.6f, h + 2.6f }, { 11, h + .4f } }, 1.6f); put(); }
}
static void tower(real tv, bool lit) {
  const int i = P.tower.i; const real b = P.tower.built; at(i, groundZ(i) - .5f);
  if (b < 1) {                                                           // im Bau: Turm wächst, Gerüst daneben
    const real h = 4 + 21 * b; poly({ { -5.4f, 0 }, { 5.4f, 0 }, { 5.4f - 2 * h / 25, h }, { -5.4f + 2 * h / 25, h } }); path({ { -4.6f, 5 }, { 4.6f, 5 } }, 1, 2); put();
    path({ { 8, 0 }, { 8, h + 5 } }, 1); path({ { -8, 0 }, { -8, h + 5 } }, 1); path({ { -8, h + 3 }, { 8, h + 3 } }, 1); put(BARE); return;
  }
  poly({ { -5.6f, 0 }, { 5.6f, 0 }, { 3.7f, 24 }, { -3.7f, 24 } });
  poly({ { -4.3f, 5.4f }, { 4.3f, 5.4f }, { 3.9f, 10.4f }, { -3.9f, 10.4f } }, 2); poly({ { -3.5f, 15.4f }, { 3.5f, 15.4f }, { 3.1f, 20.4f }, { -3.1f, 20.4f } }, 2);
  oval(0, 1.4f, 1.5f, 2.8f, 0, 3); put();
  box(-5, 24, 5, 25.8f); put(); poly({ { -3.6f, 30.6f }, { 3.6f, 30.6f }, { 0, 35 } }); box(-2.8f, 25.8f, 2.8f, 30.6f); box(-1.5f, 26.6f, 1.7f, 30, lit ? 4 : 2); put();
}
static void beam(real tv) {                                              // Lichtkegel dreht sich um den Turm
  const real c = Cos(tv * .9f), L = 95 * c, half = 1.6f + 9 * Abs(c);
  at(P.tower.i, groundZ(P.tower.i) + 28);
  if (Abs(c) < .12f) disc(0, 0, 6); else poly({ { 0, 1 }, { L, half + 5 }, { L, -half + 5 }, { 0, -1 } });
  put(BARE);
}

// ---------- Himmel
static void drawSun(real x, real y, real tv, real veil) {
  flat(x, y); disc(0, 0, 7.4f);
  if (veil < .6f) for (int j = 0; j < 8; j++) { real a = j * PI_ / 4 + tv * .06f, s = Sin(a), c = Cos(a); stroke(c * 10, s * 10, c * 12.6f, s * 12.6f, 2); }
  put(FILL);
}
static void drawMoon(real x, real y, real ph) {
  flat(x, y); const real r = 6.4f, k = Cos(ph * 2 * PI_);
  area(0, 0, r, 1, [=](real u, real v) { real q = r * r - v * v; if (q < 0) return false; real h = Sqrt(q); return Abs(u) <= h && (ph < .5f ? u >= h * k : u <= -h * k); });
  if (ph > .38f && ph < .62f) { disc(-2, 1.6f, 1.3f, 2); disc(2.4f, -1.6f, 1.6f, 2); disc(1.6f, 3, .8f, 2); }
  put(FILL);
}
static real cloudZ(real a) { return Max(37, solid(a) + 17); }
static void cloud(const Wolke &c, real tv) {
  const real q = Sqrt(clamp(c.m, .12f, 1.6f)), w = 9 + 13 * q, h = 3.6f + 3.4f * q;
  at(c.a, cloudZ(c.a) + Sin(tv * .5f + c.id) * .6f); T.vmin = 0;
  disc(0, h * .9f, h * 1.15f); disc(-w * .42f, h * .5f, h * .82f); disc(w * .44f, h * .56f, h * .88f); disc(-w * .8f, h * .22f, h * .5f); disc(w * .82f, h * .24f, h * .52f);
  if (c.rain) path({ { -w * .75f, 1.8f }, { w * .72f, 1.8f } }, 1, 2);
  path({ { -w * .5f, h * .95f }, { -w * .34f, h * 1.2f }, { -w * .16f, h * 1.05f } }, 1, 2);
  put();
}
static void fallout(const Wolke &c, real tv) {                           // Regen und Schnee fallen zum Planeten hin
  const real w = 9 + 13 * Sqrt(clamp(c.m, .12f, 1.6f)), top = cloudZ(c.a) - 1; const int n = c.snow ? 9 : 15;
  for (int j = 0; j < n; j++) {
    const real u = (hash(c.id * 31 + j) * 2 - 1) * w * .9f, a = c.a + u / (R0 + 18) / STEP, gz = groundZ(a), g = gz < -1 ? waterZ() : gz;
    const real p = modr(hash(c.id * 17 + j * 5) + tv * (c.snow ? .22f : 1.5f), 1), z = top - p * (top - g);
    at(a, z);
    if (c.snow) { real s = Sin(tv * 1.5f + j) * 2; if (j % 3) disc(s, 0, .7f); else { stroke(s - 1, 0, s + 1, 0, 1); stroke(s, -1, s, 1, 1); } put(FILL); }
    else { const real q = P.wind * 1.2f; for (int t = 0; t <= 4; t++) { int x = Rnd(toX(-q * t / 4, t)), y = Rnd(toY(-q * t / 4, t)); if (x >= 0 && y >= 0 && x < SW && y < SH) fb[y * SW + x] ^= 1; } }
  }
}

// =====================================================================================
// Epochen: alles, was Menschen zwischen 100 v. Chr. und heute bauen und bewegen.
// Jede Zeichnung steht im Koordinatensystem T: u nach rechts, v nach oben, Boden bei 0.
// =====================================================================================
#define LAMP (LIT > 0 ? 4 : 2)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
static void win(real u, real v, real w, real h, int seed) { const bool on = LIT > 0 && hash(seed * 131 + Rnd(u * 7 + v * 53)) < LIT; box(u - w / 2, v, u + w / 2, v + h, on ? 4 : 2); }
static void wins(L1 us, L1 vs, real w, real h, int seed) { for (real v : vs) for (real u : us) win(u, v, w, h, seed); }
static void arch(real u, real v, real w, real h, int val = 2) { box(u - w / 2, v, u + w / 2, v + h - w / 2, val); disc(u, v + h - w / 2, w / 2, val); }
static void wheelRing(real u, real v, real r, real a = 0) { const real c = Cos(a) * r, s = Sin(a) * r; disc(u, v, r); disc(u, v, r - 1.1f, 2); stroke(u - c, v - s, u + c, v + s, 1); disc(u, v, .7f); }
static void puff(real u, real v, real tv, int n, real drift, real r0) {  // Rauch zieht mit dem Wind davon
  for (int j = 0; j < n; j++) { const real p = modr(tv * .22f + j / (real)n, 1); disc(u + drift * p * p * 14, v + p * 15, r0 + p * 2.2f); put(); }
}

// ---------- Häuser
static void h_rundhuette(const Bau &b, real tv, real wind) {
  box(-7, 0, 7, 6.4f); put();
  poly({{-10, 5}, {-1.2f, 19}, {1.2f, 19}, {10, 5}, {7, 6.4f}, {4.4f, 4.8f}, {1.6f, 6.2f}, {-1.6f, 4.8f}, {-4.4f, 6.2f}, {-7, 4.8f}}); path({{-4.6f, 7.6f}, {-1.4f, 15}}, 1, 2); path({{4.8f, 7.8f}, {1.6f, 14.6f}}, 1, 2); put();
  arch(0, 0, 4, 4.6f, LAMP); put();
}
static void h_langhaus(const Bau &b, real tv, real wind) {
  box(-10, 0, 10, 6.6f); arch(-4.6f, 0, 3.6f, 5, LIT > .2f ? 4 : 2); win(4, 2.6f, 2.4f, 2, b.v); put();
  poly({{-12, 5.4f}, {-8.6f, 15.4f}, {8.6f, 15.4f}, {12, 5.4f}}); stroke(-9, 14, -11.4f, 18.6f, 1.4f); stroke(-8, 14.6f, -6.6f, 18.6f, 1.4f); for (real u : L1{-5.4f, -1.2f, 3, 7}) path({{u - .8f, 7.4f}, {u, 13}}, 1, 2); put();
}
static void h_villa(const Bau &b, real tv, real wind) {
  box(-10.6f, 0, 10.6f, 9); for (real u : L1{-7.6f, 7.6f}) box(u - 1.7f, 0, u + 1.7f, 7, 2); arch(0, 0, 4.4f, 7.4f, LIT > .3f ? 4 : 2); put();
  poly({{-12.6f, 8.8f}, {-10, 13}, {10, 13}, {12.6f, 8.8f}}); put(); box(-5, 13, 5, 16.4f); win(0, 13.6f, 3, 1.8f, b.v); put(); poly({{-6.4f, 16.4f}, {0, 20}, {6.4f, 16.4f}}); put();
}
static void h_truemmer(const Bau &b, real tv, real wind) {
  poly({{-9, 0}, {-9, 12}, {-7.4f, 14.6f}, {-6, 10.4f}, {-3, 9}, {-1.6f, 5}, {2, 4.4f}, {4.4f, 7}, {6, 11.6f}, {7.6f, 10}, {9, 0}}); box(-7, 5, -4.4f, 8.4f, 2); box(5.4f, 4, 7.4f, 7, 2); put(); disc(0, 1.6f, 2.4f); disc(3.8f, 1, 1.8f); put();
}
static void h_fachwerk(const Bau &b, real tv, real wind) {
  real h = b.v % 2 ? 11.4f : 15.4f;
  box(-7.6f, 0, 7.6f, h); path({{-7.6f, h / 2 + .6f}, {7.6f, h / 2 + .6f}}, 1, 2); for (real u : L1{-3, 3}) path({{u, h / 2 + .6f}, {u, h}}, 1, 2); path({{-7, h / 2 + 1.2f}, {-3.6f, h - .4f}}, 1, 2); path({{7, h / 2 + 1.2f}, {3.6f, h - .4f}}, 1, 2);
  arch(-3.4f, 0, 3.4f, 4.8f, 2); win(3.6f, 1.8f, 3, 2.6f, b.v); win(0, h / 2 + 2, 2.4f, 2.6f, b.v + 3); put();
  poly({{-9.6f, h - .6f}, {0, h + 12.6f}, {9.6f, h - .6f}}); win(0, h + 2.4f, 2.6f, 2.8f, b.v + 5); path({{-4.6f, h + 1}, {4.6f, h + 1}}, 1, 2); put();
  if (b.v % 3 == 0) { box(4, h + 5, 6.2f, h + 11); put(); }
}
static void h_buerger(const Bau &b, real tv, real wind) {
  if (b.v % 2) { poly({{-7.4f, 0}, {7.4f, 0}, {7.4f, 17}, {5.4f, 17}, {5.4f, 20.4f}, {3.2f, 20.4f}, {3.2f, 23.8f}, {1.2f, 23.8f}, {1.2f, 26.4f}, {-1.2f, 26.4f}, {-1.2f, 23.8f}, {-3.2f, 23.8f}, {-3.2f, 20.4f}, {-5.4f, 20.4f}, {-5.4f, 17}, {-7.4f, 17}}); wins({-4.4f, 0, 4.4f}, {6.6f, 12.2f}, 2, 3.2f, b.v); win(0, 18.4f, 2.2f, 2.8f, b.v); arch(0, 0, 3.6f, 5, 2); }
  else { box(-9, 0, 9, 13); wins({-6, -2, 2, 6}, {7.2f}, 2, 3.4f, b.v); wins({-6, 6}, {1.6f}, 2, 3.2f, b.v); arch(0, 0, 3.6f, 5.2f, 2); put(); poly({{-10.4f, 12.6f}, {-8.4f, 18}, {-5, 20.4f}, {5, 20.4f}, {8.4f, 18}, {10.4f, 12.6f}}); wins({-4, 4}, {14.4f}, 2.2f, 2.8f, b.v + 9); }
  put();
}
static void h_mietshaus(const Bau &b, real tv, real wind) {
  real h = b.v % 2 ? 26 : 21; box(5, h, 7.4f, h + 5); put();
  box(-9, 0, 9, h); wins({-6.4f, -2.2f, 2.2f, 6.4f}, h > 22 ? L1{7, 13, 19} : L1{8, 14}, 2.2f, 3.4f, b.v); arch(0, 0, 3.8f, 5.6f, 2); wins({-6, 6}, {1.4f}, 3, 3.4f, b.v + 2); path({{-9, 6.4f}, {9, 6.4f}}, 1, 2); put();
  box(-10.2f, h, 10.2f, h + 1.8f); put();
}
static void h_siedlung(const Bau &b, real tv, real wind) {
  box(5.6f, 9, 7.6f, 16); put();
  box(-9, 0, 9, 8.4f); win(-5, 2.4f, 4, 3.4f, b.v); box(-.4f, 0, 2.6f, 5.4f, 2); win(6, 2.8f, 3, 3, b.v + 1); put();
  poly({{-11, 7.6f}, {0, 16}, {11, 7.6f}}); win(0, 9.6f, 3, 2.8f, b.v + 4); put();
  if (YEAR > 1955) { stroke(-4, 13, -4, 19, 1); stroke(-6.6f, 18.4f, -1.4f, 18.4f, 1); stroke(-5.8f, 16.6f, -2.2f, 16.6f, 1); put(BARE); }
}
static void h_block(const Bau &b, real tv, real wind) {
  const real h = 28; box(-10, 0, 10, h); for (real v = 4.6f; v < h - 2; v += 4.8f) for (real u : L1{-7.2f, -2.4f, 2.4f, 7.2f}) win(u, v, 3, 2.6f, b.v); box(-1.4f, 0, 1.4f, 3.4f, 2); put();
  box(-4, h, 1, h + 3); put();
}
static void h_modern(const Bau &b, real tv, real wind) {
  box(-10, 0, 4, 7.6f); win(-5.4f, 1.8f, 6, 4, b.v); box(.6f, 0, 2.8f, 5, 2); put();
  box(-6, 7.6f, 10, 14.4f); win(3.6f, 9.4f, 8.4f, 3.4f, b.v + 1); stroke(9, 0, 9, 8, 1.4f); put();
  poly({{-4.6f, 15}, {4.4f, 19.4f}, {5.4f, 18.4f}, {-3.4f, 14.4f}}); stroke(3.4f, 14.4f, 3.4f, 18, 1); put();
}
// ---------- Wahrzeichen
static void l_steinkreis(const Bau &b, real tv, real wind) {
  for (auto [u, w, h] : L3{{-9.4f, 3, 12}, {-3.6f, 3, 12}, {4.2f, 3, 11}, {9.8f, 3, 11}}) poly({{u - w / 2, 0}, {u + w / 2, 0}, {u + w / 2 - .4f, h}, {u - w / 2 + .5f, h}}); put();
  poly({{-11.8f, 12}, {-1.4f, 12.4f}, {-1.6f, 15}, {-11.4f, 14.8f}}); put(); poly({{2, 11}, {12, 11.4f}, {11.6f, 14}, {2.4f, 13.6f}}); put(); oval(.4f, 1, 2, 1.4f); put();
}
static void l_ringwall(const Bau &b, real tv, real wind) {
  for (real u = -12; u <= 12; u += 3) poly({{u - 1.4f, 0}, {u + 1.4f, 0}, {u + 1.4f, 8}, {u, 11}, {u - 1.4f, 8}}); path({{-12, 4.4f}, {12, 4.4f}}, 1, 2); put();
  box(-4.6f, 0, 4.6f, 14); arch(0, 0, 4.4f, 7.6f, 2); path({{-4.6f, 10}, {4.6f, 10}}, 1, 2); put(); poly({{-6.6f, 13.6f}, {0, 20}, {6.6f, 13.6f}}); put();
}
static void l_tempel(const Bau &b, real tv, real wind) {
  box(-12.6f, 0, 12.6f, 1.8f); box(-11.4f, 1.8f, 11.4f, 3.4f); put(); box(-10.6f, 3.4f, 10.6f, 14); for (real u : L1{-6.6f, -2.2f, 2.2f, 6.6f}) box(u - 1.2f, 3.8f, u + 1.2f, 13.4f, 0); put();
  box(-12, 14, 12, 16.4f); put(); poly({{-12.6f, 16.4f}, {0, 23.4f}, {12.6f, 16.4f}}); poly({{-6.4f, 17.8f}, {0, 21.2f}, {6.4f, 17.8f}}, 2); put();
}
static void l_tempelruine(const Bau &b, real tv, real wind) {
  box(-12.6f, 0, 12.6f, 2.6f); put(); for (auto [u, h] : L2{{-9, 15}, {-3.6f, 15}, {2, 9}, {8, 5.4f}}) { box(u - 1.5f, 2.6f, u + 1.5f, h); path({{u, 4}, {u, h - 1}}, .8f, 2); } put(); poly({{-11.6f, 14.6f}, {-.8f, 14.6f}, {-2, 18}, {-10, 18}}); put(); oval(12.4f, 1.8f, 2.8f, 2, .2f); put();
}
static void l_brunnen(const Bau &b, real tv, real wind) {
  if (Q->xmas) {                                             // im Dezember steht hier der Weihnachtsbaum
    box(-1.6f, 0, 1.6f, 5); poly({{-11, 4}, {-5, 13}, {-8.6f, 13}, {-3.6f, 22}, {-6, 22}, {0, 34}, {6, 22}, {3.6f, 22}, {8.6f, 13}, {5, 13}, {11, 4}});
    { int j = 0; for (auto [u, v] : L2{{-6, 6.4f}, {0, 7.4f}, {6, 6}, {-3.4f, 11.6f}, {3.4f, 12}, {-4.6f, 15.4f}, {1, 16.8f}, {4.6f, 15.2f}, {-1.6f, 21}, {2.4f, 22.4f}, {0, 27}}) { disc(u, v, 1.1f, LIT > 0 && (Flo(tv * 1.5f + j * .7f) % 3) ? 4 : 2); j++; } } put(); for (int q = 0; q < 5; q++) stroke(0, 36, Sin(q * 1.257f) * 3.4f, 36 + Cos(q * 1.257f) * 3.4f, 1.4f); put(); return;
  }
  box(-10, 0, 10, 5); path({{-10, 3}, {10, 3}}, 1, 2); put(); box(-1.4f, 5, 1.4f, 14); disc(0, 15.6f, 2.2f); put(); for (real s : L1{-1, 1}) path({{s * 1.4f, 12}, {s * 4, 13}, {s * 6.2f, 10.4f}, {s * 7, 6 + Sin(tv * 7) * .6f}}, 1); put(BARE);
}
static void l_park(const Bau &b, real tv, real wind) { box(-10, 0, 10, 2.4f); put(); for (real u : L1{-6.6f, 6.6f}) { stroke(u, 2, u, 6, 1.2f); disc(u, 8, 3.4f); } poly({{-2.6f, 2}, {2.6f, 2}, {0, 12}}); put(); }
static void l_solar(const Bau &b, real tv, real wind) { for (real u : L1{-7.4f, 0, 7.4f}) { stroke(u, 0, u, 4, 1); poly({{u - 4.4f, 2.6f}, {u + 2, 9}, {u + 3.6f, 7.6f}, {u - 2.8f, 1.2f}}); put(); } }
static void l_mast(const Bau &b, real tv, real wind) { poly({{-3.4f, 0}, {-1, 24}, {1, 24}, {3.4f, 0}, {2, 0}, {0, 17}, {-2, 0}}); stroke(-7, 20, 7, 20, 1.2f); stroke(-5, 15, 5, 15, 1.2f); path({{-2.6f, 6}, {2.2f, 10}}, 1); path({{2.6f, 6}, {-2.2f, 10}}, 1); put(); }
static void l_aquaedukt(const Bau &b, real tv, real wind) {
  if (b.old) { box(-35, -5, -8, 24); for (real u : L1{-28, -14}) { box(u - 4.6f, -5, u + 4.6f, 9.4f, 0); disc(u, 9.4f, 4.6f, 0); } for (real u = -31.5f; u <= -16; u += 7) { box(u - 1.9f, 16, u + 1.9f, 19, 0); disc(u, 19, 1.9f, 0); } poly({{-13, 25}, {-8, 14}, {-7, 25}}, 0); put(); poly({{-9, -4}, {-9, 12}, {-5, 9}, {-4, -4}}); put(); poly({{14, -4}, {14, 10}, {17, 13}, {20, 7}, {21, -4}}); put(); disc(4, 0, 3); disc(9, -.4f, 2.2f); put(); return; }
  box(-35, -5, 35, 26); for (real u = -28; u <= 28; u += 14) { box(u - 4.6f, -5, u + 4.6f, 9.4f, 0); disc(u, 9.4f, 4.6f, 0); } for (real u = -31.5f; u <= 32; u += 7) { box(u - 1.9f, 17, u + 1.9f, 20, 0); disc(u, 20, 1.9f, 0); }
  path({{-35, 24}, {35, 24}}, 1, 2); put();
}
static void l_kirche(const Bau &b, real tv, real wind) {
  box(-3, 0, 11.6f, 9); for (real u : L1{1.4f, 5.4f, 9.2f}) { real on = LIT > .25f; box(u - .9f, 2.6f, u + .9f, 6, on ? 4 : 2); } put(); poly({{-3.4f, 8.6f}, {-3.4f, 15.4f}, {9.6f, 15.4f}, {12.8f, 8.6f}}); for (real u : L1{0, 4, 8}) path({{u, 9.8f}, {u - .6f, 14}}, 1, 2); put();
  box(-10.4f, 0, -3, 20); arch(-6.7f, 0, 3.2f, 5.4f, 2); arch(-6.7f, 13, 2.8f, 4.6f, 2); path({{-10.4f, 10.4f}, {-3, 10.4f}}, 1, 2); put(); poly({{-11.6f, 19.6f}, {-6.7f, 30}, {-1.8f, 19.6f}}); put(); stroke(-6.7f, 29, -6.7f, 35, 1); stroke(-8.5f, 32.6f, -4.9f, 32.6f, 1); put(BARE);
}
static void l_burg(const Bau &b, real tv, real wind) {
  auto zin = [](real u0, real u1, real v) { for (real u = u0; u <= u1 - 1.4f; u += 3.2f) box(u, v, u + 1.8f, v + 2.2f); };
  box(-4.4f, 0, 5.4f, 27); zin(-4.4f, 5.6f, 27); win(.5f, 20, 2, 3.4f, b.v); win(.5f, 13, 2, 3, b.v + 1); put();
  box(-15, -2, 15, 9.6f); zin(-15, 15, 9.6f); arch(.4f, -2, 6, 9.4f, 2); put();
  for (real u : L1{-12.6f, 13}) { box(u - 3.4f, -2, u + 3.4f, 16); win(u, 10, 1.8f, 3, b.v + u); put(); poly({{u - 4.6f, 15.6f}, {u, 24}, {u + 4.6f, 15.6f}}); put(); }
  stroke(.6f, 27, .6f, 37, 1); real w = Sin(tv * 3) * .8f; poly({{.6f, 36.6f}, {8, 35.4f + w}, {8, 32.2f + w}, {.6f, 32.6f}}); put();
}
static void l_ruine(const Bau &b, real tv, real wind) {
  poly({{-13, -2}, {-13, 6}, {-10.4f, 7.6f}, {-9, 5}, {-6, 8.6f}, {-3.6f, 5.6f}, {-3.6f, 17}, {-1.6f, 20}, {0, 17.4f}, {1.4f, 21.6f}, {4, 22.4f}, {5, 14}, {5.6f, 7}, {8, 4.4f}, {10, 5.4f}, {12, 2}, {13, -2}});
  arch(-8, -2, 3.6f, 6.6f, 2); box(.4f, 13.6f, 2.4f, 17, 2); path({{-3, 9.6f}, {.6f, 9.6f}}, 1, 2); path({{1, 5}, {4.6f, 5}}, 1, 2); put(); disc(9.4f, 1, 3); disc(12, .6f, 2.2f); put();
}
static void l_muehle(const Bau &b, real tv, real wind) {
  poly({{-6.2f, 0}, {6.2f, 0}, {4, 17}, {-4, 17}}); arch(0, 0, 3.4f, 5.4f, 2); win(0, 9, 2, 2.6f, b.v); put(); disc(0, 17, 4.4f); put();
  real a = tv * (.35f + Abs(wind)) * (wind < 0 ? 1 : -1) + b.v; for (int j = 0; j < 4; j++) { real p = a + j * PI_ / 2, c = Cos(p), s = Sin(p); stroke(0, 17.6f, c * 14, 17.6f + s * 14, 1); poly({{c * 4, 17.6f + s * 4}, {c * 14, 17.6f + s * 14}, {c * 14 - s * 3.2f, 17.6f + s * 14 + c * 3.2f}, {c * 4 - s * 3.2f, 17.6f + s * 4 + c * 3.2f}}); } put(); disc(0, 17.6f, 1.2f, 1); put();
}
static void l_dom(const Bau &b, real tv, real wind) {
  real c = b.c, top = 46 * c; auto clip = [&]() { if (c >= 1) return; for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) { int8_t &m = mask[y * MW + x]; if (m && ((x - T.x) * T.s - (y - T.y) * T.c) / T.k > top) m = 0; } };
  box(-7, 0, 7, 23); poly({{-7, 22.6f}, {0, 31}, {7, 22.6f}}); disc(0, 18.6f, 3.6f, LIT > .2f ? 4 : 2); if (LIT <= .2f) { stroke(-3, 18.6f, 3, 18.6f, 1, 1); stroke(0, 15.6f, 0, 21.6f, 1, 1); } poly({{-3, 0}, {-3, 7}, {0, 11.6f}, {3, 7}, {3, 0}}, 2); clip(); put();
  for (real s : L1{-1, 1}) { real u = s * 10.4f; box(u - 4, 0, u + 4, 30); poly({{u - 4, 29.6f}, {u, 46}, {u + 4, 29.6f}}); for (real v : L1{5, 13, 21}) { real on = LIT > .3f && v < 20; box(u - 1, v, u + 1, v + 5, on ? 4 : 2); } path({{u - 4, 11}, {u + 4, 11}}, 1, 2); path({{u - 4, 29}, {u + 4, 29}}, 1, 2); path({{u, 33}, {u, 39}}, 1, 2); clip(); put(); }
  if (c < 1) { real z = Min(top, 34); stroke(3, z - 3, 3, z + 7, 1.4f); stroke(3, z + 7, 12, z + 9, 1.4f); stroke(12, z + 9, 12, z + 3 + Sin(tv) * 2, 1); box(10.6f, z + 1 + Sin(tv) * 2, 13.4f, z + 3.4f + Sin(tv) * 2); put(); }
}
static void l_schloss(const Bau &b, real tv, real wind) {
  box(-21, -1, 21, 12); for (real u : L1{-18, -14, -10, 10, 14, 18}) { win(u, 6.4f, 2, 3.6f, b.v); win(u, 1.2f, 2, 3.4f, b.v + 1); } put();
  for (real s : L1{-1, 1}) { poly({{s * 7, 11.6f}, {s * 8.4f, 16.4f}, {s * 20, 16.4f}, {s * 22, 11.6f}}); put(); }
  box(-7.6f, 0, 7.6f, 17); wins({-4.6f, 4.6f}, {10, 3}, 2, 4, b.v + 2); arch(0, 0, 3.8f, 7, 2); win(0, 10, 2.4f, 4, b.v); put(); poly({{-8.6f, 16.6f}, {0, 20.6f}, {8.6f, 16.6f}}); put(); oval(0, 20, 5.4f, 6); T.vmin = -99; path({{-2, 21.6f}, {-1.2f, 25}}, 1, 2); put(); box(-1.2f, 25.6f, 1.2f, 29.4f); put(); stroke(0, 29, 0, 33, 1); put(BARE);
}
static void l_fabrik(const Bau &b, real tv, real wind) {
  poly({{7, 0}, {11.8f, 0}, {11, 34}, {7.8f, 34}}); path({{7.4f, 30.6f}, {11.4f, 30.6f}}, 1, 2); put();
  if (b.smoke) puff(9.4f, 36, tv, 5, wind * 1.3f, 1.6f);
  poly({{-13, 0}, {-13, 11}, {-7, 16.4f}, {-7, 11}, {-1, 16.4f}, {-1, 11}, {5, 16.4f}, {5, 0}}); for (real u : L1{-10.4f, -4.4f, 1.6f}) win(u, 5, 3.8f, 3.6f, b.v); box(-6, 0, -2.6f, 3.4f, 2); put();
}
static void l_fernsehturm(const Bau &b, real tv, real wind) {
  poly({{-3, 0}, {3, 0}, {1.2f, 30}, {-1.2f, 30}}); put(); poly({{-4, 29}, {4, 29}, {6, 33}, {5, 37}, {-5, 37}, {-6, 33}}); path({{-5.4f, 33.6f}, {5.4f, 33.6f}}, 1.4f, LAMP); put(); box(-1.4f, 37, 1.4f, 40); stroke(0, 40, 0, 50, 1); put();
  if (LIT > 0 && Flo(tv * 1.4f) % 2) { disc(0, 50, 1.6f); put(BARE); }
}
static void l_hochhaus(const Bau &b, real tv, real wind) {
  real h = b.v % 2 ? 39 : 34; box(-7.4f, 0, 7.4f, h); for (real v = 3.6f; v < h - 2; v += 4) for (real u : L1{-4.6f, 0, 4.6f}) win(u, v, 2.6f, 2, b.v); put(); if (b.v % 2) { stroke(0, h, 0, h + 6, 1); put(BARE); }
}
static void l_glasturm(const Bau &b, real tv, real wind) {
  poly({{-7, 0}, {7, 0}, {7, 41}, {-7, 33}}); if (LIT > 0) { for (real v = 3; v < 32; v += 3.4f) for (real u : L1{-4.4f, 0, 4.4f}) if (hash(b.v * 7 + v * 3 + u) < LIT) box(u - 1.5f, v, u + 1.5f, v + 1.6f, 4); } else { path({{-6, 6}, {6, 18}}, 1, 2); path({{-6, 9}, {6, 21}}, 1, 2); path({{-6, 22}, {5.6f, 34}}, 1, 2); path({{2, 1}, {6, 5}}, 1, 2); } put();
}
static void l_windrad(const Bau &b, real tv, real wind) {
  poly({{-1.6f, 0}, {1.6f, 0}, {.8f, 30}, {-.8f, 30}}); put(); real a = tv * (.5f + Abs(wind) * 1.6f) + b.v; for (int j = 0; j < 3; j++) { real p = a + j * 2.094f, c = Cos(p), s = Sin(p); poly({{-s * 1, 30 + c * 1}, {c * 15, 30 + s * 15}, {s * 1.2f, 30 - c * 1.2f}}); } put(); disc(0, 30, 1.6f); put();
}
static void l_rakete(const Bau &b, real tv, real wind) {
  real z = Q->fly; stroke(-8, 0, -8, 30, 1.4f); for (real v = 4; v < 30; v += 6) { stroke(-10.4f, v, -8, v + 4, 1); stroke(-8, v + 5, -4.6f, v + 5, 1); } stroke(-10.4f, 0, -10.4f, 28, 1); put(BARE); box(-7, 0, 7, 2); put();
  if (z > .5f) { poly({{-2.6f, z + 2}, {2.6f, z + 2}, {Sin(tv * 30) * 1.4f, z - 9}}); put(); }
  poly({{-3.4f, z + 3}, {3.4f, z + 3}, {3.4f, z + 25}, {0, z + 34}, {-3.4f, z + 25}}); poly({{-3.4f, z + 9}, {-7, z + 2.4f}, {-3.4f, z + 4}}); poly({{3.4f, z + 9}, {7, z + 2.4f}, {3.4f, z + 4}}); disc(0, z + 23, 1.5f, 2); path({{-3, z + 18.4f}, {3, z + 18.4f}}, 1, 2); path({{-3, z + 9.6f}, {3, z + 9.6f}}, 1, 2); put();
}
// ---------- Felder: Furchen, Saat, Ähren, Stoppeln
static void field(int i, int dy) {
  const real gr = dy < 75 ? 0 : dy < 190 ? (dy - 75) / (real)115 : dy < 215 ? 1 : 0; const bool ripe = dy > 172 && dy < 215, stub = dy >= 215 && dy < 285;
  for (real u = -10; u <= 10; u += 3.1f) {
  real a = i + u / ARC; at(a, groundZ(a));
  if (gr > .08f) { real h = 1.4f + gr * 7; stroke(0, -1, 0, h, 1); if (ripe) { oval(0, h + 1, 1.2f, 2); } else if (gr > .35f) { stroke(0, h * .4f, 1.6f, h * .75f, 1); stroke(0, h * .3f, -1.6f, h * .65f, 1); } }
  else if (stub) stroke(0, -1, 0, 1.6f, 1); else if (P.snow[i] < .05f) { disc(0, 0, 1.1f); }
  }
  put(BARE);
}



// ---------- Menschen: elf Punkte hoch, Kleidung nach der Zeit
static void person(const Leute &w, real tv) {
  static const char *const KITTEL[] = { ".##.", ".##.", "oooo", ".##.", "####", "####", ".##.", "####", "####", "#..#" };
  static const char *const HOSE[]   = { ".##.", ".##.", "oooo", "####", "####", "####", ".##.", "####", "#..#", "#..#" };
  static const char *const HOSE2[]  = { ".##.", ".##.", "oooo", "####", "####", "####", ".##.", ".##.", ".##.", ".##." };
  static const char *const ROCK[]   = { ".##.", ".##.", "oooo", ".##.", "####", ".##.", "####", "####", "####", "#..#" };
  const int m3 = w.id % 3; const bool k = w.move && mod(Flo(tv * 5 + w.id), 2); const char *const *src = m3 == 1 ? ROCK : YEAR < 1500 ? KITTEL : k ? HOSE2 : HOSE;
  const char *b[10]; memcpy(b, src, sizeof b); b[9] = k ? ".##." : "#..#"; art(b, 10);
  if (w.hoe) { const real q = Sin(tv * 4 + w.id) * 2; stroke(1.6f, 6, 5, 7 + q, 1); stroke(5, 9 + q, 6.4f, 2.6f + q, 1); }
  else if (YEAR < 450 && m3 == 0) stroke(3.6f, 0, 3.6f, 13, 1);
  else if (YEAR >= 1000 && YEAR < 1550 && w.id % 2) poly({ { -2, 9.6f }, { 0, 13.6f }, { 2, 9.6f } });
  else if (YEAR >= 1750 && YEAR < 1935 && m3 == 0) { box(-1.2f, 10, 1.2f, 13); stroke(-2.4f, 10, 2.4f, 10, 1); }
  else if (YEAR >= 1990 && m3 == 2) box(-4, 4.4f, -2, 8);
  put();
}

// ---------- Fahrzeuge, alle schauen nach rechts. Wagen hängen einzeln am Zug, damit er der Rundung folgt
static void horse(real u, real tv, bool run) {
  const real g = run ? tv * 11 : 0, l[4] = {Sin(g) * 2, Sin(g + 2) * 2, Sin(g + 3.4f) * 2, Sin(g + 5) * 2};
  stroke(u - 4, 5, u - 4 + l[0], 0, 1.4f); stroke(u - 2.6f, 5, u - 2.6f + l[1], 0, 1.4f); stroke(u + 3, 5, u + 3 + l[2], 0, 1.4f); stroke(u + 4.4f, 5, u + 4.4f + l[3], 0, 1.4f);
  oval(u, 6.6f, 5.6f, 2.6f); poly({{u + 2.6f, 7}, {u + 5.4f, 5.6f}, {u + 8.4f, 12}, {u + 5.8f, 12.6f}}); oval(u + 8.6f, 11.2f, 2.8f, 1.5f, -.5f); stroke(u - 5, 7.4f, u - 7.4f, 4, 1.4f);
}

static void r_karren(real tv, bool m, real wind) { box(-13, 4, -2, 9.4f); path({{-13, 6.8f}, {-2, 6.8f}}, 1, 2); put(); wheelRing(-7.6f, 3, 3.2f, m ? -tv * 3 : 0); put(); real s = m ? Sin(tv * 6) * 1.2f : 0; for (auto [u, d] : L2{{3, s}, {5, -s}, {9, s}, {11, -s}}) stroke(u, 4, u + d, 0, 1.4f); oval(7, 5.8f, 5.6f, 3); disc(13, 6.6f, 2.2f); stroke(13, 8, 15.4f, 10, 1); stroke(-2, 5.4f, 3, 5.4f, 1); put(); }
static void r_reiter(real tv, bool m, real wind) { horse(0, tv, m); put(); box(-1.6f, 8, 1.4f, 13); disc(0, 14.8f, 1.8f); if (YEAR < 1550) { stroke(2, 4, 5, 22, 1); poly({{4.6f, 21.6f}, {-1, 20.4f}, {4, 18}}); oval(-2, 10.6f, 1.8f, 2.6f); } else { stroke(-2.6f, 16, 2.6f, 16, 1); box(-1.3f, 16, 1.3f, 18); } put(); }
static void r_kutsche(real tv, bool m, real wind) { horse(11, tv, m); put(); poly({{-13, 5}, {0, 5}, {1, 13.6f}, {-14, 13.6f}}); box(-9.6f, 8, -4, 12, 2); path({{-13, 6.6f}, {0, 6.6f}}, 1, 2); put(); stroke(0, 7, 7, 7, 1); box(0, 8, 2.4f, 13); disc(1.4f, 15, 1.7f); put(); wheelRing(-10.6f, 3, 3.2f, m ? -tv * 5 : 0); wheelRing(-1.6f, 2.6f, 2.8f, m ? -tv * 5 : 0); put(); }
static void r_dampfzug(real tv, bool m, real wind) {
    box(-12, 3, -4, 15); box(-10, 8.6f, -6, 12.4f, LAMP); put(); box(-13, 15, -3, 16.4f); put(); box(-4, 4, 10, 11); disc(10, 7.5f, 3.4f); path({{0, 4}, {0, 11}}, 1, 2); path({{5, 4}, {5, 11}}, 1, 2); put(); poly({{6, 11}, {9, 11}, {10, 17}, {5, 17}}); disc(1.6f, 11.4f, 2); put(); for (real u : L1{-9, -2, 4.6f}) { disc(u, 2.6f, 2.9f); disc(u, 2.6f, 1.2f, 2); } poly({{11, 0}, {15, 0}, {12, 4}}); put(); puff(7.6f, 19, tv * 2.2f, 5, m ? -3 : wind, 1.4f);
}
static void r_oldtimer(real tv, bool m, real wind) { poly({{-9, 3}, {9.6f, 3}, {9.6f, 7.6f}, {3, 8}, {2, 13}, {-7, 13}, {-8, 8}, {-9, 7.6f}}); box(-5.6f, 8.6f, .8f, 11.8f, 2); path({{3.4f, 4.4f}, {3.4f, 7.4f}}, 1, 2); put(); for (real u : L1{-5.4f, 6}) { disc(u, 2.2f, 2.7f); disc(u, 2.2f, 1, 2); } put(); if (LIT > 0) { poly({{10, 6}, {24, 9}, {24, 1}}); put(BARE); } }
static void r_auto(real tv, bool m, real wind) { poly({{-11, 2.4f}, {11, 2.4f}, {11.6f, 5.6f}, {7, 7.4f}, {3, 11.4f}, {-5, 11.4f}, {-8.6f, 7.6f}, {-11.4f, 6.6f}}); poly({{-6, 7.6f}, {-4, 10.4f}, {-1.4f, 10.4f}, {-1.4f, 7.6f}}, 2); poly({{0, 7.6f}, {0, 10.4f}, {2.4f, 10.4f}, {5, 7.6f}}, 2); put(); for (real u : L1{-6.6f, 6.6f}) { disc(u, 2, 2.5f); disc(u, 2, .9f, 2); } put(); if (LIT > 0) { poly({{12, 5.6f}, {28, 9}, {28, 1}}); put(BARE); } }
static void r_ice(real tv, bool m, real wind) { poly({{-12, 1}, {15, 1}, {17, 3}, {12, 8.6f}, {5, 12.4f}, {-12, 12.4f}}); path({{-10, 8.6f}, {2, 8.6f}}, 1.8f, LAMP); poly({{6.4f, 7.6f}, {10.8f, 7.6f}, {6.4f, 10.6f}}, 2); put(); }
static void r_elok(real tv, bool m, real wind) { box(-12, 2, 12, 12); poly({{-12, 12}, {-9.6f, 14.4f}, {9.6f, 14.4f}, {12, 12}}); for (real u : L1{-9, 9}) box(u - 1.6f, 7.6f, u + 1.6f, 11, LAMP); path({{-5, 9}, {5, 9}}, 1, 2); path({{-12, 5}, {12, 5}}, 1, 2); put(); path({{-3, 14}, {0, 17}, {-3, 20}}, 1); stroke(-6, 20, 1, 20, 1); put(BARE); for (real u : L1{-8, -4, 4, 8}) { disc(u, 1.8f, 2); disc(u, 1.8f, .7f, 2); } put(); }
static void r_rad(real tv, bool m, real wind) { wheelRing(-4.4f, 2.8f, 3, -tv * 6); wheelRing(4.4f, 2.8f, 3, -tv * 6); put(); path({{-4.4f, 2.8f}, {-1, 6.6f}, {3.4f, 6.6f}, {0, 3}, {-4.4f, 2.8f}}, 1); path({{3.4f, 7.4f}, {4.4f, 2.8f}}, 1); stroke(-1.4f, 8, 1, 12, 2); disc(1.6f, 14.4f, 1.7f); stroke(1, 11, 4, 8.4f, 1); stroke(-1.2f, 8, Sin(tv * 6) * 1.2f, 3 + Cos(tv * 6) * 1.2f, 1.2f); put(); }
static void c_dampfzug(real tv, bool m, real wind) { box(-9.4f, 3, 9.4f, 12.6f); for (real u : L1{-6.4f, -2.2f, 2.2f, 6.4f}) box(u - 1.2f, 7, u + 1.2f, 10, LAMP); put(); box(-10.4f, 12.8f, 10.4f, 14.2f); put(); for (real u : L1{-6, 6}) { disc(u, 2, 2.2f); disc(u, 2, .8f, 2); } put(); }
static void c_elok(real tv, bool m, real wind) { box(-10.6f, 2.4f, 10.6f, 12.6f); for (real u : L1{-7.4f, -2.6f, 2.6f, 7.4f}) box(u - 1.5f, 7, u + 1.5f, 10, LAMP); path({{-10.6f, 5}, {10.6f, 5}}, 1, 2); put(); for (real u : L1{-7, 7}) { disc(u, 1.8f, 2); disc(u, 1.8f, .7f, 2); } put(); }
static void c_ice(real tv, bool m, real wind) { box(-10.8f, 1, 10.8f, 12.4f); path({{-9, 8.6f}, {9, 8.6f}}, 1.8f, LAMP); put(); }
// ---------- Schiffe (v = 0 ist die Wasserlinie) und Luftfahrt
static void s_galeere(real tv, bool m, real wind) { stroke(-1, 4, -1, 20, 1.2f); poly({{-8, 9}, {6, 9}, {7.4f, 18.6f}, {-7, 18.6f}}); path({{-7.4f, 13.6f}, {6.6f, 13.6f}}, 1, 2); put(); poly({{-16, -1}, {13, -1}, {18, 6.6f}, {13.6f, 4}, {-12, 4}, {-17, 9.4f}, {-18, 6}}); for (real u = -10; u <= 8; u += 4.4f) disc(u, 2, .9f, 2); put(); for (real u = -10; u <= 8; u += 4.4f) stroke(u, 1.6f, u - 2.4f + Sin(tv * 2) * 2, -3.6f, 1); put(BARE); }
static void s_langschiff(real tv, bool m, real wind) { stroke(0, 3, 0, 21, 1.2f); poly({{-8.4f, 8.6f}, {8.4f, 8.6f}, {7, 19.6f}, {-7, 19.6f}}); for (real u : L1{-4.4f, 0, 4.4f}) box(u - .9f, 8.6f, u + .9f, 19.6f, 2); put(); poly({{-13, -1}, {13, -1}, {17, 5}, {18, 12}, {15.6f, 11.4f}, {14, 5.4f}, {11, 3.4f}, {-11, 3.4f}, {-14.4f, 6}, {-16.4f, 11}, {-18, 10}, {-17, 4}}); put(); oval(19, 12.4f, 2.4f, 1.4f, .2f); put(); for (real u = -8; u <= 8; u += 4) disc(u, 3.6f, 1.7f); put(); }
static void s_kogge(real tv, bool m, real wind) { stroke(0, 5, 0, 27, 1.4f); poly({{-9, 11}, {9.4f, 11}, {8, 23.4f}, {-7.6f, 23.4f}}); stroke(0, 13, 0, 21.4f, 2, 2); stroke(-4, 17.4f, 4.4f, 17.4f, 2, 2); put(); poly({{-13, -1}, {12, -1}, {16, 8}, {11, 8}, {10.4f, 5.6f}, {-8, 5.6f}, {-8.6f, 10.4f}, {-16, 10.4f}, {-15, 4}}); path({{-13, 2.6f}, {13, 2.6f}}, 1, 2); for (real u : L1{-14, -11, 12.6f}) box(u, 10 - (u > 0 ? 2.4f : 0), u + 1.6f, 12.4f - (u > 0 ? 2.4f : 0)); put(); }
static void s_karavelle(real tv, bool m, real wind) { for (auto [u, h, w] : L3{{-9, 22, 5}, {1, 28, 6.4f}, {10, 21, 4.6f}}) { stroke(u, 5, u, h, 1.2f); poly({{u - w, 8.4f}, {u + w, 8.4f}, {u + w * .84f, h * .5f + 3}, {u - w * .84f, h * .5f + 3}}); poly({{u - w * .76f, h * .5f + 4.6f}, {u + w * .76f, h * .5f + 4.6f}, {u + w * .5f, h - 2}, {u - w * .5f, h - 2}}); put(); } poly({{-15, -1}, {13, -1}, {17, 6}, {24, 9.6f}, {14, 7.4f}, {-9, 6.4f}, {-10, 11}, {-18, 11}, {-17, 4}}); path({{-15, 3.4f}, {15, 3.4f}}, 1, 2); put(); }
static void s_dampfer(real tv, bool m, real wind) { poly({{-3, 8}, {2, 8}, {2.6f, 21}, {-2.6f, 21}}); path({{-2.6f, 18.4f}, {2.4f, 18.4f}}, 1.6f, 2); put(); puff(0, 23, tv, 4, wind * 1.4f, 1.5f); box(-12, 6, 9, 11); for (real u = -9.6f; u <= 7; u += 3.4f) win(u, 7.4f, 1.8f, 2, 9); put(); poly({{-17, -1}, {15, -1}, {19, 6.4f}, {-18, 6.4f}}); for (real u = -13; u <= 13; u += 4.4f) disc(u, 3, .8f, 2); put(); }
static void s_container(real tv, bool m, real wind) { box(-19, 6, -13, 17); win(-16, 13, 4, 2, 3); put(); for (real u = -11; u <= 11; u += 7.4f) for (int r = 0; r < (u > 8 ? 1 : 2); r++) { box(u, 6 + r * 4.6f, u + 6.6f, 10 + r * 4.6f); if (((int)(u + r * 3)) % 2) path({{u + 2.2f, 6.6f + r * 4.6f}, {u + 2.2f, 9.6f + r * 4.6f}}, 1, 2); put(); } poly({{-21, -1}, {17, -1}, {23, 6}, {-22, 6}}); path({{-20, 2.4f}, {19, 2.4f}}, 1, 2); put(); }
static void a_ballon(real tv, bool m, real wind) { disc(0, 6, 8.4f); poly({{-7, 2.6f}, {7, 2.6f}, {2.4f, -5}, {-2.4f, -5}}); path({{-3, 13}, {-4, 6}, {-1.6f, -4}}, 1, 2); path({{3, 13}, {4, 6}, {1.6f, -4}}, 1, 2); put(); box(-2.2f, -10, 2.2f, -7); stroke(-2, -7, -2, -5, 1); stroke(2, -7, 2, -5, 1); put(); }
static void a_zeppelin(real tv, bool m, real wind) { oval(0, 0, 22, 5.6f); path({{-18, 1.6f}, {18, 1.6f}}, 1, 2); path({{-18, -1.8f}, {18, -1.8f}}, 1, 2); put(); poly({{-17, 2}, {-24, 7}, {-22, 0}, {-24, -6.6f}, {-17, -2}}); put(); box(4, -8, 12, -5.6f); put(); }
static void a_doppeldecker(real tv, bool m, real wind) { poly({{-11, 1}, {8, -2}, {9, 2}, {-4, 2.6f}, {-10, 6}, {-12, 5.6f}}); put(); stroke(-3, 6, 6, 6, 2); stroke(-4, -3, 5, -3, 2); stroke(-1, -3, -1, 6, 1); stroke(4, -3, 4, 6, 1); put(); real p = Sin(tv * 40) * 4; stroke(10, -p, 10, p, 1); disc(3, -6, 1.6f); put(); }
static void a_jet(real tv, bool m, real wind) { poly({{-15, -1.6f}, {11, -1.8f}, {15, 0}, {11, 1.8f}, {-12, 1.8f}, {-16.6f, 7}, {-18, 6.4f}}); path({{-9, .6f}, {10, .6f}}, 1, 2); put(); poly({{2, -.6f}, {-6, -7.6f}, {-9, -7.4f}, {-4, -.6f}}); put(); }
// ---------- Funde in der Erde: schwarz in die gefüllte Erde, nachts als weiße Linie
static void f_amphore() { oval(0, 0, 2.6f, 3.6f, 0, 2); box(-1, 3, 1, 6, 2); path({{-1.6f, 5}, {-3.2f, 3.6f}, {-2.4f, 1.6f}}, 1, 2); path({{1.6f, 5}, {3.2f, 3.6f}, {2.4f, 1.6f}}, 1, 2); }
static void f_schwert() { path({{-6, -1.6f}, {4, 1.4f}}, 1.6f, 2); path({{3, -1.4f}, {1.6f, 3.4f}}, 1.4f, 2); path({{4, 1.4f}, {6.4f, 2.2f}}, 1.4f, 2); }
static void f_saurier() { disc(-6, 1, 3, 2); disc(-7, 1.6f, .9f, 1); path({{-3, 0}, {6, 0}, {10, -2}}, 1.2f, 2); for (real u : L1{-1, 1.4f, 3.8f}) path({{u, 0}, {u + .6f, -3.4f}}, 1, 2); path({{-8.6f, -1}, {-4, -1.4f}}, 1, 2); }
static void f_truhe() { box(-4, -3, 4, 1, 2); poly({{-4, 1.8f}, {4, 1.8f}, {3, 4}, {-3, 4}}, 2); disc(0, 0, .9f, 1); }
static void relic(int k) {
  const int x0 = maxi(0, Flo(T.x) - 14), x1 = mini(SW - 1, Flo(T.x) + 14), y0 = maxi(0, Flo(T.y) - 12), y1 = mini(SH - 1, Flo(T.y) + 12);
  if (x0 > x1 || y0 > y1) return;
  for (int y = y0; y <= y1; y++) memset(mask + y * MW + x0, 1, x1 - x0 + 1);
  switch (k) { case R_AMPHORE: f_amphore(); break; case R_SCHWERT: f_schwert(); break; case R_TRUHE: f_truhe(); break; default: f_saurier(); }
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { int8_t &m = mask[y * MW + x]; if (m == 2 || m == 3) fb[y * SW + x] = nt(x); m = 0; }
  frameReset();
}
#pragma GCC diagnostic pop

// ---------- Tabellen: welche Zeichnung zu welchem Bauwerk oder Fahrzeug gehört
typedef void (*BauFn)(const Bau &, real, real);
typedef void (*FahrtFn)(real, bool, real);
static const BauFn DRAW[K_COUNT] = { nullptr, h_rundhuette, h_villa, h_langhaus, h_fachwerk, h_buerger, h_mietshaus, h_siedlung, h_block, h_truemmer, h_modern,
  l_steinkreis, l_ringwall, l_tempel, l_tempelruine, l_aquaedukt, l_kirche, l_burg, l_ruine, l_muehle, l_dom, l_brunnen,
  l_schloss, l_park, l_fabrik, l_fernsehturm, l_hochhaus, l_glasturm, l_windrad, l_solar, l_mast, l_rakete };
static const uint8_t HIGH[K_COUNT] = { 0, 26, 26, 26, 26, 26, 31, 26, 31, 26, 26, 26, 26, 26, 26, 26, 35, 38, 26, 32, 47, 38, 33, 26, 44, 51, 45, 42, 45, 26, 26, 36 };
static const FahrtFn GO[F_NONE] = { r_karren, r_reiter, r_kutsche, r_dampfzug, r_oldtimer, r_auto, r_elok, r_ice, r_rad, s_galeere, s_langschiff, s_kogge, s_karavelle, s_dampfer, s_container, a_ballon, a_zeppelin, a_doppeldecker, a_jet };
static real highOf(const Bau &b) { return HIGH[b.k] * (b.k == K_DOM ? Max(.6f, b.c) : 1); }

// Wie viele Fenster nachts leuchten: Feuerstelle, Kerze, Gaslicht, Glühbirne
static real glow(real y) { return y < 1000 ? .22f : y < 1800 ? .3f : y < 1890 ? .42f : y < 1950 ? .55f : .7f; }
static void build(int i, real tv) {
  const Bau &b = P.b[i]; at(i, groundZ(i) - .5f, 1, b.f);
  if (b.c < 1 && b.k != K_DOM) {                                         // Baustelle: wächst hinter einem Gerüst
    const real top = isHouse(b) ? 3 + b.c * 16 : 4 + b.c * 26; holdOn = true; holdV = top;
    DRAW[b.k](b, tv, P.wind); holdOn = false;
    for (real u : L1{ -9, 0, 9 }) stroke(u, 0, u, top + 4, 1);
    stroke(-10, top * .5f, 10, top * .5f, 1); stroke(-10, top + 2, 10, top + 2, 1); put();
    return;
  }
  DRAW[b.k](b, tv, P.wind);
}
static real gapOf(int k) { return k == F_KARREN ? 1.5f : k == F_DAMPFZUG ? 1.02f : k == F_ELOK ? 1.06f : k == F_ICE ? 1.05f : 1; }
static void rideAt(const Wagen &c, real a, FahrtFn fn, real tv) {
  if (Abs(ringd(a, cam.rot)) > 3.9f) return;
  const real s = solid(a); at(a, c.hid ? Min(7, Max(1, s > 8 ? 1 : s + 1.4f)) : s + snowPx(a), 1, c.f); fn(tv, c.move, P.wind * c.f);
}
static void ride(const Wagen &c, real tv) {
  const FahrtFn car = c.k == F_DAMPFZUG ? c_dampfzug : c.k == F_ELOK ? c_elok : c.k == F_ICE ? c_ice : GO[c.k];
  for (int j = c.n; j > 0; j--) rideAt(c, c.a - c.f * j * gapOf(c.k), car, tv);
  rideAt(c, c.a, GO[c.k], tv);
}
static void bolt(const Wolke &c) {
  at(c.a, 0); const real top = cloudZ(c.a), g = groundZ(c.a);
  poly({ { 2, top }, { -5, mix(g, top, .45f) }, { -1, mix(g, top, .5f) }, { -4, g }, { 5, mix(g, top, .62f) }, { 1, mix(g, top, .58f) }, { 7, top } }); put();
}
static void grad(real x, real y) { static const uint8_t D[8][2] = { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 3, 1 }, { 0, 2 }, { 3, 2 }, { 1, 3 }, { 2, 3 } }; for (auto &d : D) dotr(x + d[0], y + d[1]); }   // Gradzeichen

static real skyX(real az) { return 64 + (az - 180) / 105 * 60; }
static real skyY(real el) { return el > 0 ? 38 - Pow(el / 65, .42f) * 27 : 38 - el * 4; }
static real setNight(const Himmel &sky) {                                // Schatten wandert in der Dämmerung über das Bild
  const real k = clamp((1.5f - sky.sun.el) / 6, 0, 1); nl = -1; nr = 999;
  if (k >= 1) nl = 999; else if (k > 0) { if (sky.noon > 0) nl = Rnd(k * SW); else nr = Rnd((1 - k) * SW); }
  return k;
}
static inline bool vis(real a) { return Abs(ringd(a, cam.rot)) < 3.7f; }

// ---------- Nahansicht: das Feld oben auf dem Planeten und seine Nachbarn
void bildNah(const Bild &q, const Himmel &sky, real tv) {
  maskInit(); memset(fb, 0, sizeof fb); Q = &q;
  const real dark = setNight(sky);
  if (dark > 0) for (int i = 0; i < 34; i++) {                           // Sterne
    int x = Flo(hash(i * 3 + 1) * SW), y = Flo(hash(i * 3 + 2) * 46);
    if (nt(x) && q.veil < .8f && Sin(tv * 2 + x) > -.8f) { dot(x, y); if (hash(i * 3 + 3) > .86f) { dot(x - 1, y); dot(x + 1, y); dot(x, y - 1); dot(x, y + 1); } }
  }
  if (sky.moon.el > -6 && sky.sun.el < 2) drawMoon(skyX(sky.moon.az), skyY(sky.moon.el), sky.ph);
  if (sky.sun.el > -5) drawSun(skyX(sky.sun.az), skyY(sky.sun.el), tv, q.veil);
  if (P.tower.on && P.tower.built >= 1 && dark > .6f) beam(tv);
  YEAR = P.year; LIT = dark > .5f ? glow(P.year) : 0;
  if (q.airOn && vis(q.airA)) { at(q.airA, q.airZ, 1, q.airF); GO[q.airK](tv, true, 0); }
  for (int i = 0; i < q.ncar; i++) if (q.car[i].hid) ride(q.car[i], tv);      // verschwindet hinter dem Berg
  drawGround(tv);
  for (int i = 0; i < P.nr; i++) { const Rest &r = P.relic[i]; if (vis(r.a) && !sea(Rnd(r.a))) { at(r.a, solid(r.a) - 9.5f, 1, r.f); relic(r.k); } }
  if (P.whale.on && vis(q.whaleA)) whale(q.whaleA, q.whaleUp, q.whaleF, tv);
  if (q.shipOn && vis(q.shipA)) { at(q.shipA, waterZ() + Sin(tv * 1.1f + q.shipA) * .7f + 1.4f, 1, q.shipF); GO[q.shipK](tv, true, P.wind * q.shipF); }
  if (P.bear.on && P.bear.sleep && vis(P.bear.a)) den(P.bear.a, tv);
  // Pflanzen und Häuser: außen zuerst, die Mitte zuletzt
  int ord[10], n = 0; for (int i = Cei(cam.rot - 3.7f), e = Flo(cam.rot + 3.7f); i <= e && n < 10; i++) { int k = n++; while (k > 0 && Abs(ord[k - 1] - cam.rot) < Abs(i - cam.rot)) { ord[k] = ord[k - 1]; k--; } ord[k] = i; }
  for (int j = 0; j < n; j++) {
    const int i = mo(ord[j]); if (!vis(i)) continue;
    if (P.field[i]) field(i, q.dy);
    if (P.b[i].k) build(i, tv);
    if (P.bloom[i] > 0) flower(i + (hash(i * 11 + P.jahr) - .5f) * .5f, hash(i * 5 + P.jahr) < .45f, P.bloom[i], tv);
    const Baum &w = P.wood[i];
    switch (w.k) { case W_LEAF: tree(w, i, tv); break; case W_FIR: fir(w, i, tv); break; case W_CACTUS: cactus(w, i); break; case W_BUSH: bush(w, i); break; default: break; }
    if (P.tower.on && P.tower.i == i) tower(tv, dark > .6f);
    if (P.stork.on && P.stork.i == i && w.k) nest(i, w, tv);
  }
  if (P.stork.on && q.sFly && vis(q.sA)) { at(q.sA, q.sZ, 1, q.sF); if (Flo(tv * 3) % 2) ART(FLY1, 0, -5); else ART(FLY0); put(); }
  if (P.stork.on && q.sWalk && vis(q.sA)) { at(q.sA, groundZ(q.sA), 1, q.sF); stork(2); }
  for (int i = 0; i < P.nsh; i++) if (vis(q.sheep[i].a)) sheep(P.sh[i], q.sheep[i], tv);
  if (P.bear.on && !P.bear.sleep && vis(q.bear.a)) bear(q.bear, tv);
  HALO = 2;
  for (int i = 0; i < q.ncar; i++) if (!q.car[i].hid) ride(q.car[i], tv);
  for (int i = 0; i < q.nfolk; i++) if (vis(q.folk[i].a)) { at(q.folk[i].a, groundZ(q.folk[i].a), 1, q.folk[i].f); person(q.folk[i], tv); }
  HALO = 1;
  if (P.year > 1957.8f && dark > .9f) { real x = modr(tv * 5, 520); if (x < 130) { dotr(x, 6 + x * .06f); dotr(x + 1, 6 + x * .06f); } }   // Satellit
  if (q.fire) for (int j = 0; j < 4; j++) {                              // Feuerwerk an Silvester
    const real s = tv * .55f + j * .27f; const int m = Flo(s); const real p = s - m, x = 14 + hash(m * 5 + j) * 100, y = 9 + hash(m * 7 + j) * 14, r = 3 + p * 11;
    if (p < .85f) for (int k = 0; k < 14; k++) { real a = k * PI_ / 7, c = Cos(a), t = Sin(a); dotr(x + c * r, y + t * r + p * p * 5); if (p < .5f) dotr(x + c * r * .55f, y + t * r * .55f); }
  }
  for (int i = 0; i < q.nbit; i++) {
    const Teil &l = q.bit[i]; if (!vis(l.a)) continue; at(l.a, l.z);
    if (l.k == T_LEAF) oval(0, 0, 2.2f, 1.2f, l.r); else if (l.k == T_APPLE) disc(0, 0, 1.6f);
    else if (l.k == T_SEED) { disc(0, 0, 1.2f); stroke(0, 0, 0, 7, 1); for (real s : L1{ -1, -.5f, 0, .5f, 1 }) stroke(0, 7, s * 5, 11 - Abs(s) * 1.6f, 1); } else disc(0, 0, .8f);
    put(FILL);
  }
  for (int i = 0; i < P.nc; i++) { const Wolke &c = P.cl[i]; if (!vis(c.a)) continue; if (c.rain) fallout(c, tv); cloud(c, tv); if (c.bolt > 0) bolt(c); }
}

// ---------- Ferne: der ganze Planet auf einmal. Land gefüllt, Meer leer; oben ist das Feld, vor dem man steht
void bildFern(const Himmel &sky, real tv, const char *year, const char *folk, const char *season, const char *temp) {
  maskInit(); memset(fb, 0, sizeof fb); nl = -1; nr = 999; LIT = 0; YEAR = P.year;
  static uint8_t land[SW * SH]; memset(land, 0, sizeof land);
  const int cx = 95, cy = 33; const real r = 21; const bool dark = sky.sun.el < -2;
  auto H3 = [](real a) -> real { real s = solid(a); return s < 0 ? -9 : 1 + s * .2f; };
  for (int y = 0; y < SH; y++) for (int x = cx - 32; x < SW; x++) {
    const real dx = x - cx, dy = cy - y, d = Sqrt(dx * dx + dy * dy); if (d > 31 || d < r - 5.2f) continue;
    const real a = cam.rot + Atan2(dx, dy) / STEP, z = d - r, h = H3(a); const int i = y * SW + x;
    if (h > -5 && z < h) land[i] = 1; else if (h < -5 && z < -.2f) { if (Abs(z + .8f + Sin(a * 3 + tv) * .3f) < .55f || Abs(z + 4.6f) < .5f) fb[i] = 1; }
  }
  for (int y = 1; y < SH - 1; y++) for (int x = cx - 32; x < SW; x++) { const int i = y * SW + x; if (land[i]) fb[i] = !dark || !land[i - 1] || !land[i + 1] || !land[i - SW] || !land[i + SW]; }
  for (int i = 0; i < N; i++) {
    const Baum &w = P.wood[i]; const Bau &b = P.b[i]; const real th = ringd(i, cam.rot) * STEP, s = Sin(th), c = Cos(th), z = P.lev[i] < 0 ? 0 : H3(i); T = { cx + (r + z) * s, cy - (r + z) * c, s, c, 1, 1, -99 };
    if (b.k && b.k != K_SOLAR && b.k != K_MAST) { const real h = 1 + highOf(b) * .13f * (.3f + .7f * Min(1, b.c)), wd = isHouse(b) ? .55f : .8f; box(-wd, -.6f, wd, h); put(BARE); }
    else if (P.tower.on && P.tower.i == i) { box(-.6f, -.5f, .6f, 5.6f); put(BARE); }
    else if (w.k && !(w.stump > 0) && w.s > .3f) { stroke(0, -.5f, 0, 1.6f, 1); disc(0, 2.6f, 1.2f); put(BARE); }
  }
  flat(cx, cy - 8.6f); poly({ { 0, 3.6f }, { -3.6f, -1.6f }, { 3.6f, -1.6f } }); put(BARE);
  char num[12]; strncpy(num, year, 11); num[11] = 0; char *sp = strchr(num, ' '); if (sp) { *sp = 0; text(FS, 1, 25, "v. Chr."); } text(FM, 1, 13, num);
  flat(5, 43); disc(0, 6.4f, 1.9f); poly({ { -2.6f, 0 }, { 2.6f, 0 }, { 2, 4 }, { -2, 4 } }); put(BARE); text(FS, 11, 43, folk);
  text(FS, 1, 61, season); const real w = textW(FS, temp); text(FS, cx - w / 2 - 1, cy + 9, temp); grad(cx + w / 2, cy + 1);
}

// ---------- Kräfte: sie stehen selbst auf einem Planeten, Drehen holt sie nach oben
const char *const KRAFT[NKRAFT] = { "Regen", "Sonne", "Land", "Samen", "Wind", "Idee", "Planet", "Tempo", "Neue Welt" };
static void emblem(int id, real tv) {
  switch (id) {
    case 0: T.vmin = 12; disc(0, 18, 8.5f); disc(-9, 15, 6); disc(9.5f, 15.4f, 6.4f); T.vmin = -99; put(); for (int j = 0; j < 4; j++) { real u = -9 + j * 6, d = j & 1 ? 3 : 0; stroke(u, 9.4f - d, u - 1.6f, 5 - d, 2); } put(); break;
    case 1: disc(0, 15, 6.6f); for (int j = 0; j < 8; j++) { real a = j * PI_ / 4 + tv * .15f, c = Cos(a), s = Sin(a); stroke(c * 9.4f, 15 + s * 9.4f, c * 13, 15 + s * 13, 2.4f); } put(); break;
    case 2: poly({ { -15, 0 }, { -5, 15 }, { -1.5f, 10.4f }, { 4, 19 }, { 16, 0 } }); path({ { .4f, 13.6f }, { 2.4f, 11.6f }, { 4.4f, 13.8f }, { 6.2f, 11.6f }, { 8, 13 } }, 1, 2); put(); poly({ { -13, 22 }, { -9, 28 }, { -5, 22 } }); poly({ { 9, 28 }, { 13, 22 }, { 17, 28 } }); put(); break;
    case 3: stroke(0, 0, 0, 11, 2); poly({ { 0, 9 }, { -11, 13 }, { -12, 20 }, { -3, 17 } }); poly({ { 0, 11 }, { 10, 17 }, { 12, 25 }, { 2, 20 } }); path({ { -9, 17 }, { -3, 12.6f } }, 1, 2); path({ { 9.4f, 21.4f }, { 2.6f, 14 } }, 1, 2); put(); break;
    case 4: for (auto [v, l, r] : L3{ { 21, 7, 4 }, { 14, 12, 4.6f }, { 7, 4, 3.6f } }) { real x = -14, y = v; for (int q = -90; q <= 150; q += 24) { real a = q * PI_ / 180, nx = l + Cos(a) * r, ny = v + r + Sin(a) * r; stroke(x, y, nx, ny, 2.2f); x = nx; y = ny; } } put(); break;
    case 5: disc(0, 17, 8); poly({ { -5, 12 }, { 5, 12 }, { 3.4f, 6 }, { -3.4f, 6 } }); path({ { -3, 14 }, { -1.6f, 18 }, { 0, 15.4f }, { 1.6f, 18 }, { 3, 14 } }, 1, 2); put(); box(-3.4f, 3.4f, 3.4f, 5.2f); box(-2.4f, 1.4f, 2.4f, 3); put(); for (int q = -60; q <= 60; q += 30) { real a = (90 + q) * PI_ / 180, l = 14 + Sin(tv * 3 + q) * .4f, c = Cos(a), s = Sin(a); stroke(c * 11, 17 + s * 11, c * l, 17 + s * l, 1.6f); } put(); break;
    case 6: {                                                            // der ganze Planet: Kugel mit schrägem Ring, wie im Menü
      auto ring = [](int q0, int q1) { real x = 0, y = 0; for (int q = q0; q <= q1; q += 20) { const real a = q * PI_ / 180, u = Cos(a) * 14.6f, v = Sin(a) * 4, nx = u * .93f - v * .36f, ny = 13 + u * .36f + v * .93f; if (q > q0) stroke(x, y, nx, ny, 2); x = nx; y = ny; } put(); };
      ring(0, 180); disc(0, 13, 8); put(); ring(180, 360); } break;
    case 7: { const real g = modr(tv * .25f, 1); box(-8, 0, 8, 2.6f); box(-8, 23.4f, 8, 26); put(); poly({ { -6.4f, 2.6f }, { 6.4f, 2.6f }, { 6.4f, 5 }, { .9f, 13 }, { 6.4f, 21 }, { 6.4f, 23.4f }, { -6.4f, 23.4f }, { -6.4f, 21 }, { -.9f, 13 }, { -6.4f, 5 } });   // Sanduhr
            poly({ { -5, 22.4f }, { 5, 22.4f }, { 5, 21.4f }, { 5 - 4 * g, 21.4f - 6 * g }, { -5 + 4 * g, 21.4f - 6 * g }, { -5, 21.4f } }, 2); if (g < .97f) poly({ { -4.8f, 5.4f }, { 4.8f, 5.4f }, { 1.4f, 11 }, { -1.4f, 11 } }, 2); if (g > .2f) poly({ { -4.4f * g, 4 }, { 4.4f * g, 4 }, { 0, 4 + 5 * g } }, 1); put(); } break;
    case 8: disc(0, 12, 5.4f); put();                                     // neue Welt: Pfeil im Kreis um einen kleinen Planeten
            { real x = 0, y = 0; for (int q = 0; q <= 280; q += 20) { real a = (100 - q) * PI_ / 180, nx = Cos(a) * 10.4f, ny = 12 + Sin(a) * 10.4f; if (q) stroke(x, y, nx, ny, 2.2f); x = nx; y = ny; } poly({ { x - 4.6f, y - 1.6f }, { x + 3.6f, y - 1.8f }, { x + .4f, y + 6 } }); } put(); break;
  }
}
void bildKraefte(real sel, real tv, const Himmel &sky) {                 // sel: Kommazahl, läuft beim Drehen weich nach
  maskInit(); memset(fb, 0, sizeof fb); setNight(sky); LIT = 0;
  const Kamera keep = cam; cam.rot = 0; cam.cy = R0 + 41; cam.r = R0; const bool n = nt(64);
  for (int x = 0; x < SW; x++) { const real dx = x - CX, top = cam.cy - Sqrt(R0 * R0 - dx * dx); for (int y = maxi(0, Cei(top)); y < SH; y++) fb[y * SW + x] = !n || y < top + 1; }
  const int k0 = Rnd(sel);
  for (int j = -2; j <= 2; j++) { const int k = k0 + j; const real off = k - sel; at(off * 2.5f, 1, mix(1, .8f, Min(1, Abs(off)))); emblem(mod(k, NKRAFT), tv); }
  const char *p = KRAFT[mod(k0, NKRAFT)]; text(FM, CX - textW(FM, p) / (real)2, 60, p, n ? 0 + 1 : 0);
  cam = keep;
}

// Kamera: hohe Dinge in der Mitte brauchen Platz nach oben
real tall(real rot) {
  const int i = mo(Rnd(rot)); const Baum &w = P.wood[i]; const real z = Max(0, solid(i)); real h = z + (z > 20 ? 6 : 0);
  if (w.k && !(w.stump > 0)) h = z + (w.k == W_LEAF ? 36 * (.36f + .74f * w.s) : w.k == W_FIR ? 33 * (.38f + .72f * w.s) : w.k == W_CACTUS ? 27 : 14);
  if (P.stork.on && P.stork.i == i && Q && Q->sHome) h += 17;
  if (P.tower.on && P.tower.i == i) h = z + 36;
  if (P.b[i].k) h = Max(h, z + highOf(P.b[i]));
  if (P.bear.on && P.bear.sleep && Rnd(P.bear.a) == i && h < 34) return -8;                  // Blick tiefer in den Boden
  if (P.hpx[i] < 0) return -4;
  return clamp(h - 45, 0, 5 + Min(z, 9));
}

// ---------- Überlagerungen und kleine Bildschirme
void windLinien(real wind, real tv) {
  if (Abs(wind) > .1f) for (int j = 0; j < 7; j++) { const int y = 5 + j * 5, L = Flo(10 + hash(j) * 16); const real x = modr(hash(j + 9) * 170 + tv * wind * 60, 170) - 20; for (int k = 0; k < L; k++) dotr(x + k, y); }
}
void pfeile(const char *s, int mode, real wind) {                        // Zeichen links und rechts vom Schild
  const real w = textW(FS, s) / (real)2 + 13;
  for (int d = -1; d <= 1; d += 2) {
    if (mode == 1 && (Abs(wind) < .2f || (wind > 0) != (d > 0))) continue;
    flat(CX + d * w, 57); disc(0, 0, 6); wipe();
    if (mode == 0) { if (d > 0) poly({ { 0, 4 }, { 4.6f, -3 }, { -4.6f, -3 } }); else poly({ { 0, -4 }, { 4.6f, 3 }, { -4.6f, 3 } }); }
    else poly({ { d * (real)4, 0 }, { -d * (real)3, 4.6f }, { -d * (real)3, -4.6f } });
    put(BARE);
  }
}
void jahreszahl(const char *s) {                                         // in den Boden geschrieben
  const int y = 62, w = textW(FS, s), x0 = Rnd(CX - w / (real)2); bool wet[SW] = { false };
  for (int x = x0 - 2; x < x0 + w + 2; x++) if (x >= 0 && x < SW && solid(cam.rot + (x - CX) / ARC) < -1.2f) { wet[x] = true; for (int yy = y - 8; yy <= y + 1; yy++) dot(x, yy, 0); }
  text(FS, x0, y, s, 2);
  for (int i = 0; i < SW * SH; i++) if (fb[i] == 2) fb[i] = wet[i % SW] || nt(i % SW);
}
static void mitte(const Font &f, int y, const char *s, uint8_t v = 1, real x = CX) { text(f, x - textW(f, s) / (real)2, y, s, v); }
void bildZeit(int sel, real tv) {
  static const char *const N1[NTEMPO] = { "30 Tagen", "1 Stunde", "15 Minuten", "5 Minuten" };
  maskInit(); memset(fb, 0, sizeof fb); nl = -1; nr = 999;
  mitte(FS, 11, "Geschichte in"); mitte(FM, 34, N1[sel]); mitte(FS, 49, sel ? "Zeitraffer" : "echte Uhrzeit");
  for (int d = -1; d <= 1; d += 2) if (sel + d >= 0 && sel + d < NTEMPO) { flat(CX + d * (55 + Sin(tv * 4) * .8f), 29); poly({ { d * (real)4, 0 }, { -d * (real)3, 5 }, { -d * (real)3, -5 } }); put(BARE); }
  for (int i = 0; i < NTEMPO; i++) { flat(CX + (i - (NTEMPO - 1) / (real)2) * 9, 58); disc(0, 0, i == sel ? 2.4f : 1); put(BARE); }
}
void bildNeu(int sel) {
  maskInit(); memset(fb, 0, sizeof fb); nl = -1; nr = 999;
  mitte(FM, 14, "Neue Welt?"); mitte(FS, 30, "Diese verschwindet");
  for (int i = 0; i < 2; i++) {
    const int x0 = i ? 68 : 12, x1 = x0 + 48; const bool on = i == sel;
    for (int y = 42; y <= 58; y++) for (int x = x0; x <= x1; x++) { const bool edge = y == 42 || y == 58 || x == x0 || x == x1, corner = (y == 42 || y == 58) && (x == x0 || x == x1); if (!corner && (on || edge)) dot(x, y); }
    mitte(FS, 54, i ? "Ja" : "Nein", on ? 0 : 1, (x0 + x1) / (real)2);
  }
}
void bildWarten(const char *title, int percent) {
  memset(fb, 0, sizeof fb); nl = -1; nr = 999; mitte(FS, 28, title);
  for (int x = 24; x <= 104; x++) for (int y = 38; y <= 45; y++) if (y == 38 || y == 45 || x == 24 || x == 104 || (y >= 40 && y <= 43 && x >= 26 && x <= 26 + percent * 76 / 100)) dot(x, y);
}
