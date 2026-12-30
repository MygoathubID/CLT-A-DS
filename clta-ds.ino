/*
 * =========================================================================
 *  CLT/A-DS — Dual-Screen Command Line Tool for Arduino (v1.0-DS)
 *  Arduino Uno R3 + Dual 1602A LCDs (I2C Top + 16-pin Parallel Bottom)
 *  + DS1302 RTC + 4x4 Matrix Keypad (ZERO extra chips!)
 * =========================================================================
 *  - MAIN Screen (I2C LCD, A4/A5):     CLI Prompt, DIR, CMOS Setup, Games
 *  - SUB Screen  (16-pin 4-bit LCD):   Live Clock / Date / Mode / Game HUD
 *  - Clever Pin-Share: D5 is shared safely between DS1302 CLK and LCD2 RS!
 *      * During LCD2 writes:  RTC_RST (D3) = LOW  (DS1302 ignores CLK)
 *      * During RTC access:   LCD2_E  (D2) = LOW  (LCD2 ignores RS & D4-D7)
 *  - Bottom 16-pin 1602A wiring (4-bit mode):
 *      Pin 1 VSS -> GND        Pin 9  D2 -> (NC)
 *      Pin 2 VDD -> 5V         Pin 10 D3 -> (NC)
 *      Pin 3 V0  -> GND (or 10k pot middle pin for contrast)
 *      Pin 4 RS  -> D5 (shared with DS1302 CLK)
 *      Pin 5 RW  -> GND        Pin 11 D4 -> A0
 *      Pin 6 E   -> D2         Pin 12 D5 -> A1
 *      Pin 7 D0  -> (NC)       Pin 13 D6 -> A2
 *      Pin 8 D1  -> (NC)       Pin 14 D7 -> A3
 *      Pin 15 A  -> 5V (220ohm resistor recommended)
 *      Pin 16 K  -> GND
 * =========================================================================
 */

#include <Wire.h>
#include "games.h"

// ---- Pin configuration ----
const uint8_t RTC_RST = 3;
const uint8_t RTC_DAT = 4;
const uint8_t RTC_CLK = 5;   // shared safely with LCD2_RS!

const uint8_t LCD2_RS = 5;   // shared safely with RTC_CLK!
const uint8_t LCD2_E  = 2;   // dedicated enable pin for Bottom LCD
const uint8_t LCD2_D4 = A0;
const uint8_t LCD2_D5 = A1;
const uint8_t LCD2_D6 = A2;
const uint8_t LCD2_D7 = A3;

const uint8_t ROW_PINS[4] = { 9, 8, 7, 6 };      // R1..R4 (D9..D6)
const uint8_t COL_PINS[4] = { 10, 11, 12, 13 };  // C1..C4 (D10..D13)

// =========================================================================
//  1A) TOP Screen — Direct PCF8574 I2C 1602A LCD (A4/A5)
// =========================================================================
uint8_t lcdAddr = 0x27;
const uint8_t LCD_BACKLIGHT = 0x08;
const uint8_t LCD_ENABLE    = 0x04;
const uint8_t LCD_RS        = 0x01;
bool lcdBacklightOn = true;

void lcdExpanderWrite(uint8_t data) {
  Wire.beginTransmission(lcdAddr);
  Wire.write(data | (lcdBacklightOn ? LCD_BACKLIGHT : 0x00));
  Wire.endTransmission();
}

void lcdPulseEnable(uint8_t data) {
  lcdExpanderWrite(data | LCD_ENABLE);
  delayMicroseconds(1);
  lcdExpanderWrite(data & ~LCD_ENABLE);
  delayMicroseconds(50);
}

void lcdWrite4Bits(uint8_t val) {
  lcdExpanderWrite(val);
  lcdPulseEnable(val);
}

void lcdTopSend(uint8_t value, uint8_t mode) {
  lcdWrite4Bits((value & 0xF0) | mode);
  lcdWrite4Bits(((value << 4) & 0xF0) | mode);
}

void lcdTopCommand(uint8_t cmd) {
  lcdTopSend(cmd, 0);
  if (cmd == 0x01 || cmd == 0x02) delayMicroseconds(2000);
}

void lcdTopChar(uint8_t ch) {
  lcdTopSend(ch, LCD_RS);
}

void lcdTopSetCursor(uint8_t col, uint8_t row) {
  const uint8_t rowOffsets[2] = { 0x00, 0x40 };
  lcdTopCommand(0x80 | (col + rowOffsets[row & 1]));
}

uint8_t lcdDetectAddress() {
  uint8_t candidates[2] = { 0x27, 0x3F };
  for (uint8_t i = 0; i < 2; i++) {
    Wire.beginTransmission(candidates[i]);
    if (Wire.endTransmission() == 0) return candidates[i];
  }
  return 0x27;
}

void lcdTopInit() {
  Wire.begin();
  delay(50);
  lcdAddr = lcdDetectAddress();
  lcdExpanderWrite(0x00);
  delay(50);
  lcdWrite4Bits(0x30); delayMicroseconds(4500);
  lcdWrite4Bits(0x30); delayMicroseconds(4500);
  lcdWrite4Bits(0x30); delayMicroseconds(150);
  lcdWrite4Bits(0x20);
  lcdTopCommand(0x28);
  lcdTopCommand(0x0C);
  lcdTopCommand(0x01);
  lcdTopCommand(0x06);
}

