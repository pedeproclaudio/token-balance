// Token Balance - Claude puck
// Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (Arduino-ESP32 3.3.10)
// Shows plan usage (5-hour session and week) received over Wi-Fi from Claude Code on the PC.
// The PC sends: http://puck.local/usage?f=<5h %>&fr=<5h reset epoch>&w=<7d %>&wr=<7d reset epoch>&t=<epoch now>&tz=<offset min>
// Claude Code hooks send: http://puck.local/act?s=think|read|search|write|run|web|agents|ask|done
// Permission requests: /perm/new?tool=&desc=  -> id,secs ; /perm/state?id= -> pending|allow|deny|gone

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Update.h>
#include <Wire.h>
#include <time.h>
#include <sys/time.h>
#include <math.h>
#include "Arduino_GFX_Library.h"
#include "pin_config.h"
#include "XPowersLib.h"
#include "TouchDrvCSTXXX.hpp"
#include "SensorQMI8658.hpp"
#include "ESP_I2S.h"
#include "es8311.h"

#define FW_VERSION "1.6.11"
#include "ui.h"
#define PA_PIN 46

// ---------------- colors (RGB565) ----------------
static inline uint16_t rgb(uint32_t c) { return ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F); }
uint16_t C_TRACK, C_ORANGE, C_AMBER, C_RED, C_WHITE, C_TEXT, C_GRAY, C_DIM, C_GREEN;

// ---------------- hardware ----------------
Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *gfx = new Arduino_CO5300(bus, LCD_RESET, 0, LCD_WIDTH, LCD_HEIGHT, 6, 0, 0, 0);
XPowersPMU pmu;
TouchDrvCST92xx touch;
SensorQMI8658 imu;
I2SClass i2s;
WebServer server(80);
DNSServer dns;
WiFiMulti wifiMulti;
Preferences prefs;

uint16_t *fb = nullptr, *bgBuf = nullptr, *txBuf = nullptr;
static bool pmuOk = false, touchOk = false, audioOk = false, imuOk = false;

// ---------------- state ----------------
Usage U;
UiState UI;
static bool portalMode = false;
static volatile bool needDraw = true;
int rot = 2;                     // 0..3 x 90° clockwise; 2 = hanging upside down
int shiftX = 0, shiftY = 0;      // anti burn-in
int batPct = -1; bool vbusIn = true, charging = false, batConn = false;
static String ipStr = "";
static bool screenOn = true;
static bool locked = false;       // v1.6.8 pocket lock: touch is ignored and the screen stays off (two quick presses on PWR lock / unlock)
static uint32_t lastDraw = 0, lastShift = 0, lastPmu = 0, bootHeldSince = 0, lastTouchMs = 0;

// settings (saved in Preferences)
struct Settings {
  int bright = 2;          // 0..4
  bool nightDim = true;
  int screenOff = 0;       // minutes, 0 = never
  int restMode = REST_CLOCK;
  int restAfter = 10;      // minutes
  int refresh = 5;         // minutes between usage updates; the PC script asks for it in the /usage reply
  bool autoRot = true, sounds = true, approve = true, fahr = false, clock24 = true;
} S;
static const uint8_t BRIGHT[5] = { 25, 60, 110, 170, 240 };
static String city = "";

static char toastBuf[40] = ""; static uint32_t toastUntil = 0;
const char *uiToast() { return (toastBuf[0] && (int32_t)(millis() - toastUntil) < 0) ? toastBuf : ""; }
static void toast(const char *m, uint32_t ms = 2000) { snprintf(toastBuf, sizeof toastBuf, "%s", m); toastUntil = millis() + ms; needDraw = true; }

// ---------------- time ----------------
static long nowEpoch() { time_t t; time(&t); return (long)t; }
static bool timeValid() { return nowEpoch() > 1767225600L; }
long uiNow() { return nowEpoch(); }
bool uiWifiOk() { return WiFi.status() == WL_CONNECTED; }
const char *uiIp() { return ipStr.c_str(); }
void uiFlush() { if (screenOn) gfx->draw16bitRGBBitmap(0, 0, fb, W, H); }
uint32_t uiMillis() { return millis(); }
void uiFlushRect(int x, int y, int w, int h) {
  if (!screenOn) return;
  for (int j = 0; j < h; j++) memcpy(txBuf + j * w, fb + (y + j) * W + x, w * 2);
  gfx->draw16bitRGBBitmap(x, y, txBuf, w, h);
}
static int localHour() { struct tm t; localTm(nowEpoch(), t); return t.tm_hour; }

