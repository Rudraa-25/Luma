// ============================================================
// XIAO ESP32S3 Sense — NOTHING OS x RETRO DIGICAM PRO
// ============================================================
#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <TJpg_Decoder.h>
#include "driver/gpio.h"
#include "esp_camera.h"
#include "img_converters.h"
#include "FS.h"
#include "SD.h"

#if __has_include(<driver/i2s_pdm.h>)
  #include <driver/i2s_pdm.h>
  #define USE_IDF5_PDM 1
#else
  #include <driver/i2s.h>
  #define USE_IDF5_PDM 0
#endif

// ================= PINS =================
#define TFT_CS      D7
#define TFT_DC      D3
#define TFT_RST     D4
#define BTN_1       D0
#define BTN_2       D1
#define BTN_3       D2
#define BTN_4       D5
#define FLASH_PIN   43
#define SD_CS       21
#define PDM_CLK_PIN 42
#define PDM_DAT_PIN 41
#define CAMERA_MODEL_XIAO_ESP32S3
#include "camera_pins.h"

// ================= WI-FI CONFIG =================
const char* PHONE_SSID  = "";
const char* PHONE_PASS  = "";
const char* AP_SSID     = "XIAO-CAM-PRO";
const char* AP_PASS     = "XiaoCam#2026";
const char* WEB_PIN     = "2026";
const IPAddress AP_IP(192, 168, 4, 1);

// ================= LIMITS & QUALITY =================
#define AUDIO_SAMPLE_RATE  16000
#define AUDIO_GAIN         4
#define VIDEO_INTERVAL_MS  55
#define AVI_MAX_INDEX      30000
#define GAL_MAX_VID_FRAMES 15000
#define MAX_GALLERY_ITEMS  2000
#define JPEG_LIVE_QUALITY  11
#define JPEG_PHOTO_QUALITY 5

const unsigned long DEBOUNCE_MS  = 35;
const unsigned long LONGPRESS_MS = 600;

// ================= NOTHING OS & RETRO COLORS =================
#define COL_BG_DEEP    0x0841
#define COL_SURFACE    0x18E3
#define COL_BORDER     0x39E7
#define COL_MUTED      0x7BEF
#define COL_CREAM      0xF79E
#define COL_CRIMSON    0xD0C4
#define COL_ORANGE     0xFA80
#define COL_VOLT       0xD7E0
#define COL_AMBER      0xFD60
#define COL_MINT       0x07B3
#define COL_CYAN       0x073F

// ================= DISPLAY (INTERNAL SRAM CANVAS) =================
Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);
static uint16_t canvasBuf[240 * 240];

class SramCanvas16 : public Adafruit_GFX {
public:
  uint16_t *buffer = canvasBuf;
  SramCanvas16() : Adafruit_GFX(240, 240) {}
  inline void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if ((uint16_t)x >= 240 || (uint16_t)y >= 240) return;
    buffer[y * 240 + x] = color;
  }
  void fillScreen(uint16_t color) override {
    for (int i = 0; i < 57600; i++) buffer[i] = color;
  }
};

SramCanvas16 canvas;

static uint16_t *rotBuf        = nullptr;
static uint8_t  *mediaBuf      = nullptr;
static const size_t MEDIA_BUF_SZ = 524288;
static uint8_t  *webPreviewJpg = nullptr;
static size_t    webPreviewLen = 0;
static const size_t WEB_PREVIEW_MAX = 131072;

static uint16_t *decDstBuf = nullptr;
static int16_t   decDstW   = 240;
static int16_t   decDstH   = 240;
static int16_t   decOffX   = 0;
static int16_t   decOffY   = 0;

// ================= NOTHING OS DOT-MATRIX FONT =================
struct NdotGlyph { char ch; uint8_t col[5]; };
static const NdotGlyph NDOT_TABLE[] = {
  {' ', {0x00,0x00,0x00,0x00,0x00}}, {'0', {0x3E,0x51,0x49,0x45,0x3E}},
  {'1', {0x00,0x42,0x7F,0x40,0x00}}, {'2', {0x42,0x61,0x51,0x49,0x46}},
  {'3', {0x21,0x41,0x45,0x4B,0x31}}, {'4', {0x18,0x14,0x12,0x7F,0x10}},
  {'5', {0x27,0x45,0x45,0x45,0x39}}, {'6', {0x3C,0x4A,0x49,0x49,0x30}},
  {'7', {0x01,0x71,0x09,0x05,0x03}}, {'8', {0x36,0x49,0x49,0x49,0x36}},
  {'9', {0x06,0x49,0x49,0x29,0x1E}}, {'A', {0x7E,0x11,0x11,0x11,0x7E}},
  {'B', {0x7F,0x49,0x49,0x49,0x36}}, {'C', {0x3E,0x41,0x41,0x41,0x22}},
  {'D', {0x7F,0x41,0x41,0x22,0x1C}}, {'E', {0x7F,0x49,0x49,0x49,0x41}},
  {'F', {0x7F,0x09,0x09,0x09,0x01}}, {'G', {0x3E,0x41,0x49,0x49,0x7A}},
  {'H', {0x7F,0x08,0x08,0x08,0x7F}}, {'I', {0x00,0x41,0x7F,0x41,0x00}},
  {'J', {0x20,0x40,0x41,0x3F,0x01}}, {'K', {0x7F,0x08,0x14,0x22,0x41}},
  {'L', {0x7F,0x40,0x40,0x40,0x40}}, {'M', {0x7F,0x02,0x0C,0x02,0x7F}},
  {'N', {0x7F,0x04,0x08,0x10,0x7F}}, {'O', {0x3E,0x41,0x41,0x41,0x3E}},
  {'P', {0x7F,0x09,0x09,0x09,0x06}}, {'Q', {0x3E,0x41,0x51,0x21,0x5E}},
  {'R', {0x7F,0x09,0x19,0x29,0x46}}, {'S', {0x46,0x49,0x49,0x49,0x31}},
  {'T', {0x01,0x01,0x7F,0x01,0x01}}, {'U', {0x3F,0x40,0x40,0x40,0x3F}},
  {'V', {0x1F,0x20,0x40,0x20,0x1F}}, {'W', {0x3F,0x40,0x38,0x40,0x3F}},
  {'X', {0x63,0x14,0x08,0x14,0x63}}, {'Y', {0x07,0x08,0x70,0x08,0x07}},
  {'Z', {0x61,0x51,0x49,0x45,0x43}}, {'/', {0x20,0x10,0x08,0x04,0x02}},
  {':', {0x00,0x36,0x36,0x00,0x00}}, {'.', {0x00,0x60,0x60,0x00,0x00}},
  {'-', {0x08,0x08,0x08,0x08,0x08}}, {'+', {0x08,0x08,0x3E,0x08,0x08}},
  {'!', {0x00,0x00,0x5F,0x00,0x00}}, {'%', {0x23,0x13,0x08,0x64,0x62}},
  {'>', {0x41,0x22,0x14,0x08,0x00}}, {'<', {0x00,0x08,0x14,0x22,0x41}},
  {'_', {0x40,0x40,0x40,0x40,0x40}}, {'(', {0x00,0x1C,0x22,0x41,0x00}},
  {')', {0x00,0x41,0x22,0x1C,0x00}}, {'#', {0x14,0x7F,0x14,0x7F,0x14}}
};

const uint8_t* getNdotCols(char c) {
  if (c >= 'a' && c <= 'z') c -= 32;
  for (size_t i = 0; i < sizeof(NDOT_TABLE) / sizeof(NDOT_TABLE[0]); i++) {
    if (NDOT_TABLE[i].ch == c) return NDOT_TABLE[i].col;
  }
  return NDOT_TABLE[0].col;
}

int measureNdotWidth(const char *txt, int step, int dotSz, int gap) {
  int len = strlen(txt);
  if (len == 0) return 0;
  return len * (4 * step + dotSz) + (len - 1) * gap;
}

void drawNdotText(int x, int y, const char *txt, int step, int dotSz, int gap, uint16_t color) {
  int cx = x, glyphW = 4 * step + dotSz;
  for (int i = 0; txt[i] != '\0'; i++) {
    const uint8_t *cols = getNdotCols(txt[i]);
    for (int col = 0; col < 5; col++) {
      uint8_t bits = cols[col];
      for (int row = 0; row < 7; row++) {
        if (bits & (1 << row)) {
          int px = cx + col * step, py = y + row * step;
          if (dotSz <= 1) canvas.drawPixel(px, py, color);
          else canvas.fillRect(px, py, dotSz, dotSz, color);
        }
      }
    }
    cx += glyphW + gap;
  }
}

void drawNdotCentered(int cx, int y, const char *txt, int step, int dotSz, int gap, uint16_t color) {
  drawNdotText(cx - measureNdotWidth(txt, step, dotSz, gap) / 2, y, txt, step, dotSz, gap, color);
}
// ================= HARDWARE & APP STATE =================
Preferences prefs;
#if USE_IDF5_PDM
static i2s_chan_handle_t rx_handle = nullptr;
#endif
bool micReady = false, sdReady = false, camReady = false;

WebServer server(80);
String sessionToken = "", activeWifiIp = "0.0.0.0";
bool wifiIsSta = false;

enum AppMode     { MODE_LIVE, MODE_MENU, MODE_GALLERY };
enum CaptureMode { CAP_VIDEO = 0, CAP_AUDIO = 1 };
enum FlashMode   { FLASH_OFF = 0, FLASH_AUTO = 1, FLASH_TORCH = 2 };
enum DriveMode   { DRIVE_SINGLE = 0, DRIVE_BURST3 = 1, DRIVE_T3S = 2, DRIVE_T5S = 3 };

volatile AppMode mode      = MODE_LIVE;
CaptureMode capMode        = CAP_VIDEO;
FlashMode   flashMode      = FLASH_OFF;
DriveMode   driveMode      = DRIVE_SINGLE;
bool        wifiEnabled    = true;
bool        centerCross    = true;

uint8_t uiRot = 3, camRot = 0, digiPreset = 1;
bool camHFlip = false, camVFlip = false;

const framesize_t photoSizes[] = {FRAMESIZE_QVGA, FRAMESIZE_VGA, FRAMESIZE_SVGA, FRAMESIZE_UXGA};
const char* photoQualNames[]   = {"LOW 320", "FAST VGA", "HIGH SVGA", "ULTRA 2MP"};
const char* photoQualShort[]   = {"LOW", "FAST", "HIGH", "2MP"};
int photoQualIdx = 1;

const char* vidQualNames[] = {"LOW 320", "HIGH VGA"};
int vidQualIdx = 1;
const char* tlQualNames[]  = {"LOW 320", "HIGH VGA"};
int tlQualIdx = 1;
const uint16_t tlIntervalsSec[] = {1, 2, 5, 10, 30};
int tlIntervalIdx = 1;
bool tlSaveAsVideo = true;

const char* aeMoodNames[] = {"AUTO", "BRIGHT +", "MOODY -"};
int aeMoodIdx = 0, currentAeLevel = 0;
unsigned long lastAeCheckMs = 0;

volatile bool timelapseOn = false;
volatile uint32_t tlStartMs = 0;
unsigned long lastTlShotMs = 0;
uint32_t tlShotCount = 0;
uint8_t burstRemaining = 0;

unsigned long lastStatMs = 0;
uint32_t fpsFrameCounter = 0, highestSeqNum = 0;
float measuredFps = 0.0f;

const char* rotLabels[]    = {"0 DEG", "90 R", "180 DEG", "270 DEG"};
const char* presetLabels[] = {"STD", "CANON", "SONY", "KODAK", "RETRO", "MONO"};
const char* driveLabels[]  = {"1-SHOT", "BURST3", "3S TMR", "5S TMR"};

struct UiTheme { const char* name; uint16_t primary; uint16_t secondary; uint16_t recCol; uint16_t surface; };
const UiTheme themes[] = {
  {"NOTHING",   COL_CRIMSON, COL_ORANGE, COL_CRIMSON, COL_SURFACE},
  {"CMF ORG",   COL_ORANGE,  COL_VOLT,   COL_CRIMSON, COL_SURFACE},
  {"ACID 2A",   COL_VOLT,    COL_CYAN,   COL_CRIMSON, COL_SURFACE},
  {"RETRO VFD", COL_AMBER,   COL_MINT,   COL_ORANGE,  0x10A2}
};
int themeIdx = 0, menuIdx = 0;
#define WATCH_MENU_COUNT 18

unsigned long toastUntilMs = 0;
char toastMsg[24] = "";

// ================= AVI / WAV & GALLERY STRUCTS =================
struct __attribute__((packed)) AviIndexEntry { uint32_t ckid; uint32_t flags; uint32_t offset; uint32_t size; };
static AviIndexEntry *aviIdx = nullptr;
static uint32_t aviIdxCount = 0, lastVidMs = 0, vidFrames = 0, audBytes = 0, maxVidChunk = 0, maxAudChunk = 0, moviDataBytes = 0;
static File recFile;
volatile bool recording = false;
static bool recIsAudioOnly = false, recIsTimelapse = false;
static char recPath[40] = "";
volatile uint32_t recStartMs = 0;
static uint16_t recVidW = 640, recVidH = 480;
static int16_t micVuLevel = 0;
static const size_t AUDIO_BUF_SAMPLES = 1024;
static int16_t audioSampleBuf[AUDIO_BUF_SAMPLES];

enum MediaType { MEDIA_IMG, MEDIA_VID, MEDIA_AUD };
struct GalleryItem { MediaType type; char path[36]; uint32_t sizeBytes; uint32_t seqNum; };
static GalleryItem *gallery = nullptr;
int galleryCount = 0, galleryIndex = 0;
bool galleryFitMode = false, galleryVidPlaying = true, galleryDeleteAsk = false;

File galleryAviFile;
static uint32_t *galVidOff = nullptr, *galVidSz = nullptr;
static uint32_t galVidFrames = 0, galVidCur = 0, galVidFrameMs = 55;
static unsigned long lastGalStepMs = 0;

// ================= 200Hz BUTTON HANDLER =================
struct Button {
  uint8_t pin; bool lastReading; bool stableState;
  unsigned long lastChangeMs; unsigned long pressStartMs;
  bool longFired; bool consumedWhileBusy;
};
Button btns[4] = {
  {BTN_1, HIGH, HIGH, 0, 0, false, false}, {BTN_2, HIGH, HIGH, 0, 0, false, false},
  {BTN_3, HIGH, HIGH, 0, 0, false, false}, {BTN_4, HIGH, HIGH, 0, 0, false, false}
};
portMUX_TYPE btnMux = portMUX_INITIALIZER_UNLOCKED;
volatile bool evt1Short = false, evt1Long = false, evt2Short = false, evt2Long = false, evtRecStop = false;
volatile bool evt3Short = false, evt3Long = false, evt4Short = false, evt4Long = false, evtTlStop  = false;