void lcdTopShowLines(const char *top, const char *bot) {
  char t[17], b[17];
  snprintf(t, sizeof(t), "%-16.16s", top);
  snprintf(b, sizeof(b), "%-16.16s", bot);
  lcdTopSetCursor(0, 0);
  for (uint8_t i = 0; i < 16; i++) lcdTopChar((uint8_t)t[i]);
  lcdTopSetCursor(0, 1);
  for (uint8_t i = 0; i < 16; i++) lcdTopChar((uint8_t)b[i]);
}

void lcdTopShowLinesPP(const __FlashStringHelper *top, const __FlashStringHelper *bot) {
  char t[17], b[17];
  strncpy_P(t, (const char *)top, 16); t[16] = '\0';
  strncpy_P(b, (const char *)bot, 16); b[16] = '\0';
  lcdTopShowLines(t, b);
}

// =========================================================================
//  1B) BOTTOM Screen — Direct 16-pin Parallel 4-bit 1602A LCD
//      (Shares D5 with DS1302 CLK safely: RTC_RST=LOW during LCD2 writes)
// =========================================================================
void lcd2WriteNibble(uint8_t nibble) {
  digitalWrite(LCD2_D4, (nibble >> 0) & 1);
  digitalWrite(LCD2_D5, (nibble >> 1) & 1);
  digitalWrite(LCD2_D6, (nibble >> 2) & 1);
  digitalWrite(LCD2_D7, (nibble >> 3) & 1);
  digitalWrite(LCD2_E, HIGH);
  delayMicroseconds(1);
  digitalWrite(LCD2_E, LOW);
  delayMicroseconds(50);
}

void lcd2Send(uint8_t value, uint8_t rs) {
  digitalWrite(RTC_RST, LOW); // keep DS1302 deselected!
  digitalWrite(LCD2_RS, rs);
  lcd2WriteNibble(value >> 4);
  lcd2WriteNibble(value & 0x0F);
}

void lcd2Command(uint8_t cmd) {
  lcd2Send(cmd, LOW);
  if (cmd == 0x01 || cmd == 0x02) delayMicroseconds(2000);
}

void lcd2Char(uint8_t ch) {
  lcd2Send(ch, HIGH);
}

void lcd2SetCursor(uint8_t col, uint8_t row) {
  const uint8_t rowOffsets[2] = { 0x00, 0x40 };
  lcd2Command(0x80 | (col + rowOffsets[row & 1]));
}

void lcd2Init() {
  pinMode(LCD2_RS, OUTPUT);
  pinMode(LCD2_E, OUTPUT);
  pinMode(LCD2_D4, OUTPUT);
  pinMode(LCD2_D5, OUTPUT);
  pinMode(LCD2_D6, OUTPUT);
  pinMode(LCD2_D7, OUTPUT);
  digitalWrite(RTC_RST, LOW);
  digitalWrite(LCD2_E, LOW);
  digitalWrite(LCD2_RS, LOW);
  delay(50);

  lcd2WriteNibble(0x03); delayMicroseconds(4500);
  lcd2WriteNibble(0x03); delayMicroseconds(4500);
  lcd2WriteNibble(0x03); delayMicroseconds(150);
  lcd2WriteNibble(0x02); // 4-bit mode

  lcd2Command(0x28); // 2 lines, 5x8 font
  lcd2Command(0x0C); // display ON, cursor OFF
  lcd2Command(0x01); // clear display
  lcd2Command(0x06); // entry mode increment
}

void lcdSubShowLines(const char *top, const char *bot) {
  char t[17], b[17];
  snprintf(t, sizeof(t), "%-16.16s", top);
  snprintf(b, sizeof(b), "%-16.16s", bot);
  lcd2SetCursor(0, 0);
  for (uint8_t i = 0; i < 16; i++) lcd2Char((uint8_t)t[i]);
  lcd2SetCursor(0, 1);
  for (uint8_t i = 0; i < 16; i++) lcd2Char((uint8_t)b[i]);
}

void lcdSubShowLinesPP(const __FlashStringHelper *top, const __FlashStringHelper *bot) {
  char t[17], b[17];
  strncpy_P(t, (const char *)top, 16); t[16] = '\0';
  strncpy_P(b, (const char *)bot, 16); b[16] = '\0';
  lcdSubShowLines(t, b);
}

// Default MAIN interactive output goes to crisp I2C LCD (TOP Screen)
void lcdShowLines(const char *top, const char *bot) {
  lcdTopShowLines(top, bot);
}

void lcdShowLinesP(const __FlashStringHelper *top, const char *bot) {
  char t[17];
  strncpy_P(t, (const char *)top, 16);
  t[16] = '\0';
  lcdShowLines(t, bot);
}

void lcdShowLinesPP(const __FlashStringHelper *top, const __FlashStringHelper *bot) {
  char t[17], b[17];
  strncpy_P(t, (const char *)top, 16); t[16] = '\0';
  strncpy_P(b, (const char *)bot, 16); b[16] = '\0';
  lcdShowLines(t, b);
}