// ---------------- 8-bit sound ----------------
struct Note { uint16_t hz, ms; };
static const Note MEL_HELLO[] = { { 1319, 70 }, { 0, 30 }, { 1976, 110 } };
static const Note MEL_80[] = { { 1568, 90 }, { 0, 60 }, { 1568, 90 } };
static const Note MEL_95[] = { { 1760, 90 }, { 0, 40 }, { 1397, 90 }, { 0, 40 }, { 1047, 180 } };
static const Note MEL_WEEK[] = { { 988, 120 }, { 0, 50 }, { 784, 200 } };
static const Note MEL_WIN[] = { { 1047, 90 }, { 1319, 90 }, { 1568, 90 }, { 2093, 220 } };
static const Note MEL_LONG[] = { { 784, 110 }, { 0, 20 }, { 784, 110 }, { 0, 20 }, { 784, 110 }, { 1047, 360 }, { 0, 60 }, { 932, 140 }, { 1175, 140 }, { 1047, 300 } };
static const Note MEL_ASK[] = { { 1760, 60 }, { 0, 40 }, { 2349, 90 } };
static const Note MEL_LOW[] = { { 880, 150 }, { 0, 60 }, { 660, 250 } };
struct Mel { const Note *n; int c; };
static const Mel MELS[] = { { MEL_HELLO, 3 }, { MEL_80, 3 }, { MEL_95, 5 }, { MEL_WEEK, 3 }, { MEL_WIN, 4 }, { MEL_LONG, 10 }, { MEL_ASK, 3 }, { MEL_LOW, 3 } };
enum { M_HELLO, M_80, M_95, M_WEEK, M_WIN, M_LONG, M_ASK, M_LOW };
static volatile int pendingMel = -1;
static TaskHandle_t audioTaskH = nullptr;
#define SR 16000
static void playMelody(const Note *m, int n) {
  static int16_t buf[256 * 2];
  digitalWrite(PA_PIN, HIGH); delay(20);
  for (int k = 0; k < n; k++) {
    uint32_t total = (uint32_t)m[k].ms * SR / 1000, done = 0, period = m[k].hz ? SR / m[k].hz : 0;
    while (done < total) {
      int frames = min<uint32_t>(256, total - done);
      for (int i = 0; i < frames; i++) {
        uint32_t t = done + i; int16_t v = 0;
        if (period) {
          float env = 1.0f; uint32_t edge = SR / 400;
          if (t < edge) env = (float)t / edge; else if (total - t < edge) env = (float)(total - t) / edge;
          v = (int16_t)(((t % period) < period / 2 ? 1 : -1) * 5200 * env);
        }
        buf[i * 2] = v; buf[i * 2 + 1] = v;
      }
      i2s.write((uint8_t *)buf, frames * 4); done += frames;
    }
  }
  memset(buf, 0, sizeof(buf));
  for (int i = 0; i < 6; i++) i2s.write((uint8_t *)buf, sizeof(buf));
  delay(30); digitalWrite(PA_PIN, LOW);
}
static void audioTask(void *) {
  for (;;) { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); int m = pendingMel; pendingMel = -1; if (m >= 0 && m < 8) playMelody(MELS[m].n, MELS[m].c); }
}
// beeps only when the sounds are on and the screen is "awake" (never on the rest screen or with the screen off)
static void beep(int m, bool force = false) {
  if (!audioOk || (!S.sounds && !force) || (locked && !force)) return;
  if (!force && (!screenOn || UI.screen == SCR_REST)) return;
  pendingMel = m; xTaskNotifyGive(audioTaskH);
}
static bool initAudio() {
  pinMode(PA_PIN, OUTPUT); digitalWrite(PA_PIN, LOW);
  i2s.setPins(9, 45, 8, 10, 42);
  if (!i2s.begin(I2S_MODE_STD, SR, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) return false;
  es8311_handle_t es = es8311_create(0, ES8311_ADDRRES_0);
  if (!es) return false;
  const es8311_clock_config_t clk = { .mclk_inverted = false, .sclk_inverted = false, .mclk_from_mclk_pin = true, .mclk_frequency = SR * 256, .sample_frequency = SR };
  if (es8311_init(es, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) return false;
  es8311_sample_frequency_config(es, clk.mclk_frequency, clk.sample_frequency);
  es8311_voice_volume_set(es, 72, NULL);
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 3, &audioTaskH, 0);
  return true;
}

// ---------------- screen on/off, brightness ----------------
static int curBrightLevel() { return (S.nightDim && timeValid() && (localHour() >= 22 || localHour() < 7)) ? 0 : S.bright; }
static void applyBrightness() { gfx->setBrightness(screenOn ? BRIGHT[curBrightLevel()] : 0); }
static void setScreen(bool on) {
  if (on == screenOn) return;
  screenOn = on; applyBrightness();
  if (on) needDraw = true;
}

// ---------------- companion state ----------------
static int actState = -1; static uint32_t actMs = 0, lastActivityMs = 0, workStartMs = 0, verbMs = 0, doneHold = 3500;
static bool working = false; static int toolState = -1; static uint32_t toolMs = 0;
static uint32_t demoStart = 0; static bool demo = false;
static const char *V_READ[] = { "Reading…", "Skimming…", "Studying…", "Leafing through…" };
static const char *V_SEARCH[] = { "Digging around…", "Sniffing it out…", "Hunting…", "Searching…" };
static const char *V_WRITE[] = { "Scribbling…", "Writing…", "Crafting…", "Polishing…" };
static const char *V_RUN[] = { "Running…", "Crunching…", "Executing…", "Building…" };
static const char *V_WEB[] = { "Browsing…", "Surfing the web…", "Looking it up…" };
static const char *V_AGENTS[] = { "Calling friends…", "Delegating…", "Teaming up…" };
#define PICK(a) a[esp_random() % (sizeof(a) / sizeof(a[0]))]
static const char *statusFor(int st) {
  switch (st) {
    case PS_READ: return PICK(V_READ); case PS_SEARCH: return PICK(V_SEARCH); case PS_WRITE: return PICK(V_WRITE);
    case PS_RUN: return PICK(V_RUN); case PS_WEB: return PICK(V_WEB); case PS_AGENTS: return PICK(V_AGENTS);
    case PS_ASK: return "Needs you!"; case PS_DONE: return "Done!";
    default: return "";
  }
}
static float curF() { long now = nowEpoch(); if (U.hasF && timeValid() && U.fr > 0 && now >= U.fr) return 0; return U.hasF ? U.f : 0; }
static uint32_t ago(uint32_t ms, uint32_t t) { return (int32_t)(ms - t) < 0 ? 0 : ms - t; }
static int computePetState(uint32_t ms) {
  if (demo) return PS_THINK;
  if (actState == PS_DONE && ago(ms, actMs) < doneHold) return PS_DONE;
  if (working && ago(ms, actMs) > 5 * 60000UL) working = false;          // missed the end of a turn
  if (working) {
    if (actState == PS_ASK) return PS_ASK;
    if (toolState >= 0 && ago(ms, toolMs) < 4000) return toolState;       // tools are often done in ms: keep them visible
    return PS_THINK;
  }
  if (lastActivityMs == 0 || ago(ms, lastActivityMs) > 10 * 60000UL) return PS_SLEEP;
  float f = curF();
  if (f >= 95) return PS_PANIC;
  if (f >= 80) return PS_SWEAT;
  return ((ms / 1000) % 40) < 4 ? PS_DANCE : PS_CALM;
}
static void updatePet(uint32_t ms) {
  if (UI.pet >= PET_COUNT && UI.screen == SCR_MAIN) {   // classic screen still shows what Claude is doing
    int st = computePetState(ms);
    const char *s = (st == PS_THINK) ? "Thinking…" : statusFor(st);
    if (s != UI.status && strcmp(s, UI.status)) { UI.status = s; UI.petState = st; needDraw = true; }
    return;
  }
  int st = computePetState(ms);
  bool change = st != UI.petState;
  if (st == PS_THINK) {
    int v = UI.verb;
    if (demo) v = ((ms - demoStart) / 3000) % VERB_COUNT;
    else if (UI.verb < 0 || ago(ms, verbMs) > 6000) { v = esp_random() % VERB_COUNT; verbMs = ms; }
    if (v != UI.verb) { UI.verb = v; UI.petT0 = ms; if (UI.screen == SCR_MAIN) needDraw = true; }
    if (demo && ms - demoStart > VERB_COUNT * 3000UL) demo = false;
  } else UI.verb = -1;
  if (change) {
    const char *nv = statusFor(st);
    bool text = nv[0] || UI.status[0] || st == PS_THINK || UI.petState == PS_THINK;
    UI.petState = st; UI.petT0 = ms; UI.status = nv;
    if (UI.screen == SCR_MAIN) { if (text) needDraw = true; else if (SPR.seq) { SPR.seq = petSeq(); SPR.t0 = ms; SPR.anim = true; lastSprStep = -1; } }
  }
}

// ---------------- alarms ----------------
static float lastF = -1, lastW = -1; static long lastFr = 0, lastWr = 0, celebratedFr = 0;
static void celebrate(const char *msg, int mel, uint32_t hold) {
  actState = PS_DONE; actMs = millis(); doneHold = hold; working = false; toolState = -1;
  toast(msg, hold); beep(mel);
}
static void checkAlarms() {
  if (U.hasF) {
    if (U.fr != lastFr) { lastFr = U.fr; lastF = -1; }
    if (lastF >= 0) { if (lastF < 95 && U.f >= 95) beep(M_95); else if (lastF < 80 && U.f >= 80) beep(M_80); }
    lastF = U.f;
  }
  if (U.hasW) {
    if (U.wr != lastWr) { lastWr = U.wr; lastW = -1; }
    if (lastW >= 0 && lastW < 90 && U.w >= 90) beep(M_WEEK);
    lastW = U.w;
  }
}
// the 5 h window just reset: victory beep + jump (only when the screen is awake)
static void checkReset() {
  if (!U.hasF || !timeValid() || U.fr <= 0 || celebratedFr == U.fr) return;
  if (nowEpoch() >= U.fr) {
    celebratedFr = U.fr;
    if (screenOn && UI.screen == SCR_MAIN && U.f > 0) celebrate("Fresh 5h window!", M_WIN, 4000);
  }
}

// ---------------- permission requests ----------------
static int permId = 0; static int permState = 0;   // 0 none, 1 pending, 2 allow, 3 deny, 4 gone
static uint32_t permDecidedMs = 0;
static void closePerm(int st) {
  if (permState == 1) permState = st;
  permDecidedMs = millis();
  if (UI.screen == SCR_PERM) { UI.screen = SCR_MAIN; needDraw = true; }
}

// ---------------- rotation (motion sensor or swipes) ----------------
// v1.6.10: two separate modes. Auto-rotate on: only the sensor turns the picture, swipes do nothing. Off: only swipes.
// The direction and the zero of the sensor are fixed by the board, so they are constants (with +1 the picture was upside
// down at 90 degrees left and right; with offset 2 the top pointed 90 degrees to the right on every side, seen on the puck). The reading is smoothed and works with the puck almost flat in the hand: before,
// it needed half a second without a single doubtful reading, and a hand never gives that.
static const int ROT_SIGN = -1, ROT_OFF = 1;
static const float MIN_TILT = 0.26f, KEEP_DEG = 52;   // sin of 15 degrees from flat; the side changes only this far from its middle
static const uint32_t SIDE_MS = 250;                  // the new side must last this long
static float tiltX = 0, tiltY = 0;                    // smoothed gravity along the screen, in g
static int side = -1;                                 // sensor quadrant the picture follows, -1 = not known yet
static void setRot(int r) { r &= 3; if (r == rot) return; rot = r; needDraw = true; prefs.putInt("rot4", rot); }
static void autoRotate(uint32_t ms) {
  static uint32_t lastRead = 0, since = 0; static int cand = -1;
  if (!imuOk || ms - lastRead < 50) return;
  bool gap = ms - lastRead > 400; lastRead = ms;                                  // after a pause (Wi-Fi retry, lock) start from the new reading
  float ax, ay, az; if (!imu.getAccelerometer(ax, ay, az)) return;
  if (gap) { tiltX = ax; tiltY = ay; cand = -1; }
  tiltX += 0.3f * (ax - tiltX); tiltY += 0.3f * (ay - tiltY);
  if (!S.autoRot) { side = cand = -1; return; }
  if (sqrtf(tiltX * tiltX + tiltY * tiltY) < MIN_TILT) { cand = -1; return; }     // flat: keep the picture as it is
  float a = atan2f(tiltX, tiltY) * 57.2958f; if (a < 0) a += 360;
  int q = ((int)lroundf(a / 90.0f)) & 3;
  if (side >= 0) { float d = fabsf(a - side * 90.0f); if (d > 180) d = 360 - d; if (d < KEEP_DEG) { cand = -1; return; } }
  if (q != cand) { cand = q; since = ms; return; }
  if (ms - since >= SIDE_MS) { side = q; cand = -1; setRot(ROT_SIGN * q + ROT_OFF); }
}
// touch panel -> display alignment (v1.5). Measured on the board (2026-12-17) with /touch: the panel is turned 180°
// against the display, so both axes are mirrored by default. Changeable over Wi-Fi: /touch?mx=1&my=1&sw=0
// (saved in Preferences tmx/tmy/tsw).
static bool tMirX = true, tMirY = true, tSwap = false;
static int lastRawX = -1, lastRawY = -1, lastLogX = -1, lastLogY = -1;
// touch (device) -> screen (logical) coordinates
static void toLogical(int X, int Y, int &x, int &y) {
  if (tSwap) { int t = X; X = Y; Y = t; }
  if (tMirX) X = W - 1 - X;
  if (tMirY) Y = H - 1 - Y;
  switch (rot) {
    case 1: x = Y; y = W - 1 - X; break;
    case 2: x = W - 1 - X; y = H - 1 - Y; break;
    case 3: x = H - 1 - Y; y = X; break;
    default: x = X; y = Y;
  }
  x -= shiftX; y -= shiftY;
}

// ---------------- settings ----------------
static const int REFRESH_OPTS[] = { 1, 5, 10, 20, 30 };
static int validRefresh(int m) { for (int k = 0; k < 5; k++) if (REFRESH_OPTS[k] == m) return m; return 5; }
static int validRest(int m, int cur) { return m >= REST_CLOCK && m <= REST_ALL ? m : cur; }
static void loadSettings() {
  S.bright = prefs.getInt("br", 2); S.nightDim = prefs.getBool("nd", true); S.screenOff = prefs.getInt("so", 0);
  S.restMode = validRest(prefs.getInt("rm", REST_CLOCK), REST_CLOCK); S.restAfter = prefs.getInt("ra", 10); S.autoRot = prefs.getBool("arot", true);
  S.refresh = validRefresh(prefs.getInt("uev", 5));
  S.sounds = prefs.getBool("snd", true); S.approve = prefs.getBool("apv", true); S.fahr = prefs.getBool("fah", false); S.clock24 = prefs.getBool("c24", true);
  city = prefs.getString("city", "");
  if (prefs.isKey("pet3")) UI.pet = prefs.getInt("pet3", 0);   // v1.6.1: only Flora, Capybara, Koala (+ None)
  else { static const int8_t MAP5[6] = {0, 1, 0, 0, 2, 3}; int o = prefs.getInt("pet", 0); UI.pet = (o >= 0 && o <= 5) ? MAP5[o] : 0; }
  if (UI.pet < 0 || UI.pet > PET_COUNT) UI.pet = 0;
  UI.restMode = S.restMode; UI.clock24 = S.clock24; UI.fahr = S.fahr;
}
static void saveSettings() {
  prefs.putInt("br", S.bright); prefs.putBool("nd", S.nightDim); prefs.putInt("so", S.screenOff); prefs.putInt("rm", S.restMode);
  prefs.putInt("ra", S.restAfter); prefs.putInt("uev", S.refresh); prefs.putBool("arot", S.autoRot); prefs.putBool("snd", S.sounds); prefs.putBool("apv", S.approve);
  prefs.putBool("fah", S.fahr); prefs.putBool("c24", S.clock24); prefs.putInt("pet3", UI.pet); prefs.putString("city", city);
  UI.restMode = S.restMode; UI.clock24 = S.clock24; UI.fahr = S.fahr;
}

// ---------------- settings menu ----------------
enum { MI_BRIGHT, MI_NIGHT, MI_SCREENOFF, MI_REST, MI_RESTAFTER, MI_PET, MI_ROTATE, MI_SOUNDS, MI_APPROVE, MI_REFRESH, MI_UNITS, MI_CLOCK, MI_MIC, MI_WIFI, MI_INFO, MI_COUNT };
static const char *REST_NAMES[] = { "Clock", "Weather", "Clock + weather", "Companion nap", "Screen off", "All in one" };   // by stored value
static const int REST_ORDER[] = { REST_CLOCK, REST_WEATHER, REST_BOTH, REST_NAP, REST_ALL, REST_OFF };   // order in the menu and on the page
static const int OFF_OPTS[] = { 0, 5, 15, 30 }; static const int AFTER_OPTS[] = { 5, 10, 20, 30 };
int uiMenuCount() { return MI_COUNT; }
const char *uiMenuName(int i) {
  static const char *N[] = { "Brightness", "Night dim", "Screen off", "Rest screen", "Rest after", "Companion", "Auto-rotate", "Sounds", "Approve on puck", "Usage refresh", "Units", "Clock", "Microphone", "Wi-Fi", "Info" };
  return N[i];
}
int uiMenuIcon(int i) {
  static const int I[] = { IC_BRIGHTNESS, IC_NIGHT, IC_SCREEN_OFF, IC_REST, IC_REST_AFTER, IC_COMPANION, IC_ROTATE, IC_SOUNDS, IC_APPROVE, IC_REFRESH, IC_UNITS, IC_CLOCK, IC_MIC, IC_WIFI, IC_INFO };
  return I[i];
}
void uiMenuValue(int i, char *b, int n) {
  switch (i) {
    case MI_BRIGHT: snprintf(b, n, "%d of 5", S.bright + 1); break;
    case MI_NIGHT: snprintf(b, n, S.nightDim ? "On, 22h-7h" : "Off"); break;
    case MI_SCREENOFF: if (S.screenOff) snprintf(b, n, "After %d min", S.screenOff); else snprintf(b, n, "Never"); break;
    case MI_REST: snprintf(b, n, "%s", REST_NAMES[S.restMode]); break;
    case MI_RESTAFTER: snprintf(b, n, "%d min idle", S.restAfter); break;
    case MI_PET: snprintf(b, n, "%s", UI.pet < PET_COUNT ? PET_NAMES[UI.pet] : "None"); break;
    case MI_ROTATE: snprintf(b, n, S.autoRot ? "On" : "Off, swipe to turn"); break;
    case MI_SOUNDS: snprintf(b, n, S.sounds ? "On" : "Off"); break;
    case MI_APPROVE: snprintf(b, n, S.approve ? "On" : "Off"); break;
    case MI_REFRESH: snprintf(b, n, "Every %d min", S.refresh); break;
    case MI_UNITS: snprintf(b, n, S.fahr ? "°F" : "°C"); break;
    case MI_CLOCK: snprintf(b, n, S.clock24 ? "24 h" : "12 h"); break;
    case MI_MIC: snprintf(b, n, "Off (voice soon)"); break;
    case MI_WIFI: snprintf(b, n, "Tap: add a network"); break;
    case MI_INFO: snprintf(b, n, "v" FW_VERSION " · %s", ipStr.length() ? ipStr.c_str() : "offline"); break;
  }
}
static void startPortalRestart() { prefs.putBool("portal", true); delay(50); ESP.restart(); }
static void menuChange(int i) {
  switch (i) {
    case MI_BRIGHT: S.bright = (S.bright + 1) % 5; applyBrightness(); break;
    case MI_NIGHT: S.nightDim = !S.nightDim; applyBrightness(); break;
    case MI_SCREENOFF: { int k = 0; while (k < 4 && OFF_OPTS[k] != S.screenOff) k++; S.screenOff = OFF_OPTS[(k + 1) % 4]; break; }
    case MI_REST: { int k = 0; while (k < 6 && REST_ORDER[k] != S.restMode) k++; S.restMode = REST_ORDER[(k + 1) % 6]; break; }
    case MI_RESTAFTER: { int k = 0; while (k < 4 && AFTER_OPTS[k] != S.restAfter) k++; S.restAfter = AFTER_OPTS[(k + 1) % 4]; break; }
    case MI_PET: UI.pet = (UI.pet + 1) % (PET_COUNT + 1); break;
    case MI_ROTATE: S.autoRot = !S.autoRot; break;
    case MI_SOUNDS: S.sounds = !S.sounds; if (S.sounds) beep(M_ASK); break;
    case MI_APPROVE: S.approve = !S.approve; break;
    case MI_REFRESH: { int k = 0; while (k < 5 && REFRESH_OPTS[k] != S.refresh) k++; S.refresh = REFRESH_OPTS[(k + 1) % 5]; break; }
    case MI_UNITS: S.fahr = !S.fahr; break;
    case MI_CLOCK: S.clock24 = !S.clock24; break;
    case MI_WIFI: saveSettings(); startPortalRestart(); break;
    default: break;
  }
  saveSettings(); needDraw = true;
}
static uint32_t menuOpenedMs = 0;
static void openMenu() { UI.screen = SCR_MENU; UI.menuItem = 0; UI.menuPress = -1; menuOpenedMs = millis(); needDraw = true; }
static void closeMenu() { saveSettings(); UI.screen = SCR_MAIN; UI.menuPress = -1; UI.petState = -1; toast("Saved"); }

// ---------------- weather (own task, Open-Meteo, no key) ----------------
static volatile bool wxWanted = true; static float wxLat = NAN, wxLon = NAN; static String wxLocFor = "#";
static String httpGet(const String &url) {
  HTTPClient http; String out;
  if (url.startsWith("https")) { NetworkClientSecure c; c.setInsecure(); if (http.begin(c, url)) { http.setTimeout(6000); if (http.GET() == 200) out = http.getString(); http.end(); } }
  else { if (http.begin(url)) { http.setTimeout(6000); if (http.GET() == 200) out = http.getString(); http.end(); } }
  return out;
}
static bool jnum(const String &s, const char *key, float &v, int from = 0) {
  String k = String("\"") + key + "\":"; int i = s.indexOf(k, from); if (i < 0) return false;
  v = s.substring(i + k.length()).toFloat(); return true;
}
static String jstr(const String &s, const char *key) {
  String k = String("\"") + key + "\":\""; int i = s.indexOf(k); if (i < 0) return "";
  int j = s.indexOf('"', i + k.length()); return s.substring(i + k.length(), j);
}
static int wxKindFor(int code, bool day) {
  if (code <= 1) return day ? WX_CLEAR_DAY : WX_CLEAR_NIGHT;
  if (code == 2) return day ? WX_PARTLY : WX_PARTLY_NIGHT;
  if (code == 3) return WX_CLOUDY;
  if (code == 45 || code == 48) return WX_FOG;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WX_SNOW;
  if (code >= 95) return WX_STORM;
  return WX_RAIN;
}
static void weatherTask(void *) {
  uint32_t last = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (WiFi.status() != WL_CONNECTED || portalMode) continue;
    if (!wxWanted && millis() - last < 15 * 60000UL) continue;
    wxWanted = false; last = millis();
    if (wxLocFor != city || isnan(wxLat)) {      // find where we are: typed city, or by the internet connection
      if (city.length()) {
        String g = httpGet("https://geocoding-api.open-meteo.com/v1/search?count=1&name=" + city);
        float la, lo; if (jnum(g, "latitude", la) && jnum(g, "longitude", lo)) { wxLat = la; wxLon = lo; snprintf(UI.wxCity, sizeof UI.wxCity, "%s", jstr(g, "name").c_str()); wxLocFor = city; }
      } else {
        String g = httpGet("http://ip-api.com/json/?fields=status,city,lat,lon");
        float la, lo; if (jnum(g, "lat", la) && jnum(g, "lon", lo)) { wxLat = la; wxLon = lo; snprintf(UI.wxCity, sizeof UI.wxCity, "%s", jstr(g, "city").c_str()); wxLocFor = city; }
      }
      if (isnan(wxLat)) { last = millis() - 13 * 60000UL; continue; }   // try again in ~2 min
    }
    char url[200];
    snprintf(url, sizeof url, "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,relative_humidity_2m,weather_code,is_day&timezone=auto", wxLat, wxLon);
    String r = httpGet(url);
    int c = r.indexOf("\"current\":{");
    float t, h, code, day, off;
    if (c >= 0 && jnum(r, "temperature_2m", t, c) && jnum(r, "relative_humidity_2m", h, c) && jnum(r, "weather_code", code, c) && jnum(r, "is_day", day, c)) {
      UI.wxTemp = t; UI.wxHum = (int)h; UI.wxKind = wxKindFor((int)code, day > 0.5f); UI.wxOk = true;
      if (jnum(r, "utc_offset_seconds", off)) { UI.tzMin = (int)(off / 60); UI.tzOk = true; }
      if (UI.screen == SCR_REST) needDraw = true;
    } else last = millis() - 13 * 60000UL;
  }
}

