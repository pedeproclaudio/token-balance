#pragma once
#ifndef FW_VERSION
#define FW_VERSION "1.6.11"
#endif
// Puck screen drawing (used by the firmware and by the PC preview)
#include "fonts.h"
#include "sprites.h"
#define W 466
#define H 466
#define CX 233
#define CY 233

struct Usage {
  bool has = false;
  float f = 0, w = 0;      // % used
  long fr = 0, wr = 0;     // reset (epoch s)
  bool hasF = false, hasW = false;
  long recvEpoch = 0;      // when it arrived
  int tzMin = 0;           // PC time zone offset (min)
};

enum Screen { SCR_MAIN, SCR_REST, SCR_MENU, SCR_PERM, SCR_LOCK };
enum RestMode { REST_CLOCK, REST_WEATHER, REST_BOTH, REST_NAP, REST_OFF, REST_ALL };   // stored in flash: append only

struct UiState {
  int screen = SCR_MAIN;
  int pet = 0;                   // 0..PET_COUNT-1, PET_COUNT = no companion (classic screen)
  int petState = PS_CALM; uint32_t petT0 = 0;
  int verb = -1;                 // spinner word shown while thinking (-1 none)
  const char *status = "";       // phrase under the numbers (tool actions, "Needs you!", "Done!")
  int restMode = REST_CLOCK; bool clock24 = true; bool fahr = false; int tzMin = 0; bool tzOk = false;
  bool wxOk = false; int wxKind = WX_CLEAR_DAY; float wxTemp = 0; int wxHum = 0; char wxCity[32] = "";
  int menuItem = 0, menuPress = -1;             // press: 0 card, 1 save button
  char permTool[28] = ""; char permDesc[96] = ""; int permPress = -1; uint32_t permT0 = 0; int permSecs = 30;
};

extern Usage U;
extern UiState UI;
extern uint16_t *fb, *bgBuf;
extern int shiftX, shiftY, rot;   // rot: 0..3 = 0/90/180/270° clockwise
extern uint16_t C_TRACK, C_ORANGE, C_AMBER, C_RED, C_WHITE, C_TEXT, C_GRAY, C_DIM, C_GREEN;
extern int batPct; extern bool vbusIn, charging, batConn;
long uiNow(); bool uiWifiOk(); const char *uiIp(); void uiFlush(); uint32_t uiMillis(); void uiFlushRect(int x, int y, int w, int h);
const char *uiToast();
int uiMenuCount(); const char *uiMenuName(int i); void uiMenuValue(int i, char *buf, int n); int uiMenuIcon(int i);

static inline void blendPx(int x, int y, uint16_t c, uint8_t a) {
  x += shiftX; y += shiftY;
  if (x < 0 || y < 0 || x >= W || y >= H || a == 0) return;
  switch (rot) {
    case 1: { int t = x; x = W - 1 - y; y = t; break; }
    case 2: x = W - 1 - x; y = H - 1 - y; break;
    case 3: { int t = x; x = y; y = H - 1 - t; break; }
  }
  uint16_t &d = fb[y * W + x];
  if (a >= 250) { d = c; return; }
  uint32_t ia = 255 - a;
  uint32_t r = (((c >> 11) & 31) * a + ((d >> 11) & 31) * ia) / 255;
  uint32_t g = (((c >> 5) & 63) * a + ((d >> 5) & 63) * ia) / 255;
  uint32_t b = ((c & 31) * a + (d & 31) * ia) / 255;
  d = (r << 11) | (g << 5) | b;
}
static void clearFb() { memset(fb, 0, W * H * 2); }
static void fillRect(int x0, int y0, int x1, int y1, uint16_t c) { for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) blendPx(x, y, c, 255); }
static void fillRound(int x0, int y0, int x1, int y1, int r, uint16_t c, uint8_t a = 255) {
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    int dx = x < x0 + r ? x0 + r - x : (x > x1 - r ? x - (x1 - r) : 0);
    int dy = y < y0 + r ? y0 + r - y : (y > y1 - r ? y - (y1 - r) : 0);
    if (dx * dx + dy * dy <= r * r) blendPx(x, y, c, a);
  }
}

