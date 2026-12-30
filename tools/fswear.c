// tools/fswear.c - Flash-Verschleiß und Stromausfall-Sicherheit des LittleFS am PC messen
//
// Nutzt den littlefs-Code aus dem arduino-pico-Core mit dessen Konfiguration
// (LittleFS.h: 256/256/4096, block_cycles 16, 2 MB) auf einem simulierten
// NOR-Flash und spielt die Schreibmuster der Firmware ab.
//
//   L=~/.arduino15/packages/rp2040/hardware/rp2040/6.5.0/libraries/LittleFS/lib/littlefs
//   gcc -O2 -I$L tools/fswear.c $L/lfs.c $L/lfs_util.c -o fswear \
//       -DLFS_NO_DEBUG -DLFS_NO_WARN -DLFS_NO_ERROR && ./fswear
//
// Ergebnisse und Einordnung: docs/firmware.md, Abschnitt "Flash-Verschleiß".
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <time.h>
#include "lfs.h"

#define BS 4096
#define BC 512                       // 2 MB FS
#define FW 743000                    // Größe des Firmware-Images
#define WELT 9888                    // Kleiner Planet: /world.bin
static uint8_t img[BS * BC];
static uint32_t er[BC];
static uint64_t progB, erN, ops, crashAt; static int crashMode;
static jmp_buf jb;

static int bd_read(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, void *buf, lfs_size_t s) {
  memcpy(buf, img + (size_t)b * BS + o, s); return 0; }
static int bd_prog(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, const void *buf, lfs_size_t s) {
  ops++;
  uint8_t *d = img + (size_t)b * BS + o; const uint8_t *p = buf;
  if (crashAt && ops == crashAt) {               // Strom weg mitten im Programmieren
    if (crashMode) for (lfs_size_t i = 0; i < s / 2; i++) d[i] &= p[i];
    longjmp(jb, 1);
  }
  for (lfs_size_t i = 0; i < s; i++) d[i] &= p[i];   // NOR: nur 1 -> 0
  progB += s; return 0; }
static int bd_erase(const struct lfs_config *c, lfs_block_t b) {
  ops++;
  if (crashAt && ops == crashAt) {               // Strom weg mitten im Löschen
    if (crashMode) memset(img + (size_t)b * BS, 0xFF, BS / 2);
    longjmp(jb, 1);
  }
  memset(img + (size_t)b * BS, 0xFF, BS); er[b]++; erN++; return 0; }
static int bd_sync(const struct lfs_config *c) { return 0; }

static struct lfs_config cfg = {
  .read = bd_read, .prog = bd_prog, .erase = bd_erase, .sync = bd_sync,
  .read_size = 256, .prog_size = 256, .block_size = BS, .block_count = BC,
  .block_cycles = 16, .cache_size = 256, .lookahead_size = 256,
};
static lfs_t fs;
static long long fakeTime = 1765000000;
static int useTime = 1;                           // arduino-pico: Standard-Zeit-Callback aktiv

// Nachbildung von LittleFSImpl::open("w") + File::write + File::close
static void af_write(const char *path, const void *data, size_t n) {
  struct lfs_info info; long long creation = 0;
  if (strchr(path, '/')) lfs_mkdir(&fs, "");      // arduino-pico legt "Unterordner" an (hier: leerer Name)
  if (useTime && lfs_stat(&fs, path, &info) != 0) creation = ++fakeTime;
  lfs_file_t f;
  if (lfs_file_open(&fs, &f, path, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC)) { puts("open"); exit(1); }
  if (lfs_file_write(&fs, &f, data, n) != (lfs_ssize_t)n) { puts("write"); exit(1); }
  lfs_file_close(&fs, &f);
  if (useTime) {
    if (creation) lfs_setattr(&fs, path, 'c', &creation, 8);
    long long now = ++fakeTime; lfs_setattr(&fs, path, 't', &now, 8);
  }
}
static int af_read(const char *path, char *buf, size_t max) {
  lfs_file_t f; if (lfs_file_open(&fs, &f, path, LFS_O_RDONLY)) return -1;
  int n = lfs_file_read(&fs, &f, buf, max - 1); lfs_file_close(&fs, &f);
  if (n < 0) return -1; buf[n] = 0; return n;
}

