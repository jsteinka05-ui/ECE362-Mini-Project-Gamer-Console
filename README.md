# ECE 362 Mini Project — Cup Pong Game Console

## Project Overview

This project is a mini game console developed for **ECE 362: Microprocessor Systems and Interfacing** at Purdue University. Using the RP2350B microcontroller on the Purdue Proton development board, our team is building a perspective Cup Pong game that integrates multiple hardware peripherals.

The goal is to create an interactive game where players use a joystick to aim and throw a ball into a rack of ten cups. Sinking a shot removes the cup from the table.

The project incorporates SPI, ADC, PWM, and I2C communication to support graphics, player controls, audio feedback, and score storage.

## Hardware Components

| Component | Purpose | Interface |
|---|---|---|
| Purdue Proton (RP2350B) | Main microcontroller | — |
| 2.2" TFT LCD (ILI9341) | Game graphics and animations | SPI |
| Analog Joystick | Aiming and shooting controls | ADC / GPIO |
| Speaker | Game sound effects | PWM |
| EEPROM | High-score and Options settings storage | I2C |

## Schematic and PCB

### Rev 1.2 schematic

[![Cup Pong carrier schematic](hardware/images/schematic.svg)](hardware/images/schematic.svg)

### Rev 1.2 PCB

Top view of the bare carrier board.

![Top view of the Cup Pong carrier PCB](hardware/images/pcb-top.png)

## Team Responsibilities

| Team Member | Responsibility |
|---|---|
| Adi | SPI LCD initialization, display driver, and Cup Pong graphics |
| Brandon | ADC joystick input and controls |
| Raghav | PWM speaker and sound effects |
| Joey | I2C EEPROM and score storage, KiCad Schematic and PCB Creation |

Each peripheral is developed separately before being integrated into the complete game.

## Gameplay

Choose a mode with the joystick and press SW1 to start. The rules and shooting controls appear briefly before play. Press SW1 to advance either card. Hold the stick to aim the short arrow, press SW1 to lock the aim and start the power meter, then press SW1 again to launch. A shot that catches the rim deflects away.

- **Endless** ends on the first miss. Clear a rack to get a fresh one. A new best streak opens a three-character name entry screen. Move the stick up or down to change a character and left or right to move between characters. Press SW1 through the last character to save the record to EEPROM.
- **Timed** counts cups made in 60 seconds and replaces cleared racks. A shot launched before time expires can finish. A new record uses the same name-entry screen and is saved to EEPROM independently of Endless.
- **Two Players** is local pass-and-play with a red and a blue rack. Each player throws twice. Two hits earn two more throws. When the turn changes, a card names the next player and the view flips to the other rack. Clearing a rack gives the other player redemption. They keep shooting until they miss. Clearing every remaining cup resets both racks.

All three modes automatically slide the cups into smaller formations at six, three, and one remaining cup. SW1 on GPIO 20 selects menu items, locks aim, and launches shots. SW2 on GPIO 17 pauses play and opens Resume or Exit to Menu. Options includes a mute toggle and two themes, Classic and Purdue. Each theme or sound change is saved to EEPROM and restored before the first menu is drawn at startup. Endless and Timed each show their saved score and name on the mode's opening card.

Purdue uses a glossy maple table with the official Motion P and a single line across the middle. Soft overhead reflections are baked into the artwork. Player 1 has black cups and Player 2 has gold cups. The orange basketball has a shaded spherical surface and supersampled seams that backspin around a horizontal axis at 1.25 revolutions per second. Spin follows the shot clock, freezes during pause, and keeps its direction through the arc and rebounds. Its size and shot physics stay the same. Purdue switches ends with a brief, warm flash of the incoming full-resolution view, then shows its exact colors. Its antialiased 256-by-512 texture and palette stay in flash, using 131,584 bytes and no additional RAM framebuffer. Shot animation continues to update only the existing ball and shadow patches through the double-buffered SPI DMA renderer.

## Rev 1.2 PCB pin assignments

The firmware uses the carrier schematic and PCB mappings defined in `include/board_pins.h`.

| Signal | GPIO | PCB connection |
|---|---:|---|
| Joystick horizontal | 40, ADC0 | U4 H2 |
| Joystick vertical | 41, ADC1 | U4 V2 |
| Joystick button | 28 | U4 B1A |
| Select / SW1 | 20 | SW1 pin 1 |
| Pause / SW2 | 17 | SW2 pin 1 |
| LCD MOSI | 19 | J5 pin 6 |
| LCD clock | 18 | J5 pin 7 |
| LCD chip select | 29 | J5 pin 3 |
| LCD DC | 30 | J5 pin 5 |
| LCD reset | 27 | J5 pin 4 |
| Speaker PWM | 14 | R3 pin 2 |
| EEPROM SDA | 36 | U7 pin 5 |
| EEPROM SCL | 37 | U7 pin 6 |

## EEPROM records

The PCB uses the project's 24AA32AF EEPROM on I2C0 at 100 kHz. The firmware checks addresses 0x50 through 0x57 to accommodate the A0–A2 connections. EEPROM pin 5 connects to GPIO 36 and pin 6 connects to GPIO 37.

| EEPROM pin | PCB connection |
|---|---|
| 1, 2, 3 — A0, A1, A2 | Ground selects address 0x50 |
| 4 — VSS | Ground shared with the Proton |
| 5 — SDA | GPIO 36, with a 4.7 kΩ pull-up to 3.3 V |
| 6 — SCL | GPIO 37, with a 4.7 kΩ pull-up to 3.3 V |
| 7 — WP | Ground |
| 8 — VCC | 3.3 V, with a nearby 100 nF capacitor to ground |

