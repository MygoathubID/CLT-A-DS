/*
 * =========================================================================
 *  games.h — CLT/A-DS (Dual-Screen 16x2 LCD + 4x4 Keypad) 4-in-1 Game Pack
 *  Includes: DINO · RACE · REACT · GUESS (SRAM-optimized with PROGMEM)
 *  Renders games on the MAIN I2C LCD while 16-pin SUB LCD shows HUD
 * =========================================================================
 */

#ifndef CLTA_DS_GAMES_H
#define CLTA_DS_GAMES_H

#include <avr/pgmspace.h>

extern void lcdTopCommand(uint8_t cmd);
extern void lcdTopChar(uint8_t ch);
extern void lcdShowLines(const char *top, const char *bot);
extern void lcdShowLinesP(const __FlashStringHelper *top, const char *bot);
extern void lcdShowLinesPP(const __FlashStringHelper *top, const __FlashStringHelper *bot);
extern void lcdSubShowLinesPP(const __FlashStringHelper *top, const __FlashStringHelper *bot);
extern void updateIdleClock();
extern bool idleClockMode;

enum GameId : uint8_t {
  GAME_NONE  = 0,
  GAME_DINO  = 1,
  GAME_RACE  = 2,
  GAME_REACT = 3,
  GAME_GUESS = 4
};

uint8_t activeGame = GAME_NONE;
unsigned long gameTickMs = 0;
uint16_t gameScore = 0;
uint16_t dinoBest = 0;
uint16_t raceBest = 0;
bool gameOver = false;

// Custom 5x8 sprites stored in Flash (PROGMEM)
const uint8_t GAME_SPRITES[24] PROGMEM = {
  // 1: dino
  0b00111, 0b00101, 0b00111, 0b00110, 0b10111, 0b11110, 0b01010, 0b01010,
  // 2: cactus
  0b00100, 0b10100, 0b10101, 0b11101, 0b00111, 0b00100, 0b00100, 0b00100,
  // 3: car
  0b00000, 0b01110, 0b11111, 0b11111, 0b01010, 0b00000, 0b00000, 0b00000
};

void gameLoadCustomChars() {
  // CGRAM slots 1, 2, 3 on MAIN I2C LCD (avoid slot 0 so '\0' never truncates)
  lcdTopCommand(0x48);
  for (uint8_t i = 0; i < 24; i++) lcdTopChar(pgm_read_byte(&GAME_SPRITES[i]));
  lcdTopCommand(0x80);
}

static void drawScoreLine(char *top, uint16_t s) {
  char sc[6];
  snprintf(sc, sizeof(sc), "%u", s);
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
  randomSeed(millis() + analogRead(A0));
  dinoObs1X = 15;
  dinoObs2X = 15 + random(7, 13);
  dinoObs1Double = false;
  dinoObs2Double = (random(0, 4) == 0);
  gameTickMs = millis();
  gameLoadCustomChars();
  lcdSubShowLinesPP(F("CLT/A-DS [DINO]"), F("S6=Jump S12=Exit"));
  lcdShowLinesPP(F("DINO! S6=Jump"), F("S12=Exit GO!"));
  delay(450);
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
  if (dinoInAir && now >= dinoJumpEndMs) dinoInAir = false;
  uint16_t interval = (gameScore < 40) ? (220 - gameScore * 2) : 130;
  if (now - gameTickMs >= interval) {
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
      snprintf(b, sizeof(b), "S:%u B:%u", gameScore, dinoBest);
      lcdShowLinesP(F("OVER! #=Retry"), b);
      return;
    }
    drawDino();
  }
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
  randomSeed(millis() + analogRead(A0));
  raceObsLane = random(0, 2);
  gameTickMs = millis();
  gameLoadCustomChars();
  lcdSubShowLinesPP(F("CLT/A-DS [RACE]"), F("S6=Up S10=Dn"));
  lcdShowLinesPP(F("RACE S6=U S10=D"), F("S12=Exit GO!"));
  delay(450);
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
  uint16_t interval = (gameScore < 30) ? (240 - gameScore * 4) : 120;
  if (now - gameTickMs >= interval) {
    gameTickMs = now;
    raceObsX--;
    if (raceObsX < 0) { raceObsX = 15; raceObsLane = random(0, 2); gameScore++; }
    if (raceObsX == 2 && raceObsLane == raceLane) {
      gameOver = true;
      if (gameScore > raceBest) raceBest = gameScore;
      char b[17];
      snprintf(b, sizeof(b), "S:%u B:%u", gameScore, raceBest);
      lcdShowLinesP(F("CRASH! #=Retry"), b);
      return;
    }
    drawRace();
  }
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
  randomSeed(millis() + analogRead(A0));
  reactGoAtMs = millis() + random(1500, 4200);
  lcdSubShowLinesPP(F("CLT/A-DS [REACT]"), F("S12=Exit"));
  lcdShowLinesPP(F("REACT TEST"), F("WAIT FOR GO..."));
}