// ---------------- Wi-Fi + web ----------------
static int netCount() { return prefs.getInt("n", 0); }
static void addNetwork(const String &s, const String &p) {
  String ss[4], pp[4]; int n = netCount(), k = 0;
  ss[k] = s; pp[k] = p; k++;
  for (int i = 0; i < n && k < 4; i++) {
    String si = prefs.getString(("s" + String(i)).c_str(), "");
    if (si.length() && si != s) { ss[k] = si; pp[k] = prefs.getString(("p" + String(i)).c_str(), ""); k++; }
  }
  for (int i = 0; i < k; i++) { prefs.putString(("s" + String(i)).c_str(), ss[i]); prefs.putString(("p" + String(i)).c_str(), pp[i]); }
  prefs.putInt("n", k);
}
static String htmlHead(const char *title) {
  return String("<!doctype html><html lang=en><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>") + title +
         "</title><style>body{font-family:system-ui,sans-serif;background:#111;color:#eee;max-width:960px;margin:20px auto;padding:0 16px}"
         "h1{font-size:20px;color:#D97757;margin:0 0 8px}h2{font-size:16px;margin:20px 0 8px;color:#D97757}"
         "input,select,button{width:100%;padding:7px 9px;margin:0;border-radius:8px;border:1px solid #444;background:#1d1d1d;color:#eee;font-size:15px;box-sizing:border-box}"
         "button{background:#D97757;color:#111;border:0;font-weight:600;padding:10px}td{padding:3px 10px 3px 0}a{color:#D97757}label{font-size:13px;color:#aaa}"
         // v1.5.2: wide layout. Status table as a row of cards; settings as a grid of label/field pairs, two pairs per row
         ".st{display:flex;flex-wrap:wrap;gap:8px}.st div{background:#1a1a1a;border-radius:8px;padding:6px 12px}.st b{display:block;font-size:12px;color:#aaa;font-weight:400}"
         "form.g{display:grid;grid-template-columns:max-content 1fr max-content 1fr;gap:8px 12px;align-items:center}form.g button{grid-column:1/-1;margin-top:6px}"
         "@media(max-width:600px){form.g{grid-template-columns:max-content 1fr}}</style></head><body>";
}
static String scanOptions() {
  String o; int n = WiFi.scanNetworks();
  for (int i = 0; i < n && i < 20; i++) { String s = WiFi.SSID(i); if (s.length() && o.indexOf(">" + s + "<") < 0) o += "<option>" + s + "</option>"; }
  return o;
}
static void handleWifiForm() {
  String h = htmlHead("Puck - Wi-Fi");
  h += "<h1>Add a Wi-Fi network</h1><form method=post action=/save>"
       "<label>Network</label><select name=s onchange=\"document.getElementById('m').value=this.value\"><option value=''>choose...</option>" + scanOptions() +
       "</select><label>or type the name</label><input id=m name=m><label>Password</label><input name=p type=password>"
       "<button>Save and restart</button></form><p>The puck stores up to 4 networks (home, phone hotspot...) and joins whichever is available.</p></body></html>";
  server.send(200, "text/html", h);
}
static void handleSave() {
  String s = server.arg("m"); if (!s.length()) s = server.arg("s");
  if (!s.length()) { server.send(400, "text/plain", "Choose or type a network"); return; }
  addNetwork(s, server.arg("p"));
  server.send(200, "text/html", htmlHead("Puck") + "<h1>Saved!</h1><p>Restarting and joining <b>" + s + "</b>...</p></body></html>");
  delay(1500); ESP.restart();
}
static String opt(const String &v, const String &label, bool sel) { return "<option value='" + v + "'" + (sel ? " selected" : "") + ">" + label + "</option>"; }
static int tsMv = -1; static String tsLog;   // charger thermistor, see initChargeTemp()
static void handleRoot() {
  String h = htmlHead("Puck - Token Balance");
  h += "<h1>Token Balance</h1><div class=st>";
  h += "<div><b>5h session</b>" + (U.hasF ? String(U.f, 1) + "%" : String("-")) + "</div>";
  h += "<div><b>Week</b>" + (U.hasW ? String(U.w, 1) + "%" : String("-")) + "</div>";
  h += "<div><b>Last update</b>" + (U.has ? String(nowEpoch() - U.recvEpoch) + " s ago" : String("never")) + "</div>";
  h += "<div><b>Battery</b>" + (batConn ? String(batPct) + "%" + (charging ? " (charging)" : "") : String("none")) + "</div>";
  if (pmuOk) {   // 10K NTC at 50 uA: ~500 mV at 25 C, less when hot
    int cc = pmu.getChargerConstantCurr();
    h += "<div><b>Charger</b>" + String(cc <= 8 ? cc * 25 : (cc - 8) * 100 + 200) + " mA max · " + (tsMv > 0 ? "sensor " + String(pmu.getTsTemperature() / 2) + " mV" : String("no temp sensor")) + "</div><!-- ts " + tsLog + " -->";
  }
  float wt = S.fahr ? UI.wxTemp * 9 / 5 + 32 : UI.wxTemp;
  h += "<div><b>Weather</b>" + (UI.wxOk ? String(wt, 1) + (S.fahr ? "°F · " : "°C · ") + String(UI.wxHum) + "% · " + UI.wxCity : String("-")) + "</div>";
  h += "<div><b>IP</b>" + ipStr + "</div><div><b>Firmware</b>v" FW_VERSION "</div></div>";
  h += "<h2>Settings</h2><form action=/set class=g>";
  h += "<label>Companion</label><select name=pet>"; for (int i = 0; i <= PET_COUNT; i++) h += opt(String(i), i < PET_COUNT ? PET_NAMES[i] : "None (classic screen)", i == UI.pet); h += "</select>";
  h += "<label>Brightness</label><select name=br>"; for (int i = 0; i < 5; i++) h += opt(String(i), String(i + 1), i == S.bright); h += "</select>";
  h += "<label>Night dim (22h-7h)</label><select name=nd>" + opt("1", "On", S.nightDim) + opt("0", "Off", !S.nightDim) + "</select>";
  h += "<label>Screen off when idle</label><select name=so>"; for (int k = 0; k < 4; k++) h += opt(String(OFF_OPTS[k]), OFF_OPTS[k] ? String(OFF_OPTS[k]) + " min" : String("Never"), OFF_OPTS[k] == S.screenOff); h += "</select>";
  h += "<label>Rest screen</label><select name=rm>"; for (int m : REST_ORDER) h += opt(String(m), REST_NAMES[m], m == S.restMode); h += "</select>";
  h += "<label>Rest after</label><select name=ra>"; for (int k = 0; k < 4; k++) h += opt(String(AFTER_OPTS[k]), String(AFTER_OPTS[k]) + " min idle", AFTER_OPTS[k] == S.restAfter); h += "</select>";
  h += "<label>Usage refresh</label><select name=uev>"; for (int k = 0; k < 5; k++) h += opt(String(REFRESH_OPTS[k]), "Every " + String(REFRESH_OPTS[k]) + " min", REFRESH_OPTS[k] == S.refresh); h += "</select>";
  h += "<label>Weather city</label><input name=city placeholder='empty = find it automatically' value='" + city + "'>";
  h += "<label>Units</label><select name=fah>" + opt("0", "°C", !S.fahr) + opt("1", "°F", S.fahr) + "</select>";
  h += "<label>Clock</label><select name=c24>" + opt("1", "24 h", S.clock24) + opt("0", "12 h", !S.clock24) + "</select>";
  h += "<label>Auto-rotate</label><select name=arot>" + opt("1", "On", S.autoRot) + opt("0", "Off, swipe to turn", !S.autoRot) + "</select>";
  h += "<label>Sounds</label><select name=snd>" + opt("1", "On", S.sounds) + opt("0", "Off", !S.sounds) + "</select>";
  h += "<label>Approve on puck</label><select name=apv>" + opt("1", "On", S.approve) + opt("0", "Off", !S.approve) + "</select>";
  h += "<button>Save</button></form>";
  h += "<p><a href=/act?s=demo>Show all of Flora's actions</a> (3 s each, tap the puck to stop)" + String(S.autoRot ? "" : " &middot; <a href=/rot?r=1>Turn screen 90&deg;</a>") + "</p>";
  h += "<p><a href=/wifi>Add a Wi-Fi network</a> &middot; <a href=/beep>Test beep</a> &middot; <a href=/update>Update firmware</a></p></body></html>";
  server.send(200, "text/html", h);
}
static void handleSet() {
  if (server.hasArg("pet")) UI.pet = constrain((int)server.arg("pet").toInt(), 0, PET_COUNT);
  if (server.hasArg("br")) S.bright = constrain((int)server.arg("br").toInt(), 0, 4);
  if (server.hasArg("nd")) S.nightDim = server.arg("nd") == "1";
  if (server.hasArg("so")) S.screenOff = server.arg("so").toInt();
  if (server.hasArg("rm")) { String a = server.arg("rm"); S.restMode = validRest(a.length() == 1 ? a[0] - '0' : -1, S.restMode); }
  if (server.hasArg("ra")) S.restAfter = server.arg("ra").toInt();
  if (server.hasArg("uev")) S.refresh = validRefresh(server.arg("uev").toInt());
  if (server.hasArg("fah")) S.fahr = server.arg("fah") == "1";
  if (server.hasArg("c24")) S.clock24 = server.arg("c24") == "1";
  if (server.hasArg("arot")) S.autoRot = server.arg("arot") == "1";
  if (server.hasArg("snd")) S.sounds = server.arg("snd") == "1";
  if (server.hasArg("apv")) S.approve = server.arg("apv") == "1";
  if (server.hasArg("city")) { String c = server.arg("city"); c.trim(); if (c != city) { city = c; wxWanted = true; } }
  saveSettings(); applyBrightness(); UI.petState = -1; needDraw = true;
  server.sendHeader("Location", "/", true); server.send(303, "text/plain", "");
}
// v1.6.2: the last usage survives restarts (OTA, crash, power loss). Saved at most every 10 min
// (or when a window resets) so the flash is not written on every status-line refresh.
struct UsageSave { uint32_t magic; float f, w; int32_t fr, wr, recv, tz; uint8_t hasF, hasW; };
static const uint32_t USAGE_MAGIC = 0x55534731;   // "USG1"
static uint32_t usageSavedMs = 0;
static long usageSavedFr = 0;
static void saveUsage(bool force) {
  if (!force && usageSavedMs && millis() - usageSavedMs < 600000UL && U.fr == usageSavedFr) return;
  UsageSave s = { USAGE_MAGIC, U.f, U.w, (int32_t)U.fr, (int32_t)U.wr, (int32_t)U.recvEpoch, U.tzMin, U.hasF, U.hasW };
  prefs.putBytes("usage", &s, sizeof s);
  usageSavedMs = millis() | 1; usageSavedFr = U.fr;
}
static void loadUsage() {
  UsageSave s;
  if (prefs.getBytes("usage", &s, sizeof s) != sizeof s || s.magic != USAGE_MAGIC) return;
  U.f = s.f; U.w = s.w; U.fr = s.fr; U.wr = s.wr; U.recvEpoch = s.recv; U.tzMin = s.tz;
  U.hasF = s.hasF; U.hasW = s.hasW; U.has = U.hasF || U.hasW;
  usageSavedFr = U.fr;
}
static long recvF = 0;   // when the 5h number itself last arrived (the status line may send only the week)
static void handleUsage() {
  if (server.hasArg("t")) {
    long t = server.arg("t").toInt();
    if (t > 1767225600L && labs(t - nowEpoch()) > 30) { struct timeval tv = { t, 0 }; settimeofday(&tv, nullptr); }
  }
  if (server.hasArg("tz")) U.tzMin = server.arg("tz").toInt();
  // v1.5.3: Claude Code's status line can leave one window out (e.g. only seven_day). A missing or empty
  // value no longer clears the old one; it is kept until a real value arrives (the 5h ring used to drop to 0)
  bool gotF = server.hasArg("f") && server.arg("f").length();
  bool gotW = server.hasArg("w") && server.arg("w").length();
  if (gotF) { U.hasF = true; U.f = server.arg("f").toFloat(); long r = server.arg("fr").toInt(); if (r > 0) U.fr = r; recvF = nowEpoch(); }
  if (gotW) { U.hasW = true; U.w = server.arg("w").toFloat(); long r = server.arg("wr").toInt(); if (r > 0) U.wr = r; }
  if (gotF || gotW) { U.has = true; U.recvEpoch = nowEpoch(); checkAlarms(); saveUsage(false); }
  if (UI.screen == SCR_MAIN) needDraw = true;
  // v1.6.2: the reply says whether the puck holds numbers and how old they are (the PC ping uses it)
  // v1.6.6: age is the age of the 5h number, "ended" says its window is over, "every" is the interval chosen on the puck
  if (!recvF && U.hasF) recvF = U.recvEpoch;
  long age = U.hasF ? nowEpoch() - recvF : -1;
  bool ended = U.hasF && U.fr > 0 && nowEpoch() >= U.fr;
  char b[96]; snprintf(b, sizeof b, "{\"ok\":true,\"has\":%d,\"age\":%ld,\"ended\":%d,\"every\":%d}", U.hasF ? 1 : 0, age, ended ? 1 : 0, S.refresh);
  server.send(200, "application/json", b);
}
static void wake() { lastActivityMs = millis(); if (locked) return; setScreen(true); if (UI.screen == SCR_REST) { UI.screen = SCR_MAIN; needDraw = true; } }
static void handleAct() {
  String a = server.arg("s"); uint32_t ms = millis();
  if (a == "demo" && locked) { server.send(409, "text/plain", "locked"); return; }
  if (a == "demo") { demo = true; demoStart = ms; wake(); if (UI.screen != SCR_MAIN) { UI.screen = SCR_MAIN; } if (UI.pet >= PET_COUNT) UI.pet = 0; needDraw = true;
    server.sendHeader("Location", "/", true); server.send(303, "text/plain", ""); return; }
  int st = -1;
  for (int i = PS_THINK; i <= PS_DONE; i++) if (a == PST_NAMES[i]) st = i;
  if (st < 0) { server.send(400, "text/plain", "unknown"); return; }
  // answered in the terminal. v1.5.1: ignore activity in the first 3 s, because the async PreToolUse hook of the
  // very tool being asked about (or any other quick hook) can land just after /perm/new and closed the screen at once
  if (permState == 1 && st != PS_ASK && ago(ms, UI.permT0) > 3000) closePerm(4);
  if (!working && st != PS_DONE) workStartMs = ms;
  if (st == PS_DONE && working && ago(ms, workStartMs) > 3 * 60000UL) {
    actState = st; actMs = ms; lastActivityMs = ms; working = false; toolState = -1;
    wake(); celebrate("Long task done!", M_LONG, 6000);
    server.send(204); return;
  }
  actState = st; actMs = ms; lastActivityMs = ms; working = st != PS_DONE; doneHold = 3500;
  if (st >= PS_READ && st <= PS_AGENTS) { toolState = st; toolMs = ms; }
  else if (st == PS_ASK || st == PS_DONE) toolState = -1;
  if (st == PS_ASK) beep(M_ASK);
  if (st != PS_DONE) wake();
  server.send(204);
}
static void handlePermNew() {
  if (!S.approve || locked) { server.send(200, "text/plain", "off"); return; }   // locked in a pocket: ask on the PC only
  snprintf(UI.permTool, sizeof UI.permTool, "%s", server.arg("tool").c_str());
  snprintf(UI.permDesc, sizeof UI.permDesc, "%s", server.arg("desc").c_str());
  permId++; permState = 1; UI.permT0 = millis(); UI.permPress = -1; UI.permSecs = 30;
  wake(); UI.screen = SCR_PERM; needDraw = true; beep(M_ASK);
  server.send(200, "text/plain", String(permId) + "," + String(UI.permSecs));
}
static void handlePermState() {
  int id = server.arg("id").toInt();
  const char *r = "gone";
  if (id == permId) r = permState == 1 ? "pending" : permState == 2 ? "allow" : permState == 3 ? "deny" : "gone";
  server.send(200, "text/plain", r);
}
// firmware update over Wi-Fi
static bool otaBad = false; static String otaMsg = "";
static void handleUpdateForm() {
  server.send(200, "text/html", htmlHead("Puck - Update") +
    "<h1>Update firmware</h1><p>Choose the file that ends in <b>_ota.bin</b> (not the _usb.bin one).</p>"
    "<form method=post action=/update enctype=multipart/form-data><input type=file name=f accept=.bin><button>Upload and install</button></form>"
    "<p>The puck restarts by itself when it is done (about 30 s). Settings and Wi-Fi are kept.</p></body></html>");
}
static void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    otaBad = false; otaMsg = "";
    UI.screen = SCR_MAIN; toast("Updating...", 60000); drawMain();
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) { otaBad = true; otaMsg = "Could not start the update."; }
  } else if (up.status == UPLOAD_FILE_WRITE && !otaBad) {
    if (up.totalSize == 0 && up.currentSize >= 36) {
      // an app image has its description magic (0xABCD5432) at byte 32; the full USB image starts with the bootloader
      const uint8_t *b = up.buf;
      if (b[0] != 0xE9 || !(b[32] == 0x32 && b[33] == 0x54 && b[34] == 0xCD && b[35] == 0xAB)) { otaBad = true; otaMsg = "Wrong file: use the one that ends in _ota.bin."; Update.abort(); return; }
    }
    if (Update.write(up.buf, up.currentSize) != up.currentSize) { otaBad = true; otaMsg = "Write failed."; }
  } else if (up.status == UPLOAD_FILE_END && !otaBad) {
    if (!Update.end(true)) { otaBad = true; otaMsg = "The file did not check out."; }
  }
}
static void handleUpdateDone() {
  if (otaBad) { toast("Update failed", 4000); server.send(200, "text/html", htmlHead("Puck") + "<h1>Update failed</h1><p>" + otaMsg + "</p><p><a href=/update>Try again</a></p></body></html>"); return; }
  server.send(200, "text/html", htmlHead("Puck") + "<h1>Done!</h1><p>Restarting with the new firmware...</p></body></html>");
  if (U.has) saveUsage(true);   // keep the newest numbers across the update
  delay(1200); ESP.restart();
}