// =========================================================================
//  2) Built-in DS1302 RTC driver (global vars for IDE compatibility)
//     (Keeps LCD2_E=LOW so Bottom LCD ignores shared D5=CLK/RS!)
// =========================================================================
uint16_t rtcYear  = 2026;
uint8_t  rtcMonth = 12;
uint8_t  rtcDay   = 30;
uint8_t  rtcHour  = 0;
uint8_t  rtcMin   = 0;
uint8_t  rtcSec   = 0;

static inline uint8_t bcdToDec(uint8_t b) { return ((b >> 4) * 10) + (b & 0x0F); }
static inline uint8_t decToBcd(uint8_t d) { return ((d / 10) << 4) | (d % 10); }

void rtcWriteByte(uint8_t value) {
  pinMode(RTC_DAT, OUTPUT);
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(RTC_DAT, (value >> i) & 1);
    delayMicroseconds(5);
    digitalWrite(RTC_CLK, HIGH);
    delayMicroseconds(5);
    if (i < 7) {
      digitalWrite(RTC_CLK, LOW);
      delayMicroseconds(5);
    }
  }
}

uint8_t rtcReadByte() {
  uint8_t value = 0;
  pinMode(RTC_DAT, INPUT_PULLUP);
  delayMicroseconds(5);
  for (uint8_t i = 0; i < 8; i++) {
    if (digitalRead(RTC_DAT)) value |= (1 << i);
    digitalWrite(RTC_CLK, HIGH);
    delayMicroseconds(5);
    digitalWrite(RTC_CLK, LOW);
    delayMicroseconds(5);
  }
  return value;
}

void rtcWriteReg(uint8_t cmd, uint8_t data) {
  digitalWrite(LCD2_E, LOW); // keep LCD2 deselected!
  digitalWrite(RTC_RST, LOW);
  digitalWrite(RTC_CLK, LOW);
  delayMicroseconds(5);
  digitalWrite(RTC_RST, HIGH);
  delayMicroseconds(5);
  rtcWriteByte(cmd);
  digitalWrite(RTC_CLK, LOW);
  delayMicroseconds(5);
  rtcWriteByte(data);
  digitalWrite(RTC_CLK, LOW);
  delayMicroseconds(5);
  digitalWrite(RTC_RST, LOW);
  delayMicroseconds(5);
}

uint8_t rtcReadReg(uint8_t cmd) {
  digitalWrite(LCD2_E, LOW); // keep LCD2 deselected!
  digitalWrite(RTC_RST, LOW);
  digitalWrite(RTC_CLK, LOW);
  delayMicroseconds(5);
  digitalWrite(RTC_RST, HIGH);
  delayMicroseconds(5);
  rtcWriteByte(cmd | 0x01);
  pinMode(RTC_DAT, INPUT_PULLUP);
  digitalWrite(RTC_CLK, LOW);
  delayMicroseconds(5);
  uint8_t val = rtcReadByte();
  digitalWrite(RTC_RST, LOW);
  delayMicroseconds(5);
  return val;
}

void rtcInit() {
  pinMode(LCD2_E, OUTPUT);
  digitalWrite(LCD2_E, LOW);
  pinMode(RTC_RST, OUTPUT);
  pinMode(RTC_CLK, OUTPUT);
  pinMode(RTC_DAT, INPUT_PULLUP);
  digitalWrite(RTC_RST, LOW);
  digitalWrite(RTC_CLK, LOW);
}

void rtcSetTime(uint16_t y, uint8_t mo, uint8_t d, uint8_t h, uint8_t mi, uint8_t s) {
  rtcWriteReg(0x8E, 0x00);
  rtcWriteReg(0x80, decToBcd(s) & 0x7F);
  rtcWriteReg(0x82, decToBcd(mi) & 0x7F);
  rtcWriteReg(0x84, decToBcd(h) & 0x3F);
  rtcWriteReg(0x86, decToBcd(d) & 0x3F);
  rtcWriteReg(0x88, decToBcd(mo) & 0x1F);
  rtcWriteReg(0x8C, decToBcd(y >= 2000 ? y - 2000 : y));
  rtcWriteReg(0x8E, 0x80);
}

void rtcReadNow() {
  rtcSec   = bcdToDec(rtcReadReg(0x80) & 0x7F);
  rtcMin   = bcdToDec(rtcReadReg(0x82) & 0x7F);
  uint8_t rawH = rtcReadReg(0x84);
  if (rawH & 0x80) {
    uint8_t hr12 = bcdToDec(rawH & 0x1F);
    bool pm = (rawH & 0x20) != 0;
    if (pm && hr12 < 12) hr12 += 12;
    if (!pm && hr12 == 12) hr12 = 0;
    rtcHour = hr12;
  } else {
    rtcHour = bcdToDec(rawH & 0x3F);
  }
  rtcDay   = bcdToDec(rtcReadReg(0x86) & 0x3F);
  rtcMonth = bcdToDec(rtcReadReg(0x88) & 0x1F);
  rtcYear  = 2000 + bcdToDec(rtcReadReg(0x8C));
}

bool rtcIsRunning() { return (rtcReadReg(0x80) & 0x80) == 0; }

// DS1302 battery-backed RAM magic (0xC0 / 0xC2) & CMOS flags (0xC4)
const uint8_t CMOS_REG_FLAGS = 0xC4;
const uint8_t CMOS_FLAG_BL   = 0x01;
const uint8_t CMOS_FLAG_12H  = 0x02;
const uint8_t CMOS_FLAG_BOOT = 0x04;
const uint8_t CMOS_FLAG_MON  = 0x08;
const uint8_t CMOS_DEFAULT   = CMOS_FLAG_BL;