void pollOneButton(int bi, volatile bool &shortEvt, volatile bool &longEvt) {
  Button &b = btns[bi];
  bool reading = digitalRead(b.pin);
  unsigned long now = millis();
  if (reading != b.lastReading) b.lastChangeMs = now;
  b.lastReading = reading;
  if ((now - b.lastChangeMs) >= DEBOUNCE_MS) {
    if (reading != b.stableState) {
      b.stableState = reading;
      if (b.stableState == LOW) { b.pressStartMs = now; b.longFired = false; b.consumedWhileBusy = false; }
      else if (!b.longFired && !b.consumedWhileBusy) { portENTER_CRITICAL(&btnMux); shortEvt = true; portEXIT_CRITICAL(&btnMux); }
    }
  }
  if (b.pin == BTN_2 && mode == MODE_LIVE && recording && !recIsTimelapse && b.stableState == LOW && !b.consumedWhileBusy && (now - recStartMs > 300)) {
    b.consumedWhileBusy = true; b.longFired = true; portENTER_CRITICAL(&btnMux); evtRecStop = true; portEXIT_CRITICAL(&btnMux); return;
  }
  if (b.pin == BTN_4 && mode == MODE_LIVE && timelapseOn && b.stableState == LOW && !b.consumedWhileBusy && (now - tlStartMs > 300)) {
    b.consumedWhileBusy = true; b.longFired = true; portENTER_CRITICAL(&btnMux); evtTlStop = true; portEXIT_CRITICAL(&btnMux); return;
  }
  if (b.stableState == LOW && !b.longFired && !b.consumedWhileBusy && (now - b.pressStartMs >= LONGPRESS_MS)) {
    b.longFired = true; portENTER_CRITICAL(&btnMux); longEvt = true; portEXIT_CRITICAL(&btnMux);
  }
}

void buttonTask(void *pv) {
  for (;;) {
    pollOneButton(0, evt1Short, evt1Long); pollOneButton(1, evt2Short, evt2Long);
    pollOneButton(2, evt3Short, evt3Long); pollOneButton(3, evt4Short, evt4Long);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void saveSettings() {
  prefs.putUChar("uiRot", uiRot); prefs.putUChar("camRot", camRot);
  prefs.putBool("camFlip", camHFlip); prefs.putBool("camVFlip", camVFlip);
  prefs.putUChar("preset", digiPreset); prefs.putUChar("theme", themeIdx);
  prefs.putUChar("flash", (uint8_t)flashMode); prefs.putUChar("pQual", photoQualIdx);
  prefs.putUChar("vQual", vidQualIdx); prefs.putUChar("tlQual", tlQualIdx);
  prefs.putUChar("tlInt", tlIntervalIdx); prefs.putBool("tlVid", tlSaveAsVideo);
  prefs.putUChar("aeMood", aeMoodIdx); prefs.putUChar("drive", (uint8_t)driveMode);
  prefs.putUChar("cap", (uint8_t)capMode); prefs.putBool("cross", centerCross);
}

void loadSettings() {
  uiRot = prefs.getUChar("uiRot", 3) % 4; camRot = prefs.getUChar("camRot", 0) % 4;
  camHFlip = prefs.getBool("camFlip", false); camVFlip = prefs.getBool("camVFlip", false);
  digiPreset = prefs.getUChar("preset", 1) % 6; themeIdx = prefs.getUChar("theme", 0) % 4;
  flashMode = (FlashMode)(prefs.getUChar("flash", 0) % 3); photoQualIdx = prefs.getUChar("pQual", 1) % 4;
  vidQualIdx = prefs.getUChar("vQual", 1) % 2; tlQualIdx = prefs.getUChar("tlQual", 1) % 2;
  tlIntervalIdx = prefs.getUChar("tlInt", 1) % 5; tlSaveAsVideo = prefs.getBool("tlVid", true);
  aeMoodIdx = prefs.getUChar("aeMood", 0) % 3; driveMode = (DriveMode)(prefs.getUChar("drive", 0) % 4);
  capMode = (CaptureMode)(prefs.getUChar("cap", 0) % 2); centerCross = prefs.getBool("cross", true);
}
// ================= DISPLAY, CAMERA & MIC HELPERS =================
void showToast(const char* msg, unsigned long ms = 700) {
  strncpy(toastMsg, msg, sizeof(toastMsg) - 1);
  toastMsg[sizeof(toastMsg) - 1] = '\0';
  toastUntilMs = millis() + ms;
}

void applyFlashPin(bool capturePulse = false) {
  digitalWrite(FLASH_PIN, (flashMode == FLASH_TORCH || capturePulse) ? HIGH : LOW);
}

void applyCameraSensorSettings() {
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;
  s->set_hmirror(s, camHFlip ? 1 : 0);
  bool vf = camVFlip; if (s->id.PID == OV3660_PID) vf = !vf;
  s->set_vflip(s, vf ? 1 : 0);
  s->set_exposure_ctrl(s, 1); s->set_gain_ctrl(s, 1); s->set_aec2(s, 1);
  s->set_bpc(s, 1); s->set_wpc(s, 1); s->set_raw_gma(s, 1);
  s->set_whitebal(s, 1); s->set_awb_gain(s, 1);

  switch (digiPreset) {
    case 0: s->set_special_effect(s, 0); s->set_wb_mode(s, 0); s->set_contrast(s, 0); s->set_saturation(s, 0); s->set_lenc(s, 1); s->set_gainceiling(s, GAINCEILING_8X); break;
    case 1: s->set_special_effect(s, 0); s->set_wb_mode(s, 2); s->set_contrast(s, 1); s->set_saturation(s, 1); s->set_lenc(s, 1); s->set_gainceiling(s, GAINCEILING_8X); break;
    case 2: s->set_special_effect(s, 0); s->set_wb_mode(s, 3); s->set_contrast(s, 1); s->set_saturation(s, 0); s->set_lenc(s, 0); s->set_gainceiling(s, GAINCEILING_16X); break;
    case 3: s->set_special_effect(s, 0); s->set_wb_mode(s, 1); s->set_contrast(s, 0); s->set_saturation(s, 2); s->set_lenc(s, 0); s->set_gainceiling(s, GAINCEILING_8X); break;
    case 4: s->set_special_effect(s, 0); s->set_wb_mode(s, 1); s->set_contrast(s, 2); s->set_saturation(s, -1); s->set_lenc(s, 0); s->set_gainceiling(s, GAINCEILING_16X); break;
    case 5: s->set_special_effect(s, 2); s->set_wb_mode(s, 0); s->set_contrast(s, 2); s->set_saturation(s, 0); s->set_lenc(s, 0); s->set_gainceiling(s, GAINCEILING_16X); break;
  }
  int brBias = (aeMoodIdx == 1) ? 1 : (aeMoodIdx == 2 ? -1 : 0);
  if (s->id.PID == OV3660_PID) brBias += 1;
  s->set_brightness(s, constrain(brBias, -2, 2));
}

void updateSmartSubjectExposure() {
  if ((recording && !recIsTimelapse) || millis() - lastAeCheckMs < 400) return;
  lastAeCheckMs = millis();
  uint32_t cSum = 0, cCnt = 0, bSum = 0, bCnt = 0;
  for (int y = 20; y < 220; y += 8) {
    const uint16_t *row = canvas.buffer + y * 240;
    for (int x = 20; x < 220; x += 8) {
      uint16_t c = row[x];
      uint16_t luma = (((c >> 8) & 0xF8) * 2 + ((c >> 3) & 0xFC) * 5 + ((c << 3) & 0xF8)) >> 3;
      if (x >= 80 && x <= 160 && y >= 80 && y <= 160) { cSum += luma; cCnt++; } else { bSum += luma; bCnt++; }
    }
  }
  int cLuma = cCnt ? (int)(cSum / cCnt) : 128, bLuma = bCnt ? (int)(bSum / bCnt) : 128;
  int lowTarget  = (aeMoodIdx == 1) ? 128 : (aeMoodIdx == 2 ? 52  : 88);
  int highTarget = (aeMoodIdx == 1) ? 210 : (aeMoodIdx == 2 ? 108 : 175);
  int baseAe     = (aeMoodIdx == 1) ? 1   : (aeMoodIdx == 2 ? -1  : 0);

  int nextAe = currentAeLevel;
  if (cLuma < lowTarget || (aeMoodIdx != 2 && bLuma > 160 && cLuma < lowTarget + 25)) { if (nextAe < 2) nextAe++; }
  else if (cLuma > highTarget) { if (nextAe > -2) nextAe--; }
  else if (nextAe != baseAe && bLuma < 155) nextAe += (nextAe > baseAe) ? -1 : 1;

  if (nextAe != currentAeLevel) {
    currentAeLevel = nextAe;
    sensor_t *s = esp_camera_sensor_get();
    if (s) s->set_ae_level(s, currentAeLevel);
  }
}

void rotateCanvas240(uint8_t angle) {
  if (angle == 0 || !rotBuf) return;
  uint16_t *src = canvas.buffer, *dst = rotBuf;
  if (angle == 1) {
    for (int y = 0; y < 240; y++) {
      uint16_t *row = src + y * 240; int dc = 239 - y;
      for (int x = 0; x < 240; x++) dst[x * 240 + dc] = row[x];
    }
  } else if (angle == 2) {
    for (int i = 0; i < 57600; i++) dst[57599 - i] = src[i];
  } else if (angle == 3) {
    for (int y = 0; y < 240; y++) {
      uint16_t *row = src + y * 240;
      for (int x = 0; x < 240; x++) dst[(239 - x) * 240 + y] = row[x];
    }
  }
  memcpy(canvas.buffer, rotBuf, 240 * 240 * sizeof(uint16_t));
}

bool tjpgCallback(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap) {
  if (!decDstBuf) return false;
  int16_t dx0 = x + decOffX, dy0 = y + decOffY;
  for (uint16_t sy = 0; sy < h; sy++) {
    int16_t dy = dy0 + sy;
    if (dy < 0 || dy >= decDstH) continue;
    int16_t sxS = (dx0 < 0) ? -dx0 : 0;
    int16_t sxE = (dx0 + (int16_t)w > decDstW) ? (decDstW - dx0) : (int16_t)w;
    if (sxE > sxS) memcpy(&decDstBuf[dy * decDstW + dx0 + sxS], &bitmap[sy * w + sxS], (size_t)(sxE - sxS) * 2);
  }
  return true;
}

bool decodeJpgToBuffer(const uint8_t *jpg, size_t len, uint16_t *dst, int16_t dstW, int16_t dstH, bool fitInside) {
  uint16_t iw = 0, ih = 0;
  if (TJpgDec.getJpgSize(&iw, &ih, jpg, len) != JDR_OK || iw == 0 || ih == 0) return false;
  uint8_t scale = 1;
  if (fitInside) { while ((iw / scale) > dstW || (ih / scale) > dstH) { if (scale >= 8) break; scale *= 2; } }
  else { while ((iw / (scale * 2)) >= dstW && (ih / (scale * 2)) >= dstH) { if (scale >= 8) break; scale *= 2; } }
  decDstBuf = dst; decDstW = dstW; decDstH = dstH;
  decOffX = (dstW - (iw / scale)) / 2; decOffY = (dstH - (ih / scale)) / 2;
  TJpgDec.setJpgScale(scale); TJpgDec.drawJpg(0, 0, jpg, len);
  return true;
}

void decodeSdJpgFast(const char *path, bool fitInside) {
  canvas.fillScreen(COL_BG_DEEP);
  File f = SD.open(path, FILE_READ);
  if (!f) return;
  size_t sz = f.size();
  if (sz > 0 && sz <= MEDIA_BUF_SZ && mediaBuf) {
    size_t got = f.read(mediaBuf, sz); f.close();
    if (got == sz) decodeJpgToBuffer(mediaBuf, sz, canvas.buffer, 240, 240, fitInside);
    return;
  }
  f.close();
  uint16_t iw = 0, ih = 0;
  if (TJpgDec.getSdJpgSize(&iw, &ih, path) != JDR_OK || iw == 0) return;
  uint8_t scale = 1;
  if (fitInside) { while ((iw / scale) > 240 || (ih / scale) > 240) { if (scale >= 8) break; scale *= 2; } }
  else { while ((iw / (scale * 2)) >= 240 && (ih / (scale * 2)) >= 240) { if (scale >= 8) break; scale *= 2; } }
  decDstBuf = canvas.buffer; decDstW = 240; decDstH = 240;
  decOffX = (240 - (iw / scale)) / 2; decOffY = (240 - (ih / scale)) / 2;
  TJpgDec.setJpgScale(scale); TJpgDec.drawSdJpg(0, 0, path);
}

void drawMicroPill(int cy, const char* txt, uint16_t fg, uint16_t bg, uint16_t border, bool useBorder, uint16_t dotCol, bool hasDot) {
  int tw = measureNdotWidth(txt, 1, 1, 1);
  int innerW = tw + (hasDot ? 8 : 0);
  int pw = max(44, innerW + 14), px = 120 - pw / 2, py = cy - 7;
  canvas.fillRoundRect(px, py, pw, 15, 7, bg);
  if (useBorder) canvas.drawRoundRect(px, py, pw, 15, 7, border);
  int sx = 120 - innerW / 2;
  if (hasDot) { canvas.fillCircle(sx + 2, cy, 2, dotCol); sx += 8; }
  drawNdotText(sx, py + 4, txt, 1, 1, 1, fg);
}

void initMic() {
#if USE_IDF5_PDM
  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan_cfg.dma_desc_num = 6; chan_cfg.dma_frame_num = 256;
  if (i2s_new_channel(&chan_cfg, nullptr, &rx_handle) == ESP_OK) {
    i2s_pdm_rx_clk_config_t clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE);
    i2s_pdm_rx_slot_config_t slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    i2s_pdm_rx_config_t pdm_rx_cfg = {};
    pdm_rx_cfg.clk_cfg = clk_cfg; pdm_rx_cfg.slot_cfg = slot_cfg;
    pdm_rx_cfg.gpio_cfg.clk = (gpio_num_t)PDM_CLK_PIN;
    pdm_rx_cfg.gpio_cfg.din = (gpio_num_t)PDM_DAT_PIN;
    if (i2s_channel_init_pdm_rx_mode(rx_handle, &pdm_rx_cfg) == ESP_OK && i2s_channel_enable(rx_handle) == ESP_OK) micReady = true;
  }
#else
  i2s_config_t i2s_config = {};
  i2s_config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX | I2S_MODE_PDM);
  i2s_config.sample_rate = AUDIO_SAMPLE_RATE; i2s_config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  i2s_config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT; i2s_config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  i2s_config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1; i2s_config.dma_buf_count = 6; i2s_config.dma_buf_len = 256;
  i2s_pin_config_t pin_config = {};
  pin_config.mck_io_num = I2S_PIN_NO_CHANGE; pin_config.bck_io_num = I2S_PIN_NO_CHANGE;
  pin_config.ws_io_num = PDM_CLK_PIN; pin_config.data_out_num = I2S_PIN_NO_CHANGE; pin_config.data_in_num = PDM_DAT_PIN;
  if (i2s_driver_install(I2S_NUM_0, &i2s_config, 0, nullptr) == ESP_OK && i2s_set_pin(I2S_NUM_0, &pin_config) == ESP_OK) micReady = true;
#endif
}