static void startPortal() {
  portalMode = true;
  WiFi.disconnect(true); WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("Puck-Setup");
  dns.start(53, "*", WiFi.softAPIP());
  server.on("/", handleWifiForm);
  server.on("/wifi", handleWifiForm);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound([]() { server.sendHeader("Location", "http://192.168.4.1/", true); server.send(302, "text/plain", ""); });
  server.begin();
  drawPortal();
}
static void startNormal() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("puck");
  int n = netCount();
  for (int i = 0; i < n; i++) wifiMulti.addAP(prefs.getString(("s" + String(i)).c_str(), "").c_str(), prefs.getString(("p" + String(i)).c_str(), "").c_str());
  server.on("/", handleRoot);
  server.on("/set", handleSet);
  server.on("/usage", handleUsage);
  server.on("/act", handleAct);
  server.on("/perm/new", handlePermNew);
  server.on("/perm/state", handlePermState);
  server.on("/perm/cancel", []() { if (server.arg("id").toInt() == permId) closePerm(4); server.send(204); });
  server.on("/wifi", handleWifiForm);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/beep", []() { beep(M_80, true); server.send(200, "text/plain", "beep!"); });
  // touch diagnostics + alignment: GET /touch -> last touch; /touch?mx=1&my=0&sw=0 sets the panel alignment
  server.on("/touch", []() {
    bool ch = false;
    if (server.hasArg("mx")) { tMirX = server.arg("mx") == "1"; prefs.putBool("tmx", tMirX); ch = true; }
    if (server.hasArg("my")) { tMirY = server.arg("my") == "1"; prefs.putBool("tmy", tMirY); ch = true; }
    if (server.hasArg("sw")) { tSwap = server.arg("sw") == "1"; prefs.putBool("tsw", tSwap); ch = true; }
    char b[200];
    snprintf(b, sizeof b, "raw %d,%d  logical %d,%d  rot %d  side %d  tilt %.2f %.2f  mx %d my %d sw %d%s\n", lastRawX, lastRawY, lastLogX, lastLogY, rot, side, tiltX, tiltY,
             tMirX, tMirY, tSwap, ch ? "  (saved)" : "");
    server.send(200, "text/plain", b);
  });
  server.on("/rot", []() { if (server.hasArg("r")) { if (!S.autoRot) setRot(rot + 1); } server.sendHeader("Location", "/", true); server.send(303, "text/plain", ""); });
  server.on("/update", HTTP_GET, handleUpdateForm);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound([]() { server.send(404, "text/plain", "not found"); });
  configTime(0, 0, "pool.ntp.org", "time.google.com");
}

