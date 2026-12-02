#include "cup_pong_game_internal.h"
#include "adc_aim.h"
#include "game_settings.h"
#include "sound.h"

#include <string.h>

void cup_pong_game_pause_input(bool select, bool pause) {
    if (pause || (select && !game.pause_exit_selected)) {
        cup_pong_game_resume_play();
    } else if (select) {
        cup_pong_game_show_menu();
    } else {
        int horizontal, vertical;
        adc_aim_read(&horizontal, &vertical);
        if (!vertical) game.stick_ready = true;
        else if (game.stick_ready) {
            game.stick_ready = false;
            bool exit_selected = vertical > 0;
            if (exit_selected != game.pause_exit_selected) {
                game.pause_exit_selected = exit_selected;
                cup_pong_display_show_pause(game.pause_exit_selected);
            }
        }
    }
}

void cup_pong_game_menu_input(bool pressed) {
    int horizontal, direction;
    adc_aim_read(&horizontal, &direction);
    if (!direction) game.stick_ready = true;
    if (pressed) {
        if (game.menu_choice == MODE_COUNT) {
            game.phase = OPTIONS_MENU;
            game.option_choice = OPTIONS_SOUND;
            game.stick_ready = false;
            cup_pong_display_show_options(game.theme_choice, game.option_choice, game.muted);
            sound_play(SFX_MENU_SELECT);
        } else {
            game.mode = (game_mode_t)game.menu_choice;
            cup_pong_game_start_game();
        }
    } else if (direction && game.stick_ready) {
        game.stick_ready = false;
        const int choices = MODE_COUNT + 1;
        game.menu_choice = (game.menu_choice + choices + (direction > 0 ? 1 : -1)) % choices;
        cup_pong_display_select_mode(game.menu_choice);
        sound_play(SFX_MENU_MOVE);
    }
}

static void change_option(int direction) {
    if (game.option_choice == OPTIONS_SOUND) {
        game.muted = !game.muted;
        sound_set_muted(game.muted);
        cup_pong_display_update_options(game.option_choice, game.muted);
    } else if (game.option_choice == OPTIONS_THEME) {
        game.theme_choice = ((int)game.theme_choice + CUP_PONG_THEME_COUNT + direction) % CUP_PONG_THEME_COUNT;
        cup_pong_display_show_options(game.theme_choice, game.option_choice, game.muted);
    } else {
        sound_play(SFX_MENU_MOVE);
        return;
    }
    game_settings_t settings = {.theme = game.theme_choice, .muted = game.muted};
    cup_pong_display_show_settings_status(game_settings_save(&settings));
    sound_play(SFX_MENU_MOVE);
}

void cup_pong_game_options_input(bool select, bool back) {
    if (back || (select && game.option_choice == OPTIONS_BACK)) {
        cup_pong_game_show_menu();
        return;
    }
    if (select) {
        change_option(1);
        return;
    }

    int horizontal, vertical;
    adc_aim_read(&horizontal, &vertical);
    if (!horizontal && !vertical) {
        game.stick_ready = true;
    } else if (game.stick_ready) {
        game.stick_ready = false;
        if (vertical) {
            game.option_choice = (game.option_choice + OPTIONS_COUNT + (vertical > 0 ? 1 : -1)) % OPTIONS_COUNT;
            cup_pong_display_update_options(game.option_choice, game.muted);
            sound_play(SFX_MENU_MOVE);
        } else {
            change_option(horizontal > 0 ? 1 : -1);
        }
    }
}

void cup_pong_game_name_input(bool pressed) {
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    const int length = sizeof(alphabet) - 1;
    int horizontal, vertical;
    adc_aim_read(&horizontal, &vertical);
    if (!horizontal && !vertical) game.stick_ready = true;

    if (pressed) {
        if (++game.name_index == RECORD_NAME_LENGTH) {
            cup_pong_game_confirm_record();
            return;
        }
        cup_pong_display_show_name(game.entered_name, game.name_index, game.score, game.mode == TIMED);
    } else if ((horizontal || vertical) && game.stick_ready) {
        game.stick_ready = false;
        if (horizontal) {
            if (horizontal < 0 && game.name_index > 0) --game.name_index;
            if (horizontal > 0 && game.name_index + 1 < RECORD_NAME_LENGTH) ++game.name_index;
        } else {
            int index = (int)(strchr(alphabet, game.entered_name[game.name_index]) - alphabet);
            game.entered_name[game.name_index] = alphabet[(index + length + (vertical < 0 ? 1 : -1)) % length];
        }
        cup_pong_display_show_name(game.entered_name, game.name_index, game.score, game.mode == TIMED);
        sound_play(SFX_MENU_MOVE);
    }
}
