/*
 * =========================================================================
 *  games.h — CLT/A-DS (Dual-Screen 16x2 LCD + 4x4 Keypad) 4-in-1 Game Pack
 *  Includes: DINO · RACE · REACT · GUESS (SRAM-optimized with PROGMEM)
 *  Renders games on the MAIN I2C LCD while the 16-pin SUB LCD shows the HUD
 * =========================================================================
 *  Interface only: guard, shared enum/state (extern) and prototypes.
 *  Every definition lives in games.cpp so clta-ds.ino + games.h + games.cpp
 *  link without multiple-definition errors.
 *
 *  LCD / clock helpers provided by clta-ds.ino:
 *    lcdTopCommand, lcdTopChar, lcdShowLines, lcdShowLinesP, lcdShowLinesPP,
 *    lcdSubShowLinesPP, updateIdleClock, idleClockMode, cltaRandomSeed
 * =========================================================================
 */

#ifndef CLTA_DS_GAMES_H
#define CLTA_DS_GAMES_H

#include <Arduino.h>
#include <avr/pgmspace.h>

// ---- Helpers implemented in clta-ds.ino (extern linkage) ----
extern void lcdTopCommand(uint8_t cmd);
extern void lcdTopChar(uint8_t ch);
extern void lcdShowLines(const char *top, const char *bot);
extern void lcdShowLinesP(const __FlashStringHelper *top, const char *bot);
extern void lcdShowLinesPP(const __FlashStringHelper *top, const __FlashStringHelper *bot);
extern void lcdSubShowLinesPP(const __FlashStringHelper *top, const __FlashStringHelper *bot);
extern void updateIdleClock();
extern bool idleClockMode;
// Mixed seed: micros() + millis() + RTC fields (A0 is used by the SUB LCD,
// so unlike single-screen CLT/A no analogRead(A0) noise is mixed in)
extern uint32_t cltaRandomSeed();

// ---- Game IDs ----
enum GameId : uint8_t {
  GAME_NONE  = 0,
  GAME_DINO  = 1,
  GAME_RACE  = 2,
  GAME_REACT = 3,
  GAME_GUESS = 4
};

// ---- Shared game state (defined once in games.cpp) ----
extern uint8_t activeGame;
extern unsigned long gameTickMs;
extern uint16_t gameScore;
extern uint16_t dinoBest;
extern uint16_t raceBest;
extern bool gameOver;

// ---- Entry points (implemented in games.cpp) ----
void startDino();
void startRace();
void startReact();
void startGuess();
void gameTick();
bool gameHandleKey(char k);
void exitGame();

#endif // CLTA_DS_GAMES_H