// ---------------- touch ----------------
static void handleTouch(uint32_t ms) {
  static uint32_t lastPoll = 0, touchStart = 0, tapMs = 0; static bool touching = false, holdDone = false, tapPending = false, wakeTouch = false, ignoreTouch = false;
  static int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  if (!touchOk || ms - lastPoll < 30) return;
  lastPoll = ms; int16_t tx[2], ty[2];
  if (locked) { touching = false; tapPending = false; ignoreTouch = true; return; }
  bool t = touch.getPoint(tx, ty, 1) > 0;
  if (ignoreTouch) { if (!t) ignoreTouch = false; return; }   // just unlocked: a finger already on the glass does not count
  int lx = 0, ly = 0;
  if (t) {
    toLogical(tx[0], ty[0], lx, ly);
    lastRawX = tx[0]; lastRawY = ty[0]; lastLogX = lx; lastLogY = ly;
    if (!touching) { touchStart = ms; holdDone = false; x0 = lx; y0 = ly; wakeTouch = !screenOn || UI.screen == SCR_REST; }
    x1 = lx; y1 = ly; lastTouchMs = ms;
    if (wakeTouch) { setScreen(true); if (UI.screen == SCR_REST) { UI.screen = SCR_MAIN; needDraw = true; } }
  }
  int dist = abs(x1 - x0) + abs(y1 - y0), dx = x1 - x0;
  bool isTap = !t && touching && !holdDone && dist < 40 && ms - touchStart < 800;
  bool isSwipe = !t && touching && !holdDone && dist >= 90 && ms - touchStart < 900;

  // pressed highlight: shows which button is under the finger before letting go
  if (t && !wakeTouch) {
    if (UI.screen == SCR_PERM) { int p = (y1 >= 300 && y1 <= 375) ? (x1 < CX ? 0 : 1) : -1; if (p != UI.permPress) { UI.permPress = p; needDraw = true; } }
    if (UI.screen == SCR_MENU && dist < 40) { int p = y1 >= 345 ? 1 : 0; if (p != UI.menuPress) { UI.menuPress = p; needDraw = true; } }
  }
  if (t && touching && !holdDone && dist < 40 && ms - touchStart > 1200 && !wakeTouch) {   // hold
    holdDone = true;
    if (UI.screen == SCR_MAIN) openMenu();
    else if (UI.screen == SCR_MENU) closeMenu();
  }
  if (!t && touching) {
    if (wakeTouch) { /* this touch only woke the screen */ }
    else if (UI.screen == SCR_PERM) {
      if (isTap && UI.permPress >= 0 && permState == 1) { permState = UI.permPress == 0 ? 2 : 3; toast(permState == 2 ? "Allowed" : "Denied", 1500); closePerm(permState); }
      UI.permPress = -1; needDraw = true;
    } else if (UI.screen == SCR_MENU) {
      if (isSwipe) { UI.menuItem = (UI.menuItem + (dx < 0 ? 1 : MI_COUNT - 1)) % MI_COUNT; }
      else if (isTap) { if (y1 >= 345) closeMenu(); else menuChange(UI.menuItem); }
      UI.menuPress = -1; menuOpenedMs = ms; needDraw = true;
    } else if (UI.screen == SCR_MAIN) {
      if (demo && isTap) { demo = false; needDraw = true; }
      else if (isSwipe) { tapPending = false; if (!S.autoRot) setRot(rot + 1); }
      else if (isTap) {
        if (tapPending && ms - tapMs < 400) { tapPending = false; UI.pet = (UI.pet + 1) % (PET_COUNT + 1); prefs.putInt("pet3", UI.pet); UI.petState = -1; needDraw = true; }
        else { tapPending = true; tapMs = ms; }
      }
    }
  }
  // v1.5.2: a single tap no longer changes the brightness (it felt like the menu was still open); brightness is in
  // the settings menu and on the web page. The single tap just expires; double tap still switches the companion.
  if (tapPending && !t && ms - tapMs >= 400) tapPending = false;
  touching = t;
}

