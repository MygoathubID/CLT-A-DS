/*
 * =========================================================================
 *  games.cpp — CLT/A-DS (Dual-Screen 16x2 LCD + 4x4 Keypad) 4-in-1 Game Pack
 *  Includes: DINO · RACE · REACT · GUESS (SRAM-optimized with PROGMEM)
 * =========================================================================
 *  All mutable game state and game logic live here.
 *  The game field is drawn on the MAIN I2C LCD (lcdShowLines*) and the
 *  SUB 16-pin LCD shows the game HUD (lcdSubShowLinesPP) while playing.
 *  Key numbers S1..S16 are the physical keypad keys; the matrix character
 *  each S-key sends is noted next to the checks.
 * =========================================================================
 */

#include "games.h"
#include <stdio.h>
#include <string.h>

// ---- Shared state (declared extern in games.h) ----
uint8_t activeGame = GAME_NONE;
unsigned long gameTickMs = 0;
uint16_t gameScore = 0;
uint16_t dinoBest = 0;
uint16_t raceBest = 0;
bool gameOver = false;

// ---- Custom 5x8 sprites stored in Flash (PROGMEM) ----
const uint8_t GAME_SPRITES[24] PROGMEM = {
  // 1: dino
  0b00111, 0b00101, 0b00111, 0b00110, 0b10111, 0b11110, 0b01010, 0b01010,
  // 2: cactus
  0b00100, 0b10100, 0b10101, 0b11101, 0b00111, 0b00100, 0b00100, 0b00100,
  // 3: car
  0b00000, 0b01110, 0b11111, 0b11111, 0b01010, 0b00000, 0b00000, 0b00000
};

// ---- Non-blocking start banner (replaces the old blocking delay(450)) ----
// While the banner is visible the game field is paused, but keypad input is
// still read: any game key ends the banner on the spot (the key is not lost).
static const unsigned long GAME_INTRO_MS = 450UL;
static unsigned long gameIntroMs = 0;  // 0 = banner already finished

static void seedGameRandom() {
  randomSeed(cltaRandomSeed());
}

static void gameLoadCustomChars() {
  // CGRAM slots 1, 2, 3 on the MAIN I2C LCD
  // (avoid slot 0 so the C-string '\0' never truncates the sprite data)
  lcdTopCommand(0x48);
  for (uint8_t i = 0; i < 24; i++) lcdTopChar(pgm_read_byte(&GAME_SPRITES[i]));
  lcdTopCommand(0x80);
}

static void drawScoreLine(char *top, uint16_t s) {
  char sc[6];
  snprintf_P(sc, sizeof(sc), PSTR("%u"), s);
  uint8_t sl = strlen(sc);
  for (uint8_t i = 0; i < sl && (16 - sl + i) < 16; i++) top[16 - sl + i] = sc[i];
}

// =========================================================================
//  1) DINO (Jump Runner)
// =========================================================================
bool dinoInAir = false;
unsigned long dinoJumpEndMs = 0;
int8_t dinoObs1X = 15;
int8_t dinoObs2X = 25;
bool dinoObs1Double = false;
bool dinoObs2Double = false;

void startDino() {
  activeGame = GAME_DINO;
  gameOver = false;
  gameScore = 0;
  dinoInAir = false;
  seedGameRandom();
  dinoObs1X = 15;
  dinoObs2X = 15 + random(7, 13);
  dinoObs1Double = false;
  dinoObs2Double = (random(0, 4) == 0);
  gameIntroMs = millis() + GAME_INTRO_MS;
  gameTickMs = gameIntroMs;  // first obstacle move only after the banner elapses
  gameLoadCustomChars();
  // S6/S16 = Jump (S2/S15 also jump), S12 = Exit
  lcdSubShowLinesPP(F("CLT/A-DS [DINO]"), F("S6=Jump S12=Exit"));
  lcdShowLinesPP(F("DINO S6/S16=Jmp"), F("S12=Exit GO!"));
}

void drawDino() {
  char top[17], bot[17];
  memset(top, ' ', 16); top[16] = '\0';
  memset(bot, ' ', 16); bot[16] = '\0';
  if (dinoInAir) top[2] = 0x01; else bot[2] = 0x01;
  if (dinoObs1X >= 0 && dinoObs1X < 16) bot[dinoObs1X] = 0x02;
  if (dinoObs1Double && dinoObs1X + 1 >= 0 && dinoObs1X + 1 < 16) bot[dinoObs1X + 1] = 0x02;
  if (dinoObs2X >= 0 && dinoObs2X < 16) bot[dinoObs2X] = 0x02;
  if (dinoObs2Double && dinoObs2X + 1 >= 0 && dinoObs2X + 1 < 16) bot[dinoObs2X + 1] = 0x02;
  drawScoreLine(top, gameScore);
  lcdShowLines(top, bot);
}

static bool dinoHit(int8_t x, bool dbl) {
  return (x == 2) || (dbl && (x + 1) == 2);
}