size_t readMicPcm(int16_t *outBuf, size_t maxSamples) {
  if (!micReady) return 0;
  size_t totalBytes = 0;
#if USE_IDF5_PDM
  while (totalBytes + 512 <= maxSamples * 2) {
    size_t got = 0;
    esp_err_t err = i2s_channel_read(rx_handle, ((uint8_t *)outBuf) + totalBytes, 512, &got, 0);
    totalBytes += got;
    if (err != ESP_OK || got < 512) break;
  }
#else
  i2s_read(I2S_NUM_0, outBuf, maxSamples * 2, &totalBytes, 0);
#endif
  size_t samples = totalBytes / 2;
  if (samples == 0) return 0;
  int32_t peak = 0;
  for (size_t i = 0; i < samples; i++) {
    int32_t v = (int32_t)outBuf[i] * AUDIO_GAIN;
    if (v > 32767) v = 32767; if (v < -32768) v = -32768;
    outBuf[i] = (int16_t)v;
    if (abs(v) > peak) peak = abs(v);
  }
  micVuLevel = (int16_t)min(100L, (peak * 100L) / 22000L);
  return samples;
}

void flushMicBuffer() {
  if (!micReady) return;
  for (int i = 0; i < 8; i++) if (readMicPcm(audioSampleBuf, AUDIO_BUF_SAMPLES) == 0) break;
}
// ================= GALLERY CACHE, AVI/WAV, PHOTO & WATCH MENU =================
uint32_t extractSeqNum(const char *name) {
  const char *u = strchr(name, '_');
  return u ? (uint32_t)atol(u + 1) : 0;
}

void addGalleryItemToCache(uint8_t t, const char *path, uint32_t sz, uint32_t seq) {
  if (!gallery) return;
  if (galleryCount >= MAX_GALLERY_ITEMS) galleryCount = MAX_GALLERY_ITEMS - 1;
  if (galleryCount > 0) memmove(&gallery[1], &gallery[0], galleryCount * sizeof(GalleryItem));
  gallery[0].type = (MediaType)t;
  strncpy(gallery[0].path, path, 35); gallery[0].path[35] = '\0';
  gallery[0].sizeBytes = sz; gallery[0].seqNum = seq;
  galleryCount++;
}

void removeGalleryItemFromCache(const char *path) {
  if (!gallery) return;
  for (int i = 0; i < galleryCount; i++) {
    if (strcmp(gallery[i].path, path) == 0) {
      if (i < galleryCount - 1) memmove(&gallery[i], &gallery[i + 1], (galleryCount - 1 - i) * sizeof(GalleryItem));
      galleryCount--; return;
    }
  }
}

void scanSdGalleryOnce() {
  galleryCount = 0; highestSeqNum = 0;
  if (!gallery || !sdReady) return;
  File root = SD.open("/");
  if (!root) return;
  File entry = root.openNextFile();
  while (entry) {
    if (!entry.isDirectory()) {
      String name = entry.name();
      int slash = name.lastIndexOf('/'); if (slash >= 0) name = name.substring(slash + 1);
      bool ok = false; MediaType t = MEDIA_IMG;
      if (name.endsWith(".jpg") || name.endsWith(".JPG")) { t = MEDIA_IMG; ok = true; }
      else if (name.endsWith(".avi") || name.endsWith(".AVI")) { t = MEDIA_VID; ok = true; }
      else if (name.endsWith(".wav") || name.endsWith(".WAV")) { t = MEDIA_AUD; ok = true; }
      if (ok) {
        uint32_t seq = extractSeqNum(name.c_str());
        if (seq > highestSeqNum) highestSeqNum = seq;
        String fullPath = "/" + name;
        if (galleryCount < MAX_GALLERY_ITEMS) {
          gallery[galleryCount].type = t; fullPath.toCharArray(gallery[galleryCount].path, 36);
          gallery[galleryCount].sizeBytes = entry.size(); gallery[galleryCount].seqNum = seq;
          galleryCount++;
        } else {
          int minIdx = 0;
          for (int k = 1; k < MAX_GALLERY_ITEMS; k++) if (gallery[k].seqNum < gallery[minIdx].seqNum) minIdx = k;
          if (seq > gallery[minIdx].seqNum) {
            gallery[minIdx].type = t; fullPath.toCharArray(gallery[minIdx].path, 36);
            gallery[minIdx].sizeBytes = entry.size(); gallery[minIdx].seqNum = seq;
          }
        }
      }
    }
    entry.close(); entry = root.openNextFile();
  }
  root.close();
  for (int i = 0; i < galleryCount - 1; i++) {
    for (int j = i + 1; j < galleryCount; j++) {
      if (gallery[j].seqNum > gallery[i].seqNum || (gallery[j].seqNum == gallery[i].seqNum && strcmp(gallery[j].path, gallery[i].path) > 0)) {
        GalleryItem tmp = gallery[i]; gallery[i] = gallery[j]; gallery[j] = tmp;
      }
    }
  }
}

int countScreenGalleryItems() { int c = 0; for (int i = 0; i < galleryCount; i++) if (gallery[i].type != MEDIA_AUD) c++; return c; }
int screenGalleryPos(int r) { int p = 0; for (int i = 0; i <= r && i < galleryCount; i++) if (gallery[i].type != MEDIA_AUD) p++; return p; }
int firstScreenGalleryIdx() { for (int i = 0; i < galleryCount; i++) if (gallery[i].type != MEDIA_AUD) return i; return -1; }
int stepScreenGalleryIdx(int cur, int dir) {
  if (galleryCount == 0) return -1;
  int idx = cur;
  for (int k = 0; k < galleryCount; k++) { idx = (idx + dir + galleryCount) % galleryCount; if (gallery[idx].type != MEDIA_AUD) return idx; }
  return -1;
}

inline void putLE32(uint8_t *p, uint32_t v) { p[0]=v&0xFF; p[1]=(v>>8)&0xFF; p[2]=(v>>16)&0xFF; p[3]=(v>>24)&0xFF; }
inline void putLE16(uint8_t *p, uint16_t v) { p[0]=v&0xFF; p[1]=(v>>8)&0xFF; }
inline void putFourCC(uint8_t *p, const char *s) { p[0]=s[0]; p[1]=s[1]; p[2]=s[2]; p[3]=s[3]; }
inline uint32_t fourccU32(const char *s) { return (uint32_t)s[0]|((uint32_t)s[1]<<8)|((uint32_t)s[2]<<16)|((uint32_t)s[3]<<24); }

void writeAviHeader(File &f, uint32_t riffPayload, uint32_t moviPayload, uint32_t frames, uint32_t durationMs, uint16_t w, uint16_t h, uint32_t maxVid, uint32_t audioBytesTotal, uint32_t maxAud) {
  uint8_t hdr[324]; memset(hdr, 0, sizeof(hdr));
  uint32_t usPerFrame = (frames > 0 && durationMs > 0) ? (uint32_t)(((uint64_t)durationMs * 1000ULL) / frames) : 66666;
  uint32_t vidRate    = (frames > 0 && durationMs > 0) ? (uint32_t)(((uint64_t)frames * 1000000ULL) / durationMs) : 15000;
  putFourCC(hdr+0,"RIFF"); putLE32(hdr+4,riffPayload); putFourCC(hdr+8,"AVI ");
  putFourCC(hdr+12,"LIST"); putLE32(hdr+16,292); putFourCC(hdr+20,"hdrl");
  putFourCC(hdr+24,"avih"); putLE32(hdr+28,56); putLE32(hdr+32,usPerFrame); putLE32(hdr+36,900000); putLE32(hdr+44,0x10);
  putLE32(hdr+48,frames); putLE32(hdr+56,2); putLE32(hdr+60,maxVid); putLE32(hdr+64,w); putLE32(hdr+68,h);
  putFourCC(hdr+88,"LIST"); putLE32(hdr+92,116); putFourCC(hdr+96,"strl");
  putFourCC(hdr+100,"strh"); putLE32(hdr+104,56); putFourCC(hdr+108,"vids"); putFourCC(hdr+112,"MJPG");
  putLE32(hdr+128,1000); putLE32(hdr+132,vidRate); putLE32(hdr+140,frames); putLE32(hdr+144,maxVid);
  putFourCC(hdr+164,"strf"); putLE32(hdr+168,40); putLE32(hdr+172,40); putLE32(hdr+176,w); putLE32(hdr+180,h);
  putLE16(hdr+184,1); putLE16(hdr+186,24); putFourCC(hdr+188,"MJPG"); putLE32(hdr+192,(uint32_t)w*h*3);
  putFourCC(hdr+212,"LIST"); putLE32(hdr+216,92); putFourCC(hdr+220,"strl");
  putFourCC(hdr+224,"strh"); putLE32(hdr+228,56); putFourCC(hdr+232,"auds"); putLE32(hdr+252,2);
  putLE32(hdr+256,AUDIO_SAMPLE_RATE*2); putLE32(hdr+264,audioBytesTotal/2); putLE32(hdr+268,maxAud); putLE32(hdr+276,2);
  putFourCC(hdr+288,"strf"); putLE32(hdr+292,16); putLE16(hdr+296,1); putLE16(hdr+298,1);
  putLE32(hdr+300,AUDIO_SAMPLE_RATE); putLE32(hdr+304,AUDIO_SAMPLE_RATE*2); putLE16(hdr+308,2); putLE16(hdr+310,16);
  putFourCC(hdr+312,"LIST"); putLE32(hdr+316,moviPayload); putFourCC(hdr+320,"movi");
  f.seek(0); f.write(hdr, sizeof(hdr));
}

void writeWavHeaderBytes(uint8_t *hdr, uint32_t dataBytes) {
  putFourCC(hdr+0,"RIFF"); putLE32(hdr+4,dataBytes+36); putFourCC(hdr+8,"WAVE");
  putFourCC(hdr+12,"fmt "); putLE32(hdr+16,16); putLE16(hdr+20,1); putLE16(hdr+22,1);
  putLE32(hdr+24,AUDIO_SAMPLE_RATE); putLE32(hdr+28,AUDIO_SAMPLE_RATE*2); putLE16(hdr+32,2); putLE16(hdr+34,16);
  putFourCC(hdr+36,"data"); putLE32(hdr+40,dataBytes);
}

void writeAviChunk(const char *fourcc, uint32_t flags, const uint8_t *data, uint32_t len) {
  if (!recFile || len == 0) return;
  uint8_t ch[8]; putFourCC(ch, fourcc); putLE32(ch + 4, len);
  uint32_t relOffset = 4 + moviDataBytes;
  recFile.write(ch, 8); recFile.write(data, len);
  uint32_t padded = len;
  if (len & 1) { uint8_t zero = 0; recFile.write(&zero, 1); padded++; }
  moviDataBytes += 8 + padded;
  if (aviIdx && aviIdxCount < AVI_MAX_INDEX) {
    aviIdx[aviIdxCount].ckid = fourccU32(fourcc); aviIdx[aviIdxCount].flags = flags;
    aviIdx[aviIdxCount].offset = relOffset; aviIdx[aviIdxCount].size = len; aviIdxCount++;
  }
}

void ensureLiveSensorResolution(framesize_t target) {
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;
  s->set_framesize(s, target); s->set_quality(s, JPEG_LIVE_QUALITY);
  uint16_t wantW = (target == FRAMESIZE_QVGA) ? 320 : 640;
  for (int i = 0; i < 3; i++) {
    camera_fb_t *f = esp_camera_fb_get();
    if (!f) break;
    bool ok = (f->width == wantW); esp_camera_fb_return(f);
    if (ok) break;
  }
}

void capturePhoto(camera_fb_t *liveFb = nullptr, bool allowTimer = true) {
  if (recording && !recIsTimelapse) return;
  int waitSec = allowTimer ? ((driveMode == DRIVE_T3S) ? 3 : (driveMode == DRIVE_T5S ? 5 : 0)) : 0;
  for (int t = waitSec; t > 0; t--) {
    digitalWrite(FLASH_PIN, HIGH);
    canvas.fillScreen(COL_BG_DEEP);
    canvas.drawCircle(120, 120, 86, themes[themeIdx].primary);
    canvas.drawCircle(120, 120, 84, themes[themeIdx].secondary);
    char numStr[4]; sprintf(numStr, "%d", t);
    drawNdotCentered(120, 106, numStr, 4, 3, 2, COL_CREAM);
    tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240);
    delay(120); applyFlashPin(false); delay(880);
  }
  uint32_t num = ++highestSeqNum;
  char path[32]; sprintf(path, "/img_%04lu.jpg", num);
  if (photoQualIdx == 1 && liveFb && flashMode != FLASH_AUTO && waitSec == 0) {
    File f = SD.open(path, FILE_WRITE); bool saved = false;
    if (f) { size_t wr = f.write(liveFb->buf, liveFb->len); f.close(); saved = (wr == liveFb->len); }
    if (saved) addGalleryItemToCache(MEDIA_IMG, path, liveFb->len, num);
    char nbuf[16]; sprintf(nbuf, "IMG %04lu", num);
    showToast(saved ? nbuf : "SD ERR", 650); return;
  }
  if (flashMode == FLASH_AUTO || flashMode == FLASH_TORCH) digitalWrite(FLASH_PIN, HIGH);
  sensor_t *s = esp_camera_sensor_get();
  camera_fb_t *fb = nullptr;
  if (photoQualIdx == 1) { if (flashMode == FLASH_AUTO) delay(35); fb = esp_camera_fb_get(); }
  else {
    if (s) { s->set_framesize(s, photoSizes[photoQualIdx]); s->set_quality(s, JPEG_PHOTO_QUALITY); }
    uint16_t targetW = (photoQualIdx == 0) ? 320 : ((photoQualIdx == 2) ? 800 : 1600);
    for (int tries = 0; tries < 5; tries++) {
      fb = esp_camera_fb_get(); if (!fb) break;
      if (fb->width == targetW) break;
      esp_camera_fb_return(fb); fb = nullptr;
    }
  }
  applyFlashPin(false);
  if (fb) {
    File f = SD.open(path, FILE_WRITE); bool saved = false; size_t flen = fb->len;
    if (f) { size_t wr = f.write(fb->buf, flen); f.close(); saved = (wr == flen); }
    if (saved) addGalleryItemToCache(MEDIA_IMG, path, flen, num);
    esp_camera_fb_return(fb);
    char nbuf[16]; sprintf(nbuf, "IMG %04lu", num);
    showToast(saved ? nbuf : "SD ERR", 650);
  }
  if (photoQualIdx != 1) ensureLiveSensorResolution(FRAMESIZE_VGA);
}