The record store uses EEPROM addresses 0x0000–0x003F. Two 32-byte pages alternate between saves. Each page contains a format version, sequence number, both scores and names, and a CRC-32 checksum. The saved page is read back and verified. An interrupted write can recover the previous valid page on startup. Equal or lower scores leave the stored records intact.

Options settings use separate addresses 0x0040–0x007F, with two alternating 32-byte pages, a format version, sequence number, and CRC-32. This leaves the existing score format and stored records intact. The selected theme and sound on/off are saved together and read back for verification; unchanged settings skip the write. A blank or invalid settings store defaults to Classic with sound on, without writing on startup. Options briefly shows `SETTINGS SAVED` or `SAVE FAILED` after a change. A failed save keeps the selection active for the current session.

The result screen displays `RECORD SAVED` after a verified write or `EEPROM SAVE FAILED` if communication or verification fails. Gameplay can continue with the session record when the EEPROM is unavailable. The driver limits transfer and write-completion waits and resets the I2C controller after transfer failures.

## Display updates

The firmware caches the table and cups in RGB565. Cup edges and shadows blend into the table and overlapping sprites. During flight, it redraws small LCD windows around the old and new positions of the ball and its shadow. The full trajectory is calculated when the shot launches and is sampled on a 60 Hz clock. Two patch buffers let the CPU compose the next LCD window while SPI DMA sends the current one.

The approved cup geometry and lighting are stored as read-only flash data. Theme changes recolor the sprite cache without repeating the supersampling calculations. Classic keeps the 34-frame, full-resolution camera rotation. Purdue bypasses the rotation and uses two full-resolution transfers with a 40 ms flash hold, reusing the scratch framebuffer. The regular turn card lasts 650 ms; redemption keeps its longer explanation. The renderer compares camera frames and sends their changed regions. Its scratch framebuffer also serves the Options preview and pause-panel restoration.

## Firmware organization

| Source | Responsibility |
|---|---|
| `src/main.c` | Hardware initialization and the event loop |
| `src/cup_pong_game.c` | Modes, turns, redemption, scoring, and game timing |
| `src/cup_pong_menu.c` | Menu, Options, pause, and name-entry input |
| `src/cup_pong_display.c` | Shot playback, power meter, cup lift, and animated reracks |
| `src/cup_pong_render.c` | Table rendering, framebuffers, changed-region composition, and DMA patch scheduling |
| `src/cup_pong_overlays.c` | Antialiased aim arrow, ball, shadows, and lifted cup |
| `src/basketball_sprite.c` | Supersampled spherical basketball shading and horizontal-axis backspin |
| `src/cup_pong_ui.c` | Menus, instruction cards, pause panels, and results |
| `src/cup_pong_transition.c` | Two-player camera movement and projected cup rendering |
| `src/purdue_court.c`, `src/purdue_court_data.c` | Bilinear court sampling, projected table rendering, and read-only Purdue court artwork |
| `src/cup_pong_shot.c` | Precomputed flight, cup collisions, rebounds, and scoring |
| `src/cup_sprite.c` | Team palette application and sprite access |
| `src/cup_sprite_data.c` | Generated, read-only cup geometry and lighting |
| `src/adc_aim.c` | Joystick input, button debouncing, and pause interrupt |
| `src/eeprom.c` | GPIO 36/37 I2C access, address discovery, page writes, and transfer timeouts |
| `src/high_scores.c` | Persistent Endless and Timed records, CRC validation, and alternate-page commits |
| `src/game_settings.c` | Persistent theme and sound settings, CRC validation, and alternate-page commits |
| `src/lcd.c`, `src/lcd_spi.c`, `src/lcd_dma.c` | LCD initialization, drawing API, SPI, and DMA transfers |
| `src/sound.c` | Nonblocking sound effects, volume, and mute |

The private headers in `src` keep controller state and rendering details out of the public hardware interfaces. `tools/generate_cup_sprite.c` preserves the approved 4×4 supersampling algorithm and regenerates `src/cup_sprite_data.c` using a host C compiler. `tools/generate_purdue_court.py` regenerates the court texture with Pillow and NumPy; rebuilding the firmware uses both checked-in data files directly. The Motion P source in `assets/purdue-motion-p.png` comes from [Purdue Brand Studio's official logo package](https://www.purdue.edu/brand-studio/brand/logos-usage/). Court styling references [Purdue Athletics' Mackey Arena photographs](https://purduesports.com/facilities/mackey-arena).

The separate `sound_test` build keeps the standalone speaker diagnostic available. Defining `LCD_COLOR_TEST=1` retains the existing LCD color diagnostic.


## Building the Project

### Requirements

- Visual Studio Code
- PlatformIO extension
- Purdue Proton development board
- Raspberry Pi Pico SDK (configured through PlatformIO)

### Instructions

1. Clone the repository:

   ```bash
   git clone https://github.com/jsteinka05-ui/ECE362-Mini-Project-Gamer-Console.git
   ```

2. Open the repository folder in VS Code.

3. Allow PlatformIO to install the necessary dependencies.

4. Select the `proton` environment and run **PlatformIO: Build**.

5. Once the hardware is connected, upload the firmware to the Proton using the configured upload/debug interface.

The PlatformIO build has been completed successfully. LCD hardware testing is still pending.