void tickDino() {
  unsigned long now = millis();
  if (gameOver) return;
  if (gameIntroMs != 0) {
    if ((long)(now - gameIntroMs) < 0) return;  // banner still showing
    gameIntroMs = 0;
    gameTickMs = now;
    drawDino();
    return;
  }
  if (dinoInAir && (long)(now - dinoJumpEndMs) >= 0) dinoInAir = false;
  uint16_t interval = (gameScore < 40) ? (220 - gameScore * 2) : 130;
  if (now - gameTickMs < interval) return;
  gameTickMs = now;
  dinoObs1X--;
  dinoObs2X--;
  if (dinoObs1X < -1) {
    int8_t base = (dinoObs2X > 15) ? dinoObs2X : 15;
    dinoObs1X = base + random(6, 13);
    dinoObs1Double = (random(0, 3) == 0);
    gameScore++;
  }
  if (dinoObs2X < -1) {
    int8_t base = (dinoObs1X > 15) ? dinoObs1X : 15;
    dinoObs2X = base + random(6, 13);
    dinoObs2Double = (random(0, 3) == 0);
    gameScore++;
  }
  if (!dinoInAir && (dinoHit(dinoObs1X, dinoObs1Double) || dinoHit(dinoObs2X, dinoObs2Double))) {
    gameOver = true;
    if (gameScore > dinoBest) dinoBest = gameScore;
    char b[17];
    snprintf_P(b, sizeof(b), PSTR("S:%u B:%u"), gameScore, dinoBest);
    lcdShowLinesP(F("OVER! S15=Retry"), b);  // S15 = '#' key
    return;
  }
  drawDino();
}

// =========================================================================
//  2) RACE (2-Lane Dodge)
// =========================================================================
uint8_t raceLane = 1;
int8_t raceObsX = 15;
uint8_t raceObsLane = 0;

void startRace() {
  activeGame = GAME_RACE;
  gameOver = false;
  gameScore = 0;
  raceLane = 1;
  raceObsX = 15;
  seedGameRandom();
  raceObsLane = random(0, 2);
  gameIntroMs = millis() + GAME_INTRO_MS;
  gameTickMs = gameIntroMs;
  gameLoadCustomChars();
  // S6/S2 = Up (lane 0), S10/S16 = Down (lane 1), S12 = Exit
  lcdSubShowLinesPP(F("CLT/A-DS [RACE]"), F("S6=Up S10=Dn"));
  lcdShowLinesPP(F("RACE S6=U S10=D"), F("S12=Exit GO!"));
}

void drawRace() {
  char top[17], bot[17];
  memset(top, ' ', 16); top[16] = '\0';
  memset(bot, ' ', 16); bot[16] = '\0';
  if (raceLane == 0) top[2] = 0x03; else bot[2] = 0x03;
  if (raceObsX >= 0 && raceObsX < 16) {
    if (raceObsLane == 0) top[raceObsX] = '#'; else bot[raceObsX] = '#';
  }
  drawScoreLine(top, gameScore);
  lcdShowLines(top, bot);
}

void tickRace() {
  unsigned long now = millis();
  if (gameOver) return;
  if (gameIntroMs != 0) {
    if ((long)(now - gameIntroMs) < 0) return;  // banner still showing
    gameIntroMs = 0;
    gameTickMs = now;
    drawRace();
    return;
  }
  uint16_t interval = (gameScore < 30) ? (240 - gameScore * 4) : 120;
  if (now - gameTickMs < interval) return;
  gameTickMs = now;
  raceObsX--;
  if (raceObsX < 0) { raceObsX = 15; raceObsLane = random(0, 2); gameScore++; }
  if (raceObsX == 2 && raceObsLane == raceLane) {
    gameOver = true;
    if (gameScore > raceBest) raceBest = gameScore;
    char b[17];
    snprintf_P(b, sizeof(b), PSTR("S:%u B:%u"), gameScore, raceBest);
    lcdShowLinesP(F("CRASH! S15=Retry"), b);  // S15 = '#' key
    return;
  }
  drawRace();
}

// =========================================================================
//  3) REACT (Reaction Timer)
// =========================================================================
bool reactWaiting = true;
unsigned long reactGoAtMs = 0;
bool reactReady = false;

void startReact() {
  activeGame = GAME_REACT;
  gameOver = false;
  reactWaiting = true;
  reactReady = false;
  seedGameRandom();
  reactGoAtMs = millis() + random(1500, 4200);
  lcdSubShowLinesPP(F("CLT/A-DS [REACT]"), F("S12=Exit"));
  lcdShowLinesPP(F("REACT TEST"), F("WAIT FOR GO..."));
}

void tickReact() {
  if (gameOver) return;
  if (reactWaiting && (long)(millis() - reactGoAtMs) >= 0) {
    reactWaiting = false;
    reactReady = true;
    gameTickMs = millis();
    lcdShowLinesPP(F(">> GO! GO! <<"), F("PRESS ANY KEY!"));
  }
}

