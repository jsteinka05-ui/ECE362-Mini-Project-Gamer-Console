#ifndef CUP_PONG_DISPLAY_H
#define CUP_PONG_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#include "cup_pong.h"

typedef enum { OPTIONS_SOUND, OPTIONS_THEME, OPTIONS_BACK, OPTIONS_COUNT } cup_pong_option_t;

typedef enum {
    CUP_PONG_IN_FLIGHT,
    CUP_PONG_SCORED,
    CUP_PONG_MISS,
    CUP_PONG_HIT
} cup_pong_shot_result_t;

void cup_pong_display_init(void);
void cup_pong_display_set_rack(unsigned mask, bool blue);
void cup_pong_display_slide_rack(unsigned mask);
void cup_pong_display_switch_side(unsigned mask, bool blue);
unsigned cup_pong_display_rack(void);
void cup_pong_display_show_menu(int selected, unsigned theme, unsigned best, const char *name);
void cup_pong_display_select_mode(int selected);
void cup_pong_display_show_options(unsigned theme, cup_pong_option_t selected, bool muted);
void cup_pong_display_update_options(cup_pong_option_t selected, bool muted);
void cup_pong_display_show_settings_status(bool saved);
void cup_pong_display_show_name(const char *name, unsigned active, unsigned score, bool timed);
void cup_pong_display_show_result(const char *title, const char *score, const char *detail);
void cup_pong_display_show_save_status(bool saved);
void cup_pong_display_show_card(const char *title, const char *line1, const char *line2,
                                const char *line3);
void cup_pong_display_clear_card(void);
void cup_pong_display_show_pause(bool exit_selected);
void cup_pong_display_clear_pause(void);
void cup_pong_display_show_timer(unsigned seconds, unsigned score);
void cup_pong_display_prepare_shot(void);
void cup_pong_display_aim(float x, float y, bool active);
void cup_pong_display_start_power(void);
void cup_pong_display_set_power(int power);
void cup_pong_display_launch(void);
uint64_t cup_pong_display_next_frame_us(void);
void cup_pong_display_delay_shot(uint64_t delay_us);
cup_pong_shot_result_t cup_pong_display_advance_shot(void);

#endif