// ---------------- pocket lock (v1.6.8) ----------------
// Two quick presses on PWR lock the puck, two more unlock it. Locked: screen off, touch ignored, no sounds, permission
// questions stay on the PC. One press while locked only shows the padlock for a moment. Plugging in the cable unlocks.
static const uint32_t PRESS2_MS = 700, LOCK_SHOW_MS = 2500;
static uint32_t pwrMs = 0, lastPressMs = 0, lockShownMs = 0;   // first press waiting for a second one (0 = none), last press of any kind, padlock shown since
static void showLock(uint32_t ms) { UI.screen = SCR_LOCK; lockShownMs = lastTouchMs = ms; setScreen(true); needDraw = true; }
static void lockPuck(uint32_t ms) {
  if (UI.screen == SCR_MENU) closeMenu();
  closePerm(4); demo = false; locked = true; showLock(ms);
}
static void unlockPuck(uint32_t ms) { locked = false; UI.screen = SCR_MAIN; UI.petState = -1; lastTouchMs = ms; setScreen(true); needDraw = true; }
static void pwrPressed(uint32_t ms) {
  bool second = pwrMs && ms - pwrMs < PRESS2_MS;
  pwrMs = second ? 0 : ms; lastPressMs = ms;
  if (second) { if (locked) unlockPuck(ms); else lockPuck(ms); return; }
  if (locked) { showLock(ms); return; }
  bool on = !screenOn; setScreen(on);
  if (on) { lastTouchMs = ms; if (UI.screen == SCR_REST) UI.screen = SCR_MAIN; }
}