void startRecording(bool asTimelapse = false) {
  if (recording) return;
  flushMicBuffer(); uint32_t num = ++highestSeqNum;
  if (!asTimelapse && capMode == CAP_AUDIO) {
    sprintf(recPath, "/aud_%04lu.wav", num);
    recFile = SD.open(recPath, FILE_WRITE); if (!recFile) { showToast("SD ERR"); return; }
    uint8_t wavHdr[44]; writeWavHeaderBytes(wavHdr, 0); recFile.write(wavHdr, 44);
    recIsAudioOnly = true; recIsTimelapse = false; audBytes = 0; recStartMs = millis(); recording = true;
  } else {
    bool useLow = asTimelapse ? (tlQualIdx == 0) : (vidQualIdx == 0);
    if (useLow) { ensureLiveSensorResolution(FRAMESIZE_QVGA); recVidW = 320; recVidH = 240; }
    else { recVidW = 640; recVidH = 480; }
    sprintf(recPath, asTimelapse ? "/tl_%04lu.avi" : "/vid_%04lu.avi", num);
    recFile = SD.open(recPath, FILE_WRITE);
    if (!recFile) { if (useLow) ensureLiveSensorResolution(FRAMESIZE_VGA); showToast("SD ERR"); return; }
    writeAviHeader(recFile, 0, 0, 0, 0, recVidW, recVidH, 0, 0, 0);
    aviIdxCount = 0; vidFrames = 0; audBytes = 0; maxVidChunk = 0; maxAudChunk = 0; moviDataBytes = 0;
    lastVidMs = 0; recStartMs = millis(); recIsAudioOnly = false; recIsTimelapse = asTimelapse; recording = true;
  }
}

void stopRecording() {
  if (!recording) return;
  recording = false;
  uint32_t durMs = recIsTimelapse ? (vidFrames * 67UL) : (millis() - recStartMs), finalSz = 0;
  if (recIsAudioOnly) {
    uint8_t wavHdr[44]; writeWavHeaderBytes(wavHdr, audBytes); recFile.seek(0); recFile.write(wavHdr, 44);
    finalSz = recFile.size(); recFile.close(); addGalleryItemToCache(MEDIA_AUD, recPath, finalSz, extractSeqNum(recPath));
  } else {
    if (aviIdx && aviIdxCount > 0) {
      uint8_t idxHdr[8]; uint32_t idxBytes = aviIdxCount * sizeof(AviIndexEntry);
      putFourCC(idxHdr, "idx1"); putLE32(idxHdr + 4, idxBytes);
      recFile.write(idxHdr, 8); recFile.write((const uint8_t *)aviIdx, idxBytes);
    }
    uint32_t moviPayload = 4 + moviDataBytes, totalIdx = 8 + aviIdxCount * sizeof(AviIndexEntry);
    writeAviHeader(recFile, 4 + 300 + 8 + moviPayload + totalIdx, moviPayload, vidFrames, durMs, recVidW, recVidH, maxVidChunk, audBytes, maxAudChunk);
    finalSz = recFile.size(); recFile.close(); addGalleryItemToCache(MEDIA_VID, recPath, finalSz, extractSeqNum(recPath));
    if (recVidW == 320) ensureLiveSensorResolution(FRAMESIZE_VGA);
  }
  micVuLevel = 0; bool wasTl = recIsTimelapse; recIsTimelapse = false;
  showToast(recIsAudioOnly ? "WAV SAVED" : (wasTl ? "TL SAVED" : "VID SAVED"), 750);
}

void startTimelapse() {
  if (recording || timelapseOn) return;
  timelapseOn = true; tlStartMs = millis(); tlShotCount = 0; lastTlShotMs = 0;
  if (tlSaveAsVideo) startRecording(true);
}

void stopTimelapse() {
  if (!timelapseOn) return;
  timelapseOn = false;
  if (recording && recIsTimelapse) stopRecording(); else showToast("TL STOPPED", 700);
}

void closeGalleryAvi() { if (galleryAviFile) galleryAviFile.close(); galVidFrames = 0; galVidCur = 0; }

void drawGalleryOverlay(int gIdx) {
  if (gIdx < 0 || gIdx >= galleryCount) return;
  const GalleryItem &item = gallery[gIdx];
  const UiTheme &th = themes[themeIdx];
  if (galleryDeleteAsk) {
    canvas.fillRoundRect(28, 84, 184, 72, 14, COL_SURFACE);
    canvas.drawRoundRect(28, 84, 184, 72, 14, th.recCol);
    drawNdotCentered(120, 96, "DELETE?", COL_CREAM, 3, 2, 2);
    drawNdotCentered(120, 128, "B1:YES  B2:NO", th.secondary, 2, 1, 2);
    return;
  }
  char topTxt[20]; snprintf(topTxt, sizeof(topTxt), "%d/%d", screenGalleryPos(gIdx), countScreenGalleryItems());
  drawMicroPill(16, topTxt, COL_CREAM, COL_SURFACE, th.primary, true, th.secondary, true);

  char botTxt[24], numOnly[12] = "";
  const char* numPart = strchr(item.path, '_'); const char* rawF = numPart ? (numPart + 1) : (item.path + 1);
  for (int i = 0; i < 10 && rawF[i] && rawF[i] != '.'; i++) { numOnly[i] = rawF[i]; numOnly[i + 1] = '\0'; }
  bool isTl = strncmp(item.path, "/tl_", 4) == 0;
  const char* tag = (item.type == MEDIA_IMG) ? "IMG" : (isTl ? (galleryVidPlaying ? "TLP" : "PAU") : (galleryVidPlaying ? "VID" : "PAU"));
  uint16_t badgeCol = (item.type == MEDIA_IMG) ? th.secondary : (isTl ? COL_ORANGE : COL_MINT);
  snprintf(botTxt, sizeof(botTxt), "%s %s", tag, numOnly);
  drawMicroPill(224, botTxt, COL_CREAM, COL_SURFACE, COL_BORDER, true, badgeCol, true);
}

bool loadGalleryAviIndex(const char *path) {
  closeGalleryAvi(); galleryAviFile = SD.open(path, FILE_READ);
  if (!galleryAviFile) return false;
  uint8_t b[8]; uint32_t usPerFrame = 66666, moviSz = 0;
  if (galleryAviFile.seek(32) && galleryAviFile.read(b, 4) == 4) usPerFrame = b[0]|(b[1]<<8)|(b[2]<<16)|(b[3]<<24);
  galVidFrameMs = constrain((uint32_t)(usPerFrame / 1000), 40UL, 90UL);
  if (galleryAviFile.seek(316) && galleryAviFile.read(b, 4) == 4) moviSz = b[0]|(b[1]<<8)|(b[2]<<16)|(b[3]<<24);
  uint32_t idxPos = 320 + moviSz;
  if (galleryAviFile.seek(idxPos) && galleryAviFile.read(b, 8) == 8 && memcmp(b, "idx1", 4) == 0) {
    uint32_t idxBytes = b[4]|(b[5]<<8)|(b[6]<<16)|(b[7]<<24);
    uint32_t totalEntries = min((uint32_t)(idxBytes / sizeof(AviIndexEntry)), (uint32_t)AVI_MAX_INDEX);
    size_t readBytes = totalEntries * sizeof(AviIndexEntry);
    if (aviIdx && readBytes > 0 && galleryAviFile.read((uint8_t *)aviIdx, readBytes) == readBytes) {
      uint32_t vidTag = fourccU32("00dc");
      for (uint32_t i = 0; i < totalEntries && galVidFrames < GAL_MAX_VID_FRAMES; i++) {
        if (aviIdx[i].ckid == vidTag && aviIdx[i].size > 0 && aviIdx[i].size <= MEDIA_BUF_SZ) {
          galVidOff[galVidFrames] = 320 + aviIdx[i].offset + 8; galVidSz[galVidFrames] = aviIdx[i].size; galVidFrames++;
        }
      }
    }
  }
  galVidCur = 0; return galVidFrames > 0;
}

void renderGalleryAviFrame() {
  if (!galleryAviFile || galVidFrames == 0 || !mediaBuf) return;
  uint32_t sz = galVidSz[galVidCur], off = galVidOff[galVidCur];
  if (galleryAviFile.seek(off) && galleryAviFile.read(mediaBuf, sz) == sz) {
    decodeJpgToBuffer(mediaBuf, sz, canvas.buffer, 240, 240, false);
    rotateCanvas240(camRot); drawGalleryOverlay(galleryIndex); tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240);
  }
  galVidCur = (galVidCur + 1) % galVidFrames;
}

void displayGalleryItem() {
  closeGalleryAvi(); galleryDeleteAsk = false;
  if (galleryIndex < 0 || galleryIndex >= galleryCount || countScreenGalleryItems() == 0) {
    canvas.fillScreen(COL_BG_DEEP); canvas.drawCircle(120, 120, 117, COL_BORDER);
    drawMicroPill(120, "EMPTY", COL_CREAM, themes[themeIdx].surface, themes[themeIdx].primary, true, themes[themeIdx].recCol, true);
    tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240); return;
  }
  GalleryItem &item = gallery[galleryIndex];
  if (item.type == MEDIA_IMG) {
    decodeSdJpgFast(item.path, galleryFitMode); rotateCanvas240(camRot);
    drawGalleryOverlay(galleryIndex); tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240);
  } else {
    galleryVidPlaying = true; lastGalStepMs = millis();
    if (loadGalleryAviIndex(item.path)) renderGalleryAviFrame();
    else { canvas.fillScreen(COL_BG_DEEP); drawMicroPill(120, "VID ERR", COL_CREAM, themes[themeIdx].surface, themes[themeIdx].recCol, true, themes[themeIdx].recCol, true); tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240); }
  }
}

void stepGalleryAvi() {
  if (!galleryAviFile || !galleryVidPlaying || galleryDeleteAsk || galVidFrames == 0) return;
  if (millis() - lastGalStepMs < galVidFrameMs) return;
  lastGalStepMs = millis(); renderGalleryAviFrame();
}