void tickReact() {
  if (gameOver) return;
  if (reactWaiting && millis() >= reactGoAtMs) {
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
  randomSeed(millis() + analogRead(A0));
  guessSecret = (uint8_t)random(1, 100);
  guessTries = 0;
  guessBuf[0] = '\0';
  guessLen = 0;
  lcdSubShowLinesPP(F("CLT/A-DS [GUESS]"), F("Num+# S12=Exit"));
  lcdShowLinesPP(F("GUESS 1~99"), F("NUM + #=Enter"));
}

void showGuessInput(const __FlashStringHelper *msg) {
  char bot[17];
  snprintf(bot, sizeof(bot), "T%u> %s", guessTries, guessBuf);
  lcdShowLinesP(msg, bot);
}

void exitGame() {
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
  if (k == 'C') { exitGame(); return true; }

  if (activeGame == GAME_DINO) {
    if (gameOver && k == '#') { startDino(); return true; }
    if (!gameOver && (k == '5' || k == 'D' || k == '#' || k == '2')) {
      if (!dinoInAir) { dinoInAir = true; dinoJumpEndMs = millis() + 620; drawDino(); }
    }
    return true;
  }

  if (activeGame == GAME_RACE) {
    if (gameOver && k == '#') { startRace(); return true; }
    if (!gameOver) {
      if (k == '5' || k == '2') { raceLane = 0; drawRace(); }
      if (k == '8' || k == 'D') { raceLane = 1; drawRace(); }
    }
    return true;
  }

  if (activeGame == GAME_REACT) {
    if (gameOver) { if (k == '#') startReact(); return true; }
    if (reactWaiting) {
      gameOver = true;
      lcdShowLinesPP(F("TOO EARLY!"), F("#=Retry"));
    } else if (reactReady) {
      unsigned long ms = millis() - gameTickMs;
      gameOver = true;
      char b[17];
      snprintf(b, sizeof(b), "%lu ms (#=Re)", ms);
      lcdShowLinesP(F("YOUR SPEED:"), b);
    }
    return true;
  }

  if (activeGame == GAME_GUESS) {
    if (gameOver) { if (k == '#') startGuess(); return true; }
    if (k >= '0' && k <= '9') {
      if (guessLen < 2) { guessBuf[guessLen++] = k; guessBuf[guessLen] = '\0'; }
      showGuessInput(F("GUESS 1~99"));
      return true;
    }
    if (k == 'B') {
      if (guessLen > 0) guessBuf[--guessLen] = '\0';
      showGuessInput(F("GUESS 1~99"));
      return true;
    }
    if (k == '#' && guessLen > 0) {
      int n = atoi(guessBuf);
      guessLen = 0; guessBuf[0] = '\0';
      guessTries++;
      if (n == guessSecret) {
        gameOver = true;
        char b[17];
        snprintf(b, sizeof(b), "Ans:%u T:%u", guessSecret, guessTries);
        lcdShowLinesP(F("WIN! #=Retry"), b);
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

#endif