// ---------------- setup / loop ----------------
// Board thermistor (AXP2101 TS pin, 10K NTC). Lets the chip pause charging when hot/cold, but only if the reading makes
// sense: on v1.6.3 a missing/unpowered sensor read full scale and blocked charging. tsMv < 0 = no usable sensor.

static void initChargeTemp() {
  int r0 = pmu.readRegister(XPOWERS_AXP2101_TS_PIN_CTRL); if (r0 < 0) return;
  tsLog = "r0=" + String(r0, HEX);
  pmu.enableTSPinMeasure();
  const uint8_t modes[2] = {0x04, 0x0C};              // bits 3:2 = current source (with the ADC / always on), bits 1:0 = 2 -> 50 uA
  for (uint8_t m : modes) {
    pmu.writeRegister(XPOWERS_AXP2101_TS_PIN_CTRL, (uint8_t)((r0 & 0xE0) | 0x10 | m | 0x02));   // bit 4 = 1: does not affect the charger yet
    delay(200);
    int mv = pmu.getTsTemperature() / 2; tsLog += " m" + String(m, HEX) + "=" + String(mv);
    if (mv >= 100 && mv <= 1700) {                    // about 70 C .. 0 C
      pmu.clrRegisterBit(XPOWERS_AXP2101_TS_PIN_CTRL, 4); tsMv = mv; return;
    }
  }
  pmu.setRegisterBit(XPOWERS_AXP2101_TS_PIN_CTRL, 4); pmu.disableTSPinMeasure();                // as before v1.6.3: charging ignores TS
}
void setup() {
  Serial.begin(115200);
  C_TRACK = (4 << 11) | (8 << 5) | 4; C_ORANGE = rgb(0xD97757); C_AMBER = rgb(0xE8A13A); C_RED = rgb(0xE5484D);
  C_WHITE = rgb(0xF2F0EC); C_TEXT = rgb(0xCFCBC4); C_GRAY = rgb(0x9A968F); C_DIM = rgb(0x5E5B57); C_GREEN = rgb(0x5BB974);
  pinMode(BOOT_PIN, INPUT_PULLUP);

  Wire.begin(IIC_SDA, IIC_SCL);
  pmuOk = pmu.begin(Wire, AXP2101_SLAVE_ADDRESS, IIC_SDA, IIC_SCL);
  if (pmuOk) {
    pmu.setChargeTargetVoltage(XPOWERS_AXP2101_CHG_VOL_4V2);
    // v1.6.3: gentle fixed charge current (0.3C of the 1000 mAh cell); before, the chip's factory value was used.
    pmu.setChargerConstantCurr(XPOWERS_AXP2101_CHG_CUR_300MA);
    initChargeTemp();
    pmu.enableBattDetection(); pmu.enableBattVoltageMeasure(); pmu.enableVbusVoltageMeasure(); pmu.enableSystemVoltageMeasure();
    pmu.disableIRQ(XPOWERS_AXP2101_ALL_IRQ); pmu.clearIrqStatus(); pmu.enableIRQ(XPOWERS_AXP2101_PKEY_SHORT_IRQ);
  }
  touchOk = touch.begin(Wire, 0x5A, IIC_SDA, IIC_SCL);
  if (touchOk) touch.setMaxCoordinates(LCD_WIDTH, LCD_HEIGHT);
  imuOk = imu.begin(Wire, 0x6B, IIC_SDA, IIC_SCL) || imu.begin(Wire, 0x6A, IIC_SDA, IIC_SCL);
  if (imuOk) { imu.configAccelerometer(SensorQMI8658::ACC_RANGE_2G, SensorQMI8658::ACC_ODR_62_5Hz, SensorQMI8658::LPF_MODE_0); imu.enableAccelerometer(); }

  fb = (uint16_t *)heap_caps_malloc(W * H * 2, MALLOC_CAP_SPIRAM);
  bgBuf = (uint16_t *)heap_caps_malloc((SPR_W * SPR_SC_MAX + 4) * (SPR_H * SPR_SC_MAX + 4) * 2, MALLOC_CAP_SPIRAM);
  txBuf = (uint16_t *)heap_caps_malloc((SPR_W * SPR_SC_MAX + 4) * (SPR_H * SPR_SC_MAX + 4) * 2, MALLOC_CAP_SPIRAM);
  gfx->begin();
  gfx->fillScreen(0);

  audioOk = initAudio();
  prefs.begin("puck", false);
  loadSettings();
  rot = prefs.isKey("rot4") ? prefs.getInt("rot4", 2) : (prefs.getBool("rot", true) ? 2 : 0);
  tMirX = prefs.getBool("tmx", true); tMirY = prefs.getBool("tmy", true); tSwap = prefs.getBool("tsw", false);
  loadUsage();
  applyBrightness();

  delay(50);
  bool wantPortal = prefs.getBool("portal", false);
  if (wantPortal) prefs.putBool("portal", false);
  if (netCount() == 0 || wantPortal || digitalRead(BOOT_PIN) == LOW) startPortal();
  else startNormal();
  if (!portalMode) {
    xTaskCreatePinnedToCore(weatherTask, "wx", 8192, nullptr, 1, nullptr, 0);
    UI.petState = computePetState(millis()); UI.petT0 = millis(); drawMain();
  }
}