// ================= COMPACT 16x16 DESIGNER HEX ICONS (3-COLOR, 3x SCALED) =================
struct WatchIcon16 { uint16_t fg[16]; uint16_t acc[16]; };
static const WatchIcon16 WATCH_ICONS[WATCH_MENU_COUNT] = {
  // 0: PHOTO QUAL
  {{0x0000,0x0000,0x03C0,0x07E0,0x7FFE,0x4002,0x43C2,0x4422,0x4812,0x4812,0x4422,0x43C2,0x4002,0x7FFE,0x0000,0x0000},
   {0x0000,0x0000,0x0000,0x3000,0x0000,0x0006,0x0000,0x0180,0x03C0,0x03C0,0x0180,0x0000,0x0000,0x0000,0x0000,0x0000}},
  // 1: VIDEO QUAL
  {{0x0000,0x1F80,0x0400,0x7FF0,0x4012,0x4016,0x43CE,0x424E,0x424E,0x43CE,0x4016,0x4012,0x7FF0,0x0000,0x0000,0x0000},
   {0x0000,0x0000,0x0000,0x0000,0x2000,0x2000,0x0006,0x0186,0x0186,0x0006,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000}},
  // 2: TLAPSE QUAL
  {{0x0000,0x07E0,0x1818,0x2004,0x4002,0x4002,0x8001,0x8001,0x8001,0x8001,0x4002,0x4002,0x2004,0x1818,0x07E0,0x0000},
   {0x0000,0x0000,0x0000,0x0180,0x0180,0x0180,0x0180,0x01E0,0x00F8,0x003C,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000}},
  // 3: TLAPSE SPD
  {{0x0000,0x0000,0x0180,0x07E0,0x1818,0x2004,0x4002,0x4002,0x4002,0x4002,0x4002,0x2004,0x1818,0x07E0,0x0000,0x0000},
   {0x07E0,0x07E0,0x0000,0x000C,0x0008,0x0030,0x0060,0x00C0,0x0180,0x0180,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000}},
  // 4: TLAPSE OUT
  {{0x0000,0x7FFE,0x4002,0x4FF2,0x4812,0x4812,0x4FF2,0x4002,0x7FFE,0x4002,0x4FF2,0x4812,0x4812,0x4FF2,0x4002,0x7FFE},
   {0x0000,0x0000,0x2004,0x2004,0x0000,0x2004,0x2004,0x0000,0x0000,0x2004,0x2004,0x0000,0x2004,0x2004,0x0000,0x0000}},
  // 5: AESTHETIC AE
  {{0x0180,0x0180,0x0000,0x07E0,0x0C30,0x1818,0x1008,0xD00B,0xD00B,0x1008,0x1818,0x0C30,0x07E0,0x0000,0x0180,0x0180},
   {0x0000,0x2004,0x1008,0x0000,0x0000,0x03C0,0x07E0,0x07E0,0x07E0,0x07E0,0x03C0,0x0000,0x0000,0x1008,0x2004,0x0000}},
  // 6: DIGI LOOK
  {{0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x3C3C,0x7E7E,0x7E7E,0x7E7E,0x3C3C,0x0000,0x0000,0x0000},
   {0x0000,0x03C0,0x07E0,0x07E0,0x07E0,0x03C0,0x0000,0x0000,0x3C00,0x7E00,0x7E00,0x7E00,0x3C00,0x0000,0x3FFE,0x0000}},
  // 7: FLASH PIN 43
  {{0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x07F8,0x00F0,0x01E0,0x03C0,0x0780,0x0F00,0x1E00,0x0000},
   {0x0070,0x00E0,0x01C0,0x0380,0x0700,0x0E00,0x1C00,0x3FF0,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000}},
  // 8: DRIVE MODE
  {{0x0000,0x7FC0,0x4040,0x4FE0,0x4820,0x4820,0x4820,0x4820,0x4820,0x4FE0,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},
   {0x0000,0x0000,0x0000,0x0000,0x0000,0x03FC,0x0204,0x0204,0x0204,0x0204,0x0204,0x0204,0x03FC,0x0000,0x0000,0x0000}},
  // 9: REC MODE
  {{0x03C0,0x07E0,0x07E0,0x07E0,0x07E0,0x07E0,0x07E0,0x07E0,0x03C0,0x0000,0x0000,0x0000,0x0180,0x0180,0x07E0,0x0000},
   {0x0000,0x0000,0x0180,0x0000,0x0180,0x0000,0x2184,0x2004,0x2004,0x1008,0x0FF0,0x03C0,0x0000,0x0000,0x0000,0x0000}},
  // 10: CENTER +
  {{0x0000,0x0000,0x07E0,0x1818,0x2004,0x2004,0x4002,0x4002,0x4002,0x4002,0x2004,0x2004,0x1818,0x07E0,0x0000,0x0000},
   {0x0180,0x0180,0x0180,0x0000,0x0000,0x0000,0x0180,0xE7E7,0xE7E7,0x0180,0x0000,0x0000,0x0000,0x0180,0x0180,0x0180}},
  // 11: OS THEME
  {{0x0000,0x003C,0x007E,0x007E,0x007E,0x003C,0x0000,0x0000,0x3C00,0x7E00,0x7E00,0x7E00,0x3C00,0x0000,0x0000,0x0000},
   {0x0000,0x3C00,0x7E00,0x7E00,0x7E00,0x3C00,0x0000,0x0000,0x003C,0x007E,0x007E,0x007E,0x003C,0x0000,0x3FFE,0x0000}},
  // 12: SCREEN ROT
  {{0x0000,0x0FF0,0x1818,0x300C,0x6000,0x6000,0x6000,0x6000,0x6000,0x6000,0x300C,0x1818,0x0FF0,0x0000,0x0000,0x0000},
   {0x0000,0x0000,0x0000,0x0000,0x001E,0x003F,0x001E,0x000C,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000}},
  // 13: CAM ANGLE
  {{0x0000,0x1FF8,0x1008,0x13C8,0x1428,0x1428,0x13C8,0x1008,0x1FF8,0x0000,0x0000,0x0000,0x3FFC,0x0000,0x0000,0x0000},
   {0x0000,0x0000,0x0000,0x0000,0x0180,0x0180,0x0000,0x0000,0x0000,0x0000,0x4002,0xE007,0x0000,0x0000,0x0000,0x0000}},
  // 14: CAM MIRROR
  {{0x0000,0x0000,0x0000,0x0400,0x0C00,0x1C00,0x3C00,0x7C00,0x7C00,0x3C00,0x1C00,0x0C00,0x0400,0x0000,0x0000,0x0000},
   {0x0180,0x0180,0x0180,0x01A0,0x01B0,0x0198,0x018C,0x0186,0x0186,0x018C,0x0198,0x01B0,0x01A0,0x0180,0x0180,0x0180}},
  // 15: CAM V-FLIP
  {{0x0000,0x0180,0x03C0,0x07E0,0x0FF0,0x1FF8,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000},
   {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0xFFFF,0xFFFF,0x0000,0x1FF8,0x0C30,0x0660,0x03C0,0x0180,0x0000}},
  // 16: WIFI AP
  {{0x0000,0x0000,0x0FF0,0x381C,0x6006,0x0000,0x07E0,0x1818,0x2004,0x0000,0x0180,0x03C0,0x03C0,0x0180,0x0000,0x0000},
   {0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x07E0,0x1818,0x0000,0x0000,0x0180,0x03C0,0x03C0,0x0180,0x0000,0x0000}},
  // 17: EXIT MENU
  {{0x0000,0x0FF8,0x0808,0x0808,0x0808,0x0808,0x0808,0x0808,0x0808,0x0808,0x0808,0x0808,0x0808,0x0FF8,0x0000,0x0000},
   {0x0000,0x0000,0x0000,0x0000,0x0000,0x1000,0x3000,0x7FC0,0x7FC0,0x3000,0x1000,0x0000,0x0000,0x0000,0x0000,0x0000}}
};

void drawWatchPixelIcon(int idx, int cx, int cy, uint16_t pri, uint16_t sec) {
  if (idx < 0 || idx >= WATCH_MENU_COUNT) return;
  const uint16_t *fg = WATCH_ICONS[idx].fg, *acc = WATCH_ICONS[idx].acc;
  int x0 = cx - 24, y0 = cy - 24;
  for (int r = 0; r < 16; r++) {
    int py = y0 + r * 3;
    if (py < 30 || py > 132) continue;
    uint16_t fr = fg[r], ar = acc[r];
    for (int c = 0; c < 16; c++) {
      uint16_t m = (uint16_t)(0x8000 >> c);
      bool inF = (fr & m) != 0, inA = (ar & m) != 0;
      if (!inF && !inA) continue;
      int px = x0 + c * 3;
      if (px < 30 || px > 207) continue;
      canvas.fillRect(px, py, 3, 3, (inF && inA) ? sec : (inA ? pri : COL_CREAM));
    }
  }
}

void getMenuItemText(int idx, char *title, char *val) {
  switch (idx) {
    case 0: strcpy(title,"PHOTO QUAL"); strcpy(val,photoQualNames[photoQualIdx]); break;
    case 1: strcpy(title,"VIDEO QUAL"); strcpy(val,vidQualNames[vidQualIdx]); break;
    case 2: strcpy(title,"TLAPSE QUAL"); strcpy(val,tlQualNames[tlQualIdx]); break;
    case 3: strcpy(title,"TLAPSE SPD"); sprintf(val,"%u SEC",tlIntervalsSec[tlIntervalIdx]); break;
    case 4: strcpy(title,"TLAPSE OUT"); strcpy(val,tlSaveAsVideo?"AVI VID":"JPG PIC"); break;
    case 5: strcpy(title,"AESTHETIC"); strcpy(val,aeMoodNames[aeMoodIdx]); break;
    case 6: strcpy(title,"DIGI LOOK"); strcpy(val,presetLabels[digiPreset]); break;
    case 7: strcpy(title,"FLASH P43"); strcpy(val,flashMode==FLASH_OFF?"OFF":(flashMode==FLASH_AUTO?"AUTO":"TORCH")); break;
    case 8: strcpy(title,"DRIVE MODE"); strcpy(val,driveLabels[driveMode]); break;
    case 9: strcpy(title,"REC MODE"); strcpy(val,capMode==CAP_VIDEO?"VID+MIC":"VOICE"); break;
    case 10: strcpy(title,"CENTER +"); strcpy(val,centerCross?"ON":"OFF"); break;
    case 11: strcpy(title,"OS THEME"); strcpy(val,themes[themeIdx].name); break;
    case 12: strcpy(title,"SCREEN ROT"); strcpy(val,rotLabels[uiRot]); break;
    case 13: strcpy(title,"CAM ANGLE"); strcpy(val,rotLabels[camRot]); break;
    case 14: strcpy(title,"CAM MIRROR"); strcpy(val,camHFlip?"ON":"OFF"); break;
    case 15: strcpy(title,"CAM V-FLIP"); strcpy(val,camVFlip?"ON":"OFF"); break;
    case 16: strcpy(title,"WIFI AP"); strcpy(val,wifiEnabled?"ON":"OFF"); break;
    case 17: strcpy(title,"EXIT MENU"); strcpy(val,"HOLD B4 >"); break;
  }
}

void drawWatchDialTicks(int activeStep36, uint16_t pri, uint16_t sec) {
  for (int a = 0; a < 36; a++) {
    float rad = (a * 10.0f - 90.0f) * 0.0174533f;
    int tx = 120 + (int)(cosf(rad) * 114.0f), ty = 120 + (int)(sinf(rad) * 114.0f);
    if (a <= activeStep36) canvas.fillCircle(tx, ty, (a % 3 == 0) ? 2 : 1, (a % 6 == 0) ? sec : pri);
    else canvas.drawPixel(tx, ty, (a % 3 == 0) ? COL_MUTED : COL_BORDER);
  }
}

void drawWatchMedallionAt(int idx, int cx, bool pulseSelect) {
  if (cx < 20 || cx > 220) return;
  const UiTheme &th = themes[themeIdx];
  bool isExit = (idx == WATCH_MENU_COUNT - 1);
  uint16_t ringCol = isExit ? th.recCol : th.primary;
  canvas.fillCircle(cx, 86, 40, th.surface);
  canvas.drawCircle(cx, 86, 40, ringCol);
  canvas.drawCircle(cx, 86, 37, pulseSelect ? COL_CREAM : COL_BORDER);
  drawWatchPixelIcon(idx, cx, 86, ringCol, th.secondary);
}

void renderWatchMenuFrame(int idx, bool pulseSelect) {
  const UiTheme &th = themes[themeIdx];
  bool isExit = (idx == WATCH_MENU_COUNT - 1);
  uint16_t ringCol = isExit ? th.recCol : th.primary;
  canvas.fillScreen(COL_BG_DEEP);
  drawWatchDialTicks(((idx + 1) * 36) / WATCH_MENU_COUNT, ringCol, th.secondary);

  char hdr[16]; snprintf(hdr, sizeof(hdr), "%02d/%02d", idx + 1, WATCH_MENU_COUNT);
  drawNdotCentered(120, 17, hdr, 2, 1, 2, COL_CREAM);

  canvas.fillCircle(24, 86, 12, th.surface); canvas.drawCircle(24, 86, 12, COL_BORDER); drawNdotText(21, 83, "<", 1, 1, 1, COL_MUTED);
  canvas.fillCircle(216, 86, 12, th.surface); canvas.drawCircle(216, 86, 12, COL_BORDER); drawNdotText(214, 83, ">", 1, 1, 1, COL_MUTED);

  drawWatchMedallionAt(idx, 120, pulseSelect);
  char title[24], val[20]; getMenuItemText(idx, title, val);
  drawNdotCentered(120, 136, title, 2, 1, 2, COL_CREAM);

  int vw = measureNdotWidth(val, 2, 1, 2), pw = max(84, vw + 26), px = 120 - pw / 2, py = 156;
  uint16_t pillFill = pulseSelect ? ringCol : (isExit ? 0x2800 : COL_CREAM);
  uint16_t pillTxt  = pulseSelect ? COL_BG_DEEP : (isExit ? COL_CREAM : COL_BG_DEEP);
  canvas.fillRoundRect(px, py, pw, 22, 11, pillFill);
  if (isExit && !pulseSelect) canvas.drawRoundRect(px, py, pw, 22, 11, ringCol);
  canvas.fillCircle(px + 11, py + 11, 3, pulseSelect ? COL_BG_DEEP : (isExit ? th.recCol : ringCol));
  drawNdotText(px + 19 + (pw - 26 - vw) / 2, py + 5, val, 2, 1, 2, pillTxt);
  drawNdotCentered(120, 198, "B3:NEXT  B4:OK", 1, 1, 1, COL_MUTED);
  tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240);
}

void animateWatchMenuCarousel(int oldIdx, int newIdx, int dir) {
  const UiTheme &th = themes[themeIdx];
  const int shifts[5] = {18, 46, 76, 100, 114};
  int oldT = ((oldIdx + 1) * 36) / WATCH_MENU_COUNT, newT = ((newIdx + 1) * 36) / WATCH_MENU_COUNT;
  for (int f = 0; f < 5; f++) {
    int p = shifts[f], oldCx = 120 - dir * p, newCx = 120 + dir * (120 - p);
    canvas.fillScreen(COL_BG_DEEP);
    drawWatchDialTicks(oldT + ((newT - oldT) * (f + 1)) / 5, th.primary, th.secondary);
    drawWatchMedallionAt(oldIdx, oldCx, false);
    drawWatchMedallionAt(newIdx, newCx, false);
    int showIdx = (p > 60) ? newIdx : oldIdx, textCx = (p > 60) ? newCx : oldCx;
    char title[24], val[20]; getMenuItemText(showIdx, title, val);
    drawNdotCentered(textCx, 136, title, 2, 1, 2, COL_CREAM);
    char hdr[16]; snprintf(hdr, sizeof(hdr), "%02d/%02d", showIdx + 1, WATCH_MENU_COUNT);
    drawNdotCentered(120, 17, hdr, 2, 1, 2, COL_CREAM);
    tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240);
  }
  renderWatchMenuFrame(newIdx, false);
}

void animateWatchMenuOpen(int idx) {
  const UiTheme &th = themes[themeIdx];
  for (int r = 14; r <= 38; r += 12) {
    canvas.fillScreen(COL_BG_DEEP); canvas.fillCircle(120, 86, r, th.surface); canvas.drawCircle(120, 86, r, th.primary);
    tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240);
  }
  renderWatchMenuFrame(idx, false);
}