static char advent[96];
static void mkAdvent(int i) {
  snprintf(advent, sizeof advent, "season=2026\nmask=%u\nbest=%u\nbest2=%u\nface=%u\n",
           (unsigned)(i & 0xFFFFFF), (unsigned)(i % 97), (unsigned)(i % 89), (unsigned)(i % 3));
}
// variant 0: tmp + rename (Firmware 18/19). 1: direkt schreiben
static void saveAdvent(int variant) {
  if (variant == 0) { af_write("/advent.tmp", advent, strlen(advent)); lfs_rename(&fs, "/advent.tmp", "/advent.txt"); }
  else af_write("/advent.txt", advent, strlen(advent));
}

static void setupFs(int withFw) {
  memset(img, 0xFF, sizeof img); memset(er, 0, sizeof er); erN = progB = ops = 0; crashAt = 0;
  if (lfs_format(&fs, &cfg) || lfs_mount(&fs, &cfg)) { puts("format"); exit(1); }
  const char *conf = "ssid=MeinWLAN\npass=geheimes-passwort\notapw=\n";
  af_write("/config.txt", conf, strlen(conf));
  mkAdvent(0); af_write("/advent.txt", advent, strlen(advent));
  if (withFw) {                                   // firmware.bin bleibt nach einem Update liegen
    static uint8_t fw[FW]; for (size_t i = 0; i < sizeof fw; i++) fw[i] = (uint8_t)(i * 31 + 7);
    af_write("/firmware.bin", fw, sizeof fw);
    static uint8_t cmd[512]; memset(cmd, 0x5A, sizeof cmd); af_write("/otacommand.bin", cmd, sizeof cmd);
  }
  memset(er, 0, sizeof er); erN = progB = ops = 0;
}

static void wear(const char *name, int variant, int timecb, int withFw, int n) {
  useTime = timecb; setupFs(withFw);
  for (int i = 1; i <= n; i++) { mkAdvent(i); saveAdvent(variant); }
  uint32_t mx = 0; int used = 0; for (int b = 0; b < BC; b++) { if (er[b] > mx) mx = er[b]; if (er[b]) used++; }
  printf("%-44s %7.3f Löschungen/Speichern  %6.0f B programmiert/Speichern  max %5u Löschungen auf einem Block, %3d Blöcke beteiligt  -> %.0f Mio. Speichervorgänge bis 100k\n",
         name, (double)erN / n, (double)progB / n, mx, used, 100000.0 / ((double)mx / n) / 1e6);
  lfs_unmount(&fs);
}

static void downloads(int n) {
  useTime = 1; setupFs(1);
  static uint8_t fw[FW];
  for (int k = 0; k < n; k++) { for (size_t i = 0; i < sizeof fw; i++) fw[i] = (uint8_t)(i * 13 + k);
    af_write("/firmware.bin", fw, sizeof fw); }
  uint32_t mx = 0; int used = 0; for (int b = 0; b < BC; b++) { if (er[b] > mx) mx = er[b]; if (er[b]) used++; }
  printf("OTA-Download 743 KB (Update.begin, w+)        %7.1f Löschungen/Download, max %u auf einem Block nach %d Downloads, %d Blöcke beteiligt -> %.0f Downloads bis 100k\n",
         (double)erN / n, mx, n, used, 100000.0 / ((double)mx / n));
  lfs_unmount(&fs);
}

