# CLT/A-DS — Command Line Tool for Arduino (Dual-Screen Edition)

**Languages:** [한국어](#한국어) · [English](#english) · [中文](#中文) · [日本語](#日本語) · [Français](#français)

> **Arduino IDE note:** Arduino IDE requires the sketch folder name to match the main `.ino` file name. Clone or download this repository into a folder named **`clta-ds`**, then open `clta-ds/clta-ds.ino` (**DS1302** edition) — or `clta-ds/ds3231/ds3231.ino` (**DS3231** edition). Keep `games.h` and `games.cpp` in the same folder as the `.ino`.

---

## 한국어

> **안내:** 1602A 캐릭터 LCD 특성상(내장 영문 폰트 ROM) 기기 화면의 모든 메뉴·안내 문구는 **영어**로만 표시됩니다.

**CLT/A**의 듀얼 스크린 에디션입니다. **외부 라이브러리 0개**로 동작하는 **Arduino Uno R3**용 경량 커맨드 라인 쉘 및 4종 레트로 게임팩이며, **16×2 LCD 두 개**를 함께 사용합니다. PCF8574 I2C LCD 드라이버, 4비트 병렬 LCD 드라이버, DS1302 RTC 드라이버, 4x4 매트릭스 키패드 스캐너가 모두 내장되어 있습니다.

**v1.1 (DS1302 / DS3231 에디션):** `clta-ds/clta-ds.ino`는 DS1302용, `clta-ds/ds3231/clta_ds_ds3231.ino`는 DS3231(I2C `0x68`, A4/A5 공유)용입니다. 게임은 `games.h` / `games.cpp`로 분리했고 `String`을 완전히 제거했으며(고정 `char` 버퍼), `millis()` 백업 시계, 250 ms I2C LCD 감지·자동 재초기화, CMOS `DATE`/`TIME` 저장 수정, 임시 절전(`SLEEP`/`WAKE`)이 추가되었습니다. 아래 **v1.1 변경 사항**을 참고하세요.

- **위 화면(메인):** I2C 1602A (`0x27` / `0x3F`, 자동 감지) — CLI 프롬프트, `DIR`, `CMOS` 설정 메뉴, 게임 화면, 경고 메시지
- **아래 화면(보조):** 16핀 병렬(4비트) 1602A — 실시간 시계/날짜, 입력 모드(`[ABC]` / `[123]`), 키 안내, `DIR`·`CMOS` 헤더, 게임 HUD

### 하드웨어
- **보드:** Arduino Uno R3 (ATmega328P)
- **위 화면:** 1602A 16×2 I2C LCD (`0x27` / `0x3F`, 자동 감지)
- **아래 화면:** 1602A 16×2 LCD, 4비트 병렬 모드 (I2C 백팩 불필요)
- **RTC:** DS1302 모듈 (배터리 백업 RAM 매직 체크, CMOS 플래그, 배터리 방전 경고) — 또는 **DS3231 I2C 모듈** (`ds3231/` 에디션, `0x68`, A4/A5 공유, CMOS 설정은 Uno 내장 EEPROM에 저장)
- **입력:** 4x4 매트릭스 키패드(피쳐폰 멀티탭 방식) + 시리얼 모니터(115200 baud)

### 배선

**위 화면 — I2C LCD**

| 모듈 | 핀 | Arduino Uno R3 |
| --- | --- | --- |
| 1602A I2C LCD (위) | GND / VCC / SDA / SCL | GND / 5V / A4 / A5 |

**아래 화면 — 16핀 LCD (4비트 모드)**

| LCD 핀 | 이름 | 연결 |
| --- | --- | --- |
| 1 | VSS | GND |
| 2 | VDD | 5V |
| 3 | V0 | GND (또는 10k 가변저항 가운데 핀으로 대비 조절) |
| 4 | RS | **D5** (DS1302 CLK와 공유) |
| 5 | RW | GND |
| 6 | E | D2 |
| 7 | D0 | NC |
| 8 | D1 | NC |
| 9 | D2 | NC |
| 10 | D3 | NC |
| 11 | D4 | A0 |
| 12 | D5 | A1 |
| 13 | D6 | A2 |
| 14 | D7 | A3 |
| 15 | A (백라이트 +) | 5V (220Ω 저항 권장) |
| 16 | K (백라이트 −) | GND |

**RTC 및 키패드**

| 모듈 | 핀 | Arduino Uno R3 |
| --- | --- | --- |
| DS1302 RTC | VCC / GND / RST / DAT / CLK | 5V / GND / D3 / D4 / **D5** (공유) |
| 4x4 키패드 | C4 / C3 / C2 / C1 | D13 / D12 / D11 / D10 |
| 4x4 키패드 | R1 / R2 / R3 / R4 | D9 / D8 / D7 / D6 |

### D5 핀 공유 (추가 칩 없음)

`D5`는 DS1302 `CLK`와 아래 화면 LCD의 `RS`가 안전하게 공유합니다.

- 아래 LCD에 쓸 때는 `RTC_RST`(D3)를 `LOW`로 유지하므로 DS1302가 `CLK`를 무시합니다.
- RTC에 접근할 때는 `LCD2_E`(D2)를 `LOW`로 유지하므로 아래 LCD가 `RS`와 `D4`~`D7`을 무시합니다.

### 명령어
- `VER`, `HELP`, `DIR`, `TYPE`, `MEM`, `ECHO <메시지>`, `CLS`, `CMOS` (`BIOS`), `SHUTDOWN`
- `DATE`, `TIME`, `SETDATE YYYY-MM-DD [HH:MM:SS]`, `SETTIME HH:MM[:SS]`, `RTCFIX <초>`, `RTCMON ON|OFF`
- **전원/절전:** `SLEEP` / `DARK` / `DIM` (임시 절전, 아무 키나 누르면 복귀), `WAKE` / `LIGHT`, `LED ON` / `LED OFF` (CLT/A-DS에는 RGB LED가 없어 `Not fitted`로 응답)
- **게임:** `DINO`, `RACE`, `REACT`, `GUESS`

### CMOS 설정 메뉴 (`CMOS` / `BIOS`)
DS1302 배터리 백업 RAM에 저장되는 6개 항목:

1. Backlight `ON` / `OFF`
2. Clock Fmt `12H` / `24H`
3. Boot View `CLI` / `CLK`
4. `RTCMON` `ON` / `OFF` (시리얼 모니터 실시간 시계)
5. Date — `YYYYMMDD` 8자리 입력 후 `#`로 저장
6. Time — `HHMMSS` 6자리 입력 후 `#`로 저장

`A`/`#`로 항목 전환, `D`(`S16`)로 다음 항목, `B`(`S8`)로 지우기/나가기, `C`(`S12`)로 메뉴 닫기입니다.

### 경고
- 부팅 시 DS1302 시계가 유효하지 않으면 위 화면에 `Warning!`과 함께 `The CMOS Battery is dead.`가 스크롤되고(최대 2회, 아무 키나 누르면 건너뜀), 아래 화면에는 `CLT/A-DS BIOS` / `CMOS Check FAIL`이 표시됩니다. 이후 컴파일 시각으로 시간을 복구합니다.
- 동작 중 RTC가 비정상 값을 읽으면 아래 화면에 `--/--`와 함께 `CMOS DEAD` → `CHK LINE` → `CHK BTR`이 **3.5초 간격**으로 순환 표시됩니다.
- RTC가 한 번이라도 정상 시각을 읽은 뒤 분리되면 `millis()` 백업 시계로 계속 흐르고(아래 줄 `TIME HH:MM:SS`, 위 줄은 `CMOS DEAD` → `CHK LINE` → `CHK BTR` 3.5초 순환, `MM/DD` 없음), 다시 연결하면 자동 복원됩니다. 배터리가 빠져 RTC가 초기화된 경우에도 백업 시각을 되돌려 씁니다.

### 참고
- `SHUTDOWN`은 두 화면에 종료 과정을 표시하고 위 화면 백라이트를 끈 뒤, 백라이트가 고정 5V인 아래 화면에 `Now It's safe to` / `turn off your CLT/A` 스크롤을 비차단(non-blocking)으로 보여줍니다. 하드웨어 RESET 또는 전원 재투입으로 다시 시작합니다.
- 화면의 키 안내는 실제 키패드 번호 `S1`~`S16` 기준입니다 (예: `S6` = 위/점프, `S10` = 아래, `S12` = 종료/CLS, `S15` = Enter, `S16` = 확인/다음).

### v1.1 변경 사항 (CLT/A v1.1 대응)
- **게임 분리·`String` 제거:** `games.h` / `games.cpp`로 나누고 모든 문자열을 고정 `char` 버퍼로 처리합니다 (입력 40자, LCD 16자). SRAM 1,155 B → **728 B**.
- **`millis()` 백업 시계:** 위 경고 항목 참고.
- **250 ms I2C LCD 감지:** 위 I2C LCD(`0x27`/`0x3F`)를 250 ms마다 검사해 분리 시 조용히 넘어가고, 다시 연결하면 자동 재초기화 후 현재 화면을 다시 그립니다. (아래 16핀 LCD는 병렬 방식이라 감지할 수 없습니다.)
- **CMOS `DATE`/`TIME` 저장 수정:** RTC가 없어도 `millis()` 백업 시계에 항상 반영하며, 비정상 값은 `2027-01-01 00:00:00`으로 보정합니다.
- **임시 절전:** `SLEEP` / `DARK` / `DIM` → 위 화면 백라이트 OFF + 아래 화면 표시 OFF(문자 지움, 백라이트는 고정 5V). 아무 키나 누르면 입력 없이 깨어나고, `WAKE` / `LIGHT`로도 복귀합니다.
- **RGB 상태 LED 없음:** CLT/A-DS는 두 LCD·RTC·키패드가 D2~D13과 A0~A5를 모두 사용해 빈 GPIO가 없습니다(DS3231 에디션도 D3/D4 두 핀만 비고 D5는 아래 LCD `RS`로 남아 RGB 3핀에 한 핀 부족). 16핀 LCD 배선을 그대로 유지하기 위해 두 에디션 모두 LED를 넣지 않았고, `LED ON` / `LED OFF`는 `Not fitted`로 응답합니다. DS3231 에디션의 D3/D4는 확장용으로 비워 둡니다.
- **DS3231 에디션 (`ds3231/`):** DS1302 대신 I2C `0x68`(A4/A5 공유)로 시각을 읽고, 배터리 소실은 OSF 플래그로 감지하며, CMOS 설정은 Uno 내장 EEPROM에 저장합니다. 배선은 DS1302 3선(D3/D4/D5)만 빼면 동일합니다.
- **컴파일 검증 (Arduino Uno R3, `arduino:avr@1.8.8`, `--warnings all`):** DS1302 **Flash 28,524 B (88%) · SRAM 728 B (35%, 1,320 B 여유)** / DS3231 **Flash 29,162 B (90%) · SRAM 729 B (35%, 1,319 B 여유)** · 경고 0.

### 만든 사람들
코드와 문서: **Bulgogi-Pizza (Pickle AI)** · 하드웨어 설계 및 테스트: **LeeTS_GH** (하드웨어 테스터).

---

## English

The dual-screen edition of **CLT/A**: a lightweight, standalone command-line shell and 4-in-1 retro game pack for **Arduino Uno R3** with **two 16x2 LCDs** and **zero external library dependencies** (built-in PCF8574 I2C LCD driver, 4-bit parallel LCD driver, DS1302 RTC driver, and 4x4 matrix keypad scanner).

**v1.1 (DS1302 / DS3231 editions):** `clta-ds/clta-ds.ino` is the DS1302 edition; `clta-ds/ds3231/clta_ds_ds3231.ino` is the DS3231 edition (I2C `0x68`, shared A4/A5). Games are split into `games.h` / `games.cpp`, `String` is gone (fixed `char` buffers), and v1.1 adds a `millis()` backup clock, 250 ms I2C LCD detection / auto re-init, the CMOS `DATE`/`TIME` save fix and temporary night mode (`SLEEP` / `WAKE`). See **v1.1 changes** below.

- **TOP screen (Main):** 1602A on I2C (`0x27` / `0x3F`, auto-detected) — CLI prompt, `DIR`, `CMOS` setup menu, game output, warnings.
- **BOTTOM screen (Secondary):** 1602A on 16-pin parallel 4-bit bus — live clock/date, mode indicator (`[ABC]` / `[123]`), key hints, `DIR` and `CMOS` headers, game HUD.

### Hardware
- **Board:** Arduino Uno R3 (ATmega328P)
- **Top display:** 1602A 16x2 I2C LCD (`0x27` / `0x3F`, auto-detected)
- **Bottom display:** 1602A 16x2 LCD in 4-bit parallel mode (no I2C backpack needed)
- **RTC:** DS1302 module (battery-backed RAM magic check, CMOS flags, low-battery warning) — or a **DS3231 I2C module** (`ds3231/` edition, `0x68`, shared A4/A5, CMOS settings in the Uno's internal EEPROM)
- **Input:** 4x4 matrix keypad (multi-tap feature-phone layout) + Serial Monitor (115200 baud)

### Wiring

**Top display — I2C LCD**

| Module | Pin | Arduino Uno R3 |
| --- | --- | --- |
| 1602A I2C LCD (TOP) | GND / VCC / SDA / SCL | GND / 5V / A4 / A5 |

**Bottom display — 16-pin LCD (4-bit mode)**

| LCD pin | Name | Connect to |
| --- | --- | --- |
| 1 | VSS | GND |
| 2 | VDD | 5V |
| 3 | V0 | GND (or 10k pot middle pin for contrast) |
| 4 | RS | **D5** (shared with DS1302 CLK) |
| 5 | RW | GND |
| 6 | E | D2 |
| 7 | D0 | NC |
| 8 | D1 | NC |
| 9 | D2 | NC |
| 10 | D3 | NC |
| 11 | D4 | A0 |
| 12 | D5 | A1 |
| 13 | D6 | A2 |
| 14 | D7 | A3 |
| 15 | A (backlight +) | 5V (220 ohm resistor recommended) |
| 16 | K (backlight −) | GND |

**RTC and keypad**

| Module | Pin | Arduino Uno R3 |
| --- | --- | --- |
| DS1302 RTC | VCC / GND / RST / DAT / CLK | 5V / GND / D3 / D4 / **D5** (shared) |
| 4x4 Keypad | C4 / C3 / C2 / C1 | D13 / D12 / D11 / D10 |
| 4x4 Keypad | R1 / R2 / R3 / R4 | D9 / D8 / D7 / D6 |

### D5 pin-sharing (no extra chips)

`D5` is shared safely between the DS1302 `CLK` and the bottom LCD `RS`:

- While writing to the bottom LCD, `RTC_RST` (D3) is held `LOW`, so the DS1302 ignores `CLK`.
- While accessing the RTC, `LCD2_E` (D2) is held `LOW`, so the bottom LCD ignores `RS` and `D4`–`D7`.

### Commands
- `VER`, `HELP`, `DIR`, `TYPE`, `MEM`, `ECHO <msg>`, `CLS`, `CMOS` (`BIOS`), `SHUTDOWN`
- `DATE`, `TIME`, `SETDATE YYYY-MM-DD [HH:MM:SS]`, `SETTIME HH:MM[:SS]`, `RTCFIX <sec>`, `RTCMON ON|OFF`
- **Power / night mode:** `SLEEP` / `DARK` / `DIM` (temporary dark mode, any key wakes), `WAKE` / `LIGHT`, `LED ON` / `LED OFF` (replies `Not fitted` — no RGB LED on CLT/A-DS)
- **Games:** `DINO`, `RACE`, `REACT`, `GUESS`

### CMOS setup menu (`CMOS` / `BIOS`)
Six items, stored in the DS1302 battery-backed RAM:

1. Backlight `ON` / `OFF`
2. Clock format `12H` / `24H`
3. Boot view `CLI` / `CLK`
4. `RTCMON` `ON` / `OFF` (live clock in Serial Monitor)
5. Date — enter digits as `YYYYMMDD`, then `#` to save
6. Time — enter digits as `HHMMSS`, then `#` to save

`A`/`#` toggle an option, `D` (`S16`) moves to the next item, `B` (`S8`) deletes / exits, `C` (`S12`) closes the menu.

### Warnings
- On boot, if the DS1302 clock is invalid, the top LCD shows `Warning!` and scrolls `The CMOS Battery is dead.` (at most 2 passes; any key skips) while the bottom LCD shows `CLT/A-DS BIOS` / `CMOS Check FAIL`; the time is then restored from the build timestamp.
- While running, if the RTC returns invalid values, the bottom screen shows `--/--` followed by a **3.5-second** rotating message: `CMOS DEAD` → `CHK LINE` → `CHK BTR`.
- Once a valid RTC time has been read, if the RTC is unplugged the clock keeps running from `millis()` (bottom line `TIME HH:MM:SS`, top line cycling `CMOS DEAD` → `CHK LINE` → `CHK BTR` every 3.5 s, no `MM/DD`) and is restored automatically when the RTC answers again — including pushing the backup time into a battery-lost RTC.

### Notes
- `SHUTDOWN` shows the shutdown sequence on both screens, switches the top backlight off, then shows a non-blocking `Now It's safe to` / `turn off your CLT/A` marquee on the bottom LCD (its backlight is hard-wired to 5V). Restart with the hardware RESET button or by cycling power.
- On-screen key hints use the physical keypad numbering `S1`–`S16` (e.g. `S6` = Up/Jump, `S10` = Down, `S12` = Exit/CLS, `S15` = Enter, `S16` = Confirm/Next).

### v1.1 changes (matches CLT/A v1.1)
- **Games split, no `String`:** `games.h` / `games.cpp`, fixed `char` buffers only (input 40 chars, LCD 16 chars). SRAM 1,155 B → **728 B**.
- **`millis()` backup clock:** see Warnings.
- **250 ms I2C LCD detection:** the top I2C LCD (`0x27`/`0x3F`) is probed every 250 ms; if unplugged, writes are skipped quietly; when plugged back in it is re-initialised and the current screen is redrawn. (The bottom 16-pin LCD is parallel and cannot be probed.)
- **CMOS `DATE`/`TIME` save fix:** the `millis()` backup is always synced even without the RTC; invalid values are sanitised to `2027-01-01 00:00:00`.
- **Temporary night mode:** `SLEEP` / `DARK` / `DIM` turn the top backlight OFF and blank the bottom display (characters off; its backlight is hard-wired 5V). Any keypress wakes without typing; `WAKE` / `LIGHT` also wakes.
- **No RGB status LED:** CLT/A-DS uses every GPIO (D2–D13 keypad/LCD/RTC, A0–A3 16-pin LCD data, A4/A5 I2C). The DS3231 edition frees only D3/D4 (D5 stays LCD2 RS) — still one pin short of an RGB module — so the LED is omitted on both editions to keep the 16-pin LCD wiring unchanged. `LED ON` / `LED OFF` reply `Not fitted`. D3/D4 stay free on the DS3231 edition.
- **DS3231 edition (`ds3231/`):** reads time over I2C `0x68` (shared A4/A5), detects battery loss via the OSF flag, and stores CMOS settings in the Uno's internal EEPROM. Wiring is identical except the DS1302 3-wire RTC (D3/D4/D5) is removed.
- **Verified build (Arduino Uno R3, `arduino:avr@1.8.8`, `--warnings all`):** DS1302 **Flash 28,524 B (88%) · SRAM 728 B (35%, 1,320 B free)** / DS3231 **Flash 29,162 B (90%) · SRAM 729 B (35%, 1,319 B free)** · 0 warnings.

### Credits
Code and documentation: **Bulgogi-Pizza (Pickle AI)** · Hardware design and testing: **LeeTS_GH** (hardware tester).

---

## 中文

> **说明：** 由于 1602A 字符型 LCD 的硬件限制（仅内置英文字库 ROM），设备屏幕上的所有菜单与提示信息均**仅以英文显示**。

**CLT/A** 的双屏版：适用于 **Arduino Uno R3** 的轻量级独立命令行 Shell 与 4 合 1 复古游戏包，使用**两块 16×2 LCD**，**零外部库依赖**（内置 PCF8574 I2C LCD 驱动、4 位并行 LCD 驱动、DS1302 RTC 驱动及 4x4 矩阵键盘扫描）。

**v1.1（DS1302 / DS3231 两个版本）：** `clta-ds/clta-ds.ino` 为 DS1302 版；`clta-ds/ds3231/clta_ds_ds3231.ino` 为 DS3231 版（I2C `0x68`，与 LCD 共用 A4/A5）。游戏拆分为 `games.h` / `games.cpp`，彻底去除 `String`（固定 `char` 缓冲区），并新增 `millis()` 备用时钟、250 ms I2C LCD 检测与自动重初始化、CMOS `DATE`/`TIME` 保存修复以及临时夜间模式（`SLEEP` / `WAKE`）。详见下方 **v1.1 更新**。

- **上屏（主屏）：** I2C 1602A（`0x27` / `0x3F`，自动检测）— CLI 提示符、`DIR`、`CMOS` 设置菜单、游戏画面、警告信息。
- **下屏（副屏）：** 16 针并行（4 位）1602A — 实时时钟/日期、输入模式（`[ABC]` / `[123]`）、按键提示、`DIR`/`CMOS` 标题、游戏 HUD。

### 硬件
- **开发板：** Arduino Uno R3 (ATmega328P)
- **上屏：** 1602A 16×2 I2C LCD（`0x27` / `0x3F`，自动检测）
- **下屏：** 1602A 16×2 LCD，4 位并行模式（无需 I2C 转接板）
- **RTC：** DS1302 模块（电池备份 RAM 校验、CMOS 标志、电池耗尽警告）——或 **DS3231 I2C 模块**（`ds3231/` 版，`0x68`，共用 A4/A5，CMOS 设置保存在 Uno 内部 EEPROM）
- **输入：** 4x4 矩阵键盘（功能机多击输入法）+ 串口监视器（115200 baud）

### 接线

**上屏 — I2C LCD**

| 模块 | 引脚 | Arduino Uno R3 |
| --- | --- | --- |
| 1602A I2C LCD（上） | GND / VCC / SDA / SCL | GND / 5V / A4 / A5 |

**下屏 — 16 针 LCD（4 位模式）**

| LCD 引脚 | 名称 | 连接到 |
| --- | --- | --- |
| 1 | VSS | GND |
| 2 | VDD | 5V |
| 3 | V0 | GND（或经 10k 电位器中间脚调对比度） |
| 4 | RS | **D5**（与 DS1302 CLK 共用） |
| 5 | RW | GND |
| 6 | E | D2 |
| 7 | D0 | NC |
| 8 | D1 | NC |
| 9 | D2 | NC |
| 10 | D3 | NC |
| 11 | D4 | A0 |
| 12 | D5 | A1 |
| 13 | D6 | A2 |
| 14 | D7 | A3 |
| 15 | A（背光 +） | 5V（建议串 220Ω 电阻） |
| 16 | K（背光 −） | GND |

**RTC 与键盘**

| 模块 | 引脚 | Arduino Uno R3 |
| --- | --- | --- |
| DS1302 RTC | VCC / GND / RST / DAT / CLK | 5V / GND / D3 / D4 / **D5**（共用） |
| 4x4 键盘 | C4 / C3 / C2 / C1 | D13 / D12 / D11 / D10 |
| 4x4 键盘 | R1 / R2 / R3 / R4 | D9 / D8 / D7 / D6 |

### D5 引脚共用（无需额外芯片）

`D5` 由 DS1302 的 `CLK` 与下屏 LCD 的 `RS` 安全共用：

- 写下方 LCD 时保持 `RTC_RST`（D3）为 `LOW`，DS1302 会忽略 `CLK`。
- 访问 RTC 时保持 `LCD2_E`（D2）为 `LOW`，下方 LCD 会忽略 `RS` 与 `D4`–`D7`。

### 常用命令
- `VER`, `HELP`, `DIR`, `TYPE`, `MEM`, `ECHO <内容>`, `CLS`, `CMOS` (`BIOS`), `SHUTDOWN`
- `DATE`, `TIME`, `SETDATE YYYY-MM-DD [HH:MM:SS]`, `SETTIME HH:MM[:SS]`, `RTCFIX <秒>`, `RTCMON ON|OFF`
- **电源/夜间模式：** `SLEEP` / `DARK` / `DIM`（临时变暗，按任意键唤醒）、`WAKE` / `LIGHT`、`LED ON` / `LED OFF`（CLT/A-DS 无 RGB LED，返回 `Not fitted`）
- **游戏:** `DINO`, `RACE`, `REACT`, `GUESS`

### CMOS 设置菜单（`CMOS` / `BIOS`）
共 6 项，保存在 DS1302 的电池备份 RAM 中：

1. Backlight `ON` / `OFF`
2. Clock Fmt `12H` / `24H`
3. Boot View `CLI` / `CLK`
4. `RTCMON` `ON` / `OFF`（串口监视器实时时钟）
5. Date — 输入 8 位 `YYYYMMDD` 后按 `#` 保存
6. Time — 输入 6 位 `HHMMSS` 后按 `#` 保存

`A`/`#` 切换选项，`D`（`S16`）下一项，`B`（`S8`）删除/退出，`C`（`S12`）关闭菜单。

### 警告
- 开机时若 DS1302 时钟无效，上屏显示 `Warning!` 并滚动 `The CMOS Battery is dead.`（最多 2 遍，按任意键跳过），下屏显示 `CLT/A-DS BIOS` / `CMOS Check FAIL`，随后以编译时间恢复时钟。
- 运行中若 RTC 读到非法值，下屏在 `--/--` 后以 **3.5 秒**间隔循环显示 `CMOS DEAD` → `CHK LINE` → `CHK BTR`。
- 读取到一次有效时间后若 RTC 被拔掉，时钟继续由 `millis()` 备用时钟运行（下行为 `TIME HH:MM:SS`，上行为 3.5 秒循环的 `CMOS DEAD` → `CHK LINE` → `CHK BTR`，不显示 `MM/DD`），重新接入后自动恢复；RTC 因电池耗尽被复位时也会回写备用时间。

### 说明
- `SHUTDOWN` 会在两块屏幕上显示关机过程，关闭上屏背光，然后在下屏（背光固定接 5V）以非阻塞方式滚动显示 `Now It's safe to` / `turn off your CLT/A`。用硬件 RESET 或重新上电重启。
- 屏幕上的按键提示按物理键盘编号 `S1`–`S16` 显示（例如 `S6` = 上/跳，`S10` = 下，`S12` = 退出/CLS，`S15` = 回车，`S16` = 确认/下一个）。

### v1.1 更新（与 CLT/A v1.1 同步）
- **游戏拆分、去除 `String`：** `games.h` / `games.cpp`，全部使用固定 `char` 缓冲区（输入 40 字符，LCD 16 字符）。SRAM 1,155 B → **728 B**。
- **`millis()` 备用时钟：** 见上方警告。
- **250 ms I2C LCD 检测：** 每 250 ms 检测上屏 I2C LCD（`0x27`/`0x3F`）；拔出时静默跳过写入，重新插入后自动重新初始化并重绘当前画面。（下屏 16 针 LCD 为并行接口，无法检测。）
- **CMOS `DATE`/`TIME` 保存修复：** 即使没有 RTC 也会同步 `millis()` 备用时钟；非法值修正为 `2027-01-01 00:00:00`。
- **临时夜间模式：** `SLEEP` / `DARK` / `DIM` 关闭上屏背光并使下屏不显示字符（下屏背光固定接 5V）；按任意键唤醒且不输入字符，`WAKE` / `LIGHT` 也可唤醒。
- **无 RGB 状态灯：** CLT/A-DS 已占用全部 GPIO（D2–D13 键盘/LCD/RTC，A0–A3 16 针 LCD 数据，A4/A5 I2C）。DS3231 版仅空出 D3/D4（D5 仍为下屏 RS），仍比 RGB 模块少一个引脚，因此两个版本都不安装 LED，以保持 16 针 LCD 接线不变。`LED ON` / `LED OFF` 返回 `Not fitted`。DS3231 版的 D3/D4 留作扩展。
- **DS3231 版（`ds3231/`）：** 通过 I2C `0x68`（与 LCD 共用 A4/A5）读取时间，用 OSF 标志检测电池耗尽，CMOS 设置保存在 Uno 内部 EEPROM。除去掉 DS1302 三线 RTC（D3/D4/D5）外接线完全相同。
- **编译验证（Arduino Uno R3，`arduino:avr@1.8.8`，`--warnings all`）：** DS1302 **Flash 28,524 B (88%) · SRAM 728 B (35%, 剩余 1,320 B)** / DS3231 **Flash 29,162 B (90%) · SRAM 729 B (35%, 剩余 1,319 B)** · 0 警告。

### 致谢
代码与文档：**Bulgogi-Pizza (Pickle AI)** · 硬件设计与测试：**LeeTS_GH**（硬件测试）。

---

## 日本語

> **注意：** 1602A キャラクタ LCD の仕様上（内蔵フォント ROM が英数字のみ）、画面上のメニュー・案内はすべて**英語のみ**で表示されます。

**CLT/A** のデュアルスクリーン版です。**外部ライブラリ不要**で動作する **Arduino Uno R3** 向けの軽量スタンドアロン CLI シェル＆4種レトロゲームパックで、**16×2 LCD を 2 枚**使います（PCF8574 I2C LCD ドライバ・4ビットパラレル LCD ドライバ・DS1302 RTC ドライバ・4x4 マトリクスキーパッドを内蔵）。

**v1.1（DS1302 / DS3231 エディション）：** `clta-ds/clta-ds.ino` は DS1302 版、`clta-ds/ds3231/clta_ds_ds3231.ino` は DS3231 版（I2C `0x68`、A4/A5 共有）です。ゲームは `games.h` / `games.cpp` に分け、`String` を完全に除去（固定 `char` バッファ）。さらに `millis()` バックアップ時計、250 ms I2C LCD 検出・自動再初期化、CMOS `DATE`/`TIME` 保存の修正、一時スリープ（`SLEEP` / `WAKE`）を追加しました。下記 **v1.1 の変更** を参照してください。

- **上画面（メイン）:** I2C 1602A（`0x27` / `0x3F`、自動検出）— CLI プロンプト、`DIR`、`CMOS` 設定メニュー、ゲーム画面、警告メッセージ。
- **下画面（サブ）:** 16ピンパラレル（4ビット）1602A — リアルタイム時計/日付、入力モード（`[ABC]` / `[123]`）、キー案内、`DIR`・`CMOS` ヘッダ、ゲーム HUD。

### ハードウェア
- **ボード:** Arduino Uno R3 (ATmega328P)
- **上画面:** 1602A 16×2 I2C LCD（`0x27` / `0x3F`、自動検出）
- **下画面:** 1602A 16×2 LCD、4ビットパラレルモード（I2C バックパック不要）
- **RTC:** DS1302 モジュール（バッテリバックアップ RAM のマジックチェック、CMOS フラグ、電池低下警告）— または **DS3231 I2C モジュール**（`ds3231/` 版、`0x68`、A4/A5 共有、CMOS 設定は Uno 内蔵 EEPROM に保存）
- **入力:** 4x4 マトリクスキーパッド（フィーチャーフォン風マルチタップ）＋シリアルモニタ（115200 baud）

### 配線

**上画面 — I2C LCD**

| モジュール | ピン | Arduino Uno R3 |
| --- | --- | --- |
| 1602A I2C LCD（上） | GND / VCC / SDA / SCL | GND / 5V / A4 / A5 |

**下画面 — 16ピン LCD（4ビットモード）**

| LCD ピン | 名称 | 接続先 |
| --- | --- | --- |
| 1 | VSS | GND |
| 2 | VDD | 5V |
| 3 | V0 | GND（または 10k 可変抵抗の中央ピンでコントラスト調整） |
| 4 | RS | **D5**（DS1302 CLK と共有） |
| 5 | RW | GND |
| 6 | E | D2 |
| 7 | D0 | NC |
| 8 | D1 | NC |
| 9 | D2 | NC |
| 10 | D3 | NC |
| 11 | D4 | A0 |
| 12 | D5 | A1 |
| 13 | D6 | A2 |
| 14 | D7 | A3 |
| 15 | A（バックライト +） | 5V（220Ω 抵抗推奨） |
| 16 | K（バックライト −） | GND |

**RTC とキーパッド**

| モジュール | ピン | Arduino Uno R3 |
| --- | --- | --- |
| DS1302 RTC | VCC / GND / RST / DAT / CLK | 5V / GND / D3 / D4 / **D5**（共有） |
| 4x4 キーパッド | C4 / C3 / C2 / C1 | D13 / D12 / D11 / D10 |
| 4x4 キーパッド | R1 / R2 / R3 / R4 | D9 / D8 / D7 / D6 |

### D5 ピン共有（追加チップ不要）

`D5` は DS1302 の `CLK` と下画面 LCD の `RS` で安全に共有します。

- 下画面 LCD に書き込む間は `RTC_RST`（D3）を `LOW` に保つため、DS1302 は `CLK` を無視します。
- RTC にアクセスする間は `LCD2_E`（D2）を `LOW` に保つため、下画面 LCD は `RS` と `D4`–`D7` を無視します。

### コマンド
- `VER`, `HELP`, `DIR`, `TYPE`, `MEM`, `ECHO <文字>`, `CLS`, `CMOS` (`BIOS`), `SHUTDOWN`
- `DATE`, `TIME`, `SETDATE YYYY-MM-DD [HH:MM:SS]`, `SETTIME HH:MM[:SS]`, `RTCFIX <秒>`, `RTCMON ON|OFF`
- **電源/スリープ：** `SLEEP` / `DARK` / `DIM`（一時スリープ、どのキーでも復帰）、`WAKE` / `LIGHT`、`LED ON` / `LED OFF`（CLT/A-DS に RGB LED はなく `Not fitted` と応答）
- **ゲーム:** `DINO`, `RACE`, `REACT`, `GUESS`

### CMOS 設定メニュー（`CMOS` / `BIOS`）
DS1302 のバッテリバックアップ RAM に保存される 6 項目：

1. Backlight `ON` / `OFF`
2. Clock Fmt `12H` / `24H`
3. Boot View `CLI` / `CLK`
4. `RTCMON` `ON` / `OFF`（シリアルモニタのライブ時計）
5. Date — `YYYYMMDD` を 8 桁入力し `#` で保存
6. Time — `HHMMSS` を 6 桁入力し `#` で保存

`A`/`#` で切替、`D`（`S16`）で次の項目、`B`（`S8`）で削除/終了、`C`（`S12`）でメニューを閉じます。

### 警告
- 起動時に DS1302 の時刻が無効な場合、上画面に `Warning!` とともに `The CMOS Battery is dead.` がスクロール表示され（最大 2 回、どのキーでもスキップ）、下画面には `CLT/A-DS BIOS` / `CMOS Check FAIL` が表示されます。その後コンパイル時刻で時刻を復元します。
- 動作中に RTC が不正な値を返すと、下画面の `--/--` に続いて `CMOS DEAD` → `CHK LINE` → `CHK BTR` が **3.5 秒ごと**に循環表示されます。
- 一度でも正常な時刻を読んだ後に RTC が外れると `millis()` バックアップ時計で動き続け（下段 `TIME HH:MM:SS`、上段は `CMOS DEAD` → `CHK LINE` → `CHK BTR` を 3.5 秒ごと、`MM/DD` なし）、再接続すると自動復元されます。電池切れで RTC が初期化された場合もバックアップ時刻を書き戻します。

### 補足
- `SHUTDOWN` は両画面に終了シーケンスを表示し、上画面のバックライトを消してから、バックライトが 5V 固定の下画面に `Now It's safe to` / `turn off your CLT/A` のスクロールを非ブロッキングで表示します。ハードウェア RESET または電源再投入で再起動します。
- 画面のキー案内は物理キーパッドの番号 `S1`–`S16` に基づきます（例: `S6` = 上/ジャンプ、`S10` = 下、`S12` = 終了/CLS、`S15` = Enter、`S16` = 確定/次へ）。

### v1.1 の変更（CLT/A v1.1 対応）
- **ゲーム分割・`String` 除去：** `games.h` / `games.cpp` に分け、固定 `char` バッファのみ（入力 40 文字、LCD 16 文字）。SRAM 1,155 B → **728 B**。
- **`millis()` バックアップ時計：** 上記「警告」参照。
- **250 ms I2C LCD 検出：** 上画面 I2C LCD（`0x27`/`0x3F`）を 250 ms ごとに確認し、取り外し時は書き込みを静かにスキップ、再接続時は自動で再初期化して現在の画面を描き直します。（下画面 16 ピン LCD はパラレル接続のため検出できません。）
- **CMOS `DATE`/`TIME` 保存の修正：** RTC がなくても `millis()` バックアップ時計へ常に反映し、不正値は `2027-01-01 00:00:00` に補正します。
- **一時スリープ：** `SLEEP` / `DARK` / `DIM` で上画面バックライト OFF ＋下画面表示 OFF（文字を消灯、バックライトは 5V 固定）。どのキーを押しても入力せずに復帰し、`WAKE` / `LIGHT` でも復帰します。
- **RGB ステータス LED なし：** CLT/A-DS は全 GPIO を使用済み（D2–D13 キーパッド/LCD/RTC、A0–A3 16 ピン LCD データ、A4/A5 I2C）。DS3231 版でも空くのは D3/D4 のみ（D5 は下画面 RS のまま）で RGB モジュールの 3 ピンに 1 ピン足りないため、16 ピン LCD の配線を変えないよう両版とも LED を省略しました。`LED ON` / `LED OFF` は `Not fitted` と応答します。DS3231 版の D3/D4 は拡張用に空けてあります。
- **DS3231 版（`ds3231/`）：** I2C `0x68`（A4/A5 共有）で時刻を読み、電池切れは OSF フラグで検出、CMOS 設定は Uno 内蔵 EEPROM に保存します。DS1302 の 3 線 RTC（D3/D4/D5）を外す以外、配線は同一です。
- **コンパイル検証（Arduino Uno R3、`arduino:avr@1.8.8`、`--warnings all`）：** DS1302 **Flash 28,524 B (88%) · SRAM 728 B (35%、余裕 1,320 B)** / DS3231 **Flash 29,162 B (90%) · SRAM 729 B (35%、余裕 1,319 B)** · 警告 0。

### クレジット
コードとドキュメント：**Bulgogi-Pizza (Pickle AI)** · ハードウェア設計・テスト：**LeeTS_GH**（ハードウェアテスター）。

---

## Français

> **Remarque :** En raison des limitations matérielles de l'écran LCD alphanumérique 1602A (ROM de polices latines uniquement), tous les menus et messages à l'écran sont affichés **en anglais uniquement**.

Édition double écran de **CLT/A** : un interpréteur de commandes (CLI) léger et autonome accompagné de 4 mini-jeux rétro pour **Arduino Uno R3**, avec **deux écrans 16×2** et **sans aucune bibliothèque externe** (pilotes PCF8574 I2C LCD, LCD parallèle 4 bits, DS1302 RTC et clavier matriciel 4x4 intégrés).

**v1.1 (éditions DS1302 / DS3231) :** `clta-ds/clta-ds.ino` est l'édition DS1302 ; `clta-ds/ds3231/clta_ds_ds3231.ino` est l'édition DS3231 (I2C `0x68`, A4/A5 partagés). Les jeux sont séparés dans `games.h` / `games.cpp`, `String` a disparu (tampons `char` fixes), et la v1.1 ajoute une horloge de secours `millis()`, la détection I2C de l'écran LCD toutes les 250 ms / réinitialisation automatique, la correction d'enregistrement CMOS `DATE`/`TIME` et un mode nuit temporaire (`SLEEP` / `WAKE`). Voir **Changements v1.1** ci-dessous.

- **Écran du HAUT (principal) :** 1602A sur I2C (`0x27` / `0x3F`, détection automatique) — invite CLI, `DIR`, menu `CMOS`, jeux, avertissements.
- **Écran du BAS (secondaire) :** 1602A sur bus parallèle 16 broches en mode 4 bits — horloge/date en direct, mode de saisie (`[ABC]` / `[123]`), aide des touches, en-têtes `DIR`/`CMOS`, HUD des jeux.

### Matériel
- **Carte :** Arduino Uno R3 (ATmega328P)
- **Écran du haut :** 1602A 16×2 I2C LCD (`0x27` / `0x3F`, détection automatique)
- **Écran du bas :** 1602A 16×2 LCD, mode parallèle 4 bits (sans module I2C)
- **RTC :** module DS1302 (contrôle de la RAM sauvegardée par batterie, drapeaux CMOS, avertissement de pile faible) — ou un **module DS3231 I2C** (édition `ds3231/`, `0x68`, A4/A5 partagés, réglages CMOS dans l'EEPROM interne de l'Uno)
- **Entrée :** clavier matriciel 4x4 (multi-tap façon téléphone à touches) + Moniteur Série (115200 bauds)

### Câblage

**Écran du haut — LCD I2C**

| Module | Broche | Arduino Uno R3 |
| --- | --- | --- |
| 1602A I2C LCD (HAUT) | GND / VCC / SDA / SCL | GND / 5V / A4 / A5 |

**Écran du bas — LCD 16 broches (mode 4 bits)**

| Broche LCD | Nom | Connexion |
| --- | --- | --- |
| 1 | VSS | GND |
| 2 | VDD | 5V |
| 3 | V0 | GND (ou broche centrale d'un potentiomètre 10k pour le contraste) |
| 4 | RS | **D5** (partagée avec DS1302 CLK) |
| 5 | RW | GND |
| 6 | E | D2 |
| 7 | D0 | NC |
| 8 | D1 | NC |
| 9 | D2 | NC |
| 10 | D3 | NC |
| 11 | D4 | A0 |
| 12 | D5 | A1 |
| 13 | D6 | A2 |
| 14 | D7 | A3 |
| 15 | A (rétroéclairage +) | 5V (résistance 220 Ω recommandée) |
| 16 | K (rétroéclairage −) | GND |

**RTC et clavier**

| Module | Broche | Arduino Uno R3 |
| --- | --- | --- |
| DS1302 RTC | VCC / GND / RST / DAT / CLK | 5V / GND / D3 / D4 / **D5** (partagée) |
| Clavier 4x4 | C4 / C3 / C2 / C1 | D13 / D12 / D11 / D10 |
| Clavier 4x4 | R1 / R2 / R3 / R4 | D9 / D8 / D7 / D6 |

### Partage de la broche D5 (sans puce supplémentaire)

`D5` est partagée sans risque entre `CLK` du DS1302 et `RS` du LCD du bas :

- Pendant l'écriture sur le LCD du bas, `RTC_RST` (D3) est maintenu `LOW` : le DS1302 ignore `CLK`.
- Pendant l'accès au RTC, `LCD2_E` (D2) est maintenu `LOW` : le LCD du bas ignore `RS` et `D4`–`D7`.

### Commandes
- `VER`, `HELP`, `DIR`, `TYPE`, `MEM`, `ECHO <msg>`, `CLS`, `CMOS` (`BIOS`), `SHUTDOWN`
- `DATE`, `TIME`, `SETDATE YYYY-MM-DD [HH:MM:SS]`, `SETTIME HH:MM[:SS]`, `RTCFIX <sec>`, `RTCMON ON|OFF`
- **Alimentation / mode nuit :** `SLEEP` / `DARK` / `DIM` (mode sombre temporaire, n'importe quelle touche réveille), `WAKE` / `LIGHT`, `LED ON` / `LED OFF` (répond `Not fitted` — pas de LED RGB sur CLT/A-DS)
- **Jeux :** `DINO`, `RACE`, `REACT`, `GUESS`

### Menu CMOS (`CMOS` / `BIOS`)
Six réglages, stockés dans la RAM sauvegardée par batterie du DS1302 :

1. Backlight `ON` / `OFF`
2. Clock Fmt `12H` / `24H`
3. Boot View `CLI` / `CLK`
4. `RTCMON` `ON` / `OFF` (horloge en direct dans le Moniteur Série)
5. Date — saisir 8 chiffres `YYYYMMDD`, puis `#` pour enregistrer
6. Time — saisir 6 chiffres `HHMMSS`, puis `#` pour enregistrer

`A`/`#` bascule une option, `D` (`S16`) passe à l'élément suivant, `B` (`S8`) efface / quitte, `C` (`S12`) ferme le menu.

### Avertissements
- Au démarrage, si l'horloge DS1302 est invalide, l'écran du haut affiche `Warning!` puis fait défiler `The CMOS Battery is dead.` (2 passes maximum ; n'importe quelle touche saute), tandis que l'écran du bas affiche `CLT/A-DS BIOS` / `CMOS Check FAIL` ; l'heure est ensuite restaurée depuis la date de compilation.
- En cours de fonctionnement, si le RTC renvoie des valeurs invalides, l'écran du bas affiche `--/--` suivi d'un message qui tourne toutes les **3,5 secondes** : `CMOS DEAD` → `CHK LINE` → `CHK BTR`.
- Dès qu'une heure RTC valide a été lue, si le RTC est débranché l'horloge continue via `millis()` (ligne du bas `TIME HH:MM:SS`, ligne du haut en rotation `CMOS DEAD` → `CHK LINE` → `CHK BTR` toutes les 3,5 s, sans `MM/DD`) et se restaure automatiquement dès que le RTC répond — y compris en réécrivant l'heure de secours dans un RTC ayant perdu sa pile.

### Remarques
- `SHUTDOWN` affiche la séquence d'arrêt sur les deux écrans, éteint le rétroéclairage du haut, puis affiche en défilement non bloquant `Now It's safe to` / `turn off your CLT/A` sur l'écran du bas (son rétroéclairage est câblé en 5 V). Redémarrer avec le bouton RESET ou en coupant/rétablissant l'alimentation.
- Les indications de touches à l'écran suivent la numérotation physique `S1`–`S16` (par ex. `S6` = haut/saut, `S10` = bas, `S12` = quitter/CLS, `S15` = Entrée, `S16` = confirmer/suivant).

### Changements v1.1 (alignés sur CLT/A v1.1)
- **Jeux séparés, sans `String` :** `games.h` / `games.cpp`, uniquement des tampons `char` fixes (saisie 40 caractères, LCD 16 caractères). RAM statique 1 155 B → **728 B**.
- **Horloge de secours `millis()` :** voir Avertissements.
- **Détection I2C du LCD toutes les 250 ms :** l'écran I2C du haut (`0x27`/`0x3F`) est testé toutes les 250 ms ; s'il est débranché les écritures sont ignorées en silence ; rebranché, il est réinitialisé et l'écran courant est redessiné. (L'écran du bas 16 broches est parallèle et ne peut pas être testé.)
- **Correction d'enregistrement CMOS `DATE`/`TIME` :** la sauvegarde `millis()` est toujours synchronisée même sans RTC ; les valeurs invalides sont ramenées à `2027-01-01 00:00:00`.
- **Mode nuit temporaire :** `SLEEP` / `DARK` / `DIM` éteignent le rétroéclairage du haut et effacent l'affichage du bas (caractères éteints ; son rétroéclairage est câblé en 5 V). N'importe quelle touche réveille sans rien taper ; `WAKE` / `LIGHT` réveille aussi.
- **Pas de LED RGB d'état :** CLT/A-DS utilise toutes les E/S (D2–D13 clavier/écran/RTC, A0–A3 données LCD 16 broches, A4/A5 I2C). L'édition DS3231 ne libère que D3/D4 (D5 reste RS du LCD du bas) — encore une broche de moins qu'un module RGB — la LED est donc omise sur les deux éditions afin de conserver le câblage du LCD 16 broches. `LED ON` / `LED OFF` répondent `Not fitted`. D3/D4 restent libres sur l'édition DS3231.
- **Édition DS3231 (`ds3231/`) :** lit l'heure par I2C `0x68` (A4/A5 partagés), détecte la perte de pile via l'indicateur OSF et stocke les réglages CMOS dans l'EEPROM interne de l'Uno. Le câblage est identique, sauf le RTC DS1302 3 fils (D3/D4/D5) retiré.
- **Compilation vérifiée (Arduino Uno R3, `arduino:avr@1.8.8`, `--warnings all`) :** DS1302 **Flash 28 524 B (88 %) · SRAM 728 B (35 %, 1 320 B libres)** / DS3231 **Flash 29 162 B (90 %) · SRAM 729 B (35 %, 1 319 B libres)** · 0 avertissement.

### Crédits
Code et documentation : **Bulgogi-Pizza (Pickle AI)** · Conception et tests matériels : **LeeTS_GH** (testeur matériel).