void drawLiveHud(bool audioOnlyScreen) {
  const UiTheme &th = themes[themeIdx];
  if (audioOnlyScreen) {
    canvas.fillScreen(COL_BG_DEEP);
    canvas.drawCircle(120, 120, 54, recording ? th.recCol : th.primary);
    canvas.drawCircle(120, 120, 48, COL_BORDER);
    canvas.fillCircle(120, 120, 10, recording ? th.recCol : th.secondary);
    drawMicroPill(188, "VOICE MEMO", COL_CREAM, th.surface, th.primary, true, th.secondary, true);
  }
  canvas.drawFastHLine(40,40,8,COL_BORDER); canvas.drawFastVLine(40,40,8,COL_BORDER);
  canvas.drawFastHLine(192,40,8,COL_BORDER); canvas.drawFastVLine(199,40,8,COL_BORDER);
  canvas.drawFastHLine(40,199,8,COL_BORDER); canvas.drawFastVLine(40,192,8,COL_BORDER);
  canvas.drawFastHLine(192,199,8,COL_BORDER); canvas.drawFastVLine(199,192,8,COL_BORDER);

  if (centerCross && !audioOnlyScreen) {
    uint16_t rc = (aeMoodIdx == 1) ? th.secondary : (aeMoodIdx == 2 ? COL_MUTED : COL_CREAM);
    canvas.drawFastHLine(112,120,5,rc); canvas.drawFastHLine(124,120,5,rc);
    canvas.drawFastVLine(120,112,5,rc); canvas.drawFastVLine(120,124,5,rc);
    canvas.drawPixel(120, 120, th.primary);
  }
  if (timelapseOn) {
    char tlStr[20]; snprintf(tlStr, sizeof(tlStr), "TL %lu %uS", tlShotCount, tlIntervalsSec[tlIntervalIdx]);
    drawMicroPill(16, tlStr, COL_CREAM, th.surface, th.secondary, true, th.recCol, true);
  } else if (recording) {
    uint32_t s = (millis() - recStartMs) / 1000;
    char rStr[12]; snprintf(rStr, sizeof(rStr), "%02lu:%02lu", s / 60, s % 60);
    int tw = measureNdotWidth(rStr, 1, 1, 1), pw = tw + 38, px = 120 - pw / 2;
    canvas.fillRoundRect(px, 9, pw, 15, 7, th.surface); canvas.drawRoundRect(px, 9, pw, 15, 7, th.recCol);
    if ((millis() / 400) % 2 == 0) canvas.fillCircle(px + 8, 16, 2, th.recCol);
    drawNdotText(px + 14, 13, rStr, 1, 1, 1, COL_CREAM);
    int bars = (micVuLevel * 4 + 24) / 100;
    for (int b = 0; b < 4; b++) { int bh = 2 + b * 2; canvas.fillRect(px + 18 + tw + b * 4, 20 - bh, 2, bh, (b < bars) ? ((b == 3) ? th.recCol : th.secondary) : COL_BORDER); }
  } else {
    char topStr[20];
    const char* fl = (flashMode == FLASH_OFF) ? "F0" : (flashMode == FLASH_AUTO ? "FA" : "F1");
    const char* ae = (aeMoodIdx == 0) ? "AE" : (aeMoodIdx == 1 ? "HI" : "LO");
    snprintf(topStr, sizeof(topStr), "%s %s %s", driveLabels[driveMode], ae, fl);
    drawMicroPill(16, topStr, COL_CREAM, th.surface, COL_BORDER, true, wifiEnabled ? COL_MINT : COL_BORDER, true);
  }
  char botStr[22]; snprintf(botStr, sizeof(botStr), "%s %s", presetLabels[digiPreset], photoQualShort[photoQualIdx]);
  drawMicroPill(224, botStr, COL_CREAM, th.surface, COL_BORDER, true, th.secondary, true);

  if (millis() < toastUntilMs && toastMsg[0] != '\0') {
    int tw = measureNdotWidth(toastMsg, 2, 1, 2), pw = max(76, tw + 28), px = 120 - pw / 2;
    canvas.fillRoundRect(px, 108, pw, 24, 12, COL_BG_DEEP); canvas.drawRoundRect(px, 108, pw, 24, 12, th.primary);
    canvas.fillCircle(px + 11, 120, 3, th.secondary);
    drawNdotText(px + 19 + (pw - 26 - tw) / 2, 114, toastMsg, 2, 1, 2, COL_CREAM);
  }
}
// ================= WI-FI, WEBAPP, SETUP & MAIN LOOP =================
void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) Serial.println("[WIFI] Phone connected");
  else if (event == ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED) Serial.printf("[WIFI] Phone IP: %s\n", IPAddress(info.wifi_ap_staipassigned.ip.addr).toString().c_str());
}

String generateRandomToken() {
  char buf[17]; sprintf(buf, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  return String(buf);
}

void sendCorsHeaders() {
  if (server.hasHeader("Origin")) { server.sendHeader("Access-Control-Allow-Origin", server.header("Origin")); server.sendHeader("Vary", "Origin"); }
  else server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Credentials", "true");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type, X-Cam-Token");
  server.sendHeader("Access-Control-Allow-Private-Network", "true");
  server.sendHeader("Connection", "close");
}

bool isAuthorized() {
  if (sessionToken.isEmpty()) return false;
  if (server.hasHeader("X-Cam-Token") && server.header("X-Cam-Token") == sessionToken) return true;
  if (server.hasArg("sid") && server.arg("sid") == sessionToken) return true;
  if (server.hasHeader("Cookie") && server.header("Cookie").indexOf("XCAM_SID=" + sessionToken) >= 0) return true;
  return false;
}

bool sanitizePath(String p, String &out) {
  p.trim(); if (!p.startsWith("/")) p = "/" + p;
  if (p.indexOf("..") >= 0 || p.length() < 2 || p.length() > 35) return false;
  out = p; return true;
}

void startHotspot() {
  wifiIsSta = false;
  if (strlen(PHONE_SSID) > 0) {
    WiFi.mode(WIFI_STA); WiFi.setSleep(false); WiFi.begin(PHONE_SSID, PHONE_PASS);
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 6000) delay(250);
    if (WiFi.status() == WL_CONNECTED) {
      wifiIsSta = true; activeWifiIp = WiFi.localIP().toString(); WiFi.setTxPower(WIFI_POWER_15dBm);
      if (sessionToken.isEmpty()) sessionToken = generateRandomToken();
      wifiEnabled = true; return;
    }
  }
  WiFi.mode(WIFI_AP); WiFi.setSleep(false);
  WiFi.softAPConfig(AP_IP, AP_IP, IPAddress(255, 255, 255, 0));
  bool apOk = WiFi.softAP(AP_SSID, AP_PASS, 1, 0, 4); WiFi.setTxPower(WIFI_POWER_15dBm);
  activeWifiIp = WiFi.softAPIP().toString();
  if (sessionToken.isEmpty()) sessionToken = generateRandomToken();
  wifiEnabled = apOk;
}

void stopHotspot() { WiFi.softAPdisconnect(true); WiFi.disconnect(true); WiFi.mode(WIFI_OFF); wifiEnabled = false; }

const char WEBAPP_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1"><title>XIAO CAM</title>
<style>:root{--bg:#FFFDF5;--yel:#FFE500;--red:#FF4D4D;--mint:#4ADE80;--sky:#38BDF8;--lil:#C084FC;--bd:3px solid #000}*{box-sizing:border-box;font-family:system-ui,sans-serif}body{margin:0;padding:12px;max-width:700px;margin:auto;background:var(--bg);background-image:radial-gradient(#000 1px,transparent 1px);background-size:18px 18px}.c{background:#fff;border:var(--bd);border-radius:10px;box-shadow:5px 5px 0 #000;padding:14px;margin-bottom:14px}.y{background:var(--yel)}.s{background:var(--sky)}h1{font-size:18px;font-weight:900;margin:0;display:flex;justify-content:space-between;align-items:center}.t{font-size:11px;font-weight:900;background:var(--mint);border:2px solid #000;box-shadow:2px 2px 0 #000;padding:3px 8px;border-radius:6px}label{display:block;font-size:11px;font-weight:900;margin:0 0 4px}input,select,button{width:100%;padding:10px 8px;border:var(--bd);border-radius:8px;font-size:13px;font-weight:800;background:#fff;box-shadow:3px 3px 0 #000}button:active{transform:translate(2px,2px);box-shadow:1px 1px 0 #000}.r2{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:10px}.r4{display:grid;grid-template-columns:repeat(4,1fr);gap:6px}.fb{border:var(--bd);border-radius:8px;background:#000;overflow:hidden;position:relative}#li,.mp{width:100%;aspect-ratio:4/3;object-fit:contain;display:block}.st{position:absolute;top:8px;left:8px;background:var(--mint);border:2px solid #000;padding:2px 8px;font-size:11px;font-weight:900;border-radius:6px}.tb{display:grid;grid-template-columns:1fr 1fr .65fr;gap:8px;margin-top:10px}.tb button.a,.r4 button.a{background:var(--yel)}.h{display:none}</style></head><body>
<div id="lv" class="c y" style="margin-top:20px"><h1>XIAO CAM <span class="t" style="background:var(--red);color:#fff">LOCKED</span></h1><p style="font-size:13px;font-weight:700">Enter Camera PIN</p><input id="pi" type="password" placeholder="Default: 2026"><div style="height:10px"></div><button style="background:var(--mint)" onclick="lg()">UNLOCK</button><p id="le" style="color:#b91c1c;font-weight:900"></p></div>
<div id="av" class="h"><div class="c y" style="padding:12px"><h1>XIAO CAM <span id="si" class="t">SD..</span></h1><div class="tb"><button id="tlb" class="a" onclick="st('live')">CAMERA</button><button id="tgb" onclick="st('gal')">GALLERY</button><button style="background:#000;color:#fff" onclick="lo()">LOCK</button></div></div>
<div id="lt" class="c"><div class="fb"><img id="li"><span id="lb" class="st">LIVE</span></div><div class="r2"><button style="background:var(--yel)" onclick="cm('shoot')">SHOOT</button><button id="rb" style="background:var(--red);color:#fff" onclick="cm('rec')">REC VID</button></div><div class="r2"><button id="tb" style="background:var(--sky)" onclick="cm('tl')">TIME-LAPSE</button><button style="background:var(--lil)" onclick="cm('wav')">VOICE</button></div><div class="r2"><div><label>LOOK</label><select id="ps" onchange="cm('preset',this.value)"><option value="0">STD</option><option value="1">CANON</option><option value="2">SONY</option><option value="3">KODAK</option><option value="4">RETRO</option><option value="5">MONO</option></select></div><div><label>AESTHETIC</label><select id="as" onchange="cm('aeMood',this.value)"><option value="0">AUTO</option><option value="1">BRIGHT+</option><option value="2">MOODY-</option></select></div></div><div class="r2"><div><label>PHOTO</label><select id="pq" onchange="cm('pQual',this.value)"><option value="0">LOW 320</option><option value="1">FAST VGA</option><option value="2">SVGA</option><option value="3">2MP</option></select></div><div><label>VIDEO</label><select id="vq" onchange="cm('vQual',this.value)"><option value="0">LOW 320</option><option value="1">HIGH VGA</option></select></div></div><div class="r2"><div><label>FLASH</label><select id="fs" onchange="cm('flash',this.value)"><option value="0">OFF</option><option value="1">AUTO</option><option value="2">TORCH</option></select></div><div><label>TL SPEED</label><select id="ti" onchange="cm('tlInt',this.value)"><option value="0">1S</option><option value="1">2S</option><option value="2">5S</option><option value="3">10S</option><option value="4">30S</option></select></div></div></div>
<div id="gt" class="h"><div class="c s" style="padding:10px"><div class="r4"><button id="fAll" class="a" onclick="sf('all')">ALL</button><button id="fImg" onclick="sf('img')">IMG</button><button id="fVid" onclick="sf('vid')">VID</button><button id="fAud" onclick="sf('aud')">AUD</button></div><button style="background:var(--yel);margin-top:8px" onclick="lgal()">REFRESH</button></div><div id="gl"></div></div></div>
<script>
let au=false,tk='',ct='live',mf='all',ai=[],ltm=null,bc=false,at={};
async function ap(u,o={},m=4500){const a=new AbortController(),t=setTimeout(()=>a.abort(),m);o.credentials='include';o.signal=a.signal;o.headers=Object.assign({},o.headers||{},tk?{'X-Cam-Token':tk}:{});try{const r=await fetch(u,o);clearTimeout(t);if(r.status===401){au=false;tk='';sl();throw new Error('401');}return r;}catch(e){clearTimeout(t);throw e;}}
function sl(){lv.classList.remove('h');av.classList.add('h');if(ltm)clearTimeout(ltm);}
function sa(){lv.classList.add('h');av.classList.remove('h');pst();plv();}
async function lg(){const r=await fetch('/api/login',{method:'POST',credentials:'include',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'pin='+encodeURIComponent(pi.value)});if(r.ok){tk=(await r.json()).token||'';au=true;le.textContent='';sa();}else le.textContent='WRONG PIN';}
async function lo(){await fetch('/api/logout',{method:'POST',credentials:'include',headers:tk?{'X-Cam-Token':tk}:{}});tk='';sl();}
function st(t){ct=t;lt.classList.toggle('h',t!=='live');gt.classList.toggle('h',t!=='gal');tlb.className=t==='live'?'a':'';tgb.className=t==='gal'?'a':'';if(t==='gal'){if(ltm)clearTimeout(ltm);lgal();}else{pst();plv();}}
async function pst(){if(!au)return;try{const d=await(await ap('/api/status')).json();si.textContent=d.sdFreeMB+'MB ('+d.totalFiles+')';ps.value=d.preset;as.value=d.aeMood;pq.value=d.pQual;vq.value=d.vQual;fs.value=d.flash;ti.value=d.tlInt;rb.textContent=d.recording?'STOP':'REC VID';tb.textContent=d.timelapse?'STOP TL('+d.tlShots+')':'TIME-LAPSE';lb.textContent=d.timelapse?'TLAPSE':(d.recording?'REC':'LIVE');lb.style.background=(d.recording||d.timelapse)?'var(--red)':'var(--mint)';lb.style.color=(d.recording||d.timelapse)?'#fff':'#000';}catch(e){}}
async function plv(){if(!au||ct!=='live')return;if(!bc){try{const r=await ap('/api/preview.jpg?sid='+encodeURIComponent(tk)+'&t='+Date.now(),{},2500);if(r.ok){const u=URL.createObjectURL(await r.blob());li.onload=()=>{if(li.dataset.o)URL.revokeObjectURL(li.dataset.o);li.dataset.o=u;};li.src=u;}}catch(e){}}if(ct==='live')ltm=setTimeout(plv,200);}
async function cm(c,v=''){bc=true;try{await ap('/api/control?c='+encodeURIComponent(c)+'&v='+encodeURIComponent(v),{method:'POST'});}catch(e){}bc=false;pst();}
function sf(f){mf=f;['All','Img','Vid','Aud'].forEach(k=>document.getElementById('f'+k).className=(f===k.toLowerCase()?'a':''));rg();}
async function lgal(){gl.innerHTML='<div class="c"><b>LOADING...</b></div>';try{ai=await(await ap('/api/list',{},7000)).json();rg();}catch(e){gl.innerHTML='<div class="c" style="background:var(--red);color:#fff"><b>ERR:'+e.message+'</b></div>';}}
function rg(){const l=ai.filter(x=>mf==='all'||x.type===mf);if(!l.length){gl.innerHTML='<div class="c"><b>NO FILES</b></div>';return;}const q=tk?'&sid='+encodeURIComponent(tk):'';gl.innerHTML=l.slice(0,150).map((it,i)=>{const b=it.type==='img'?`<div class="fb"><img class="mp" loading="lazy" src="/api/file?f=${encodeURIComponent(it.path)}${q}"></div>`:(it.type==='aud'?`<audio controls style="width:100%" src="/api/file?f=${encodeURIComponent(it.path)}${q}"></audio>`:`<div class="fb"><img id="vi_${i}" class="mp" src="/api/avi_frame?f=${encodeURIComponent(it.path)}&i=0${q}"></div><audio id="va_${i}" controls style="width:100%" onplay="pa(${i},'${it.path}')" onpause="sa2(${i})" onended="sa2(${i})" src="/api/avi_wav?f=${encodeURIComponent(it.path)}${q}"></audio>`);return `<div class="c"><div style="display:flex;justify-content:space-between;font-weight:900;font-size:13px;margin-bottom:8px"><span class="t">${it.path.slice(1)}</span><span>${(it.size/1024).toFixed(1)}KB</span></div>${b}<div class="r2"><a href="/api/download?f=${encodeURIComponent(it.path)}${q}" download style="text-decoration:none"><button type="button" style="background:var(--mint)">SAVE</button></a><button style="background:var(--red);color:#fff" onclick="df('${it.path}')">DEL</button></div></div>`;}).join('');}
async function pa(i,p){sa2(i);const n=await(await ap('/api/avi_info?f='+encodeURIComponent(p))).json(),a=document.getElementById('va_'+i),m=document.getElementById('vi_'+i);if(!n.frames||!a)return;const q=tk?'&sid='+encodeURIComponent(tk):'';let o=true;at[i]=()=>{o=false;};function s(){if(!o||a.paused)return;const d=Math.max(.1,n.durationMs/1000);m.src='/api/avi_frame?f='+encodeURIComponent(p)+'&i='+Math.min(n.frames-1,Math.floor((a.currentTime/d)*n.frames))+q+'&t='+Date.now();setTimeout(s,Math.max(50,Math.floor(n.durationMs/n.frames)));}s();}
function sa2(i){if(at[i]){at[i]();delete at[i];}}
async function df(p){if(!confirm('Delete '+p+'?'))return;await ap('/api/delete?f='+encodeURIComponent(p),{method:'POST'});lgal();pst();}
ap('/api/status').then(()=>{au=true;sa();}).catch(()=>{});
</script></body></html>
)rawliteral";