// Stromausfall an jeder Stelle eines Speichervorgangs: Danach muss advent.txt
// entweder ganz alt oder ganz neu sein, config.txt unverändert.
static void powerloss(const char *name, int variant, int timecb) {
  useTime = timecb;
  static uint8_t base[BS * BC];
  int bad = 0, tested = 0, firstOk = 0;
  for (int warm = 0; warm < 160; warm += 1) {       // verschiedene Füllstände der Metadaten-Blöcke
    setupFs(0);
    for (int i = 1; i <= warm; i++) { mkAdvent(i); saveAdvent(variant); }
    char oldA[96]; strcpy(oldA, advent);
    memcpy(base, img, sizeof img);
    mkAdvent(1000 + warm); char newA[96]; strcpy(newA, advent);
    // Anzahl Flash-Operationen eines Speichervorgangs ermitteln
    lfs_mount(&fs, &cfg); ops = 0; crashAt = 0; saveAdvent(variant); uint64_t total = ops; lfs_unmount(&fs);
    for (int mode = 0; mode < 2; mode++)
      for (uint64_t k = 1; k <= total; k++) {
        memcpy(img, base, sizeof img);
        lfs_mount(&fs, &cfg); ops = 0; crashAt = k; crashMode = mode;
        strcpy(advent, newA);
        if (!setjmp(jb)) { saveAdvent(variant); }
        crashAt = 0; tested++;
        lfs_t fs2; fs = fs2;                       // Zustand im RAM verloren
        if (lfs_mount(&fs, &cfg)) { bad++; printf("  mount fehlgeschlagen nach Op %llu\n", (unsigned long long)k); continue; }
        char got[128] = "", conf[128] = "";
        int n = af_read("/advent.txt", got, sizeof got);
        int nc = af_read("/config.txt", conf, sizeof conf);
        int okA = n > 0 && (!strcmp(got, oldA) || !strcmp(got, newA));
        int okC = nc > 0 && strstr(conf, "pass=geheimes-passwort");
        if (!okA || !okC) { bad++; if (bad < 5) printf("  Op %llu Modus %d: advent=%s config=%s\n", (unsigned long long)k, mode, okA ? "ok" : "KAPUTT", okC ? "ok" : "KAPUTT"); }
        // danach muss das Dateisystem normal weiterarbeiten
        int oldTime = useTime; mkAdvent(7); saveAdvent(variant); useTime = oldTime;
        char again[128]; if (af_read("/advent.txt", again, sizeof again) <= 0 || strcmp(again, advent)) bad++;
        lfs_unmount(&fs);
      }
    (void)firstOk;
  }
  printf("Stromausfall-Test %-34s %5d Unterbrechungen, %d Fehler\n", name, tested, bad);
}

// Kleiner Planet: 9888 Bytes nach /world.bin, dazwischen ab und zu ein Kalenderstand
static uint8_t welt[WELT], weltAlt[WELT], weltDa[WELT + 16];
static void mkWelt(uint32_t s) { for (size_t i = 0; i < WELT; i++) { s = s * 1664525u + 1013904223u; welt[i] = (uint8_t)(s >> 24); } }
static void weltWear(int n) {
  useTime = 0; setupFs(1);
  for (int i = 1; i <= n; i++) { mkWelt(i); af_write("/world.bin", welt, WELT); if (i % 8 == 0) { mkAdvent(i); saveAdvent(1); } }
  uint32_t mx = 0; int used = 0; for (int b = 0; b < BC; b++) { if (er[b] > mx) mx = er[b]; if (er[b]) used++; }
  const double proTag = 8, jahre = 100000.0 / ((double)mx / n) / proTag / 365.25;
  printf("Kleiner Planet, 9888 B                       %7.1f Löschungen/Speichern, max %u auf einem Block nach %d, %d Blöcke beteiligt -> bei 8-mal am Tag %.0f Jahre bis 100k\n",
         (double)erN / n, mx, n, used, jahre);
  lfs_unmount(&fs);
}
static void weltPowerloss(void) {
  static uint8_t base[BS * BC]; int bad = 0, tested = 0; useTime = 0;
  for (int warm = 0; warm < 40; warm++) {
    setupFs(0); mkWelt(1); for (int i = 0; i <= warm; i++) { mkWelt(i + 1); af_write("/world.bin", welt, WELT); }
    char oldA[96]; strcpy(oldA, advent); memcpy(weltAlt, welt, WELT); lfs_unmount(&fs); memcpy(base, img, sizeof img);
    mkWelt(5000 + warm); lfs_mount(&fs, &cfg); ops = 0; af_write("/world.bin", welt, WELT); uint64_t total = ops; lfs_unmount(&fs);
    for (int mode = 0; mode < 2; mode++) for (uint64_t k = 1; k <= total; k++) {
      memcpy(img, base, sizeof img); lfs_mount(&fs, &cfg); ops = 0; crashAt = k; crashMode = mode;
      if (!setjmp(jb)) af_write("/world.bin", welt, WELT);
      crashAt = 0; tested++; lfs_t fs2; fs = fs2; if (lfs_mount(&fs, &cfg)) { bad++; continue; }
      char a[128] = "", c[128] = ""; int na = af_read("/advent.txt", a, sizeof a), nc = af_read("/config.txt", c, sizeof c), nw = af_read("/world.bin", (char *)weltDa, sizeof weltDa);
      if (na <= 0 || strcmp(a, oldA) || nc <= 0 || !strstr(c, "pass=geheimes-passwort") || nw != WELT || (memcmp(weltDa, weltAlt, WELT) && memcmp(weltDa, welt, WELT))) bad++;
      lfs_unmount(&fs);
    }
  }
  printf("Stromausfall beim Speichern der Welt         %5d Unterbrechungen, %d Fehler\n", tested, bad);
}