uint8_t cmosFlags = CMOS_DEFAULT;

bool rtcCheckMagic() { return (rtcReadReg(0xC0) == 0xA5) && (rtcReadReg(0xC2) == 0x5A); }

void rtcWriteMagic() {
  rtcWriteReg(0x8E, 0x00);
  rtcWriteReg(0xC0, 0xA5);
  rtcWriteReg(0xC2, 0x5A);
  rtcWriteReg(0x8E, 0x80);
}

void cmosLoad() {
  cmosFlags = rtcReadReg(CMOS_REG_FLAGS);
  lcdBacklightOn = (cmosFlags & CMOS_FLAG_BL) != 0;
}

void cmosSave() {
  rtcWriteReg(0x8E, 0x00);
  rtcWriteReg(CMOS_REG_FLAGS, cmosFlags);
  rtcWriteReg(0x8E, 0x80);
  lcdBacklightOn = (cmosFlags & CMOS_FLAG_BL) != 0;
  lcdExpanderWrite(0x00);
}

void showCmosBatteryWarning() {
  static const char msg[] PROGMEM = "The CMOS Battery is dead.";
  const int len = sizeof(msg) - 1;
  char win[17];
  Serial.println(F("Warning! The CMOS Battery is dead."));
  lcdSubShowLinesPP(F("CLT/A-DS BIOS"), F("CMOS Check FAIL"));
  for (int pos = -4; pos <= len - 12; pos++) {
    for (int i = 0; i < 16; i++) {
      int idx = pos + i;
      win[i] = (idx >= 0 && idx < len) ? (char)pgm_read_byte(&msg[idx]) : ' ';
    }
    win[16] = '\0';
    lcdShowLinesP(F("Warning!"), win);
    delay(260);
  }
  delay(400);
}

void rtcSetFromCompileTime() {
  const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char monStr[4] = { __DATE__[0], __DATE__[1], __DATE__[2], '\0' };
  const char *p = strstr(months, monStr);
  uint8_t mo = p ? ((p - months) / 3) + 1 : 1;
  uint8_t d  = atoi(__DATE__ + 4);
  uint16_t y = atoi(__DATE__ + 7);
  uint8_t h  = atoi(__TIME__);
  uint8_t mi = atoi(__TIME__ + 3);
  uint8_t s  = atoi(__TIME__ + 6);
  rtcSetTime(y, mo, d, h, mi, s);
}

// =========================================================================
//  3) Built-in 4x4 keypad (multi-tap input)
// =========================================================================
const char KEY_MAP[4][4] = {
  { '1', '2', '3', 'A' },
  { '4', '5', '6', 'B' },
  { '7', '8', '9', 'C' },
  { '*', '0', '#', 'D' }
};

const char *MULTI_TAP[11] = {
  " 0_+:/\\-",     // S14 (0)
  "@!,.1",         // S1  (1)
  "ABC2",          // S2  (2)
  "DEF3",          // S3  (3)
  "GHI4",          // S5  (4)
  "JKL5",          // S6  (5)
  "MNO6",          // S7  (6)
  "PQRS7",         // S9  (7)
  "TUV8",          // S10 (8)
  "WXYZ9",         // S11 (9)
  "?!#$%&()=<>"    // S13 (*)
};

bool numericMode = false;
int lastKeyIdx = -1;
int tapStep = 0;
unsigned long lastTapMs = 0;
const unsigned long TAP_TIMEOUT_MS = 900;
bool keyWasDown[4][4] = {};

void keypadInit() {
  for (uint8_t r = 0; r < 4; r++) {
    pinMode(ROW_PINS[r], OUTPUT);
    digitalWrite(ROW_PINS[r], HIGH);
  }
  for (uint8_t c = 0; c < 4; c++) pinMode(COL_PINS[c], INPUT_PULLUP);
}

char scanKeypadEdge() {
  for (uint8_t r = 0; r < 4; r++) {
    digitalWrite(ROW_PINS[r], LOW);
    delayMicroseconds(20);
    for (uint8_t c = 0; c < 4; c++) {
      bool down = (digitalRead(COL_PINS[c]) == LOW);
      if (down && !keyWasDown[r][c]) {
        keyWasDown[r][c] = true;
        digitalWrite(ROW_PINS[r], HIGH);
        delay(20);
        return KEY_MAP[r][c];
      } else if (!down && keyWasDown[r][c]) {
        keyWasDown[r][c] = false;
      }
    }
    digitalWrite(ROW_PINS[r], HIGH);
  }
  return 0;
}

int keyToTapIndex(char k) {
  if (k >= '0' && k <= '9') return k - '0';
  if (k == '*') return 10;
  return -1;
}

// =========================================================================
//  4) CLT/A-DS Dual-Screen Shell
// =========================================================================
String inputBuf = "";
bool idleClockMode = true;
bool serialClockOn = false;
unsigned long lastClockMs = 0;
uint8_t lastShownSec = 255;