void setupWebServer() {
  const char *headerkeys[] = {"Cookie", "Origin", "X-Cam-Token"};
  server.collectHeaders(headerkeys, 3);
  server.onNotFound([]() { sendCorsHeaders(); if (server.method() == HTTP_OPTIONS) { server.send(204); return; } server.send(404, "text/plain", "Not Found"); });
  server.on("/favicon.ico", HTTP_GET, []() { sendCorsHeaders(); server.send(204, "text/plain", ""); });
  server.on("/api/ping", HTTP_GET, []() { sendCorsHeaders(); server.send(200, "application/json", "{\"ok\":true,\"name\":\"XIAO-CAM-PRO\"}"); });
  server.on("/", HTTP_GET, []() {
    sendCorsHeaders(); server.sendHeader("X-Content-Type-Options", "nosniff");
    if (sdReady && SD.exists("/webapp.html")) { File f = SD.open("/webapp.html", FILE_READ); if (f) { server.streamFile(f, "text/html"); f.close(); return; } }
    server.send_P(200, "text/html", WEBAPP_HTML);
  });
  server.on("/api/login", HTTP_POST, []() {
    sendCorsHeaders();
    if (server.arg("pin") == WEB_PIN) {
      if (sessionToken.isEmpty()) sessionToken = generateRandomToken();
      server.sendHeader("Set-Cookie", "XCAM_SID=" + sessionToken + "; Path=/; HttpOnly; SameSite=Lax; Max-Age=86400");
      server.send(200, "application/json", "{\"ok\":true,\"token\":\"" + sessionToken + "\"}");
    } else server.send(401, "application/json", "{\"ok\":false}");
  });
  server.on("/api/logout", HTTP_POST, []() { sendCorsHeaders(); sessionToken = generateRandomToken(); server.sendHeader("Set-Cookie", "XCAM_SID=0; Path=/; Max-Age=0"); server.send(200, "application/json", "{\"ok\":true}"); });
  server.on("/api/status", HTTP_GET, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    uint64_t freeMB = sdReady ? (SD.totalBytes() - SD.usedBytes()) / (1024ULL * 1024ULL) : 0;
    char json[280];
    snprintf(json, sizeof(json), "{\"sdFreeMB\":%llu,\"totalFiles\":%d,\"preset\":%d,\"aeMood\":%d,\"pQual\":%d,\"vQual\":%d,\"tlQual\":%d,\"tlInt\":%d,\"flash\":%d,\"drive\":%d,\"recording\":%s,\"timelapse\":%s,\"tlShots\":%lu}",
      freeMB, galleryCount, digiPreset, aeMoodIdx, photoQualIdx, vidQualIdx, tlQualIdx, tlIntervalIdx, (int)flashMode, (int)driveMode, recording?"true":"false", timelapseOn?"true":"false", tlShotCount);
    server.send(200, "application/json", json);
  });
  server.on("/api/preview.jpg", HTTP_GET, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    if (!webPreviewJpg || webPreviewLen == 0) { server.send(503, "text/plain", "No frame"); return; }
    server.sendHeader("Cache-Control", "no-store"); server.send_P(200, "image/jpeg", (const char *)webPreviewJpg, webPreviewLen);
  });
  server.on("/api/control", HTTP_POST, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    String c = server.arg("c"), v = server.arg("v");
    if (c == "shoot") { if (mode != MODE_LIVE) mode = MODE_LIVE; capturePhoto(nullptr, true); }
    else if (c == "rec") { capMode = CAP_VIDEO; if (!recording) startRecording(false); else stopRecording(); }
    else if (c == "wav") { capMode = CAP_AUDIO; if (!recording) startRecording(false); else stopRecording(); }
    else if (c == "tl") { if (!timelapseOn) startTimelapse(); else stopTimelapse(); }
    else if (c == "preset") { digiPreset = constrain(v.toInt(), 0, 5); applyCameraSensorSettings(); saveSettings(); }
    else if (c == "aeMood") { aeMoodIdx = constrain(v.toInt(), 0, 2); applyCameraSensorSettings(); saveSettings(); }
    else if (c == "pQual") { photoQualIdx = constrain(v.toInt(), 0, 3); saveSettings(); }
    else if (c == "vQual") { vidQualIdx = constrain(v.toInt(), 0, 1); saveSettings(); }
    else if (c == "tlQual") { tlQualIdx = constrain(v.toInt(), 0, 1); saveSettings(); }
    else if (c == "tlInt") { tlIntervalIdx = constrain(v.toInt(), 0, 4); saveSettings(); }
    else if (c == "flash") { flashMode = (FlashMode)constrain(v.toInt(), 0, 2); applyFlashPin(false); saveSettings(); }
    else if (c == "drive") { driveMode = (DriveMode)constrain(v.toInt(), 0, 3); saveSettings(); }
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/list", HTTP_GET, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    server.setContentLength(CONTENT_LENGTH_UNKNOWN); server.send(200, "application/json", ""); server.sendContent("[");
    int limit = min(galleryCount, 300); String chunk = ""; chunk.reserve(1024);
    for (int i = 0; i < limit; i++) {
      if (i > 0) chunk += ",";
      const char *t = (gallery[i].type == MEDIA_IMG) ? "img" : (gallery[i].type == MEDIA_VID ? "vid" : "aud");
      chunk += "{\"type\":\""; chunk += t; chunk += "\",\"path\":\""; chunk += gallery[i].path; chunk += "\",\"size\":"; chunk += String(gallery[i].sizeBytes); chunk += "}";
      if (chunk.length() >= 800) { server.sendContent(chunk); chunk = ""; }
    }
    if (chunk.length() > 0) server.sendContent(chunk);
    server.sendContent("]"); server.sendContent("");
  });
  server.on("/api/file", HTTP_GET, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    String p; if (!sanitizePath(server.arg("f"), p) || !SD.exists(p)) { server.send(404, "text/plain", "Not found"); return; }
    File f = SD.open(p, FILE_READ);
    server.streamFile(f, (p.endsWith(".jpg")||p.endsWith(".JPG")) ? "image/jpeg" : ((p.endsWith(".wav")||p.endsWith(".WAV")) ? "audio/wav" : "video/x-msvideo"));
    f.close();
  });
  server.on("/api/download", HTTP_GET, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    String p; if (!sanitizePath(server.arg("f"), p) || !SD.exists(p)) { server.send(404, "text/plain", "Not found"); return; }
    File f = SD.open(p, FILE_READ); server.sendHeader("Content-Disposition", "attachment; filename=\"" + p.substring(1) + "\"");
    server.streamFile(f, "application/octet-stream"); f.close();
  });
  server.on("/api/delete", HTTP_POST, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    String p; if (!sanitizePath(server.arg("f"), p) || !SD.exists(p)) { server.send(404, "text/plain", "Not found"); return; }
    if (mode == MODE_GALLERY) closeGalleryAvi();
    SD.remove(p); removeGalleryItemFromCache(p.c_str()); server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/avi_info", HTTP_GET, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    String p; if (!sanitizePath(server.arg("f"), p) || !SD.exists(p)) { server.send(404, "text/plain", "Not found"); return; }
    File f = SD.open(p, FILE_READ); uint8_t b[8]; uint32_t usPerFrame = 66666, frames = 0;
    if (f.seek(32) && f.read(b, 4) == 4) usPerFrame = b[0]|(b[1]<<8)|(b[2]<<16)|(b[3]<<24);
    if (f.seek(48) && f.read(b, 4) == 4) frames = b[0]|(b[1]<<8)|(b[2]<<16)|(b[3]<<24);
    f.close(); char json[96]; snprintf(json, sizeof(json), "{\"frames\":%lu,\"durationMs\":%lu}", frames, (uint32_t)(((uint64_t)frames*usPerFrame)/1000ULL));
    server.send(200, "application/json", json);
  });
  server.on("/api/avi_frame", HTTP_GET, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    String p; if (!sanitizePath(server.arg("f"), p) || !SD.exists(p)) { server.send(404, "text/plain", "Not found"); return; }
    int targetIdx = max(0, (int)server.arg("i").toInt()); File f = SD.open(p, FILE_READ);
    uint8_t b[8]; uint32_t moviSz = 0; if (f.seek(316) && f.read(b, 4) == 4) moviSz = b[0]|(b[1]<<8)|(b[2]<<16)|(b[3]<<24);
    uint32_t idxPos = 320 + moviSz; bool sent = false;
    if (f.seek(idxPos) && f.read(b, 8) == 8 && memcmp(b, "idx1", 4) == 0) {
      uint32_t entries = (b[4]|(b[5]<<8)|(b[6]<<16)|(b[7]<<24)) / sizeof(AviIndexEntry); int cf = 0;
      for (uint32_t k = 0; k < entries; k++) {
        AviIndexEntry e; if (f.read((uint8_t *)&e, sizeof(e)) != sizeof(e)) break;
        if (e.ckid == fourccU32("00dc")) {
          if (cf == targetIdx && e.size <= MEDIA_BUF_SZ && mediaBuf) {
            f.seek(320 + e.offset + 8); f.read(mediaBuf, e.size);
            server.sendHeader("Cache-Control", "no-store"); server.send_P(200, "image/jpeg", (const char *)mediaBuf, e.size);
            sent = true; break;
          }
          cf++;
        }
      }
    }
    f.close(); if (!sent) server.send(404, "text/plain", "Frame N/A");
  });
  server.on("/api/avi_wav", HTTP_GET, []() {
    sendCorsHeaders(); if (!isAuthorized()) { server.send(401, "text/plain", "Unauthorized"); return; }
    String p; if (!sanitizePath(server.arg("f"), p) || !SD.exists(p)) { server.send(404, "text/plain", "Not found"); return; }
    File f = SD.open(p, FILE_READ); uint8_t b[8]; uint32_t moviSz = 0, totalAud = 0;
    if (f.seek(316) && f.read(b, 4) == 4) moviSz = b[0]|(b[1]<<8)|(b[2]<<16)|(b[3]<<24);
    uint32_t idxPos = 320 + moviSz, entries = 0;
    if (f.seek(idxPos) && f.read(b, 8) == 8 && memcmp(b, "idx1", 4) == 0) {
      entries = (b[4]|(b[5]<<8)|(b[6]<<16)|(b[7]<<24)) / sizeof(AviIndexEntry);
      for (uint32_t k = 0; k < entries; k++) { AviIndexEntry e; if (f.read((uint8_t *)&e, sizeof(e)) != sizeof(e)) break; if (e.ckid == fourccU32("01wb")) totalAud += e.size; }
    }
    server.setContentLength(44 + totalAud); server.send(200, "audio/wav", "");
    uint8_t wavHdr[44]; writeWavHeaderBytes(wavHdr, totalAud); server.sendContent((const char *)wavHdr, 44);
    if (entries > 0 && mediaBuf) {
      for (uint32_t k = 0; k < entries; k++) {
        f.seek(idxPos + 8 + k * sizeof(AviIndexEntry)); AviIndexEntry e; if (f.read((uint8_t *)&e, sizeof(e)) != sizeof(e)) break;
        if (e.ckid == fourccU32("01wb") && e.size > 0 && e.size <= MEDIA_BUF_SZ) { f.seek(320 + e.offset + 8); f.read(mediaBuf, e.size); server.sendContent((const char *)mediaBuf, e.size); yield(); }
      }
    }
    f.close();
  });
  server.begin();
}

void handleSerialCommands() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n'); cmd.trim(); cmd.toLowerCase();
  if (cmd == "help") Serial.println("[CMD] help | status | shoot | flash | mic | rescan | wifi");
  else if (cmd == "status") Serial.printf("[STAT] Files=%d Seq=%lu FPS=%.1f Heap=%uKB PSRAM=%uKB IP=%s\n", galleryCount, highestSeqNum, measuredFps, ESP.getFreeHeap()/1024, ESP.getFreePsram()/1024, activeWifiIp.c_str());
  else if (cmd == "shoot") capturePhoto(nullptr, false);
  else if (cmd == "flash") { digitalWrite(FLASH_PIN, HIGH); delay(800); applyFlashPin(false); }
  else if (cmd == "mic") { flushMicBuffer(); delay(200); size_t n = readMicPcm(audioSampleBuf, AUDIO_BUF_SAMPLES); Serial.printf("[MIC] Samples=%u Peak=%d%%\n", (unsigned)n, micVuLevel); }
  else if (cmd == "rescan") scanSdGalleryOnce();
  else if (cmd == "wifi") Serial.printf("[WIFI] IP=%s Clients=%d\n", activeWifiIp.c_str(), WiFi.softAPgetStationNum());
}

