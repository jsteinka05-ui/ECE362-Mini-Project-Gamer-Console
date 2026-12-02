#ifndef LCD_SPI_H
#define LCD_SPI_H

#include "board_pins.h"

#define PIN_SDI    BOARD_LCD_MOSI_PIN
#define PIN_CS     BOARD_LCD_CS_PIN
#define PIN_SCK    BOARD_LCD_SCK_PIN
#define PIN_DC     BOARD_LCD_DC_PIN
#define PIN_nRESET BOARD_LCD_RESET_PIN

void lcd_spi_init(void);

#endif