// =========================================================================
//  4) GUESS (1~99 Number Guessing)
// =========================================================================
uint8_t guessSecret = 42;
uint8_t guessTries = 0;
char guessBuf[4] = "";
uint8_t guessLen = 0;

void startGuess() {
  activeGame = GAME_GUESS;
  gameOver = false;
  seedGameRandom();
  guessSecret = (uint8_t)random(1, 100);
  guessTries = 0;
  guessBuf[0] = '\0';
  guessLen = 0;
  // S15 = '#' key (submit / retry), S8 = 'B' key (backspace), S12 = 'C' key (exit)
  lcdSubShowLinesPP(F("CLT/A-DS [GUESS]"), F("Num+# S12=Exit"));
  lcdShowLinesPP(F("GUESS 1~99"), F("NUM + #=Enter"));
}

void showGuessInput(const __FlashStringHelper *msg) {
  char bot[17];
  snprintf_P(bot, sizeof(bot), PSTR("T%u> %s"), guessTries, guessBuf);
  lcdShowLinesP(msg, bot);
}

void exitGame() {
  gameIntroMs = 0;
  activeGame = GAME_NONE;
  gameOver = false;
  idleClockMode = true;
  updateIdleClock();
}

void gameTick() {
  if (activeGame == GAME_DINO) tickDino();
  else if (activeGame == GAME_RACE) tickRace();
  else if (activeGame == GAME_REACT) tickReact();
}

bool gameHandleKey(char k) {
  if (activeGame == GAME_NONE) return false;
  if (k == 'C') { exitGame(); return true; }  // S12 = Exit (any game)

  if (activeGame == GAME_DINO) {
    if (gameOver && k == '#') { startDino(); return true; }  // S15 = Retry
    if (!gameOver) {
      if (gameIntroMs != 0) { gameIntroMs = 0; gameTickMs = millis(); drawDino(); }
      // S2 ('2'), S6 ('5'), S15 ('#'), S16 ('D') = Jump
      if (k == '2' || k == '5' || k == 'D' || k == '#') {
        if (!dinoInAir) { dinoInAir = true; dinoJumpEndMs = millis() + 620; drawDino(); }
      }
    }
    return true;
  }

  if (activeGame == GAME_RACE) {
    if (gameOver && k == '#') { startRace(); return true; }  // S15 = Retry
    if (!gameOver) {
      if (gameIntroMs != 0) { gameIntroMs = 0; gameTickMs = millis(); drawRace(); }
      // S2 ('2'), S6 ('5') = Up (lane 0);  S10 ('8'), S16 ('D') = Down (lane 1)
      if (k == '2' || k == '5') { raceLane = 0; drawRace(); }
      if (k == '8' || k == 'D') { raceLane = 1; drawRace(); }
    }
    return true;
  }

  if (activeGame == GAME_REACT) {
    if (gameOver) { if (k == '#') startReact(); return true; }  // S15 = Retry
    if (reactWaiting) {
      gameOver = true;
      lcdShowLinesPP(F("TOO EARLY!"), F("S15=Retry"));
    } else if (reactReady) {
      unsigned long ms = millis() - gameTickMs;
      gameOver = true;
      char b[17];
      snprintf_P(b, sizeof(b), PSTR("%lu ms S15=Retry"), ms);
      lcdShowLinesP(F("YOUR SPEED:"), b);
    }
    return true;
  }

  if (activeGame == GAME_GUESS) {
    if (gameOver) { if (k == '#') startGuess(); return true; }  // S15 = Retry
    if (k >= '0' && k <= '9') {
      if (guessLen < 2) { guessBuf[guessLen++] = k; guessBuf[guessLen] = '\0'; }
      showGuessInput(F("GUESS 1~99"));
      return true;
    }
    if (k == 'B') {  // S8 = Backspace
      if (guessLen > 0) guessBuf[--guessLen] = '\0';
      showGuessInput(F("GUESS 1~99"));
      return true;
    }
    if (k == '#' && guessLen > 0) {  // S15 = Submit
      int n = atoi(guessBuf);
      guessLen = 0; guessBuf[0] = '\0';
      if (n < 1 || n > 99) {
        // Reject 0 / 00 (and anything outside 1~99) without spending a try
        showGuessInput(F("1~99 ONLY!"));
        return true;
      }
      guessTries++;
      if (n == guessSecret) {
        gameOver = true;
        char b[17];
        snprintf_P(b, sizeof(b), PSTR("Ans:%u T:%u"), guessSecret, guessTries);
        lcdShowLinesP(F("WIN! S15=Retry"), b);
      } else if (n < guessSecret) {
        showGuessInput(F("HIGHER! (UP)"));
      } else {
        showGuessInput(F("LOWER! (DOWN)"));
      }
      return true;
    }
    return true;
  }
  return true;
}