void loop() {
  uint32_t ms = millis();
  if (portalMode) {
    dns.processNextRequest(); server.handleClient();
    static uint32_t lastClient = 0;
    if (WiFi.softAPgetStationNum() > 0) lastClient = ms;
    if (netCount() > 0 && ms - lastClient > 5 * 60000UL) ESP.restart();   // nobody is setting it up: back to the saved networks
    delay(2); return;
  }

  // Wi-Fi
  static bool wasConnected = false, mdnsOn = false, serverOn = false, helloDone = false, everConnected = false;
  static uint32_t lastTry = 0;
  // each try blocks the loop for a few seconds: away from home (or locked) try less often, and never right after a button press
  static uint32_t offSince = 0;
  if (WiFi.status() == WL_CONNECTED) offSince = 0; else if (!offSince) offSince = ms ? ms : 1;
  uint32_t tryEvery = !everConnected ? 4000 : locked ? 60000 : ms - offSince > 60000 ? 30000 : 15000;
  if (offSince && ms - lastTry > tryEvery && (!lastPressMs || ago(ms, lastPressMs) > 5000)) { wifiMulti.run(3000); lastTry = everConnected ? millis() : ms; }
  bool conn = WiFi.status() == WL_CONNECTED;
  if (conn) everConnected = true;
  if (!everConnected && !locked && ms > 60000) startPortalRestart();     // no saved network for 1 min after power-on
  if (conn && !wasConnected) {
    ipStr = WiFi.localIP().toString();
    if (!mdnsOn) { mdnsOn = MDNS.begin("puck"); if (mdnsOn) MDNS.addService("http", "tcp", 80); }
    if (!serverOn) { server.begin(); serverOn = true; }
    if (!helloDone) { beep(M_HELLO); helloDone = true; }
    wxWanted = true; needDraw = true;
  }
  if (!conn && wasConnected) needDraw = true;
  wasConnected = conn;
  if (serverOn) server.handleClient();

  // BOOT held 3 s -> Wi-Fi setup
  if (digitalRead(BOOT_PIN) == LOW) { if (!bootHeldSince) bootHeldSince = ms; else if (ms - bootHeldSince > 3000) startPortalRestart(); }
  else bootHeldSince = 0;

  handleTouch(ms);
  if (!locked) autoRotate(ms);

  // PWR button: one press turns the screen off / on, two quick presses lock / unlock
  if (pmuOk) {
    static uint32_t lastIrq = 0;
    if (ms - lastIrq > 100) {
      lastIrq = ms; pmu.getIrqStatus();
      if (pmu.isPekeyShortPressIrq()) pwrPressed(millis());
      pmu.clearIrqStatus();
    }
  }

  // battery + cable
  if (pmuOk && (ms - lastPmu > 1000 || lastPmu == 0)) {
    static int lowWarned = 0; static bool lastPmuOk = false;
    lastPmu = ms;
    bool bc = pmu.isBatteryConnect(); int bp = bc ? pmu.getBatteryPercent() : -1;
    bool vb = pmu.isVbusIn(), ch = pmu.isCharging();
    if (bc != batConn || bp != batPct || vb != vbusIn || ch != charging) needDraw = true;
    if (locked && vb && !vbusIn && lastPmuOk) unlockPuck(ms);      // back on its cable
    batConn = bc; batPct = bp; vbusIn = vb; charging = ch; lastPmuOk = true;
    if (bc && !vb && bp >= 0 && bp <= 15 && !lowWarned) { lowWarned = 1; toast("Battery low", 4000); beep(M_LOW); }
    if (vb || bp > 20) lowWarned = 0;
  }

  // idle -> rest screen -> screen off
  uint32_t idle = ago(ms, lastActivityMs > lastTouchMs ? lastActivityMs : lastTouchMs);
  if (UI.screen == SCR_MENU && ago(ms, menuOpenedMs) > 25000) closeMenu();
  if (locked && screenOn && ago(ms, lockShownMs) > LOCK_SHOW_MS) setScreen(false);
  if (UI.screen == SCR_PERM && permState == 1 && ago(ms, UI.permT0) > (uint32_t)UI.permSecs * 1000) closePerm(4);
  if (UI.screen == SCR_PERM) { static uint32_t lastP = 0; if (ms - lastP > 500) { lastP = ms; needDraw = true; } }   // countdown ring
  if (UI.screen == SCR_MAIN && !working && !demo && screenOn && idle > (uint32_t)S.restAfter * 60000UL) {
    if (S.restMode == REST_OFF) setScreen(false); else { UI.screen = SCR_REST; UI.petT0 = ms; needDraw = true; }
  }
  if (screenOn && S.screenOff && idle > (uint32_t)S.screenOff * 60000UL && UI.screen != SCR_PERM) setScreen(false);
  static int lastLvl = -1; int lvl = curBrightLevel(); if (lvl != lastLvl) { lastLvl = lvl; applyBrightness(); }

  checkReset();

  // anti burn-in: shift the image a few pixels every 2 min
  if (ms - lastShift > 120000) {
    lastShift = ms; static int k = 0; static const int8_t SX[8] = { 0, 2, 3, 2, 0, -2, -3, -2 }, SY[8] = { -3, -2, 0, 2, 3, 2, 0, -2 };
    k = (k + 1) % 8; shiftX = SX[k]; shiftY = SY[k]; needDraw = true;
  }

  updatePet(ms);
  if (screenOn) {
    uint32_t every = UI.screen == SCR_REST ? 10000 : 20000;
    if (needDraw || ms - lastDraw > every) { needDraw = false; lastDraw = ms; drawMain(); }
    else sprTick();
  }
  delay(5);
}
