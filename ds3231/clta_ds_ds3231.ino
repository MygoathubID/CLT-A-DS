/*
 * =========================================================================
 *  CLT/A-DS — Dual-Screen Command Line Tool for Arduino
 *              (v1.1, DS3231 edition)
 *  Arduino Uno R3 + Dual 1602A LCDs (I2C Top + 16-pin Parallel Bottom)
 *  + DS3231 RTC (I2C 0x68) + 4x4 Matrix Keypad (ZERO extra chips!)
 * =========================================================================
 *  - MAIN Screen (I2C LCD, A4/A5):     CLI Prompt, DIR, CMOS Setup, Games
 *  - SUB Screen  (16-pin 4-bit LCD):   Live Clock / Date / Mode / Game HUD
 *  - Built-in DS3231 RTC driver over Wire.h I2C (0x68, A4=SDA, A5=SCL);
 *    no RTC library needed and NO DS1302 RTC pins — D3/D4 stay free!
 *    (D5 is still LCD2_RS, so the 16-pin LCD wiring is unchanged.)
 *    DS1302 edition: ../clta-ds.ino (repository root).
 *    (CMOS settings live in the Uno's internal EEPROM — the DS3231 has no
 *     battery-backed user RAM; its OSF flag reports battery loss)
 *  - Bottom 16-pin 1602A wiring (4-bit mode):
 *      Pin 1 VSS -> GND        Pin 9  D2 -> (NC)
 *      Pin 2 VDD -> 5V         Pin 10 D3 -> (NC)
 *      Pin 3 V0  -> GND (or 10k pot middle pin for contrast)
 *      Pin 4 RS  -> D5
 *      Pin 5 RW  -> GND        Pin 11 D4 -> A0
 *      Pin 6 E   -> D2         Pin 12 D5 -> A1
 *      Pin 7 D0  -> (NC)       Pin 13 D6 -> A2
 *      Pin 8 D1  -> (NC)       Pin 14 D7 -> A3
 *      Pin 15 A  -> 5V (220ohm resistor recommended)
 *      Pin 16 K  -> GND
 *
 *  v1.1 (same upgrade set as single-screen CLT/A v1.1):
 *  - games split into games.h / games.cpp; NO String class anywhere
 *    (fixed char buffers: input line char[41], LCD lines char[17])
 *  - millis() backup clock: keeps ticking if the DS3231 drops off the I2C
 *    bus and restores a reset RTC. While running on the backup the SUB top
 *    line cycles CMOS DEAD / CHK LINE / CHK BTR every 3500 ms (no MM/DD)
 *    and the bottom line keeps showing the backup time.
 *  - 250 ms real-time I2C LCD (TOP screen) presence probe + auto re-init
 *    when the LCD is plugged back in (the SUB 16-pin LCD is parallel and
 *    cannot be probed).
 *  - CMOS DATE/TIME save fix: the millis() backup is always synced, even
 *    with the DS3231 unplugged (bad values sanitised to 2027-01-01 00:00:00)
 *  - Temporary night mode: SLEEP / DARK / DIM switch the TOP backlight OFF
 *    and blank the SUB display (its backlight is hard-wired to 5V); any
 *    keypad key wakes without typing; WAKE / LIGHT also wakes.
 *  - LED ON / LED OFF are accepted but report "Not fitted": removing the
 *    DS1302 frees D3/D4 only (D5 stays LCD2_RS), and an RGB module needs
 *    3 pins — so the RGB status LED of CLT/A v1.1 is omitted on CLT/A-DS
 *    as well. D3/D4 are left free for future expansion.
 *  - SHUTDOWN: non-blocking marquee shown on the SUB screen (still lit after
 *    the TOP backlight goes off); restart with RESET or power cycle.
 *  - DS1302 (3-wire D3/D4/D5) edition: ../clta-ds.ino (repository root).
 *
 *  KEY MAP: S4(A)=ABC/123 toggle, S8(B)=DEL, S12(C)=CLS/Exit,
 *           S15(#)=Enter/confirm, S16(D)=next item/redraw line.
 * =========================================================================
 */

#include <Wire.h>
#include <EEPROM.h>
#include "games.h"

// ---- Pin configuration ----
// DS3231 RTC sits on the shared hardware I2C bus: A4=SDA, A5=SCL, addr 0x68
// (same Wire bus as the 1602A LCD at 0x27/0x3F). Removing the DS1302 frees
// D3 and D4; D5 stays LCD2_RS (the 16-pin LCD wiring is unchanged).
const uint8_t RTC_I2C_ADDR = 0x68;

const uint8_t LCD2_RS = 5;   // dedicated RS now (no DS1302 CLK sharing)
const uint8_t LCD2_E  = 2;   // dedicated enable pin for Bottom LCD
const uint8_t LCD2_D4 = A0;
const uint8_t LCD2_D5 = A1;
const uint8_t LCD2_D6 = A2;
const uint8_t LCD2_D7 = A3;

const uint8_t ROW_PINS[4] = { 9, 8, 7, 6 };      // R1..R4 (D9..D6)
const uint8_t COL_PINS[4] = { 10, 11, 12, 13 };  // C1..C4 (D10..D13)

// Forward declarations for functions used before their definition
char scanKeypadEdge();
bool rtcCheckMagic();
bool rtcIsRunning();

// =========================================================================
//  1A) TOP Screen — Direct PCF8574 I2C 1602A LCD (A4/A5)
// =========================================================================
uint8_t lcdAddr = 0x27;
const uint8_t LCD_BACKLIGHT = 0x08;
const uint8_t LCD_ENABLE    = 0x04;
const uint8_t LCD_RS        = 0x01;
bool lcdBacklightOn = true;
bool lcdPresent = false;          // TOP I2C LCD ACKed on the last probe
bool tempDarkMode = false;        // temporary night mode (SLEEP/DARK/DIM)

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
  // HD44780: clear display (0x01) takes up to 1.52 ms, return home (0x02)
  // 1.64 ms. delay(3) leaves a comfortable margin.
  if (cmd == 0x01 || cmd == 0x02) delay(3);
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
    if (Wire.endTransmission() == 0) {
      lcdPresent = true;
      return candidates[i];
    }
  }
  lcdPresent = false;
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

// Both buffers are char[17] = 16 visible columns + NUL, checked on every use.
void lcdTopShowLines(const char *top, const char *bot) {
  char t[17], b[17];
  snprintf_P(t, sizeof(t), PSTR("%-16.16s"), top);
  snprintf_P(b, sizeof(b), PSTR("%-16.16s"), bot);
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
//      (No DS1302 on this edition: D5 is a plain LCD2 RS line)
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
  digitalWrite(LCD2_RS, rs);
  lcd2WriteNibble(value >> 4);
  lcd2WriteNibble(value & 0x0F);
}

void lcd2Command(uint8_t cmd) {
  lcd2Send(cmd, LOW);
  if (cmd == 0x01 || cmd == 0x02) delay(3);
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
  snprintf_P(t, sizeof(t), PSTR("%-16.16s"), top);
  snprintf_P(b, sizeof(b), PSTR("%-16.16s"), bot);
  lcd2SetCursor(0, 0);
  for (uint8_t i = 0; i < 16; i++) lcd2Char((uint8_t)t[i]);
  lcd2SetCursor(0, 1);
  for (uint8_t i = 0; i < 16; i++) lcd2Char((uint8_t)b[i]);
}

void lcdSubShowLinesP(const __FlashStringHelper *top, const char *bot) {
  char t[17];
  strncpy_P(t, (const char *)top, 16);
  t[16] = '\0';
  lcdSubShowLines(t, bot);
}

void lcdSubShowLinesPP(const __FlashStringHelper *top, const __FlashStringHelper *bot) {
  char t[17], b[17];
  strncpy_P(t, (const char *)top, 16); t[16] = '\0';
  strncpy_P(b, (const char *)bot, 16); b[16] = '\0';
  lcdSubShowLines(t, b);
}

// Default MAIN interactive output goes to the crisp I2C LCD (TOP Screen)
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
//  2) Built-in DS3231 RTC driver — pure Wire.h I2C (0x68), no library
//     Registers 0x00..0x06: sec, min, hour, dow, date, month, year (BCD)
// =========================================================================
uint16_t rtcYear  = 2026;
uint8_t  rtcMonth = 12;
uint8_t  rtcDay   = 30;
uint8_t  rtcHour  = 0;
uint8_t  rtcMin   = 0;
uint8_t  rtcSec   = 0;
bool rtcPresent = false;          // DS3231 ACKed its I2C address on the last read