void setup() {
  Serial.begin(115200); delay(600);
  prefs.begin("xcam_v7", false); loadSettings();
  pinMode(BTN_1, INPUT_PULLUP); pinMode(BTN_2, INPUT_PULLUP); pinMode(BTN_3, INPUT_PULLUP); pinMode(BTN_4, INPUT_PULLUP);
  pinMode(FLASH_PIN, OUTPUT); gpio_set_drive_capability((gpio_num_t)FLASH_PIN, GPIO_DRIVE_CAP_3); applyFlashPin(false);

  rotBuf = (uint16_t *)ps_malloc(240*240*2); mediaBuf = (uint8_t *)ps_malloc(MEDIA_BUF_SZ);
  webPreviewJpg = (uint8_t *)ps_malloc(WEB_PREVIEW_MAX); aviIdx = (AviIndexEntry *)ps_malloc(AVI_MAX_INDEX*sizeof(AviIndexEntry));
  galVidOff = (uint32_t *)ps_malloc(GAL_MAX_VID_FRAMES*4); galVidSz = (uint32_t *)ps_malloc(GAL_MAX_VID_FRAMES*4);
  gallery = (GalleryItem *)ps_malloc(MAX_GALLERY_ITEMS*sizeof(GalleryItem));

  SPI.begin(7, 8, 9, 44); tft.begin(); tft.setRotation(uiRot); tft.fillScreen(COL_BG_DEEP);
  TJpgDec.setCallback(tjpgCallback); TJpgDec.setSwapBytes(false);

  if (!rotBuf || !mediaBuf || !gallery) { canvas.fillScreen(COL_BG_DEEP); drawNdotCentered(120,112,"PSRAM ERR",2,1,2,COL_CRIMSON); tft.drawRGBBitmap(0,0,canvas.buffer,240,240); while(1) delay(1000); }
  sdReady = SD.begin(SD_CS);
  if (!sdReady) { canvas.fillScreen(COL_BG_DEEP); drawNdotCentered(120,112,"SD FAIL",2,1,2,COL_CRIMSON); tft.drawRGBBitmap(0,0,canvas.buffer,240,240); while(1) delay(1000); }
  scanSdGalleryOnce(); initMic();

  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0; config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0=Y2_GPIO_NUM; config.pin_d1=Y3_GPIO_NUM; config.pin_d2=Y4_GPIO_NUM; config.pin_d3=Y5_GPIO_NUM;
  config.pin_d4=Y6_GPIO_NUM; config.pin_d5=Y7_GPIO_NUM; config.pin_d6=Y8_GPIO_NUM; config.pin_d7=Y9_GPIO_NUM;
  config.pin_xclk=XCLK_GPIO_NUM; config.pin_pclk=PCLK_GPIO_NUM; config.pin_vsync=VSYNC_GPIO_NUM; config.pin_href=HREF_GPIO_NUM;
  config.pin_sccb_sda=SIOD_GPIO_NUM; config.pin_sccb_scl=SIOC_GPIO_NUM; config.pin_pwdn=PWDN_GPIO_NUM; config.pin_reset=RESET_GPIO_NUM;
  config.xclk_freq_hz=20000000; config.pixel_format=PIXFORMAT_JPEG; config.frame_size=FRAMESIZE_UXGA;
  config.jpeg_quality=JPEG_LIVE_QUALITY; config.fb_location=CAMERA_FB_IN_PSRAM; config.fb_count=2; config.grab_mode=CAMERA_GRAB_LATEST;

  if (esp_camera_init(&config) != ESP_OK) { canvas.fillScreen(COL_BG_DEEP); drawNdotCentered(120,112,"CAM FAIL",2,1,2,COL_CRIMSON); tft.drawRGBBitmap(0,0,canvas.buffer,240,240); while(1) delay(1000); }
  camReady = true;
  ensureLiveSensorResolution(FRAMESIZE_VGA); applyCameraSensorSettings();
  WiFi.onEvent(onWiFiEvent); startHotspot(); setupWebServer();
  xTaskCreatePinnedToCore(buttonTask, "btnTask", 2048, nullptr, 3, nullptr, 0);
  showToast("READY", 750);
}

void loop() {
  handleSerialCommands();
  if (wifiEnabled) server.handleClient();
  if (millis() - lastStatMs >= 5000) {
    measuredFps = fpsFrameCounter * 1000.0f / (millis() - lastStatMs); fpsFrameCounter = 0; lastStatMs = millis();
  }
  bool b1S, b1L, b2S, b2L, recStop, b3S, b3L, b4S, b4L, tlStop;
  portENTER_CRITICAL(&btnMux);
  b1S=evt1Short; evt1Short=false; b1L=evt1Long; evt1Long=false;
  b2S=evt2Short; evt2Short=false; b2L=evt2Long; evt2Long=false; recStop=evtRecStop; evtRecStop=false;
  b3S=evt3Short; evt3Short=false; b3L=evt3Long; evt3Long=false;
  b4S=evt4Short; evt4Short=false; b4L=evt4Long; evt4Long=false; tlStop=evtTlStop; evtTlStop=false;
  portEXIT_CRITICAL(&btnMux);

  if (mode == MODE_LIVE) {
    if (recStop && recording && !recIsTimelapse) { stopRecording(); return; }
    if (tlStop && timelapseOn) { stopTimelapse(); return; }
    if (b4L) { if (timelapseOn) stopTimelapse(); if (recording) stopRecording(); mode = MODE_GALLERY; galleryIndex = firstScreenGalleryIdx(); displayGalleryItem(); return; }
    if (b3L && !recording && !timelapseOn) { mode = MODE_MENU; menuIdx = 0; animateWatchMenuOpen(menuIdx); return; }
    if (b1L) { flashMode = (FlashMode)((flashMode + 1) % 3); applyFlashPin(false); saveSettings(); showToast(flashMode==FLASH_OFF?"FLASH OFF":(flashMode==FLASH_AUTO?"FLASH AUT":"TORCH ON")); }
    if (b2L && !recording && !timelapseOn) { if (wifiEnabled) { stopHotspot(); showToast("WIFI OFF"); } else { startHotspot(); showToast("WIFI ON"); } }
    if (b3S) {
      if (timelapseOn) { tlIntervalIdx = (tlIntervalIdx + 1) % 5; saveSettings(); char tb[12]; sprintf(tb,"TL %uS",tlIntervalsSec[tlIntervalIdx]); showToast(tb); }
      else if (!recording) { photoQualIdx = (photoQualIdx + 1) % 4; saveSettings(); showToast(photoQualNames[photoQualIdx]); }
    }
    if (b4S && !recording) { if (!timelapseOn) startTimelapse(); else stopTimelapse(); }
    if (b2S && !timelapseOn) { if (!recording) startRecording(false); else stopRecording(); }
    if (recording && !recIsTimelapse) {
      size_t samples = readMicPcm(audioSampleBuf, AUDIO_BUF_SAMPLES);
      if (samples > 0) {
        uint32_t bytes = samples * 2;
        if (recIsAudioOnly) { recFile.write((const uint8_t *)audioSampleBuf, bytes); audBytes += bytes; }
        else { writeAviChunk("01wb", 0x00, (const uint8_t *)audioSampleBuf, bytes); audBytes += bytes; if (bytes > maxAudChunk) maxAudChunk = bytes; if (aviIdxCount >= AVI_MAX_INDEX - 2) stopRecording(); }
      }
    }
    if (evtRecStop && recording && !recIsTimelapse) { portENTER_CRITICAL(&btnMux); evtRecStop = false; portEXIT_CRITICAL(&btnMux); stopRecording(); return; }
    if (recording && recIsAudioOnly) { drawLiveHud(true); tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240); delay(20); }
    else {
      camera_fb_t *fb = esp_camera_fb_get();
      if (fb) {
        if (b1S && !recording && !timelapseOn) { b1S = false; if (driveMode == DRIVE_BURST3) { capturePhoto(fb, false); burstRemaining = 2; } else capturePhoto(fb, true); }
        else if (burstRemaining > 0 && !recording && !timelapseOn) { capturePhoto(fb, false); burstRemaining--; }
        if (timelapseOn) {
          unsigned long ivMs = (unsigned long)tlIntervalsSec[tlIntervalIdx] * 1000UL;
          if (lastTlShotMs == 0 || (millis() - lastTlShotMs >= ivMs)) {
            lastTlShotMs = millis(); tlShotCount++;
            if (tlSaveAsVideo && recording && recIsTimelapse) { writeAviChunk("00dc", 0x10, fb->buf, fb->len); vidFrames++; if (fb->len > maxVidChunk) maxVidChunk = fb->len; if (aviIdxCount >= AVI_MAX_INDEX - 2) stopTimelapse(); }
            else if (!tlSaveAsVideo) capturePhoto(fb, false);
          }
        }
        if (wifiEnabled && webPreviewJpg && fb->len <= WEB_PREVIEW_MAX) { memcpy(webPreviewJpg, fb->buf, fb->len); webPreviewLen = fb->len; }
        if (recording && !recIsAudioOnly && !recIsTimelapse && (millis() - lastVidMs >= VIDEO_INTERVAL_MS)) {
          lastVidMs = millis(); writeAviChunk("00dc", 0x10, fb->buf, fb->len); vidFrames++; if (fb->len > maxVidChunk) maxVidChunk = fb->len; if (aviIdxCount >= AVI_MAX_INDEX - 2) stopRecording();
        }
        bool ok = decodeJpgToBuffer(fb->buf, fb->len, canvas.buffer, 240, 240, false);
        esp_camera_fb_return(fb);
        if (wifiEnabled) server.handleClient();
        if (ok) { rotateCanvas240(camRot); updateSmartSubjectExposure(); drawLiveHud(capMode == CAP_AUDIO); tft.drawRGBBitmap(0, 0, canvas.buffer, 240, 240); fpsFrameCounter++; }
      } else if (b1S && !recording && !timelapseOn) capturePhoto(nullptr, true);
    }
  } else if (mode == MODE_MENU) {
    if (b2S || b2L) { saveSettings(); mode = MODE_LIVE; return; }
    if (b3S) { int o = menuIdx; menuIdx = (menuIdx + 1) % WATCH_MENU_COUNT; animateWatchMenuCarousel(o, menuIdx, 1); return; }
    if (b4S) { int o = menuIdx; menuIdx = (menuIdx - 1 + WATCH_MENU_COUNT) % WATCH_MENU_COUNT; animateWatchMenuCarousel(o, menuIdx, -1); return; }
    if (b4L || b1S) {
      if (menuIdx == WATCH_MENU_COUNT - 1) { saveSettings(); mode = MODE_LIVE; return; }
      switch (menuIdx) {
        case 0: photoQualIdx = (photoQualIdx+1)%4; break; case 1: vidQualIdx = (vidQualIdx+1)%2; break;
        case 2: tlQualIdx = (tlQualIdx+1)%2; break; case 3: tlIntervalIdx = (tlIntervalIdx+1)%5; break;
        case 4: tlSaveAsVideo = !tlSaveAsVideo; break; case 5: aeMoodIdx = (aeMoodIdx+1)%3; applyCameraSensorSettings(); break;
        case 6: digiPreset = (digiPreset+1)%6; applyCameraSensorSettings(); break;
        case 7: flashMode = (FlashMode)((flashMode+1)%3); applyFlashPin(false); break;
        case 8: driveMode = (DriveMode)((driveMode+1)%4); break; case 9: capMode = (capMode==CAP_VIDEO)?CAP_AUDIO:CAP_VIDEO; break;
        case 10: centerCross = !centerCross; break; case 11: themeIdx = (themeIdx+1)%4; break;
        case 12: uiRot = (uiRot+1)%4; tft.setRotation(uiRot); break; case 13: camRot = (camRot+1)%4; break;
        case 14: camHFlip = !camHFlip; applyCameraSensorSettings(); break; case 15: camVFlip = !camVFlip; applyCameraSensorSettings(); break;
        case 16: if (wifiEnabled) stopHotspot(); else startHotspot(); break;
      }
      saveSettings(); renderWatchMenuFrame(menuIdx, true); delay(90); renderWatchMenuFrame(menuIdx, false);
    }
  } else if (mode == MODE_GALLERY) {
    if (b4L || (b2S && !galleryDeleteAsk)) { closeGalleryAvi(); mode = MODE_LIVE; return; }
    if (galleryDeleteAsk) {
      if (b1S && galleryIndex >= 0 && galleryIndex < galleryCount) {
        closeGalleryAvi(); SD.remove(gallery[galleryIndex].path); removeGalleryItemFromCache(gallery[galleryIndex].path);
        if (galleryIndex >= galleryCount) galleryIndex = max(0, galleryCount - 1);
        if (galleryIndex >= 0 && gallery[galleryIndex].type == MEDIA_AUD) galleryIndex = stepScreenGalleryIdx(galleryIndex, 1);
        displayGalleryItem();
      } else if (b2S || b3S || b4S) { galleryDeleteAsk = false; displayGalleryItem(); }
      return;
    }
    if (b2L && galleryIndex >= 0 && countScreenGalleryItems() > 0) { galleryDeleteAsk = true; galleryVidPlaying = false; drawGalleryOverlay(galleryIndex); tft.drawRGBBitmap(0,0,canvas.buffer,240,240); return; }
    if (b3S && countScreenGalleryItems() > 0) { galleryIndex = stepScreenGalleryIdx(galleryIndex, 1); displayGalleryItem(); return; }
    if (b4S && countScreenGalleryItems() > 0) { galleryIndex = stepScreenGalleryIdx(galleryIndex, -1); displayGalleryItem(); return; }
    if (b1S && galleryIndex >= 0 && galleryIndex < galleryCount) {
      if (gallery[galleryIndex].type == MEDIA_IMG) { galleryFitMode = !galleryFitMode; displayGalleryItem(); }
      else if (gallery[galleryIndex].type == MEDIA_VID) { galleryVidPlaying = !galleryVidPlaying; if (!galleryVidPlaying) { drawGalleryOverlay(galleryIndex); tft.drawRGBBitmap(0,0,canvas.buffer,240,240); } }
      return;
    }
    if (galleryIndex >= 0 && galleryIndex < galleryCount && gallery[galleryIndex].type == MEDIA_VID) stepGalleryAvi();
  }
}