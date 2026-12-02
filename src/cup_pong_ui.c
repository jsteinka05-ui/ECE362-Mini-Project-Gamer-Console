#include "cup_pong_render.h"
#include "lcd_dma.h"

#include <stdio.h>
#include <string.h>

static int menu_selection;
static rect_t card;
static const rect_t timer = {18, 3, 221, 26};
static const rect_t pause_panel = {14, 108, 225, 210};

static rect_t paint_menu_choice(int index, bool selected) {
    static const char *const choices[] = {"ENDLESS", "TIMED 60S", "TWO PLAYERS", "OPTIONS"};
    int y = 176 + index * 23;
    rect_t row = {27, y, 212, y + 19};
    cup_pong_bg_fill(row, selected ? GOLD : PANEL);
    cup_pong_bg_center(y + 2, choices[index], 1, selected ? INK : CREAM);
    return row;
}

void cup_pong_display_show_menu(int selected, unsigned theme, unsigned best, const char *name) {
    cup_pong_set_theme(theme);
    cup_pong_prepare_theme();
    display.show_arrow = false;
    display.ball = (ball_t){0};
    display.cup_lifting = false;
    display.rack = FULL_RACK;
    display.blue_rack = false;
    cup_pong_paint_table(screen);
    cup_pong_bg_fill((rect_t){22, 3, 217, 35}, INK);
    cup_pong_bg_center(4, "CUP PONG", 2, CREAM);
    cup_pong_bg_fill((rect_t){18, 169, 221, 319}, INK);
    for (int i = 0; i <= CUP_PONG_MENU_OPTIONS; ++i) {
        paint_menu_choice(i, i == selected);
    }
    menu_selection = selected;
    char record[30];
    snprintf(record, sizeof(record), "BEST %s  %u", name, best);
    cup_pong_bg_center(276, record, 1, MUTED);
    cup_pong_bg_center(299, "STICK / SW1 START", 1, CREAM);
    cup_pong_show_scene();
}

void cup_pong_display_select_mode(int selected) {
    cup_pong_present(paint_menu_choice(menu_selection, false));
    cup_pong_present(paint_menu_choice(selected, true));
    menu_selection = selected;
}

static const rect_t options_header = {22, 3, 217, 34};
static const rect_t options_preview = {25, 35, 214, 154};
static const rect_t options_panel = {14, 153, 225, 314};

static void paint_options(cup_pong_option_t selected, bool muted) {
    cup_pong_bg_fill(options_panel, display.theme->line);
    cup_pong_bg_fill((rect_t){15, 154, 224, 313}, INK);
    for (int i = 0; i < OPTIONS_COUNT; ++i) {
        int y = 163 + i * 30;
        bool active = i == (int)selected;
        uint16_t text = active ? INK : CREAM;
        cup_pong_bg_fill((rect_t){23, y, 216, y + 24}, active ? GOLD : PANEL);
        if (i == OPTIONS_SOUND) {
            cup_pong_bg_text(33, y + 4, "VOLUME", 1, text);
            cup_pong_bg_text(177, y + 4, muted ? "OFF" : " ON", 1, text);
        } else if (i == OPTIONS_THEME) {
            cup_pong_bg_text(33, y + 4, "THEME", 1, text);
            cup_pong_bg_text(109, y + 4, "<", 1, text);
            cup_pong_bg_text(124, y + 4, display.theme->name, 1, text);
            cup_pong_bg_text(202, y + 4, ">", 1, text);
        } else {
            cup_pong_bg_text(33, y + 4, "BACK", 1, text);
        }
    }
    cup_pong_bg_center(265, "STICK UP/DOWN TO MOVE", 1, MUTED);
    cup_pong_bg_center(284, "LEFT/RIGHT TO CHANGE", 1, MUTED);
    cup_pong_bg_center(298, "SW1 SELECT / SW2 BACK", 1, CREAM);
}

void cup_pong_display_show_options(unsigned selected_theme, cup_pong_option_t selected, bool muted) {
    // Reuse the orbit buffer to diff the palette preview against the current screen.
    lcd_dma_wait();
    memcpy(cup_pong_scratch, cup_pong_background, sizeof(cup_pong_scratch));
    cup_pong_set_theme(selected_theme);
    cup_pong_prepare_theme();
    cup_pong_paint_empty_table(screen);
    if (display.theme->basketball) cup_pong_paint_purdue_preview(options_preview);
    const cup_t previews[] = {{73, 83, 15}, {167, 83, 15}};
    bool original_side = display.blue_rack;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < 2; ++i) {
            display.blue_rack = i == 1;
            cup_pong_paint_cup(options_preview, previews[i], pass == 0);
        }
    }
    display.blue_rack = original_side;
    cup_pong_bg_fill(options_header, INK);
    cup_pong_bg_center(8, "OPTIONS", 1, CREAM);
    for (int i = 0; i < 2; ++i) {
        int x = previews[i].x;
        cup_pong_bg_fill((rect_t){x - 35, 126, x + 35, 146}, INK);
        cup_pong_bg_text(x - 32, 128, i == 0 ? "PLAYER 1" : "PLAYER 2", 1, CREAM);
    }
    paint_options(selected, muted);
    cup_pong_present_turn_frame(false);
}

void cup_pong_display_update_options(cup_pong_option_t selected, bool muted) {
    paint_options(selected, muted);
    cup_pong_present_region(options_panel, false);
}