// progress ring with rounded caps (0° = top, clockwise)
static void drawRing(float rIn, float rOut, float pct, uint16_t col, uint16_t track) {
  const float DEG = 0.01745329f;
  float E = constrain(pct, 0.0f, 100.0f) * 3.6f;
  float rm = (rIn + rOut) * 0.5f, rc = (rOut - rIn) * 0.5f;
  float sx = 0, sy = -rm;
  float ex = sinf(E * DEG) * rm, ey = -cosf(E * DEG) * rm;
  int R = (int)rOut + 2;
  float rIn2 = (rIn - 1.5f) * (rIn - 1.5f), rOut2 = (rOut + 1.5f) * (rOut + 1.5f);
  for (int y = -R; y <= R; y++) {
    for (int x = -R; x <= R; x++) {
      float fx = x + 0.0f, fy = y + 0.0f;
      float d2 = fx * fx + fy * fy;
      if (d2 < rIn2 || d2 > rOut2) continue;
      float r = sqrtf(d2);
      float rcov = fminf(r - rIn, rOut - r) + 0.5f;
      rcov = rcov < 0 ? 0 : (rcov > 1 ? 1 : rcov);
      if (rcov <= 0) continue;
      if (track) blendPx(CX + x, CY + y, track, (uint8_t)(rcov * 255));
      if (E <= 0.01f) continue;
      float cov = 0;
      if (E >= 359.9f) cov = rcov;
      else {
        float a = atan2f(fx, -fy) / DEG; if (a < 0) a += 360.0f;
        if (a <= E) cov = rcov;
        float d1 = sqrtf((fx - sx) * (fx - sx) + (fy - sy) * (fy - sy));
        float d2c = sqrtf((fx - ex) * (fx - ex) + (fy - ey) * (fy - ey));
        float cap = rc - fminf(d1, d2c) + 0.5f;
        cap = cap < 0 ? 0 : (cap > 1 ? 1 : cap);
        if (cap > cov) cov = cap;
      }
      if (cov > 0) blendPx(CX + x, CY + y, col, (uint8_t)(cov * 255));
    }
  }
}

// ----- text (UTF-8, 4-bit alpha) -----
static uint32_t nextCp(const char *&s) {
  uint8_t c = *s++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0) { uint32_t cp = (c & 0x1F) << 6; cp |= (*s++ & 0x3F); return cp; }
  if ((c & 0xF0) == 0xE0) { uint32_t cp = (c & 0x0F) << 12; cp |= (*s++ & 0x3F) << 6; cp |= (*s++ & 0x3F); return cp; }
  s++; s++; s++; return '?';
}
static const PGlyph *findGlyph(const PFont &f, uint32_t cp) {
  int lo = 0, hi = f.n - 1;
  while (lo <= hi) { int m = (lo + hi) / 2; uint16_t c = f.glyphs[m].cp; if (c == cp) return &f.glyphs[m]; if (c < cp) lo = m + 1; else hi = m - 1; }
  return nullptr;
}
static int textWidth(const PFont &f, const char *s) {
  int w = 0; while (*s) { const PGlyph *g = findGlyph(f, nextCp(s)); if (g) w += g->adv; } return w;
}
static int drawText(const PFont &f, const char *s, int x, int y, uint16_t col) {
  while (*s) {
    const PGlyph *g = findGlyph(f, nextCp(s));
    if (!g) continue;
    const uint8_t *p = f.bits + g->off;
    int n = 0;
    for (int j = 0; j < g->h; j++)
      for (int i = 0; i < g->w; i++, n++) {
        uint8_t b = p[n >> 1]; uint8_t a4 = (n & 1) ? (b & 15) : (b >> 4);
        if (a4) blendPx(x + g->xo + i, y + g->yo + j, col, a4 * 17);
      }
    x += g->adv;
  }
  return x;
}
static int fitBytes(const PFont &f, const char *s, int maxw) {   // how many bytes of s fit in maxw pixels
  int w = 0; const char *p = s;
  while (*p) { const char *q = p; const PGlyph *g = findGlyph(f, nextCp(q)); int a = g ? g->adv : 0; if (w + a > maxw) break; w += a; p = q; }
  return p - s;
}
static void drawTextC(const PFont &f, const char *s, int y, uint16_t col) { drawText(f, s, CX - textWidth(f, s) / 2, y, col); }
// centered text that must fit `maxw`: falls back to the small bold font
static void drawFitC(const char *s, int y, int maxw, uint16_t col) {
  if (textWidth(F_SB, s) <= maxw) drawTextC(F_SB, s, y, col); else drawTextC(F_XS, s, y, col);
}