static void powerlossDownload(void) {
  useTime = 0; setupFs(1);
  static uint8_t base[BS * BC]; memcpy(base, img, sizeof img);
  static uint8_t fw[FW]; for (size_t i = 0; i < sizeof fw; i++) fw[i] = (uint8_t)(i * 7 + 3);
  char oldA[96]; strcpy(oldA, advent);
  ops = 0; af_write("/firmware.bin", fw, sizeof fw); uint64_t total = ops; lfs_unmount(&fs);
  int bad = 0, tested = 0;
  for (uint64_t k = 1; k <= total; k += 17) {
    memcpy(img, base, sizeof img); lfs_mount(&fs, &cfg); ops = 0; crashAt = k; crashMode = k & 1;
    if (!setjmp(jb)) af_write("/firmware.bin", fw, sizeof fw);
    crashAt = 0; tested++; lfs_t fs2; fs = fs2;
    if (lfs_mount(&fs, &cfg)) { bad++; continue; }
    char a[128], c[128];
    if (af_read("/advent.txt", a, sizeof a) <= 0 || strcmp(a, oldA)) bad++;
    if (af_read("/config.txt", c, sizeof c) <= 0 || !strstr(c, "pass=geheimes-passwort")) bad++;
    af_write("/firmware.bin", fw, sizeof fw);     // nächster Download muss klappen
    lfs_unmount(&fs);
  }
  printf("Stromausfall waehrend OTA-Download           %5d Unterbrechungen, %d Fehler\n", tested, bad);
}

int main(void) {
  const int N = 20000;
  puts("--- Verschleiß pro Speichervorgang (advent.txt, 20.000 Mal) ---");
  wear("FW 19: tmp+rename, Zeitstempel an", 0, 1, 1, N);
  wear("tmp+rename, Zeitstempel aus", 0, 0, 1, N);
  wear("direkt, Zeitstempel an", 1, 1, 1, N);
  wear("direkt, Zeitstempel aus", 1, 0, 1, N);
  wear("direkt, Zeitstempel aus, ohne firmware.bin", 1, 0, 0, N);
  puts("--- OTA ---");
  downloads(300);
  puts("--- Kleiner Planet ---");
  weltWear(20000);
  puts("--- Stromausfall ---");
  powerloss("tmp+rename, Zeitstempel an", 0, 1);
  powerloss("direkt, Zeitstempel aus", 1, 0);
  powerloss("direkt, Zeitstempel an", 1, 1);
  powerlossDownload();
  weltPowerloss();
  return 0;
}