const char *DIR_FILES[] = {
  "KERNEL.BIN  54K",
  "BOOT.CFG    128",
  "SYSTEM.CFG   64",
  "README.TXT  256",
  "KEYPAD.DRV   16",
  "CLOCK.BIN     8"
};
const uint8_t DIR_COUNT = 6;
bool dirViewMode = false;
int dirOffset = 0;

bool cmosMenuMode = false;
uint8_t cmosCursor = 0;
char cmosBuf[9] = "";
uint8_t cmosLen = 0;
const uint8_t CMOS_ITEM_COUNT = 6;
bool haltedMode = false;

static const __FlashStringHelper* cmosErrMsg() {
  uint8_t step = (uint8_t)((millis() / 1000UL) % 3);
  if (step == 0) return F("CMOS DEAD");
  if (step == 1) return F("CHK LINE");
  return F("CHK BTR");
}

void updateTopStatusBar() {
  rtcReadNow();
  char t[17], b[17];
  snprintf_P(t, sizeof(t), PSTR("CLT/A-DS   %s"), numericMode ? "[123]" : "[ABC]");
  if (rtcMin >= 60 || rtcSec >= 60) {
    char ebuf[10];
    strncpy_P(ebuf, (const char *)cmosErrMsg(), 9); ebuf[9] = '\0';
    snprintf_P(b, sizeof(b), PSTR("--/-- %10s"), ebuf);
  } else if (cmosFlags & CMOS_FLAG_12H) {
    uint8_t h12 = rtcHour % 12;
    if (h12 == 0) h12 = 12;
    snprintf_P(b, sizeof(b), PSTR("%02u/%02u %s%02u:%02u:%02u"),
               rtcMonth, rtcDay, (rtcHour >= 12) ? "PM" : "AM", h12, rtcMin, rtcSec);
  } else {
    snprintf_P(b, sizeof(b), PSTR("%02u/%02u   %02u:%02u:%02u"),
               rtcMonth, rtcDay, rtcHour, rtcMin, rtcSec);
  }
  lcdSubShowLines(t, b);
}

void showCmosMenu() {
  lcdSubShowLinesPP(F("CLT/A-DS [CMOS]"), F("S16=Nxt S12=Exit"));
  char top[17], bot[17];
  if (cmosCursor < 4) {
    const __FlashStringHelper *label = F("");
    const __FlashStringHelper *val   = F("");
    switch (cmosCursor) {
      case 0: label = F("Backlight"); val = (cmosFlags & CMOS_FLAG_BL)   ? F("ON ") : F("OFF"); break;
      case 1: label = F("Clock Fmt"); val = (cmosFlags & CMOS_FLAG_12H)  ? F("12H") : F("24H"); break;
      case 2: label = F("Boot View"); val = (cmosFlags & CMOS_FLAG_BOOT) ? F("CLI") : F("CLK"); break;
      case 3: label = F("RTCMON");    val = (cmosFlags & CMOS_FLAG_MON)  ? F("ON ") : F("OFF"); break;
    }
    char lbuf[11], vbuf[4];
    strncpy_P(lbuf, (const char *)label, 10); lbuf[10] = '\0';
    strncpy_P(vbuf, (const char *)val, 3);    vbuf[3]  = '\0';
    snprintf_P(top, sizeof(top), PSTR("CMOS [%u/%u]"), cmosCursor + 1, CMOS_ITEM_COUNT);
    snprintf_P(bot, sizeof(bot), PSTR(">%-10s:%s"), lbuf, vbuf);
  } else if (cmosCursor == 4) {
    rtcReadNow();
    if (cmosLen > 0) {
      snprintf_P(top, sizeof(top), PSTR("DATE YYYYMMDD #"));
      snprintf_P(bot, sizeof(bot), PSTR(">DATE:%s_"), cmosBuf);
    } else {
      snprintf_P(top, sizeof(top), PSTR("CMOS [5/6] 0-9+#"));
      snprintf_P(bot, sizeof(bot), PSTR(">DATE:%04u-%02u-%02u"), rtcYear, rtcMonth, rtcDay);
    }
  } else {
    rtcReadNow();
    if (cmosLen > 0) {
      snprintf_P(top, sizeof(top), PSTR("TIME HHMMSS #"));
      snprintf_P(bot, sizeof(bot), PSTR(">TIME:%s_"), cmosBuf);
    } else {
      snprintf_P(top, sizeof(top), PSTR("CMOS [6/6] 0-9+#"));
      snprintf_P(bot, sizeof(bot), PSTR(">TIME:%02u:%02u:%02u"), rtcHour, rtcMin, rtcSec);
    }
  }
  lcdShowLines(top, bot);
}

