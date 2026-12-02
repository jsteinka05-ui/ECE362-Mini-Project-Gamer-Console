#include "pico/stdlib.h"
#include "lcd.h"
#include "lcd_spi.h"
#include "lcd_dma.h"
#include "cup_pong_game.h"
#include "adc_aim.h"
#include "sound.h"

#define INPUT_US 16000u

#ifndef LCD_COLOR_TEST
#define LCD_COLOR_TEST 0
#endif

int main(void) {
    stdio_init_all();
    lcd_spi_init();
    LCD_Setup();

#if LCD_COLOR_TEST
    while (true) {
        LCD_Clear(RED);
        sleep_ms(700);
        LCD_Clear(GREEN);
        sleep_ms(700);
        LCD_Clear(BLUE);
        sleep_ms(700);
        LCD_Clear(BLACK);
        sleep_ms(700);
    }
#else
    lcd_dma_init();
    sound_init();
    sound_set_volume(50);
    adc_aim_init();
    cup_pong_game_init();

    uint64_t next_input = time_us_64();
    while (true) {
        const uint64_t wake = cup_pong_game_next_wake(next_input);
        if (time_us_64() < wake) sleep_until(from_us_since_boot(wake));
        next_input = time_us_64() + INPUT_US;
        bool pressed = adc_aim_button_pressed();
        bool select = adc_select_button_pressed();
        bool pause = adc_pause_button_pressed();
        cup_pong_game_update(pressed, select, pause, time_us_64());
        lcd_dma_wait();
    }
#endif
}