void cup_pong_display_show_settings_status(bool saved) {
    const rect_t status = {17, 249, 222, 264};
    cup_pong_bg_fill(status, INK);
    cup_pong_bg_center(status.y0, saved ? "SETTINGS SAVED" : "SAVE FAILED", 1,
                       saved ? MUTED : RGB(242, 146, 108));
    cup_pong_present_region(status, false);
}

void cup_pong_display_show_name(const char *name, unsigned active, unsigned score, bool timed) {
    char record[24];
    snprintf(record, sizeof(record), "%s %u", timed ? "CUPS" : "STREAK", score);
    rect_t panel = {17, 184, 222, 318};
    cup_pong_clear_result_sprites(panel);
    cup_pong_bg_fill(panel, INK);
    cup_pong_bg_center(191, "NEW RECORD", 2, GOLD);
    cup_pong_bg_center(225, record, 1, CREAM);
    int left = 84;
    for (unsigned i = 0; name[i]; ++i, left += 26) {
        cup_pong_bg_fill((rect_t){left - 3, 244, left + 18, 279}, i == active ? GOLD : PANEL);
        char letter[] = {name[i], '\0'};
        cup_pong_bg_text(left, 246, letter, 2, i == active ? INK : CREAM);
    }
    cup_pong_bg_center(283, "STICK TO EDIT", 1, MUTED);
    cup_pong_bg_center(301, "SW1 TO CONFIRM", 1, CREAM);
    cup_pong_present(panel);
}

void cup_pong_display_show_result(const char *title, const char *score, const char *detail) {
    rect_t panel = {17, 184, 222, 318};
    cup_pong_clear_result_sprites(panel);
    cup_pong_bg_fill(panel, INK);
    cup_pong_bg_center(194, title, 2, GOLD);
    cup_pong_bg_center(232, score, 1, CREAM);
    cup_pong_bg_center(256, detail, 1, MUTED);
    cup_pong_bg_center(293, "SW1 FOR MENU", 1, CREAM);
    cup_pong_present(panel);
}

void cup_pong_display_show_save_status(bool saved) {
    rect_t status = {18, 275, 221, 291};
    cup_pong_bg_fill(status, INK);
    cup_pong_bg_center(275, saved ? "RECORD SAVED" : "EEPROM SAVE FAILED", 1, GOLD);
    cup_pong_present(status);
}

void cup_pong_display_show_card(const char *title, const char *line1, const char *line2,
                                const char *line3) {
    bool title_only = !*line1 && !*line2 && !*line3;
    card = title_only ? (rect_t){34, 192, 205, 232} : (rect_t){20, 169, 219, 257};
    cup_pong_bg_fill(card, GOLD);
    cup_pong_bg_fill((rect_t){card.x0 + 1, card.y0 + 1, card.x1 - 1, card.y1 - 1}, INK);
    cup_pong_bg_center(title_only ? 204 : 177, title, 1, GOLD);
    if (!title_only) {
        cup_pong_bg_center(197, line1, 1, CREAM);
        cup_pong_bg_center(215, line2, 1, CREAM);
        cup_pong_bg_center(233, line3, 1, CREAM);
    }
    cup_pong_present(card);
}

void cup_pong_display_clear_card(void) {
    cup_pong_paint_table(card);
    cup_pong_present(card);
}

void cup_pong_display_show_pause(bool exit_selected) {
    int width = pause_panel.x1 - pause_panel.x0 + 1;
    // Draw the card using the existing font, then restore the game background.
    // Reuse the idle turn buffer to save the covered pixels.
    for (int y = pause_panel.y0; y <= pause_panel.y1; ++y) {
        memcpy(cup_pong_scratch + (y - pause_panel.y0) * width,
               cup_pong_background + y * SCREEN_WIDTH + pause_panel.x0, width * sizeof(uint16_t));
    }
    cup_pong_bg_fill(pause_panel, GOLD);
    cup_pong_bg_fill((rect_t){15, 109, 224, 209}, INK);
    cup_pong_bg_center(114, "PAUSED", 1, GOLD);
    rect_t resume = {28, 136, 211, 155}, exit = {28, 160, 211, 179};
    cup_pong_bg_fill(resume, exit_selected ? PANEL : GOLD);
    cup_pong_bg_fill(exit, exit_selected ? GOLD : PANEL);
    cup_pong_bg_center(138, "RESUME", 1, exit_selected ? CREAM : INK);
    cup_pong_bg_center(162, "EXIT TO MENU", 1, exit_selected ? INK : CREAM);
    cup_pong_bg_center(186, "SW1 OK / SW2 RESUME", 1, CREAM);
    cup_pong_present_region(pause_panel, false);
    for (int y = pause_panel.y0; y <= pause_panel.y1; ++y) {
        memcpy(cup_pong_background + y * SCREEN_WIDTH + pause_panel.x0,
               cup_pong_scratch + (y - pause_panel.y0) * width, width * sizeof(uint16_t));
    }
}

void cup_pong_display_clear_pause(void) {
    cup_pong_present(pause_panel);
}

void cup_pong_display_show_timer(unsigned seconds, unsigned score) {
    char text[24];
    if (seconds == display.displayed_seconds && score == display.displayed_score) return;
    display.displayed_seconds = seconds;
    display.displayed_score = score;
    cup_pong_bg_fill(timer, PANEL);
    snprintf(text, sizeof(text), "%02us   CUPS %u", seconds, score);
    cup_pong_bg_center(7, text, 1, CREAM);
    cup_pong_present(timer);
}