static void fmtCountdown(long secs, char *out, size_t n) {
  if (secs < 0) secs = 0;
  long d = secs / 86400, h = (secs % 86400) / 3600, m = (secs % 3600) / 60;
  if (d > 0) snprintf(out, n, "%ldd %ldh", d, h);
  else if (h > 0) snprintf(out, n, "%ldh %02ldmin", h, m);
  else snprintf(out, n, "%ldmin", m < 1 ? 1 : m);
}
static const char *WD[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *MO[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
static int localTz() { return UI.tzOk ? UI.tzMin : U.tzMin; }
static void localTm(long epoch, struct tm &tmv) { time_t t = epoch + (long)localTz() * 60; gmtime_r(&t, &tmv); }
static void fmtWeekday(long epoch, char *out, size_t n) {
  struct tm tmv; localTm(epoch, tmv);
  snprintf(out, n, "%s %02d:00", WD[tmv.tm_wday], tmv.tm_hour);
}
static uint16_t levelColor(float p, uint16_t base) { return p >= 95 ? C_RED : (p >= 80 ? C_AMBER : base); }

// ----- sprites -----
#define SPR_SC_MAX 7    // biggest scale any screen uses: sizes bgBuf/txBuf in the firmware
struct ActiveSprite { const SprSeq *seq = nullptr; int x = 0, y = 0, sc = 4; uint32_t t0 = 0; bool anim = false; int clipR = 0; };
static ActiveSprite SPR;
static int seqStep(const SprSeq &q, uint32_t t) {
  uint32_t tot = 0; for (int i = 0; i < q.n; i++) tot += SPR_STEPS[q.start + i].ms;
  t %= tot;
  for (int i = 0; i < q.n; i++) { uint16_t ms = SPR_STEPS[q.start + i].ms; if (t < ms) return q.start + i; t -= ms; }
  return q.start + q.n - 1;
}
// v1.6 frame format (export2.py): packbits-style, header h >= 0x80 -> (h & 0x7F) + 1 copies of the next
// index; h < 0x80 -> h + 1 literal indices. Index 0 = transparent. A frame with SPR_REF != SPR_NOREF is a
// delta to that (lower-numbered) frame: index SPR_KEEP = same pixel as the reference.
static uint8_t sprIdx[SPR_W * SPR_H];
static int sprIdxFrame = -1;
static const uint8_t *sprDecode(int f) {
  if (f == sprIdxFrame) return sprIdx;
  uint16_t r = SPR_REF[f];
  if (r != SPR_NOREF) sprDecode(r);          // refs always point to lower ids, so this ends
  const uint8_t *p = SPR_RLE + SPR_OFF[f];
  int pos = 0, total = SPR_W * SPR_H;
  while (pos < total) {
    int h = *p++;
    if (h & 0x80) {
      int n = (h & 0x7F) + 1, ix = *p++;
      if (ix != SPR_KEEP) memset(sprIdx + pos, ix, n);
      pos += n;
    } else {
      int n = h + 1;
      for (int k = 0; k < n; k++) if (p[k] != SPR_KEEP) sprIdx[pos + k] = p[k];
      p += n; pos += n;
    }
  }
  sprIdxFrame = f;
  return sprIdx;
}
static void blitStep(int step, int x0, int y0, int sc) {
  const uint8_t *idx = sprDecode(SPR_STEPS[step].frame);
  for (int q = 0; q < SPR_W * SPR_H; q++) {
    int ix = idx[q];
    if (!ix) continue;
    uint16_t c = SPR_PAL[ix];
    int sx = q % SPR_W, sy = q / SPR_W;
    for (int j = 0; j < sc; j++) for (int i = 0; i < sc; i++) {
      int px = x0 + sx * sc + i, py = y0 + sy * sc + j;
      if (SPR.clipR && (px - CX) * (px - CX) + (py - CY) * (py - CY) > SPR.clipR * SPR.clipR) continue;
      blendPx(px, py, c, 255);
    }
  }
}
// device rectangle of the active sprite (after shift + rotation), even-aligned for the CO5300
static void sprDevRect(int &x0, int &y0, int &w, int &h) {
  int x = SPR.x + shiftX, y = SPR.y + shiftY; w = SPR_W * SPR.sc; h = SPR_H * SPR.sc;
  switch (rot) {
    case 1: { int nx = W - (y + h), ny = x; x = nx; y = ny; int t = w; w = h; h = t; break; }
    case 2: x = W - x - w; y = H - y - h; break;
    case 3: { int nx = y, ny = H - (x + w); x = nx; y = ny; int t = w; w = h; h = t; break; }
  }
  int x1 = x + w, y1 = y + h;
  x0 = x & ~1; y0 = y & ~1; x1 = (x1 + 1) & ~1; y1 = (y1 + 1) & ~1;
  if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
  w = x1 - x0; h = y1 - y0;
}
static int lastSprStep = -1;
// place the animated sprite of this screen: saves what is under it and draws the current frame
static void sprPlace(const SprSeq *seq, int x, int y, int sc, uint32_t t0, bool anim = true, int clipR = 0) {
  SPR.seq = seq; SPR.x = x; SPR.y = y; SPR.sc = sc; SPR.t0 = t0; SPR.anim = anim && seq && seq->n > 1; SPR.clipR = clipR;
  if (!seq) return;
  int x0, y0, w, h; sprDevRect(x0, y0, w, h);
  for (int j = 0; j < h; j++) memcpy(bgBuf + j * w, fb + (y0 + j) * W + x0, w * 2);
  lastSprStep = seqStep(*seq, uiMillis() - t0);
  blitStep(lastSprStep, x, y, sc);
}
static void sprNone() { SPR.seq = nullptr; SPR.anim = false; }
// called often: redraws only the sprite area when the frame changes
static void sprTick() {
  if (!SPR.anim) return;
  int st = seqStep(*SPR.seq, uiMillis() - SPR.t0);
  if (st == lastSprStep) return;
  lastSprStep = st;
  int x0, y0, w, h; sprDevRect(x0, y0, w, h);
  for (int j = 0; j < h; j++) memcpy(fb + (y0 + j) * W + x0, bgBuf + j * w, w * 2);
  blitStep(st, SPR.x, SPR.y, SPR.sc);
  uiFlushRect(x0, y0, w, h);
}

// ----- charging / battery indicator (8-bit, drawn with blocks) -----
static void blk(int x, int y, int bw, int bh, int s, uint16_t c) { fillRect(x, y, x + bw * s - 1, y + bh * s - 1, c); }
// simple power icon (v1.5): lightning bolt on the cable (amber while charging, green when full), small battery off it.
// cx = centre, y = top, s = block size
static void drawPowerSimple(int cx, int y, int s) {
  if (!batConn || batPct < 0) return;
  if (vbusIn) {
    static const char *B[9] = { "...XXX", "..XXX.", "..XX..", ".XXXX.", "XXXXXX", "...XX.", "..XX..", ".XX...", ".X...." };
    uint16_t c = charging ? 0xF628 : C_GREEN;   // 0xF628 = #F5C542
    for (int j = 0; j < 9; j++) for (int i = 0; i < 6; i++) if (B[j][i] == 'X') blk(cx - 3 * s + i * s, y + j * s, 1, 1, s, c);
  } else {
    uint16_t grey = 0xBDF7, fc = batPct > 50 ? C_GREEN : (batPct > 15 ? C_AMBER : C_RED);
    int x0 = cx - 15 * s / 2, y0 = y + s;
    blk(x0, y0, 14, 7, s, grey); blk(x0 + s, y0 + s, 12, 5, s, 0x0000); blk(x0 + 14 * s, y0 + 2 * s, 1, 3, s, grey);
    int fw = (12 * s * batPct) / 100; if (fw > 0) fillRect(x0 + s, y0 + s, x0 + s + fw - 1, y0 + 6 * s - 1, fc);
  }
}

// ----- screens -----
static void drawPortal() {
  clearFb(); sprNone();
  drawRing(212, 226, 0, C_ORANGE, C_TRACK);
  drawTextC(F_MED, "Wi-Fi setup", 170, C_WHITE);
  drawTextC(F_SMALL, "1. On your phone or PC, join", 222, C_TEXT);
  drawTextC(F_SMALL, "the network  Puck-Setup", 250, C_ORANGE);
  drawTextC(F_SMALL, "2. Open in your browser", 290, C_TEXT);
  drawTextC(F_SMALL, "192.168.4.1", 318, C_ORANGE);
  drawTextC(F_SMALL, "v" FW_VERSION, 380, C_DIM);
  uiFlush();
}

static void usageNow(float &f, float &w, bool &fReset, bool &wReset, bool &tv) {
  long now = uiNow(); tv = now > 1767225600L;
  f = U.f; w = U.w;
  fReset = U.hasF && tv && U.fr > 0 && now >= U.fr;
  wReset = U.hasW && tv && U.wr > 0 && now >= U.wr;
  if (fReset) f = 0;
  if (wReset) w = 0;
}
static void weekLine(char *b1, int n, float w, bool wReset, bool tv) {
  char b2[32];
  if (wReset) snprintf(b1, n, "Week 0%% · new");
  else if (tv && U.wr > 0) { fmtWeekday(U.wr, b2, sizeof b2); snprintf(b1, n, "Week %d%% · %s", (int)roundf(w), b2); }
  else snprintf(b1, n, "Week %d%%", (int)roundf(w));
}

static void drawClassic() {
  clearFb(); sprNone();
  long now = uiNow(); bool wifiOk = uiWifiOk();
  float f, w; bool fReset, wReset, tv; usageNow(f, w, fReset, wReset, tv);
  drawRing(212, 226, U.hasW ? w : 0, levelColor(w, C_WHITE), C_TRACK);
  drawRing(176, 204, U.hasF ? f : 0, levelColor(f, C_ORANGE), C_TRACK);
  char b1[64], b2[32];
  if (!U.has) {
    drawTextC(F_SMALL, "5H SESSION", 150, C_GRAY);
    drawTextC(F_MED, "waiting", 228, C_WHITE);
    drawTextC(F_SMALL, "for Claude Code data", 262, C_GRAY);
    if (wifiOk) { drawTextC(F_SMALL, "puck.local", 310, C_ORANGE); drawTextC(F_SMALL, uiIp(), 338, C_DIM); }
    else drawTextC(F_SMALL, "connecting to Wi-Fi...", 320, C_DIM);
  } else {
    drawTextC(F_SMALL, "5H SESSION", 140, C_GRAY);
    snprintf(b1, sizeof b1, "%d", (int)roundf(f));
    int wn = textWidth(F_BIG, b1), wp = textWidth(F_MED, "%");
    int x0 = CX - (wn + wp) / 2;
    int xe = drawText(F_BIG, b1, x0, 256, levelColor(f, C_WHITE));
    drawText(F_MED, "%", xe + 2, 256, levelColor(f, C_WHITE));
    if (fReset) drawTextC(F_SMALL, "new window", 292, C_TEXT);
    else if (U.hasF && tv && U.fr > 0) { fmtCountdown(U.fr - now, b2, sizeof b2); snprintf(b1, sizeof b1, "resets in %s", b2); drawTextC(F_SMALL, b1, 292, C_TEXT); }
    if (U.hasW) { weekLine(b1, sizeof b1, w, wReset, tv); drawTextC(F_SMALL, b1, 324, levelColor(w, C_GRAY)); }
    const char *st = uiToast()[0] ? uiToast() : UI.status;
    if (!wifiOk) drawTextC(F_SMALL, "no Wi-Fi", 356, C_AMBER);
    else if (st[0]) drawFitC(st, 356, 200, uiToast()[0] ? C_AMBER : C_ORANGE);
  }
  drawPowerSimple(CX, 86, 3);
  uiFlush();
}

static const SprSeq *petSeq() {
  if (UI.pet >= PET_COUNT) return nullptr;
  if (UI.petState == PS_THINK && UI.verb >= 0) return &SPR_VSEQ[UI.pet][UI.verb];   // v1.6: every companion acts out the word
  return &SPR_SEQ[UI.pet][UI.petState];
}
static void verbText(char *b, int n) {
  if (UI.petState == PS_THINK && UI.verb >= 0) snprintf(b, n, "%s…", VERB_NAMES[UI.verb]);
  else snprintf(b, n, "%s", UI.status);
}

// gauge arc (main screen v1.5): starts at startDeg (0 = top, clockwise) and sweeps `sweep` degrees
// (negative = counter-clockwise); rounded caps on the track and on the fill
static void drawGauge(float rIn, float rOut, float startDeg, float sweep, float pct, uint16_t col, uint16_t track) {
  const float DEG = 0.01745329f;
  float S = fabsf(sweep), E = constrain(pct, 0.0f, 100.0f) / 100.0f * S, dir = sweep < 0 ? -1.0f : 1.0f;
  float rm = (rIn + rOut) * 0.5f, rc = (rOut - rIn) * 0.5f;
  float sa = startDeg * DEG, ta = (startDeg + dir * S) * DEG, ea = (startDeg + dir * E) * DEG;
  float sx = sinf(sa) * rm, sy = -cosf(sa) * rm, tx = sinf(ta) * rm, ty = -cosf(ta) * rm, ex = sinf(ea) * rm, ey = -cosf(ea) * rm;
  int R = (int)rOut + 2;
  for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) {
    float fx = x, fy = y, r = sqrtf(fx * fx + fy * fy);
    if (r < rIn - 2 || r > rOut + 2) continue;
    float a = atan2f(fx, -fy) / DEG; if (a < 0) a += 360;
    float rel = dir > 0 ? a - startDeg : startDeg - a; while (rel < 0) rel += 360; while (rel >= 360) rel -= 360;
    float rcov = fminf(r - rIn, rOut - r) + 0.5f; rcov = rcov < 0 ? 0 : (rcov > 1 ? 1 : rcov);
    float ds = rc + 0.5f - sqrtf((fx - sx) * (fx - sx) + (fy - sy) * (fy - sy));
    float dt = rc + 0.5f - sqrtf((fx - tx) * (fx - tx) + (fy - ty) * (fy - ty));
    float de = rc + 0.5f - sqrtf((fx - ex) * (fx - ex) + (fy - ey) * (fy - ey));
    ds = ds < 0 ? 0 : (ds > 1 ? 1 : ds); dt = dt < 0 ? 0 : (dt > 1 ? 1 : dt); de = de < 0 ? 0 : (de > 1 ? 1 : de);
    float tc = fmaxf(rel <= S ? rcov : 0, fmaxf(ds, dt));
    if (tc > 0) blendPx(CX + x, CY + y, track, (uint8_t)(tc * 255));
    if (E > 0.5f) {
      float fc = fmaxf(rel <= E ? rcov : 0, fmaxf(ds, de));
      if (fc > 0) blendPx(CX + x, CY + y, col, (uint8_t)(fc * 255));
    }
  }
}

// "78" + smaller "%", centred on cx
static void drawPctC(const PFont &fn, const PFont &fp, int v, int cx, int y, uint16_t col) {
  char b[8]; snprintf(b, sizeof b, "%d", v);
  int w1 = textWidth(fn, b), w2 = textWidth(fp, "%"), x = cx - (w1 + 2 + w2) / 2;
  x = drawText(fn, b, x, y, col); drawText(fp, "%", x + 2, y, col);
}

// Main screen layout v1.5 ("C+"):
//   two side gauges open at the bottom: session (orange) on the left, week (white) on the right, both fill upwards
//   power icon in the top gap between them (bolt on the cable, battery off it)
//   companion at PET_SC, clipped to the inner circle
//   under it: what Claude is doing
//   bottom: session % big (orange) | week % small (white) + "week", then "resets in 1h 53min"
#define PET_SC 6             // v1.5.2: 7 looked too big on the real panel and ran into the gauges
#define PET_Y 34
#define PET_CLIP_R 186       // keeps a clear gap to the gauges (inner radius 200)
#define C_GTRACK 0x39C7          // #3A3A3A gauge track
static void drawPetScreen() {
  clearFb();
  long now = uiNow(); bool wifiOk = uiWifiOk();
  float f, w; bool fReset, wReset, tv; usageNow(f, w, fReset, wReset, tv);
  drawGauge(200, 224, 226, 124, U.hasF ? f : 0, levelColor(f, C_ORANGE), C_GTRACK);
  drawGauge(200, 224, 134, -124, U.hasW ? w : 0, levelColor(w, C_WHITE), C_GTRACK);
  drawPowerSimple(CX, 14, 2);
  char b1[72], b2[32];
  if (!U.has) {
    // no usage yet (it only comes from Claude Code's status line): still show what Claude is doing
    verbText(b1, sizeof b1);
    if (b1[0]) drawFitC(b1, 346, 300, UI.petState == PS_ASK ? C_AMBER : C_ORANGE);
    drawTextC(F_SB, "no usage data yet", 390, C_WHITE);
    if (uiToast()[0]) drawFitC(uiToast(), 418, 200, C_AMBER);
    else if (!wifiOk) drawTextC(F_SMALL, "connecting to Wi-Fi...", 418, C_DIM);
    else drawTextC(F_SMALL, "open claude in a terminal", 418, C_DIM);
  } else {
    // bottom block: 78% | 47% week, then the session reset
    char wk[8]; snprintf(wk, sizeof wk, "%d%%", (int)roundf(w));
    snprintf(b1, sizeof b1, "%d", (int)roundf(f));
    int wBig = textWidth(F_NUM, b1) + 2 + textWidth(F_MED, "%"), wWk = U.hasW ? textWidth(F_SB, wk) : 0, gap = U.hasW ? 18 : 0;
    int x = CX - (wBig + gap + wWk) / 2;
    drawPctC(F_NUM, F_MED, (int)roundf(f), x + wBig / 2, 406, levelColor(f, C_ORANGE));
    if (U.hasW) {
      int xw = x + wBig + gap;
      fillRect(xw - gap / 2, 368, xw - gap / 2, 406, C_GTRACK);
      drawText(F_SB, wk, xw, 388, levelColor(w, C_WHITE));
      drawText(F_XS, "week", xw, 406, C_GRAY);
    }
    if (fReset) drawTextC(F_SMALL, "new window", 434, C_TEXT);
    else if (U.hasF && tv && U.fr > 0) { fmtCountdown(U.fr - now, b2, sizeof b2); snprintf(b1, sizeof b1, "resets in %s", b2); drawTextC(F_SMALL, b1, 434, C_TEXT); }
    // one status line: notice > Wi-Fi > what Claude is doing > stale data
    long age = tv ? now - U.recvEpoch : 0;
    uint16_t sc = C_ORANGE; bool bold = true; b1[0] = 0;
    if (uiToast()[0]) { snprintf(b1, sizeof b1, "%s", uiToast()); sc = C_AMBER; }
    else if (!wifiOk) { snprintf(b1, sizeof b1, "no Wi-Fi"); sc = C_AMBER; }
    else { verbText(b1, sizeof b1); sc = UI.petState == PS_ASK ? C_AMBER : C_ORANGE; }
    if (!b1[0] && age >= 120) {
      if (age < 3600) snprintf(b1, sizeof b1, "updated %ld min ago", age / 60); else snprintf(b1, sizeof b1, "updated %ldh ago", age / 3600);
      sc = age > 1800 ? C_AMBER : C_DIM; bold = false;
    }
    if (b1[0]) { if (bold) drawFitC(b1, 346, 300, sc); else drawTextC(F_SMALL, b1, 346, sc); }
  }
  sprPlace(petSeq(), CX - SPR_W * PET_SC / 2, PET_Y, PET_SC, UI.petT0, true, PET_CLIP_R);
  uiFlush();
}

// ----- rest screen: clock / weather / nap / all in one -----
static void clockStr(char *b, int n, char *ampm) {
  long now = uiNow(); ampm[0] = 0;
  if (now < 1767225600L) { snprintf(b, n, "--:--"); return; }
  struct tm t; localTm(now, t);
  if (UI.clock24) snprintf(b, n, "%02d:%02d", t.tm_hour, t.tm_min);
  else { int h = t.tm_hour % 12; if (!h) h = 12; snprintf(b, n, "%d:%02d", h, t.tm_min); strcpy(ampm, t.tm_hour < 12 ? "AM" : "PM"); }
}
static void dateStr(char *b, int n) {
  long now = uiNow(); if (now < 1767225600L) { b[0] = 0; return; }
  struct tm t; localTm(now, t); snprintf(b, n, "%s, %s %d", WD[t.tm_wday], MO[t.tm_mon], t.tm_mday);
}
static void tempStr(char *b, int n) {
  float t = UI.fahr ? UI.wxTemp * 9 / 5 + 32 : UI.wxTemp; snprintf(b, n, "%d°", (int)lroundf(t));
}
static void drawClockBig(int base) {
  char c[12], ap[4]; clockStr(c, sizeof c, ap);
  int w = textWidth(F_NUM, c) + (ap[0] ? textWidth(F_SB, ap) + 6 : 0);
  int x = drawText(F_NUM, c, CX - w / 2, base, C_WHITE);
  if (ap[0]) drawText(F_SB, ap, x + 6, base, C_GRAY);
}
static void drawRest() {
  clearFb();
  char b[64];
  int mode = UI.restMode;
  if (mode == REST_ALL && UI.pet >= PET_COUNT) mode = REST_BOTH;   // nobody to draw
  if ((mode == REST_WEATHER || mode == REST_BOTH) && !UI.wxOk) mode = REST_CLOCK;   // no weather yet
  if (mode == REST_ALL) drawPowerSimple(CX, 24, 2);
  else if (uiToast()[0]) drawFitC(uiToast(), 424, 220, C_AMBER);
  else drawPowerSimple(CX, 404, 2);
  if (mode == REST_CLOCK) {
    drawClockBig(196);
    dateStr(b, sizeof b); drawTextC(F_SMALL, b, 232, C_GRAY);
    if (UI.wxOk) { char t[12]; tempStr(t, sizeof t); snprintf(b, sizeof b, "%s · %d%% · %s", t, UI.wxHum, UI.wxCity); drawTextC(F_SMALL, b, 264, C_DIM); }
    if (UI.pet < PET_COUNT) sprPlace(&SPR_SEQ[UI.pet][PS_NAP], CX - SPR_W, 282, 2, UI.petT0); else sprNone();
  } else if (mode == REST_WEATHER) {
    char t[12]; tempStr(t, sizeof t);
    drawTextC(F_NUM, t, 300, C_WHITE);
    snprintf(b, sizeof b, "Humidity %d%%", UI.wxHum); drawTextC(F_SMALL, b, 332, C_GRAY);
    drawTextC(F_SMALL, UI.wxCity, 360, C_DIM);
    char c[12], ap[4]; clockStr(c, sizeof c, ap); if (ap[0]) { strcat(c, " "); strcat(c, ap); }
    drawTextC(F_SB, c, 392, C_DIM);
    sprPlace(&SPR_WX[UI.wxKind], CX - SPR_W * 2, 52, 4, 0);
  } else if (mode == REST_BOTH) {
    drawClockBig(176);
    dateStr(b, sizeof b); drawTextC(F_SMALL, b, 210, C_GRAY);
    char t[12]; tempStr(t, sizeof t);
    drawText(F_MED, t, CX + 10, 278, C_WHITE);
    snprintf(b, sizeof b, "%d%%", UI.wxHum); drawText(F_SMALL, b, CX + 12, 306, C_GRAY);
    drawTextC(F_SMALL, UI.wxCity, 350, C_DIM);
    sprPlace(&SPR_WX[UI.wxKind], CX - 100, 226, 2, 0);
  } else if (mode == REST_ALL) {   // clock and weather on top, the companion asleep in that weather below
    int k = UI.wxKind;
    drawClockBig(110);
    if (uiToast()[0]) drawFitC(uiToast(), 142, 300, C_AMBER);
    else { dateStr(b, sizeof b); drawTextC(F_SMALL, b, 142, C_GRAY); }
    if (UI.wxOk) {
      char t[12]; tempStr(t, sizeof t); snprintf(b, sizeof b, "%d%%", UI.wxHum);
      int wt = textWidth(F_MED, t), x = CX - (74 + wt + 12 + textWidth(F_SMALL, b)) / 2;   // 60 icon + 14 gap
      SPR.clipR = 0; blitStep(SPR_WX[k].start + 1, x - 18, 142, 2);
      drawText(F_MED, t, x + 74, 196, C_WHITE); drawText(F_SMALL, b, x + 74 + wt + 12, 196, C_GRAY);
    }
    bool sh = UI.wxOk && (k == WX_RAIN || k == WX_SNOW || k == WX_STORM);   // with a shelter the scene fills its canvas: smaller
    bool up = UI.pet == 0 && UI.wxOk && k != WX_CLEAR_NIGHT && k != WX_PARTLY_NIGHT;   // Flora lies low in her bed; at night the stars fill the gap
    int sc = sh ? 4 : 5;
    sprPlace(UI.wxOk ? &SPR_SCENE[UI.pet][k] : &SPR_SEQ[UI.pet][PS_NAP], CX - SPR_W * sc / 2, sh ? 236 : up ? 193 : 205, sc, UI.petT0);
  } else {   // nap
    char c[12], ap[4]; clockStr(c, sizeof c, ap); if (ap[0]) { strcat(c, " "); strcat(c, ap); }
    drawTextC(F_MED, c, 306, C_WHITE);
    dateStr(b, sizeof b); drawTextC(F_SMALL, b, 336, C_GRAY);
    if (UI.pet < PET_COUNT) sprPlace(&SPR_SEQ[UI.pet][PS_NAP], CX - SPR_W * 2, 60, 4, UI.petT0); else sprNone();
  }
  uiFlush();
}

// ----- settings menu -----
static void drawMenu() {
  clearFb();
  int n = uiMenuCount(), i = UI.menuItem;
  drawTextC(F_SMALL, "Settings", 70, C_DIM);
  char v[48]; uiMenuValue(i, v, sizeof v);
  drawTextC(F_MED, uiMenuName(i), 274, C_WHITE);
  char vv[60]; snprintf(vv, sizeof vv, "<  %s  >", v);
  drawFitC(vv, 310, 300, UI.menuPress == 0 ? C_WHITE : C_ORANGE);
  // page dots
  int dx = 10, x0 = CX - (n - 1) * dx / 2;
  for (int k = 0; k < n; k++) fillRound(x0 + k * dx - 2, 334, x0 + k * dx + 2, 338, 2, k == i ? C_ORANGE : C_DIM);
  // Save & exit button
  fillRound(CX - 92, 356, CX + 92, 398, 20, UI.menuPress == 1 ? C_ORANGE : C_TRACK);
  drawTextC(F_SB, "Save & exit", 385, UI.menuPress == 1 ? 0x0000 : C_WHITE);
  if (UI.menuPress == 0) fillRound(CX - 150, 90, CX + 150, 320, 24, C_ORANGE, 40);
  sprPlace(&SPR_ICON[uiMenuIcon(i)], CX - SPR_W * 3 / 2, 92, 3, 0, false);
  uiFlush();
}

// ----- permission request -----
static void drawPerm() {
  clearFb();
  uint32_t el = uiMillis() - UI.permT0; float left = 100.0f - el * 100.0f / (UI.permSecs * 1000.0f); if (left < 0) left = 0;
  drawRing(222, 228, left, C_AMBER, C_TRACK);
  drawTextC(F_SMALL, "Claude wants to use", 196, C_GRAY);
  drawFitC(UI.permTool, 226, 300, C_ORANGE);
  // description: up to two lines
  char l1[64] = "", l2[64] = ""; const char *d = UI.permDesc;
  int c1 = fitBytes(F_SMALL, d, 300); if (c1 > 63) c1 = 63;
  if (d[c1]) { int sp = c1; while (sp > 0 && d[sp] != ' ') sp--; if (sp > c1 / 2) c1 = sp; }
  memcpy(l1, d, c1); l1[c1] = 0;
  const char *r = d + c1; while (*r == ' ') r++;
  if (*r) { int c2 = fitBytes(F_SMALL, r, 270); if (c2 > 60) c2 = 60; memcpy(l2, r, c2); l2[c2] = 0; if (r[c2] && c2 > 3) strcpy(l2 + c2 - 3, "..."); }
  drawTextC(F_SMALL, l1, 256, C_TEXT); if (l2[0]) drawTextC(F_SMALL, l2, 282, C_TEXT);
  fillRound(110, 312, 226, 362, 22, UI.permPress == 0 ? C_WHITE : C_GREEN);
  fillRound(240, 312, 356, 362, 22, UI.permPress == 1 ? C_WHITE : C_RED);
  drawText(F_SB, "Allow", 168 - textWidth(F_SB, "Allow") / 2, 345, 0x0000);
  drawText(F_SB, "Deny", 298 - textWidth(F_SB, "Deny") / 2, 345, UI.permPress == 1 ? 0x0000 : C_WHITE);
  if (UI.pet < PET_COUNT) sprPlace(&SPR_SEQ[UI.pet][PS_ASK], CX - SPR_W * 3 / 2, 28, 3, UI.permT0); else sprNone();
  uiFlush();
}

// pocket lock: padlock in 8 px blocks
static void drawLock() {
  clearFb(); sprNone();
  static const char *L[13] = { "...XXXXXX...", "..XXXXXXXX..", "..XX....XX..", "..XX....XX..", "..XX....XX..", "OOOOOOOOOOOO", "OOOOOOOOOOOO", "OOOOO..OOOOO", "OOOOO..OOOOO", "OOOOO..OOOOO", "OOOOO..OOOOO", "OOOOOOOOOOOO", "OOOOOOOOOOOO" };
  for (int j = 0; j < 13; j++) for (int i = 0; i < 12; i++) if (L[j][i] != '.') blk(CX - 48 + i * 8, 108 + j * 8, 1, 1, 8, L[j][i] == 'X' ? C_GRAY : C_ORANGE);
  drawTextC(F_MED, "Locked", 266, C_WHITE);
  drawTextC(F_SMALL, "Press the button twice", 310, C_TEXT);
  drawTextC(F_SMALL, "to unlock", 338, C_TEXT);
  uiFlush();
}

static void drawMain() {
  switch (UI.screen) {
    case SCR_LOCK: drawLock(); break;
    case SCR_REST: drawRest(); break;
    case SCR_MENU: drawMenu(); break;
    case SCR_PERM: drawPerm(); break;
    default: if (UI.pet >= PET_COUNT) drawClassic(); else drawPetScreen();
  }
}