void cmosCommitTimeInput() {
  if (cmosLen == 0) return;
  rtcReadNow();
  int y = rtcYear, mo = rtcMonth, d = rtcDay, h = rtcHour, mi = rtcMin, s = rtcSec;
  if (cmosCursor == 4) {
    if (cmosLen == 8) {
      y  = (cmosBuf[0]-'0')*1000 + (cmosBuf[1]-'0')*100 + (cmosBuf[2]-'0')*10 + (cmosBuf[3]-'0');
      mo = (cmosBuf[4]-'0')*10 + (cmosBuf[5]-'0');
      d  = (cmosBuf[6]-'0')*10 + (cmosBuf[7]-'0');
    } else if (cmosLen == 6) {
      y  = 2000 + (cmosBuf[0]-'0')*10 + (cmosBuf[1]-'0');
      mo = (cmosBuf[2]-'0')*10 + (cmosBuf[3]-'0');
      d  = (cmosBuf[4]-'0')*10 + (cmosBuf[5]-'0');
    }
    if (y >= 2025 && y <= 2099 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31)
      rtcSetTime((uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, (uint8_t)s);
  } else if (cmosCursor == 5) {
    if (cmosLen == 6) {
      h  = (cmosBuf[0]-'0')*10 + (cmosBuf[1]-'0');
      mi = (cmosBuf[2]-'0')*10 + (cmosBuf[3]-'0');
      s  = (cmosBuf[4]-'0')*10 + (cmosBuf[5]-'0');
    } else if (cmosLen == 4) {
      h  = (cmosBuf[0]-'0')*10 + (cmosBuf[1]-'0');
      mi = (cmosBuf[2]-'0')*10 + (cmosBuf[3]-'0');
      s  = 0;
    }
    if (h >= 0 && h <= 23 && mi >= 0 && mi <= 59 && s >= 0 && s <= 59)
      rtcSetTime((uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, (uint8_t)s);
  }
  cmosLen = 0; cmosBuf[0] = '\0';
}

void enterShutdown() {
  commitTap();
  dirViewMode = false;
  cmosMenuMode = false;
  idleClockMode = false;
  Serial.println(F("\r\nShutting down CLT/A-DS..."));
  lcdShowLinesPP(F("Shutting down..."), F("Saving state..."));
  lcdSubShowLinesPP(F("Please wait..."), F("DS Shutdown"));
  delay(1200);
  Serial.println(F("Turning off CLT/A-DS..."));
  lcdShowLinesPP(F("Turning off"), F("CLT/A-DS..."));
  lcdSubShowLinesPP(F("Powering down"), F("..."));
  delay(2200);
  // Cut I2C main backlight BEFORE "Now It's safe..." (temporary — does NOT touch CMOS RAM)
  lcdBacklightOn = false;
  lcdExpanderWrite(0x00);
  Serial.println(F("Now It's safe to turn off your CLT/A"));
  haltedMode = true;

  lcdSubShowLinesPP(F("Now It's safe to"), F("power off DS"));
  static const char botMsg[] PROGMEM = "   turn off your CLT/A   ";
  const int len = sizeof(botMsg) - 1;
  char win[17];
  while (true) {
    for (int pos = 0; pos <= len - 16; pos++) {
      memcpy_P(win, botMsg + pos, 16);
      win[16] = '\0';
      lcdShowLinesP(F("Now It's safe to"), win);
      delay(350);
    }
    delay(600);
  }
}

void showDirView() {
  lcdSubShowLinesPP(F("DIR: ARDUINO"), F("S6=^ S10=v S12=X"));
  char top[17], bot[17];
  snprintf(top, sizeof(top), "%-15.15s^", DIR_FILES[dirOffset]);
  if (dirOffset + 1 < DIR_COUNT) snprintf(bot, sizeof(bot), "%-15.15sv", DIR_FILES[dirOffset + 1]);
  else snprintf(bot, sizeof(bot), "(end) [CLS=Exit]");
  lcdShowLines(top, bot);
}

void commitTap() { lastKeyIdx = -1; tapStep = 0; }

void showTypingLine() {
  updateTopStatusBar();
  char bot[17];
  const char *p = inputBuf.c_str();
  size_t ilen = inputBuf.length();
  if (ilen <= 11) snprintf_P(bot, sizeof(bot), PSTR("CLTA>%s"), p);
  else snprintf_P(bot, sizeof(bot), PSTR(">%s"), p + (ilen - 15));
  lcdShowLinesP(F("READY. TYPE HELP"), bot);
}

void updateIdleClock() {
  updateTopStatusBar();
  char bot[17];
  snprintf_P(bot, sizeof(bot), PSTR("CLTA> _  [%s]"), numericMode ? "123" : "ABC");
  lcdShowLinesP(F("CLT/A-DS v1.0"), bot);
  if (serialClockOn) {
    char sbuf[32];
    snprintf(sbuf, sizeof(sbuf), "[RTC] %04u-%02u-%02u %02u:%02u:%02u",
             rtcYear, rtcMonth, rtcDay, rtcHour, rtcMin, rtcSec);
    Serial.println(sbuf);
  }
}

void runCommand(String raw) {
  commitTap();
  raw.trim();
  if (raw.length() == 0) {
    idleClockMode = true;
    updateIdleClock();
    Serial.print(F("\r\nCLTA>"));
    return;
  }

  String upper = raw;
  upper.toUpperCase();
  idleClockMode = false;

  if (upper == "VER") {
    Serial.println(F("\r\nCLT/A-DS 1.0 — Dual-Screen Arduino Uno R3"));
    lcdShowLinesPP(F("CLT/A-DS v1.0"), F("Dual-LCD Ready!"));
  } else if (upper == "CLS") {
    Serial.println(F("\r\n\r\n"));
    idleClockMode = true;
    updateIdleClock();
  } else if (upper == "HELP") {
    Serial.println(F("\r\nVER DIR TYPE MEM DATE TIME SETDATE SETTIME RTCFIX RTCMON CMOS SHUTDOWN ECHO CLS"));
    Serial.println(F("GAMES: DINO RACE REACT GUESS"));
    lcdShowLinesPP(F("CMOS SHUTDOWN"), F("DINO RACE REACT"));
  } else if (upper == "CMOS" || upper == "BIOS") {
    cmosMenuMode = true;
    cmosCursor = 0;
    showCmosMenu();
  } else if (upper == "SHUTDOWN" || upper == "POWEROFF" || upper == "HALT") {
    enterShutdown();
  } else if (upper == "DIR") {
    dirViewMode = true;
    dirOffset = 0;
    showDirView();
  } else if (upper.startsWith("TYPE")) {
    lcdShowLinesPP(F("CLT/A-DS Shell"), F("I2C + 16pin LCD"));
  } else if (upper == "MEM") {
    lcdShowLinesPP(F("SRAM: 2048 bytes"), F("Dual LCD + RTC"));
  } else if (upper == "DATE") {
    rtcReadNow();
    char buf[17];
    snprintf(buf, sizeof(buf), "%04u-%02u-%02u", rtcYear, rtcMonth, rtcDay);
    lcdShowLinesP(F("Current DATE:"), buf);
  } else if (upper == "TIME") {
    rtcReadNow();
    char buf[17];
    if (rtcMin >= 60 || rtcSec >= 60) snprintf_P(buf, sizeof(buf), PSTR("CMOS DEAD"));
    else snprintf(buf, sizeof(buf), "%02u:%02u:%02u", rtcHour, rtcMin, rtcSec);
    lcdShowLinesP(F("Current TIME:"), buf);
  } else if (upper.startsWith("SETDATE ")) {
    int y, mo, d, h, mi, s;
    const char *arg = raw.c_str() + 8;
    if (sscanf(arg, "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) == 6) {
      rtcSetTime((uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, (uint8_t)s);
      lcdShowLinesPP(F("RTC Saved!"), F("Date+Time OK"));
    } else if (sscanf(arg, "%d-%d-%d", &y, &mo, &d) == 3) {
      rtcReadNow();
      rtcSetTime((uint16_t)y, (uint8_t)mo, (uint8_t)d, rtcHour, rtcMin, rtcSec);
      lcdShowLinesPP(F("RTC Date Saved"), F("Time Kept OK"));
    } else {
      lcdShowLinesPP(F("SETDATE Error"), F("YYYY-MM-DD"));
    }
  } else if (upper.startsWith("SETTIME ")) {
    int h, mi, s = 0;
    const char *arg = raw.c_str() + 8;
    int cnt = sscanf(arg, "%d:%d:%d", &h, &mi, &s);
    if (cnt >= 2 && h >= 0 && h < 24 && mi >= 0 && mi < 60 && s >= 0 && s < 60) {
      rtcReadNow();
      rtcSetTime(rtcYear, rtcMonth, rtcDay, (uint8_t)h, (uint8_t)mi, (uint8_t)s);
      char buf[17];
      snprintf(buf, sizeof(buf), "%02d:%02d:%02d", h, mi, s);
      lcdShowLinesP(F("RTC Time Saved"), buf);
    } else {
      lcdShowLinesPP(F("SETTIME Error"), F("Use HH:MM:SS"));
    }
  } else if (upper == "RTCMON ON" || upper == "RTCMON") {
    serialClockOn = true; cmosFlags |= CMOS_FLAG_MON; cmosSave();
    lcdShowLinesPP(F("RTCMON: ON"), F("Saved to CMOS"));
  } else if (upper == "RTCMON OFF") {
    serialClockOn = false; cmosFlags &= ~CMOS_FLAG_MON; cmosSave();
    lcdShowLinesPP(F("RTCMON: OFF"), F("Saved to CMOS"));
  } else if (upper == "DINO") {
    startDino();
  } else if (upper == "RACE") {
    startRace();
  } else if (upper == "REACT") {
    startReact();
  } else if (upper == "GUESS") {
    startGuess();
  } else if (upper.startsWith("ECHO ")) {
    lcdShowLinesP(F("ECHO:"), raw.c_str() + 5);
  } else {
    lcdShowLinesPP(F("Unknown command"), F("Type HELP"));
  }
  Serial.print(F("\r\nCLTA>"));
}

void handleKeypadKey(char k) {
  unsigned long now = millis();
  if (gameHandleKey(k)) return;
  if (cmosMenuMode) {
    if (cmosCursor >= 4 && k >= '0' && k <= '9') {
      uint8_t maxLen = (cmosCursor == 4) ? 8 : 6;
      if (cmosLen < maxLen) {
        cmosBuf[cmosLen++] = k;
        cmosBuf[cmosLen] = '\0';
        showCmosMenu();
      }
      return;
    }
    if (k == 'B') {
      if (cmosLen > 0) { cmosBuf[--cmosLen] = '\0'; showCmosMenu(); }
      else { cmosMenuMode = false; idleClockMode = true; updateIdleClock(); }
      return;
    }
    if (k == '#') {
      if (cmosCursor < 4) { cmosFlags ^= (1 << cmosCursor); cmosSave(); serialClockOn = (cmosFlags & CMOS_FLAG_MON) != 0; }
      else cmosCommitTimeInput();
      showCmosMenu();
      return;
    }
    if (k == 'A' && cmosCursor < 4) {
      cmosFlags ^= (1 << cmosCursor); cmosSave(); serialClockOn = (cmosFlags & CMOS_FLAG_MON) != 0; showCmosMenu();
      return;
    }
    if (k == 'D') { cmosLen = 0; cmosBuf[0] = '\0'; cmosCursor = (cmosCursor + 1) % CMOS_ITEM_COUNT; showCmosMenu(); return; }
    if (k == 'C') { cmosLen = 0; cmosBuf[0] = '\0'; cmosMenuMode = false; idleClockMode = true; updateIdleClock(); return; }
    if (cmosCursor < 4 && (k == '5' || k == '2')) { cmosCursor = (cmosCursor == 0) ? (CMOS_ITEM_COUNT - 1) : (cmosCursor - 1); showCmosMenu(); return; }
    if (cmosCursor < 4 && k == '8') { cmosCursor = (cmosCursor + 1) % CMOS_ITEM_COUNT; showCmosMenu(); return; }
    return;
  }
  if (dirViewMode) {
    if (k == '5' || k == '2') { if (dirOffset > 0) dirOffset--; showDirView(); return; }
    if (k == '8' || k == 'D') { if (dirOffset + 2 < DIR_COUNT) dirOffset++; else dirOffset = 0; showDirView(); return; }
    if (k == 'C' || k == '#' || k == 'B') { dirViewMode = false; idleClockMode = true; updateIdleClock(); return; }
    return;
  }
  if (k == 'A') { commitTap(); numericMode = !numericMode; idleClockMode = false; showTypingLine(); return; }
  if (k == 'B') { commitTap(); if (inputBuf.length() > 0) inputBuf.remove(inputBuf.length() - 1); idleClockMode = false; showTypingLine(); return; }
  if (k == 'C') { commitTap(); inputBuf = ""; idleClockMode = true; updateIdleClock(); return; }
  if (k == 'D') { commitTap(); idleClockMode = false; showTypingLine(); return; }
  if (k == '#') { String cmd = inputBuf; inputBuf = ""; runCommand(cmd); return; }

  int idx = keyToTapIndex(k);
  if (idx < 0) return;
  idleClockMode = false;

  if (numericMode && k != '*') {
    commitTap();
    if (inputBuf.length() < 40) inputBuf += k;
    showTypingLine();
    return;
  }

  const char *chars = MULTI_TAP[idx];
  int len = strlen(chars);
  if (idx == lastKeyIdx && (now - lastTapMs) <= TAP_TIMEOUT_MS && inputBuf.length() > 0) {
    tapStep = (tapStep + 1) % len;
    inputBuf.setCharAt(inputBuf.length() - 1, chars[tapStep]);
  } else {
    tapStep = 0;
    if (inputBuf.length() < 40) inputBuf += chars[0];
    lastKeyIdx = idx;
  }
  lastTapMs = now;
  showTypingLine();
}

void setup() {
  Serial.begin(115200);
  rtcInit();
  keypadInit();
  lcdTopInit();
  lcd2Init();

  lcdShowLinesPP(F("CLT/A-DS v1.0"), F("MAIN: I2C LCD"));
  lcdSubShowLinesPP(F("Starting..."), F("SUB: 16-pin LCD"));
  delay(1000);

  rtcReadNow();
  bool batLost = !rtcCheckMagic() || !rtcIsRunning() || rtcYear < 2025 || rtcYear > 2099 || rtcMonth == 0 || rtcMonth > 12;
  if (batLost) {
    showCmosBatteryWarning();
    rtcSetFromCompileTime();
    cmosFlags = CMOS_DEFAULT;
    cmosSave();
    rtcWriteMagic();
  } else {
    cmosLoad();
  }
  serialClockOn = (cmosFlags & CMOS_FLAG_MON) != 0;

  Serial.println(F("CLT/A-DS v1.0 Ready! (Dual 16x2 LCDs + RTC + 4x4 Keypad)"));
  Serial.print(F("CLTA>"));
  if (cmosFlags & CMOS_FLAG_BOOT) { idleClockMode = false; showTypingLine(); }
  else { idleClockMode = true; updateIdleClock(); }
}

void loop() {
  char k = scanKeypadEdge();
  if (k) handleKeypadKey(k);
  if (lastKeyIdx != -1 && (millis() - lastTapMs) > TAP_TIMEOUT_MS) commitTap();

  gameTick();
  if (activeGame != GAME_NONE) return;

  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (inputBuf.length() > 0) { String cmd = inputBuf; inputBuf = ""; runCommand(cmd); }
    } else if (c == '\b' || c == 127) {
      if (inputBuf.length() > 0) inputBuf.remove(inputBuf.length() - 1);
      showTypingLine();
    } else if (c >= 32 && c <= 126 && inputBuf.length() < 40) {
      idleClockMode = false; inputBuf += c; showTypingLine();
    }
  }

  if (idleClockMode && millis() - lastClockMs >= 200) {
    unsigned long nowMs = millis();
    rtcReadNow();
    bool badRtc = (rtcMin >= 60 || rtcSec >= 60);
    if ((!badRtc && rtcSec != lastShownSec) || (badRtc && (nowMs - lastClockMs >= 1000))) {
      lastClockMs = nowMs;
      lastShownSec = rtcSec;
      updateIdleClock();
    } else if (!badRtc) {
      lastClockMs = nowMs;
    }
  }
}