static inline uint8_t bcdToDec(uint8_t b) { return ((b >> 4) * 10) + (b & 0x0F); }
static inline uint8_t decToBcd(uint8_t d) { return ((d / 10) << 4) | (d % 10); }

bool rtcTimeValid() {
  return rtcHour < 24 && rtcMin < 60 && rtcSec < 60;
}

bool rtcDateValid(uint16_t y, uint8_t mo, uint8_t d) {
  return y >= 2000 && y <= 2099 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31;
}

// =========================================================================
//  2b) millis() backup clock
//  Once a valid DS3231 time has been seen (read or written), the clock keeps
//  running from millis() if the DS3231 drops off the bus, until it answers
//  again.  Global state = 13 bytes of SRAM.
// =========================================================================
bool swHasSync = false;           // valid RTC time read, or set by SETDATE/SETTIME/RTCFIX/CMOS
bool rtcFallbackActive = false;   // DS3231 not answering: running on the millis() backup
uint16_t swYear = 2026;
uint8_t swMonth = 12, swDay = 31, swHour = 0, swMin = 0, swSec = 0;
unsigned long swSyncedAtMs = 0;   // millis() when swYear..swSec was exact (wrap-safe diffs)

bool isLeapYear(uint16_t y) {
  return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

uint8_t daysInMonth(uint16_t y, uint8_t mo) {
  static const uint8_t dm[12] PROGMEM = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  if (mo < 1 || mo > 12) return 31;
  uint8_t d = pgm_read_byte(&dm[mo - 1]);
  if (mo == 2 && isLeapYear(y)) d = 29;
  return d;
}

// Copies the current rtcYear..rtcSec into the millis() backup (after a sane
// DS3231 read, or after SETDATE/SETTIME/RTCFIX/CMOS wrote a new time).
void swSyncFromCurrent() {
  swYear = rtcYear; swMonth = rtcMonth; swDay = rtcDay;
  swHour = rtcHour; swMin = rtcMin; swSec = rtcSec;
  swSyncedAtMs = millis();
  swHasSync = true;
  rtcFallbackActive = false;
}

// Advances swYear..swSec by `secs` seconds (Gregorian calendar, leap years).
void swAddSeconds(unsigned long secs) {
  unsigned long days = secs / 86400UL;
  unsigned long tod = (unsigned long)swHour * 3600UL + (unsigned long)swMin * 60UL +
                      (unsigned long)swSec + (secs % 86400UL);
  days += tod / 86400UL;
  tod %= 86400UL;
  swHour = (uint8_t)(tod / 3600UL);
  swMin  = (uint8_t)((tod % 3600UL) / 60UL);
  swSec  = (uint8_t)(tod % 60UL);
  while (days > 0) {
    uint8_t left = (uint8_t)(daysInMonth(swYear, swMonth) - swDay);
    if (days <= left) { swDay = (uint8_t)(swDay + days); break; }
    days -= (unsigned long)left + 1UL;
    swDay = 1;
    if (++swMonth > 12) {
      swMonth = 1;
      if (++swYear > 2099) swYear = 2000;
    }
  }
}

// Brings the backup up to "now" (whole seconds only) and fills rtcYear..rtcSec.
void swAdvanceAndFill() {
  unsigned long elapsed = (unsigned long)(millis() - swSyncedAtMs) / 1000UL;
  if (elapsed > 0) {
    swAddSeconds(elapsed);
    swSyncedAtMs += elapsed * 1000UL;   // keeps the sub-second remainder
  }
  rtcYear = swYear; rtcMonth = swMonth; rtcDay = swDay;
  rtcHour = swHour; rtcMin = swMin; rtcSec = swSec;
}

// ---- Low-level DS3231 I2C helpers (shared Wire bus, A4=SDA / A5=SCL) ----
// Single register write: START, addr, reg, value, STOP. true = ACK received.
bool rtcI2cWriteReg(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(RTC_I2C_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// Burst read from `reg` with auto-increment: repeated START then requestFrom.
// true = ACK + all n bytes received (false = unplugged / wiring fault).
bool rtcI2cReadRegs(uint8_t reg, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(RTC_I2C_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;  // repeated START; NAK = absent
  if (Wire.requestFrom((uint8_t)RTC_I2C_ADDR, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = (uint8_t)Wire.read();
  return true;
}

// DS3231 control (0x0E): EOSC=0 (oscillator keeps running on VBAT), INTCN=1,
// RS=11 (square wave off, not needed) -> 0x1C.  Status (0x0F) bit7 = OSF:
// 1 = the oscillator stopped at some point (battery dead / chip never set).
const uint8_t DS3231_REG_CTRL = 0x0E;
const uint8_t DS3231_REG_STAT = 0x0F;
const uint8_t DS3231_CTRL_RUN = 0x1C;

bool rtcOsfSet() {
  uint8_t st = 0;
  if (!rtcI2cReadRegs(DS3231_REG_STAT, &st, 1)) return true;
  return (st & 0x80) != 0;
}

void rtcClearOsf() {
  uint8_t st = 0;
  if (!rtcI2cReadRegs(DS3231_REG_STAT, &st, 1)) return;
  rtcI2cWriteReg(DS3231_REG_STAT, st & 0x7F);  // write OSF=0 -> clear the flag
}

void rtcInit() {
  Wire.begin();                 // shared bus with the LCD driver (A4=SDA, A5=SCL)
  delay(10);
  Wire.beginTransmission(RTC_I2C_ADDR);
  rtcPresent = (Wire.endTransmission() == 0);
  if (rtcPresent) {
    rtcI2cWriteReg(DS3231_REG_CTRL, DS3231_CTRL_RUN);  // battery osc ON, 24H use
  }
}

// Day of week 1..7 (1 = Sunday) for DS3231 register 0x03 (Sakamoto formula).
uint8_t rtcDayOfWeek(uint16_t y, uint8_t m, uint8_t d) {
  static const uint8_t t[12] PROGMEM = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (m < 3) y -= 1;
  uint8_t w = (uint8_t)((y + y / 4 - y / 100 + y / 400 + pgm_read_byte(&t[m - 1]) + d) % 7);
  return (uint8_t)(w + 1);
}

// Writes the DS3231 clock registers 0x00..0x06 in 24-hour mode (one burst write).
//   0x00 seconds: BCD (bit7 always 0; writing it also resets the 1 Hz divider)
//   0x01 minutes: BCD 00..59
//   0x02 hours  : bit6 = 12/24 select -> ALWAYS 0 = 24H mode (BCD 00..23 in bits 5..0;
//                 bit6=1 would select 12H mode where bit5 = PM, bits 4..0 = 01..12)
//   0x03 day of week: 1..7 (1 = Sunday, computed from the date)
//   0x04 date   : BCD 01..31
//   0x05 month  : bit7 = century (0), bits 4..0 = BCD 01..12
//   0x06 year   : BCD 00..99 (2000 + yy)
// Out-of-range values are rejected (returns false) instead of being masked
// into garbage BCD digits. Returns false too when the DS3231 does not ACK
// (unplugged / wiring fault) — callers then keep running on the millis() clock.
bool rtcSetTime(uint16_t y, uint8_t mo, uint8_t d, uint8_t h, uint8_t mi, uint8_t s) {
  if (mo < 1 || mo > 12) return false;
  if (d < 1 || d > 31) return false;
  if (h > 23) return false;
  if (mi > 59 || s > 59) return false;
  uint16_t yy = (y >= 2000) ? (uint16_t)(y - 2000) : y;
  if (yy > 99) return false;

  uint8_t dow = rtcDayOfWeek((uint16_t)(2000 + yy), mo, d);
  Wire.beginTransmission(RTC_I2C_ADDR);
  Wire.write(0x00);                   // start at seconds, auto-increment 0x00..0x06
  Wire.write(decToBcd(s) & 0x7F);     // seconds (bit7 = 0)
  Wire.write(decToBcd(mi) & 0x7F);    // minutes
  Wire.write(decToBcd(h) & 0x3F);     // bit6=0 -> 24H mode, bits 5..0 = BCD hour
  Wire.write(dow & 0x07);             // day of week 1..7
  Wire.write(decToBcd(d) & 0x3F);     // date
  Wire.write(decToBcd(mo) & 0x1F);    // month (century bit7 = 0)
  Wire.write(decToBcd((uint8_t)yy));  // year 00..99
  bool ok = (Wire.endTransmission() == 0);
  // Keep the cached fields in step with what was written (the backup itself is
  // refreshed by the callers that accept a new time: SETDATE/SETTIME/RTCFIX/CMOS).
  rtcYear = (uint16_t)(2000 + yy); rtcMonth = mo; rtcDay = d;
  rtcHour = h; rtcMin = mi; rtcSec = s;
  uint8_t rb = 0;
  bool vOk = rtcI2cReadRegs(0x02, &rb, 1);   // read back the hour register
  Serial.print(F("[RTC SET] 0x02 wrote=0x"));
  Serial.print(decToBcd(h) & 0x3F, HEX);
  Serial.print(F(" read=0x"));
  if (vOk) Serial.println(rb, HEX); else Serial.println(F("--"));
  return ok && vOk;
}

// Reads the DS3231 clock registers 0x00..0x06 into rtcYear/Month/Day/Hour/Min/Sec.
//   0x02 hours: bit6 = 12/24 select. 0 -> 24H mode (BCD 00..23, bits 5..0);
//               1 -> 12H mode (bit5 = PM, bits 4..0 = BCD 01..12) converted to 0..23.
//   0x05 month: bit7 = century -> year += 100 (outside 2000..2099, rejected by rtcDateValid).
// A missing DS3231 (I2C NAK) leaves every field as 0xFF/0xFFFF garbage, so
// the millis() backup takes over (or CMOS DEAD shows when there is no backup).
// Read values are NOT clamped here; rtcTimeValid() / rtcDateValid() check them
// (hour 0..23, min/sec 0..59, month 1..12, day 1..31) before use.
void rtcReadNow() {
  uint8_t r[7];
  if (rtcI2cReadRegs(0x00, r, 7)) {
    rtcPresent = true;
    rtcSec   = bcdToDec(r[0] & 0x7F);
    rtcMin   = bcdToDec(r[1] & 0x7F);
    uint8_t rawH = r[2];
    if (rawH & 0x40) {
      // 12-hour mode: bit6=1, bit5=PM, bits 4..0 = hour 01..12
      uint8_t hr12 = bcdToDec(rawH & 0x1F);
      bool pm = (rawH & 0x20) != 0;
      if (pm && hr12 < 12) hr12 += 12;
      if (!pm && hr12 == 12) hr12 = 0;
      rtcHour = hr12;
    } else {
      // 24-hour mode: bit6=0, bits 5..0 = BCD hour 00..23
      rtcHour = bcdToDec(rawH & 0x3F);
    }
    rtcDay   = bcdToDec(r[4] & 0x3F);
    rtcMonth = bcdToDec(r[5] & 0x1F);
    rtcYear  = 2000 + bcdToDec(r[6]) + ((r[5] & 0x80) ? 100 : 0);
  } else {
    rtcPresent = false;
    rtcSec = 0xFF; rtcMin = 0xFF; rtcHour = 0xFF;
    rtcDay = 0xFF; rtcMonth = 0xFF; rtcYear = 0xFFFF;
  }

  // ---- millis() backup clock ----
  bool regsValid = rtcDateValid(rtcYear, rtcMonth, rtcDay) && rtcTimeValid();
  if (rtcPresent && regsValid && rtcYear >= 2025) {
    // DS3231 answered with a sane running time (also the reconnect case).
    rtcFallbackActive = false;
    swSyncFromCurrent();
  } else if (rtcPresent && swHasSync && regsValid &&
             (rtcYear < 2025 || !rtcCheckMagic() || !rtcIsRunning())) {
    // DS3231 answers but was reset (battery lost): push the backup time back in.
    // (An unplugged DS3231 fails at the I2C ACK above -> !rtcPresent, which
    //  falls through to the millis() fallback branch instead.)
    swAdvanceAndFill();
    if (rtcSetTime(rtcYear, rtcMonth, rtcDay, rtcHour, rtcMin, rtcSec)) {
      swSyncFromCurrent();
      rtcWriteMagic();
    }
  } else if (swHasSync) {
    // DS3231 silent / garbage: keep the clock alive from millis().
    rtcFallbackActive = true;
    swAdvanceAndFill();
  }
}

bool rtcIsRunning() { return rtcPresent && !rtcOsfSet(); }

// DS3231 has no battery-backed user RAM: the "magic" is the DS3231 OSF flag
// (status 0x0F bit7 = oscillator stopped -> battery lost / never initialized)
// and the CMOS flags live in the Uno's internal EEPROM byte 0 (bit7 = valid).
const uint8_t EEPROM_ADDR_FLAGS = 0;
const uint8_t CMOS_FLAG_BL   = 0x01; // 1 = LCD backlight ON
const uint8_t CMOS_FLAG_12H  = 0x02; // 1 = 12-hour clock
const uint8_t CMOS_FLAG_BOOT = 0x04; // 1 = Boot to prompt (0 = clock)
const uint8_t CMOS_FLAG_MON  = 0x08; // 1 = Serial live clock ON
const uint8_t CMOS_FLAG_VALID = 0x80; // 1 = EEPROM byte holds saved flags
const uint8_t CMOS_DEFAULT   = CMOS_FLAG_BL;

uint8_t cmosFlags = CMOS_DEFAULT;

bool rtcCheckMagic() {
  return rtcPresent && !rtcOsfSet();
}

void rtcWriteMagic() {
  rtcI2cWriteReg(DS3231_REG_CTRL, DS3231_CTRL_RUN); // battery osc ON
  rtcClearOsf();                                     // OSF=0 -> time is valid
}

void cmosLoad() {
  uint8_t raw = EEPROM.read(EEPROM_ADDR_FLAGS);
  if (raw & CMOS_FLAG_VALID) cmosFlags = raw & 0x7F;
  else                       cmosFlags = CMOS_DEFAULT;
  lcdBacklightOn = (cmosFlags & CMOS_FLAG_BL) != 0;
}

void cmosSave() {
  EEPROM.update(EEPROM_ADDR_FLAGS, (uint8_t)(CMOS_FLAG_VALID | (cmosFlags & 0x7F)));
  lcdBacklightOn = (cmosFlags & CMOS_FLAG_BL) != 0;
  lcdExpanderWrite(0x00);
}

// Scrolling "CMOS Battery is dead." warning shown on boot when the RTC lost power.
//  - Never blocks forever: at most CMOS_WARN_MAX_PASSES scroll passes.
//  - Any keypad key press skips the rest immediately.
//  - TOP (I2C): "Warning!" + scrolling message; SUB: "CLT/A-DS BIOS" / "CMOS Check FAIL".
const uint8_t  CMOS_WARN_MAX_PASSES = 2;
const uint16_t CMOS_WARN_STEP_MS    = 200;

void showCmosBatteryWarning() {
  static const char msg[] PROGMEM = "The CMOS Battery is dead.";
  const int len = sizeof(msg) - 1;
  char win[17];
  Serial.println(F("Warning! The CMOS Battery is dead."));
  lcdSubShowLinesPP(F("CLT/A-DS BIOS"), F("CMOS Check FAIL"));
  bool skipped = false;
  for (uint8_t pass = 0; pass < CMOS_WARN_MAX_PASSES && !skipped; pass++) {
    // Pad 4 spaces on each side so the scroll starts and ends cleanly
    for (int pos = -4; pos <= len - 12; pos++) {
      if (scanKeypadEdge() != 0) { skipped = true; break; } // any key = skip
      for (int i = 0; i < 16; i++) {
        int idx = pos + i;
        win[i] = (idx >= 0 && idx < len) ? (char)pgm_read_byte(&msg[idx]) : ' ';
      }
      win[16] = '\0';
      lcdShowLinesP(F("Warning!"), win);
      delay(CMOS_WARN_STEP_MS);
    }
  }
  if (skipped) Serial.println(F("[WARN] Skipped by key press."));
}

void rtcSetFromCompileTime() {
  static const char months[] PROGMEM = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char monStr[4] = { __DATE__[0], __DATE__[1], __DATE__[2], '\0' };
  const char *p = strstr_P(months, monStr);
  uint8_t mo = p ? ((p - months) / 3) + 1 : 1;
  uint8_t d  = atoi(__DATE__ + 4);
  uint16_t y = atoi(__DATE__ + 7);
  uint8_t h  = atoi(__TIME__);
  uint8_t mi = atoi(__TIME__ + 3);
  uint8_t s  = atoi(__TIME__ + 6);
  rtcSetTime(y, mo, d, h, mi, s);  // compile-time values are always in range
}

// Mixed seed for randomSeed(): micros() + millis() + RTC fields
// (rtcSec/rtcMin/rtcHour/rtcDay/rtcMonth). Used by the games.
// A0 is a SUB LCD data pin on CLT/A-DS, so no analogRead(A0) noise here.
uint32_t cltaRandomSeed() {
  rtcReadNow();
  uint32_t seed = (uint32_t)micros();
  seed = seed * 31UL + (uint32_t)millis();
  seed = seed * 31UL + (uint32_t)rtcSec;
  seed = seed * 31UL + (uint32_t)rtcMin * 60UL + (uint32_t)rtcHour;
  seed = seed * 31UL + (uint32_t)rtcDay * 31UL + (uint32_t)rtcMonth;
  return seed;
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
//  4) CLT/A-DS Dual-Screen Shell (fixed char buffers only — no String / no heap)
// =========================================================================
const uint8_t INPUT_MAX = 40;            // max command length
char inputBuf[INPUT_MAX + 1] = "";       // 40 chars + NUL terminator
uint8_t inputLen = 0;

bool idleClockMode = true;
bool serialClockOn = false;
unsigned long lastClockMs = 0;
uint8_t lastShownSec = 255;

// CMOS error banner cycling: CMOS DEAD -> CHK LINE -> CHK BTR every 3.5 s
const unsigned long CMOS_ERR_CYCLE_MS = 3500UL;
uint8_t lastCmosErrIdx = 0xFF;           // 0xFF = armed (not currently showing an error)
uint8_t lastIdleMode = 0xFF;             // 0 = dead, 1 = millis() backup, 2 = normal RTC

// ---- Shell input helpers (fixed buffers) ----
void inputClear() {
  inputLen = 0;
  inputBuf[0] = '\0';
}

bool inputAppend(char c) {
  if (inputLen >= INPUT_MAX) return false;
  inputBuf[inputLen++] = c;
  inputBuf[inputLen] = '\0';
  return true;
}

bool inputBackspace() {
  if (inputLen == 0) return false;
  inputBuf[--inputLen] = '\0';
  return true;
}

void inputSetLast(char c) {
  if (inputLen > 0) inputBuf[inputLen - 1] = c;
}

void trimInPlace(char *s) {
  uint8_t start = 0;
  while (s[start] && isspace((unsigned char)s[start])) start++;
  uint8_t n = strlen(s);
  uint8_t end = n;
  while (end > start && isspace((unsigned char)s[end - 1])) end--;
  uint8_t w = 0;
  for (uint8_t r = start; r < end; r++) s[w++] = s[r];
  s[w] = '\0';
}

void toUpperInPlace(char *s) {
  for (; *s; s++) {
    if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 'a' + 'A');
  }
}

// Prefix test against a PROGMEM (PSTR) prefix, so command names stay in Flash.
bool startsWithP(const char *s, const char *flashPrefix) {
  uint8_t i = 0;
  char c;
  while ((c = (char)pgm_read_byte(flashPrefix + i)) != '\0') {
    if (s[i] != c) return false;
    i++;
  }
  return true;
}

// ---- Virtual file list (DIR viewer), stored in Flash: 6 records x 16 chars ----
const uint8_t DIR_COUNT = 6;
const char DIR_DATA[] PROGMEM =
  "KERNEL.BIN  54K "   // record 0
  "BOOT.CFG    128 "   // record 1
  "SYSTEM.CFG   64 "   // record 2
  "README.TXT  256 "   // record 3
  "KEYPAD.DRV   16 "   // record 4
  "CLOCK.BIN     8 ";  // record 5

// Copies record `i` (16 chars) from Flash into `out` (needs 17 bytes) + NUL.
void dirNameAt(uint8_t i, char *out) {
  memcpy_P(out, DIR_DATA + (uint16_t)i * 16, 16);
  out[16] = '\0';
}

bool dirViewMode = false;
int dirOffset = 0;

// ---- CMOS / BIOS Setup menu ----
bool cmosMenuMode = false;
uint8_t cmosCursor = 0;
char cmosBuf[9] = "";       // up to 8 digits + NUL
uint8_t cmosLen = 0;
const uint8_t CMOS_ITEM_COUNT = 6;

// ---- Shutdown / halt state (replaces the old blocking while(true) loop) ----
//  After SHUTDOWN the TOP backlight is switched off (temporary — CMOS RAM is
//  not touched) and systemHalted becomes true. loop() then only runs
//  shutdownTick(), a non-blocking marquee that is shown on the SUB screen
//  (its backlight is hard-wired to 5V, so it stays readable) and mirrored on
//  the dark TOP screen. There is intentionally no keypad exit: restart with
//  the hardware RESET button or by cycling power.
bool systemHalted = false;
static const char HALT_MSG[] PROGMEM = "   turn off your CLT/A   ";
const uint8_t HALT_MSG_LEN = sizeof(HALT_MSG) - 1;   // 25 chars
const uint8_t HALT_MAX_POS = HALT_MSG_LEN - 16;      // 9 scroll steps
uint8_t haltPos = 0;
unsigned long haltNextMs = 0;

void shutdownTick() {
  unsigned long now = millis();
  if ((long)(now - haltNextMs) < 0) return;
  char win[17];
  memcpy_P(win, HALT_MSG + haltPos, 16);
  win[16] = '\0';
  lcdSubShowLinesP(F("Now It's safe to"), win);    // visible SUB screen marquee
  lcdShowLinesP(F("Now It's safe to"), win);       // mirrored on the dark TOP screen
  if (haltPos >= HALT_MAX_POS) {
    haltPos = 0;
    haltNextMs = now + 600;  // short pause before the marquee loops again
  } else {
    haltPos++;
    haltNextMs = now + 350;
  }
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
      snprintf_P(top, sizeof(top), PSTR("DATE YYYYMMDD"));
      snprintf_P(bot, sizeof(bot), PSTR(">DATE:%s_"), cmosBuf);
    } else {
      snprintf_P(top, sizeof(top), PSTR("CMOS[5/6] S15=OK"));
      snprintf_P(bot, sizeof(bot), PSTR(">DATE:%04u-%02u-%02u"), rtcYear, rtcMonth, rtcDay);
    }
  } else {
    rtcReadNow();
    if (cmosLen > 0) {
      snprintf_P(top, sizeof(top), PSTR("TIME HHMMSS"));
      snprintf_P(bot, sizeof(bot), PSTR(">TIME:%s_"), cmosBuf);
    } else {
      snprintf_P(top, sizeof(top), PSTR("CMOS[6/6] S15=OK"));
      snprintf_P(bot, sizeof(bot), PSTR(">TIME:%02u:%02u:%02u"), rtcHour, rtcMin, rtcSec);
    }
  }
  lcdShowLines(top, bot);
}

void cmosCommitTimeInput() {
  if (cmosLen == 0) return;
  rtcReadNow();
  int y = rtcYear, mo = rtcMonth, d = rtcDay, h = rtcHour, mi = rtcMin, s = rtcSec;
  if (y < 2025 || y > 2099) y = 2027;
  if (mo < 1 || mo > 12) mo = 1;
  if (d < 1 || d > 31) d = 1;
  if (h < 0 || h > 23) h = 0;
  if (mi < 0 || mi > 59) mi = 0;
  if (s < 0 || s > 59) s = 0;
  bool changed = false;
  if (cmosCursor == 4) {
    // Accepts YYYYMMDD (8 digits) or YYMMDD (6 digits)
    if (cmosLen == 8) {
      y  = (cmosBuf[0]-'0')*1000 + (cmosBuf[1]-'0')*100 + (cmosBuf[2]-'0')*10 + (cmosBuf[3]-'0');
      mo = (cmosBuf[4]-'0')*10 + (cmosBuf[5]-'0');
      d  = (cmosBuf[6]-'0')*10 + (cmosBuf[7]-'0');
    } else if (cmosLen == 6) {
      y  = 2000 + (cmosBuf[0]-'0')*10 + (cmosBuf[1]-'0');
      mo = (cmosBuf[2]-'0')*10 + (cmosBuf[3]-'0');
      d  = (cmosBuf[4]-'0')*10 + (cmosBuf[5]-'0');
    }
    if (y >= 2025 && y <= 2099 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31) changed = true;
  } else if (cmosCursor == 5) {
    // Accepts HHMMSS (6 digits) or HHMM (4 digits, sec=0)
    if (cmosLen == 6) {
      h  = (cmosBuf[0]-'0')*10 + (cmosBuf[1]-'0');
      mi = (cmosBuf[2]-'0')*10 + (cmosBuf[3]-'0');
      s  = (cmosBuf[4]-'0')*10 + (cmosBuf[5]-'0');
    } else if (cmosLen == 4) {
      h  = (cmosBuf[0]-'0')*10 + (cmosBuf[1]-'0');
      mi = (cmosBuf[2]-'0')*10 + (cmosBuf[3]-'0');
      s  = 0;
    }
    if (h >= 0 && h <= 23 && mi >= 0 && mi <= 59 && s >= 0 && s <= 59) changed = true;
  }
  if (changed) {
    rtcYear = (uint16_t)y; rtcMonth = (uint8_t)mo; rtcDay = (uint8_t)d;
    rtcHour = (uint8_t)h;  rtcMin = (uint8_t)mi;   rtcSec = (uint8_t)s;
    bool hwOk = rtcSetTime((uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, (uint8_t)s);
    // Always sync software millis() backup clock even when DS3231 is unplugged!
    swSyncFromCurrent();
    rtcFallbackActive = !hwOk;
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
  // Turn off the TOP backlight BEFORE "Now It's safe..." (temporary — does NOT touch CMOS RAM)
  lcdBacklightOn = false;
  lcdExpanderWrite(0x00);
  Serial.println(F("Now It's safe to turn off your CLT/A"));
  Serial.println(F("(Restart: press the RESET button or cycle power)"));
  // Halted state instead of while(true): loop() keeps calling shutdownTick()
  // (non-blocking marquee) and ignores keypad / Serial input until reset.
  systemHalted = true;
  haltPos = 0;
  haltNextMs = millis();
  shutdownTick();
}

void showDirView() {
  lcdSubShowLinesPP(F("DIR: ARDUINO"), F("S6=^ S10=v S12=X"));
  char top[17], bot[17], fname[17];
  dirNameAt(dirOffset, fname);
  snprintf_P(top, sizeof(top), PSTR("%-15.15s^"), fname);
  if (dirOffset + 1 < DIR_COUNT) {
    dirNameAt(dirOffset + 1, fname);
    snprintf_P(bot, sizeof(bot), PSTR("%-15.15sv"), fname);
  } else {
    snprintf_P(bot, sizeof(bot), PSTR("(end) S12=Exit"));
  }
  lcdShowLines(top, bot);
}

void commitTap() { lastKeyIdx = -1; tapStep = 0; }

void showTypingLine() {
  updateSubStatusBar();
  char bot[17];
  // Fixed stack buffer — never fails under low SRAM (no String concat!)
  if (inputLen <= 11) {
    snprintf_P(bot, sizeof(bot), PSTR("CLTA>%s"), inputBuf);
  } else {
    snprintf_P(bot, sizeof(bot), PSTR(">%s"), inputBuf + (inputLen - 15));
  }
  lcdShowLinesP(F("READY. TYPE HELP"), bot);
}

// Current index of the CMOS error banner: 0 = CMOS DEAD, 1 = CHK LINE, 2 = CHK BTR.
// Changes every CMOS_ERR_CYCLE_MS (3.5 s).
uint8_t cmosErrIdx() {
  return (uint8_t)((millis() / CMOS_ERR_CYCLE_MS) % 3);
}

static const __FlashStringHelper* cmosErrMsg() {
  switch (cmosErrIdx()) {
    case 0:  return F("CMOS DEAD");
    case 1:  return F("CHK LINE");
    default: return F("CHK BTR");
  }
}

// SUB (16-pin) screen status bar: top line = title + input mode, bottom line =
// date/time.  States:
//   normal RTC : "MM/DD   HH:MM:SS" (or 12H AM/PM)
//   fallback   : top line cycles CMOS DEAD / CHK LINE / CHK BTR every 3.5 s
//                (no MM/DD), bottom line "TIME HH:MM:SS" from the millis() backup
//   dead (no RTC, no backup): bottom "--/-- <cycling error>"
void updateSubStatusBar() {
  rtcReadNow();
  char t[17], b[17];
  const char *modeStr = numericMode ? "123" : "ABC";
  if (rtcFallbackActive) {
    switch (cmosErrIdx()) {
      case 0:  snprintf_P(t, sizeof(t), PSTR("CMOS DEAD  [%s]"), modeStr); break;
      case 1:  snprintf_P(t, sizeof(t), PSTR("CHK LINE   [%s]"), modeStr); break;
      default: snprintf_P(t, sizeof(t), PSTR("CHK BTR    [%s]"), modeStr); break;
    }
    if (cmosFlags & CMOS_FLAG_12H) {
      uint8_t h12 = rtcHour % 12;
      if (h12 == 0) h12 = 12;
      snprintf_P(b, sizeof(b), PSTR("TIME %s%02u:%02u:%02u"),
                 (rtcHour >= 12) ? "PM" : "AM", h12, rtcMin, rtcSec);
    } else {
      snprintf_P(b, sizeof(b), PSTR("TIME %02u:%02u:%02u"), rtcHour, rtcMin, rtcSec);
    }
  } else if (!rtcTimeValid()) {
    char ebuf[10];
    strncpy_P(ebuf, (const char *)cmosErrMsg(), 9); ebuf[9] = '\0';
    snprintf_P(t, sizeof(t), PSTR("CLT/A-DS   [%s]"), modeStr);
    snprintf_P(b, sizeof(b), PSTR("--/-- %9s"), ebuf);
  } else if (cmosFlags & CMOS_FLAG_12H) {
    uint8_t h12 = rtcHour % 12;
    if (h12 == 0) h12 = 12;
    snprintf_P(t, sizeof(t), PSTR("CLT/A-DS   [%s]"), modeStr);
    snprintf_P(b, sizeof(b), PSTR("%02u/%02u %s%02u:%02u:%02u"),
               rtcMonth, rtcDay, (rtcHour >= 12) ? "PM" : "AM", h12, rtcMin, rtcSec);
  } else {
    snprintf_P(t, sizeof(t), PSTR("CLT/A-DS   [%s]"), modeStr);
    snprintf_P(b, sizeof(b), PSTR("%02u/%02u   %02u:%02u:%02u"),
               rtcMonth, rtcDay, rtcHour, rtcMin, rtcSec);
  }
  lcdSubShowLines(t, b);
}

void updateIdleClock() {
  updateSubStatusBar();
  char bot[17];
  snprintf_P(bot, sizeof(bot), PSTR("CLTA> _  [%s]"), numericMode ? "123" : "ABC");
  lcdShowLinesP(F("CLT/A-DS v1.1"), bot);
  if (serialClockOn) {
    char sbuf[44];
    if (rtcFallbackActive) {
      snprintf_P(sbuf, sizeof(sbuf), PSTR("[RTC-SW] %04u-%02u-%02u %02u:%02u:%02u (CHK LINE)"),
                 rtcYear, rtcMonth, rtcDay, rtcHour, rtcMin, rtcSec);
    } else if (!rtcTimeValid()) {
      snprintf_P(sbuf, sizeof(sbuf), PSTR("[RTC] CMOS DEAD / CHK LINE / BTR"));
    } else {
      snprintf_P(sbuf, sizeof(sbuf), PSTR("[RTC] %04u-%02u-%02u %02u:%02u:%02u"),
                 rtcYear, rtcMonth, rtcDay, rtcHour, rtcMin, rtcSec);
    }
    Serial.println(sbuf);
  }
}

// Runs one command. `rawIn` is copied into fixed buffers (max 40 chars).
void runCommand(const char *rawIn) {
  commitTap();
  char work[INPUT_MAX + 1];
  strncpy(work, rawIn, INPUT_MAX);
  work[INPUT_MAX] = '\0';
  trimInPlace(work);
  if (work[0] == '\0') {
    idleClockMode = true;
    updateIdleClock();
    Serial.print(F("\r\nCLTA>"));
    return;
  }

  char upper[INPUT_MAX + 1];
  strncpy(upper, work, INPUT_MAX);
  upper[INPUT_MAX] = '\0';
  toUpperInPlace(upper);
  idleClockMode = false;

  if (strcmp_P(upper, PSTR("VER")) == 0) {
    Serial.println(F("\r\nCLT/A-DS 1.1 (DS3231) — Dual-Screen Command Line Tool for Arduino (Uno R3)"));
    lcdShowLinesPP(F("CLT/A-DS v1.1"), F("Dual-LCD Ready!"));
  } else if (strcmp_P(upper, PSTR("DARK")) == 0 || strcmp_P(upper, PSTR("SLEEP")) == 0 || strcmp_P(upper, PSTR("DIM")) == 0) {
    // Temporary night mode: TOP backlight OFF + SUB display blank.
    // (No RGB LED on CLT/A-DS — every GPIO is used by the two LCDs, RTC, keypad.)
    tempDarkMode = true;
    lcdBacklightOn = false;
    lcdExpanderWrite(0x00);
    lcd2Command(0x08);            // SUB display OFF (backlight is hard-wired 5V)
    Serial.println(F("\r\n[SLEEP] Backlight OFF, SUB display blank (press any key or WAKE)"));
    Serial.print(F("CLTA>"));
    return;
  } else if (strcmp_P(upper, PSTR("WAKE")) == 0 || strcmp_P(upper, PSTR("LIGHT")) == 0) {
    tempDarkMode = false;
    lcdBacklightOn = true;
    lcdExpanderWrite(0x00);
    lcd2Command(0x0C);            // SUB display ON
    idleClockMode = true;
    updateIdleClock();
    Serial.println(F("\r\n[WAKE] Backlight ON"));
    Serial.print(F("CLTA>"));
    return;
  } else if (strcmp_P(upper, PSTR("LED OFF")) == 0) {
    Serial.println(F("\r\n[LED] Not fitted: CLT/A-DS has no free pins for the RGB LED"));
    lcdShowLinesPP(F("Status LED"), F("Not fitted"));
  } else if (strcmp_P(upper, PSTR("LED ON")) == 0) {
    Serial.println(F("\r\n[LED] Not fitted: CLT/A-DS has no free pins for the RGB LED"));
    lcdShowLinesPP(F("Status LED"), F("Not fitted"));
  } else if (strcmp_P(upper, PSTR("CLS")) == 0) {
    Serial.println(F("\r\n\r\n"));
    idleClockMode = true;
    updateIdleClock();
  } else if (strcmp_P(upper, PSTR("HELP")) == 0) {
    Serial.println(F("\r\nVER DIR TYPE MEM DATE TIME SETDATE SETTIME RTCFIX RTCMON CMOS SHUTDOWN ECHO CLS"));
    Serial.println(F("GAMES: DINO RACE REACT GUESS"));
    Serial.println(F("KEYS: S4=ABC/123 S8=DEL S12=CLS S15(#)=Enter S16=Confirm"));
    Serial.println(F("PWR: SLEEP/DARK/DIM WAKE/LIGHT (no RGB LED fitted on CLT/A-DS)"));
    lcdShowLinesPP(F("CMOS SHUTDOWN"), F("DINO RACE REACT"));
  } else if (strcmp_P(upper, PSTR("CMOS")) == 0 || strcmp_P(upper, PSTR("BIOS")) == 0) {
    Serial.println(F("\r\n[CMOS SETUP] S6/S2=Up S10/S16=Down S15(#)/S4=Toggle S12=Exit"));
    Serial.println(F("[DATE/TIME] 0-9=Digit S8=Del S15(#)=Save S16=Next S12=Exit"));
    cmosMenuMode = true;
    cmosCursor = 0;
    showCmosMenu();
  } else if (strcmp_P(upper, PSTR("SHUTDOWN")) == 0 || strcmp_P(upper, PSTR("POWEROFF")) == 0 || strcmp_P(upper, PSTR("HALT")) == 0) {
    enterShutdown();
    return;  // system halted: no prompt until RESET / power cycle
  } else if (strcmp_P(upper, PSTR("DIR")) == 0) {
    rtcReadNow();
    Serial.println(F("\r\n Volume: ARDUINO-CLTA-DS"));
    char line[48];
    for (uint8_t i = 0; i < DIR_COUNT; i++) {
      char fname[17];
      dirNameAt(i, fname);
      snprintf_P(line, sizeof(line), PSTR(" %-15.15s  %02u-%02u-%02u"), fname, rtcMonth, rtcDay, rtcYear % 100);
      Serial.println(line);
    }
    Serial.println(F(" [DIR] S6/S2=Up S10/S16=Down S12=Exit (S8/S15 also exit)"));
    dirViewMode = true;
    dirOffset = 0;
    showDirView();
  } else if (startsWithP(upper, PSTR("TYPE"))) {
    Serial.println(F("\r\nCLT/A-DS (Dual-Screen Command Line Tool for Arduino) on Uno R3!"));
    lcdShowLinesPP(F("CLT/A-DS Dual LCD"), F("on Arduino Uno!"));
  } else if (strcmp_P(upper, PSTR("MEM")) == 0) {
    Serial.println(F("\r\nSRAM: 2048B / Flash: 32KB"));
    lcdShowLinesPP(F("SRAM: 2048 bytes"), F("Dual LCD + RTC"));
  } else if (strcmp_P(upper, PSTR("DATE")) == 0) {
    rtcReadNow();
    char buf[17];
    snprintf_P(buf, sizeof(buf), PSTR("%04u-%02u-%02u"), rtcYear, rtcMonth, rtcDay);
    Serial.print(F("\r\nDate: ")); Serial.println(buf);
    lcdShowLinesP(F("Current DATE:"), buf);
  } else if (strcmp_P(upper, PSTR("TIME")) == 0) {
    rtcReadNow();
    char buf[17];
    if (!rtcTimeValid()) snprintf_P(buf, sizeof(buf), PSTR("CMOS DEAD"));
    else snprintf_P(buf, sizeof(buf), PSTR("%02u:%02u:%02u"), rtcHour, rtcMin, rtcSec);
    Serial.print(F("\r\nTime: ")); Serial.println(buf);
    lcdShowLinesP(F("Current TIME:"), buf);
  } else if (startsWithP(upper, PSTR("SETDATE "))) {
    int y, mo, d, h, mi, s;
    const char *arg = work + 8;
    if (sscanf_P(arg, PSTR("%d-%d-%d %d:%d:%d"), &y, &mo, &d, &h, &mi, &s) == 6) {
      if (rtcSetTime((uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, (uint8_t)s)) {
        swSyncFromCurrent();
        Serial.println(F("\r\nRTC date+time saved!"));
        lcdShowLinesPP(F("RTC Saved!"), F("Date+Time OK"));
      } else {
        Serial.println(F("\r\nSETDATE out of range (YYYY 2000-2099, MM 1-12, DD 1-31, HH 0-23, MI/SS 0-59)"));
        lcdShowLinesPP(F("SETDATE Error"), F("Out of range"));
      }
    } else if (sscanf_P(arg, PSTR("%d-%d-%d"), &y, &mo, &d) == 3) {
      rtcReadNow();
      if (rtcSetTime((uint16_t)y, (uint8_t)mo, (uint8_t)d, rtcHour, rtcMin, rtcSec)) {
        swSyncFromCurrent();
        Serial.println(F("\r\nRTC date saved! (time kept)"));
        lcdShowLinesPP(F("RTC Date Saved"), F("Time Kept OK"));
      } else {
        Serial.println(F("\r\nSETDATE out of range (YYYY 2000-2099, MM 1-12, DD 1-31)"));
        lcdShowLinesPP(F("SETDATE Error"), F("Out of range"));
      }
    } else {
      Serial.println(F("\r\nUsage: SETDATE YYYY-MM-DD [HH:MM:SS]"));
      lcdShowLinesPP(F("SETDATE Error"), F("YYYY-MM-DD"));
    }
  } else if (startsWithP(upper, PSTR("SETTIME "))) {
    int h = 0, mi = 0, s = 0;
    const char *arg = work + 8;
    int cnt = sscanf_P(arg, PSTR("%d:%d:%d"), &h, &mi, &s);
    if (cnt >= 2 && h >= 0 && h < 24 && mi >= 0 && mi < 60 && s >= 0 && s < 60) {
      rtcReadNow();
      if (rtcDateValid(rtcYear, rtcMonth, rtcDay) &&
          rtcSetTime(rtcYear, rtcMonth, rtcDay, (uint8_t)h, (uint8_t)mi, (uint8_t)s)) {
        swSyncFromCurrent();
        char buf[17];
        snprintf_P(buf, sizeof(buf), PSTR("%02d:%02d:%02d"), h, mi, s);
        Serial.print(F("\r\nRTC time saved -> ")); Serial.println(buf);
        lcdShowLinesP(F("RTC Time Saved"), buf);
      } else {
        Serial.println(F("\r\nSETTIME failed: RTC date invalid (run SETDATE first)"));
        lcdShowLinesPP(F("SETTIME Error"), F("Run SETDATE"));
      }
    } else {
      Serial.println(F("\r\nUsage: SETTIME HH:MM[:SS]"));
      lcdShowLinesPP(F("SETTIME Error"), F("Use HH:MM:SS"));
    }
  } else if (startsWithP(upper, PSTR("RTCFIX "))) {
    long delta = atol(work + 7);
    rtcReadNow();
    if (!rtcTimeValid() || !rtcDateValid(rtcYear, rtcMonth, rtcDay)) {
      Serial.println(F("\r\nRTCFIX aborted: RTC time/date invalid (use SETDATE)"));
      lcdShowLinesPP(F("RTCFIX Error"), F("RTC time bad"));
    } else {
      long totalSec = (long)rtcHour * 3600L + (long)rtcMin * 60L + (long)rtcSec + delta;
      while (totalSec < 0) totalSec += 86400L;
      totalSec %= 86400L;
      uint8_t nh = totalSec / 3600L;
      uint8_t nm = (totalSec % 3600L) / 60L;
      uint8_t ns = totalSec % 60L;
      rtcSetTime(rtcYear, rtcMonth, rtcDay, nh, nm, ns);
      swSyncFromCurrent();
      char buf[17];
      snprintf_P(buf, sizeof(buf), PSTR("%02u:%02u:%02u (%+ld)"), nh, nm, ns, delta);
      Serial.print(F("\r\nRTC adjusted -> ")); Serial.println(buf);
      lcdShowLinesP(F("RTC Adjusted:"), buf);
    }
  } else if (strcmp_P(upper, PSTR("RTCMON ON")) == 0 || strcmp_P(upper, PSTR("RTCMON")) == 0) {
    serialClockOn = true;
    cmosFlags |= CMOS_FLAG_MON;
    cmosSave();
    Serial.println(F("\r\n[RTC] Serial monitor live clock ON (saved to CMOS)"));
    lcdShowLinesPP(F("RTCMON: ON"), F("Saved to CMOS"));
  } else if (strcmp_P(upper, PSTR("RTCMON OFF")) == 0) {
    serialClockOn = false;
    cmosFlags &= ~CMOS_FLAG_MON;
    cmosSave();
    Serial.println(F("\r\n[RTC] Serial monitor live clock OFF (saved to CMOS)"));
    lcdShowLinesPP(F("RTCMON: OFF"), F("Saved to CMOS"));
  } else if (strcmp_P(upper, PSTR("DINO")) == 0) {
    Serial.println(F("\r\nStarting DINO... (S2/S6/S15/S16=Jump, S15(#)=Retry, S12=Exit)"));
    startDino();
  } else if (strcmp_P(upper, PSTR("RACE")) == 0) {
    Serial.println(F("\r\nStarting RACE... (S2/S6=Up, S10/S16=Down, S15(#)=Retry, S12=Exit)"));
    startRace();
  } else if (strcmp_P(upper, PSTR("REACT")) == 0) {
    Serial.println(F("\r\nStarting REACT... (Any key on GO, S15(#)=Retry, S12=Exit)"));
    startReact();
  } else if (strcmp_P(upper, PSTR("GUESS")) == 0) {
    Serial.println(F("\r\nStarting GUESS 1~99... (0-9 + S15(#)=Try, S8=Del, S15(#)=Retry, S12=Exit)"));
    startGuess();
  } else if (startsWithP(upper, PSTR("ECHO "))) {
    const char *msg = work + 5;
    Serial.print(F("\r\n")); Serial.println(msg);
    lcdShowLinesP(F("ECHO:"), msg);
  } else {
    Serial.println(F("\r\nUnknown command"));
    lcdShowLinesPP(F("Unknown command"), F("Type HELP"));
  }
  Serial.print(F("\r\nCLTA>"));
}

void handleKeypadKey(char k) {
  unsigned long now = millis();
  if (tempDarkMode) {
    // Any key wakes both screens without typing.
    tempDarkMode = false;
    lcdBacklightOn = true;
    lcdExpanderWrite(0x00);
    lcd2Command(0x0C);
    idleClockMode = true;
    updateIdleClock();
    return;
  }
  if (gameHandleKey(k)) return;
  if (cmosMenuMode) {
    // Digits 0-9 type directly into DATE (8 max) / TIME (6 max)
    if (cmosCursor >= 4 && k >= '0' && k <= '9') {
      uint8_t maxLen = (cmosCursor == 4) ? 8 : 6;
      if (cmosLen < maxLen) {
        cmosBuf[cmosLen++] = k;
        cmosBuf[cmosLen] = '\0';
        showCmosMenu();
      }
      return;
    }
    if (k == 'B') {  // S8 = backspace / exit when empty
      if (cmosLen > 0) {
        cmosBuf[--cmosLen] = '\0';
        showCmosMenu();
      } else {
        cmosMenuMode = false;
        idleClockMode = true;
        updateIdleClock();
      }
      return;
    }
    if (k == '#') {  // S15 = toggle (items 1-4) / commit input (items 5-6)
      if (cmosCursor < 4) {
        cmosFlags ^= (1 << cmosCursor);
        cmosSave();
        serialClockOn = (cmosFlags & CMOS_FLAG_MON) != 0;
      } else {
        cmosCommitTimeInput();
      }
      showCmosMenu();
      return;
    }
    if (k == 'A') {  // S4 = toggle item (1-4)
      if (cmosCursor < 4) {
        cmosFlags ^= (1 << cmosCursor);
        cmosSave();
        serialClockOn = (cmosFlags & CMOS_FLAG_MON) != 0;
        showCmosMenu();
      }
      return;
    }
    if (k == 'D') {  // S16 = next item (wraps)
      cmosLen = 0; cmosBuf[0] = '\0';
      cmosCursor = (cmosCursor + 1) % CMOS_ITEM_COUNT;
      showCmosMenu();
      return;
    }
    if (k == 'C') {  // S12 = exit menu
      cmosLen = 0; cmosBuf[0] = '\0';
      cmosMenuMode = false;
      idleClockMode = true;
      updateIdleClock();
      return;
    }
    // Items 1-4 only: S6/S2 ('5'/'2') = Up, S10 ('8') = Down
    if (cmosCursor < 4 && (k == '5' || k == '2')) {
      cmosCursor = (cmosCursor == 0) ? (CMOS_ITEM_COUNT - 1) : (cmosCursor - 1);
      showCmosMenu();
      return;
    }
    if (cmosCursor < 4 && k == '8') {
      cmosCursor = (cmosCursor + 1) % CMOS_ITEM_COUNT;
      showCmosMenu();
      return;
    }
    return;
  }
  if (dirViewMode) {
    // S6/S2 ('5'/'2') = Up, S10/S16 ('8'/'D') = Down (wraps), S12/S8/S15 = Exit
    if (k == '5' || k == '2') {
      if (dirOffset > 0) dirOffset--;
      showDirView();
      return;
    }
    if (k == '8' || k == 'D') {
      if (dirOffset + 2 < DIR_COUNT) dirOffset++;
      else dirOffset = 0;
      showDirView();
      return;
    }
    if (k == 'C' || k == '#' || k == 'B') {
      dirViewMode = false;
      idleClockMode = true;
      updateIdleClock();
      return;
    }
    return;
  }
  if (k == 'A') { commitTap(); numericMode = !numericMode; idleClockMode = false; showTypingLine(); return; }
  if (k == 'B') { commitTap(); inputBackspace(); idleClockMode = false; showTypingLine(); return; }
  if (k == 'C') { commitTap(); inputClear(); idleClockMode = true; updateIdleClock(); return; }
  if (k == 'D') { commitTap(); idleClockMode = false; showTypingLine(); return; }
  if (k == '#') {
    commitTap();
    runCommand(inputBuf);
    inputClear();
    return;
  }

  int idx = keyToTapIndex(k);
  if (idx < 0) return;
  idleClockMode = false;

  if (numericMode && k != '*') {
    commitTap();
    inputAppend(k);
    showTypingLine();
    return;
  }

  const char *chars = MULTI_TAP[idx];
  int len = strlen(chars);
  if (idx == lastKeyIdx && (now - lastTapMs) <= TAP_TIMEOUT_MS && inputLen > 0) {
    tapStep = (tapStep + 1) % len;
    inputSetLast(chars[tapStep]);
  } else {
    tapStep = 0;
    inputAppend(chars[0]);
    lastKeyIdx = idx;
  }
  lastTapMs = now;
  showTypingLine();
}

void setup() {
  Serial.begin(115200);
  rtcInit();
  if (!rtcPresent) Serial.println(F("[ERR] DS3231 not detected at I2C 0x68 (A4=SDA, A5=SCL)"));
  keypadInit();
  lcdTopInit();
  lcd2Init();
  if (!lcdPresent) {
    Serial.println(F("[ERR] TOP I2C LCD not detected (0x27/0x3F) - re-probing every 250 ms"));
  }

  lcdShowLinesPP(F("CLT/A-DS v1.1"), F("MAIN: I2C LCD"));
  lcdSubShowLinesPP(F("Starting..."), F("SUB: 16-pin LCD"));
  delay(1000);

  rtcReadNow();
  bool batLost = !rtcCheckMagic() || !rtcIsRunning() || rtcYear < 2025 || rtcYear > 2099 || rtcMonth == 0 || rtcMonth > 12;
  if (batLost) {
    showCmosBatteryWarning();   // max 2 scroll passes, any key skips
    rtcSetFromCompileTime();
    cmosFlags = CMOS_DEFAULT;
    cmosSave();
    rtcWriteMagic();
  } else {
    cmosLoad();
  }
  serialClockOn = (cmosFlags & CMOS_FLAG_MON) != 0;

  Serial.print(F("LCD I2C addr: 0x"));
  Serial.println(lcdAddr, HEX);
  Serial.println(F("RTC: DS3231 I2C 0x68 (A4=SDA, A5=SCL); D3/D4 free"));
  rtcReadNow();
  char bootRtc[32];
  snprintf_P(bootRtc, sizeof(bootRtc), PSTR("[RTC] %04u-%02u-%02u %02u:%02u:%02u"),
             rtcYear, rtcMonth, rtcDay, rtcHour, rtcMin, rtcSec);
  Serial.println(bootRtc);
  Serial.println(F("CLT/A-DS v1.1 Ready! (Dual 16x2 LCDs + DS3231 + 4x4 Keypad, no String)"));
  Serial.println(F("KEYS: S4=ABC/123 S8=DEL S12=CLS S15(#)=Enter S16=Confirm | HELP for all"));
  Serial.print(F("CLTA>"));
  if (cmosFlags & CMOS_FLAG_BOOT) {
    idleClockMode = false;
    showTypingLine();
  } else {
    idleClockMode = true;
    updateIdleClock();
  }
}

unsigned long lastLcdProbeMs = 0;

// 250 ms real-time probe of the TOP I2C LCD (0x27 / 0x3F):
//  - hot-unplug: lcdPresent becomes false (writes to the missing LCD fail quietly)
//  - hot-replug: lcdTopInit() re-initialises the LCD; returns true so loop()
//    can redraw the current screen.
// (The SUB 16-pin LCD is parallel, so it cannot be probed.)
bool lcdTopProbe() {
  unsigned long now = millis();
  if (now - lastLcdProbeMs < 250UL) return false;
  lastLcdProbeMs = now;
  if (lcdPresent) {
    Wire.beginTransmission(lcdAddr);
    if (Wire.endTransmission() != 0) {
      lcdPresent = false;
      Serial.println(F("[LCD] TOP I2C LCD lost - re-probing every 250 ms"));
    }
    return false;
  }
  uint8_t addr = lcdDetectAddress();   // probes 0x27 and 0x3F, updates lcdPresent
  if (!lcdPresent) return false;
  lcdAddr = addr;
  lcdTopInit();
  Serial.print(F("[LCD] TOP I2C LCD reconnected at 0x"));
  Serial.println(lcdAddr, HEX);
  return true;
}

void loop() {
  bool lcdBack = lcdTopProbe();
  if (systemHalted) {
    if (lcdBack) {
      lcdBacklightOn = false;      // keep the TOP screen dark while halted
      lcdExpanderWrite(0x00);
      haltNextMs = millis();       // redraw the marquee right away
    }
    shutdownTick();                // non-blocking marquee; restart only via RESET / power cycle
    return;
  }
  if (lcdBack) {
    // TOP I2C LCD was just plugged back in: redraw whatever screen is current.
    if (activeGame != GAME_NONE) { /* games redraw themselves every tick */ }
    else if (cmosMenuMode) showCmosMenu();
    else if (dirViewMode) showDirView();
    else if (idleClockMode) updateIdleClock();
    else showTypingLine();
  }

  char k = scanKeypadEdge();
  if (k) handleKeypadKey(k);
  if (systemHalted) return;   // SHUTDOWN command just ran

  if (lastKeyIdx != -1 && (millis() - lastTapMs) > TAP_TIMEOUT_MS) commitTap();

  gameTick();
  if (activeGame != GAME_NONE) return;

  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (inputLen > 0) {
        runCommand(inputBuf);
        inputClear();
        if (systemHalted) return;
      }
    } else if (c == '\b' || c == 127) {
      inputBackspace();
      showTypingLine();
    } else if (c >= 32 && c <= 126 && inputLen < INPUT_MAX) {
      idleClockMode = false;
      inputAppend(c);
      showTypingLine();
    }
  }

  if (idleClockMode && millis() - lastClockMs >= 200) {
    unsigned long nowMs = millis();
    rtcReadNow();
    uint8_t mode = rtcFallbackActive ? 1 : (rtcTimeValid() ? 2 : 0);
    if (mode == 1) {
      // millis() backup: redraw when the second OR the 3.5 s DATE cycle changes
      uint8_t cyc = cmosErrIdx();
      if (rtcSec != lastShownSec || cyc != lastCmosErrIdx || mode != lastIdleMode) {
        lastShownSec = rtcSec;
        lastCmosErrIdx = cyc;
        lastIdleMode = mode;
        lastClockMs = nowMs;
        updateIdleClock();
      } else {
        lastClockMs = nowMs;
      }
    } else if (mode == 0) {
      // CMOS DEAD -> CHK LINE -> CHK BTR: redraw exactly when the 3.5 s
      // cycle index changes (lastCmosErrIdx is armed to 0xFF while healthy,
      // so the first error frame is drawn immediately).
      uint8_t errIdx = cmosErrIdx();
      if (errIdx != lastCmosErrIdx || mode != lastIdleMode) {
        lastCmosErrIdx = errIdx;
        lastIdleMode = mode;
        lastClockMs = nowMs;
        lastShownSec = rtcSec;
        updateIdleClock();
      } else {
        lastClockMs = nowMs;
      }
    } else {
      if (rtcSec != lastShownSec || mode != lastIdleMode) {
        lastCmosErrIdx = 0xFF;  // re-arm the error/backup cycle for the next fault
        lastShownSec = rtcSec;
        lastIdleMode = mode;
        lastClockMs = nowMs;
        updateIdleClock();
      } else {
        lastCmosErrIdx = 0xFF;
        lastClockMs = nowMs;
      }
    }
  }
}
