#include "cup_pong_game_internal.h"
#include "adc_aim.h"
#include "game_settings.h"
#include "lcd_dma.h"
#include "pico/stdlib.h"
#include "sound.h"

#include <stdio.h>
#include <string.h>

cup_pong_game_state_t game = {.best_name = "---", .timed_best_name = "---"};

static float horizontal_aim(int deflection) {
    // Keep fine control near the center and reserve the widest angles for full travel.
    float stick = deflection / 1000.0f;
    return CUP_PONG_AIM_X + 76.0f * stick * (0.35f + 0.65f * stick * stick);
}

static void prepare_shot(void) {
    game.phase = AIMING;
    game.power = 0;
    cup_pong_display_aim(CUP_PONG_AIM_X, CUP_PONG_AIM_Y, false);
    cup_pong_display_prepare_shot();
    if (game.mode == TIMED) cup_pong_display_show_timer(game.seconds_left, game.score);
}

static void show_card(phase_t next, unsigned duration, const char *title,
                      const char *line1, const char *line2, const char *line3) {
    game.phase = next;
    cup_pong_display_show_card(title, line1, line2, line3);
    lcd_dma_wait();
    game.card_end = time_us_64() + duration;
}

void cup_pong_game_show_menu(void) {
    game.phase = MENU;
    game.stick_ready = false;
    cup_pong_display_show_menu(game.menu_choice, game.theme_choice, game.best, game.best_name);
}

static void reset_racks(void) {
    game.target_racks[0] = FULL_RACK;
    game.target_racks[1] = FULL_RACK;
    game.throws_left = 2;
    game.turn_hits = 0;
    game.redemption = false;
}

void cup_pong_game_start_game(void) {
    char record[32];
    game.score = 0;
    game.player = 0;
    reset_racks();
    game.seconds_left = ROUND_US / 1000000u;
    cup_pong_display_init();
    switch (game.mode) {
    case ENDLESS:
        snprintf(record, sizeof(record), "BEST %s %u CUPS", game.best_name, game.best);
        show_card(MODE_CARD, RULES_US, "ENDLESS", "SINK CUPS TO BUILD STREAK",
                  "ONE MISS ENDS THE ROUND.", record);
        break;
    case TIMED:
        snprintf(record, sizeof(record), "BEST %s %u CUPS", game.timed_best_name, game.timed_best);
        show_card(MODE_CARD, RULES_US, "TIMED", "SINK AS MANY CUPS AS",
                  "YOU CAN IN 60 SECONDS.", record);
        break;
    case TWO_PLAYERS:
        show_card(MODE_CARD, RULES_US, "TWO PLAYERS", "TWO SHOTS PER TURN.",
                  "TWO HITS EARN TWO MORE.", "PLAYER 1 STARTS.");
        break;
    default:
        return;
    }
    sound_play(SFX_MENU_SELECT);
}

void cup_pong_game_show_endless_result(void) {
    char final_score[24], record[24];
    snprintf(final_score, sizeof(final_score), "STREAK %u", game.score);
    snprintf(record, sizeof(record), "BEST %s  %u", game.best_name, game.best);
    cup_pong_display_show_result("STREAK OVER", final_score, record);
    game.phase = RESULT;
}

static void show_timed_result(void) {
    char final_score[24], record[24];
    game.phase = RESULT;
    snprintf(final_score, sizeof(final_score), "CUPS MADE  %u", game.score);
    snprintf(record, sizeof(record), "BEST %s  %u", game.timed_best_name, game.timed_best);
    cup_pong_display_show_result("TIME UP", final_score, record);
}

static void begin_record_entry(void) {
    memcpy(game.entered_name, "AAA", sizeof(game.entered_name));
    game.name_index = 0;
    game.stick_ready = false;
    game.phase = RECORD_NAME;
    cup_pong_display_show_name(game.entered_name, game.name_index, game.score, game.mode == TIMED);
}

static void apply_records(const high_scores_t *records) {
    game.best = records->endless.score;
    memcpy(game.best_name, records->endless.name, sizeof(game.best_name));
    game.timed_best = records->timed.score;
    memcpy(game.timed_best_name, records->timed.name, sizeof(game.timed_best_name));
}

void cup_pong_game_confirm_record(void) {
    high_scores_t records = {.endless = {.score = game.best}, .timed = {.score = game.timed_best}};
    memcpy(records.endless.name, game.best_name, sizeof(records.endless.name));
    memcpy(records.timed.name, game.timed_best_name, sizeof(records.timed.name));
    high_score_record_t *record = game.mode == TIMED ? &records.timed : &records.endless;
    record->score = game.score;
    memcpy(record->name, game.entered_name, sizeof(record->name));
    bool saved = high_scores_save(&records);
    apply_records(&records);
    sound_play(SFX_HIGH_SCORE);
    if (game.mode == TIMED) show_timed_result();
    else cup_pong_game_show_endless_result();
    cup_pong_display_show_save_status(saved);
}

static void end_timed(void) {
    game.seconds_left = 0;
    cup_pong_display_show_timer(game.seconds_left, game.score);
    if (game.score > game.timed_best) begin_record_entry();
    else show_timed_result();
    sound_play(SFX_WIN);
}

static unsigned compact_rack(unsigned rack) {
    unsigned count = 0;
    for (unsigned cups = rack; cups; cups &= cups - 1) ++count;
    // Cup positions start at the tip and end at the back of the triangle.
    if (count == 6 || count == 3 || count == 1) return (1u << count) - 1;
    return rack;
}

static unsigned rerack_after_hit(unsigned remaining) {
    unsigned compacted = compact_rack(remaining);
    if (compacted != remaining) {
        cup_pong_display_slide_rack(compacted);
        // Consume button presses made while the cups were moving.
        adc_aim_button_pressed();
        adc_select_button_pressed();
    }
    return compacted;
}

static const char *turn_title(void) {
    return game.player ? "PLAYER 2'S TURN" : "PLAYER 1'S TURN";
}

static void finish_two_player_shot(bool hit, unsigned rack) {
    game.target_racks[game.player] = rack;

    if (game.redemption) {
        if (!hit) {
            game.phase = RESULT;
            cup_pong_display_show_result(game.player ? "P1 WINS" : "P2 WINS",
                                         "RACK CLEARED", "REDEMPTION MISSED");
            sound_play(SFX_WIN);
        } else if (!rack) {
            reset_racks();
            // The player who cleared first opens the fresh racks.
            game.player ^= 1;
            show_card(TURN_CARD, REDEMPTION_CARD_US, "REDEMPTION MADE", "BOTH RACKS RESET.", turn_title(), "");
        } else {
            prepare_shot();
        }
        return;
    }

    if (!rack) {
        game.player ^= 1;
        game.redemption = true;
        game.throws_left = 1;
        game.turn_hits = 0;
        show_card(TURN_CARD, REDEMPTION_CARD_US, game.player ? "PLAYER 2 REDEMPTION" : "PLAYER 1 REDEMPTION",
                  "HIT TO KEEP YOUR BALL.", "CLEAR ALL TO RESET.", "FIRST MISS LOSES.");
        return;
    }

    if (hit) ++game.turn_hits;
    if (--game.throws_left == 0) {
        bool extra_throws = game.turn_hits == 2;
        game.turn_hits = 0;
        game.throws_left = 2;
        if (!extra_throws) {
            game.player ^= 1;
            show_card(TURN_CARD, TURN_CARD_US, turn_title(), "", "", "");
            return;
        }
    }
    prepare_shot();
}

static void finish_turn_card(void) {
    cup_pong_display_clear_card();
    cup_pong_display_switch_side(game.target_racks[game.player], game.player == 1);
    adc_aim_button_pressed();
    adc_select_button_pressed();
    prepare_shot();
}

static void finish_shot(cup_pong_shot_result_t result) {
    bool hit = result == CUP_PONG_HIT;
    unsigned rack = cup_pong_display_rack();
    if (!hit) sound_play(SFX_MISS);
    if (hit && rack && (game.mode != TIMED || time_us_64() < game.timed_end)) rack = rerack_after_hit(rack);

    switch (game.mode) {
    case ENDLESS:
        if (!hit) {
            if (game.score > game.best) {
                begin_record_entry();
            } else {
                cup_pong_game_show_endless_result();
            }
            return;
        }
        if (!rack) cup_pong_display_set_rack(FULL_RACK, false);
        break;
    case TIMED:
        if (time_us_64() >= game.timed_end) {
            end_timed();
            return;
        }
        if (!rack) cup_pong_display_set_rack(FULL_RACK, false);
        break;
    case TWO_PLAYERS:
        finish_two_player_shot(hit, rack);
        return;
    default:
        return;
    }
    prepare_shot();
}

static bool gameplay_phase(void) {
    return game.phase == AIMING || game.phase == POWER || game.phase == FLIGHT;
}

static void open_pause(uint64_t now) {
    game.paused_phase = game.phase;
    game.phase = PAUSED;
    game.pause_start = now;
    game.pause_exit_selected = false;
    game.stick_ready = false;
    sound_stop();
    cup_pong_display_show_pause(false);
}

void cup_pong_game_resume_play(void) {
    cup_pong_display_clear_pause();
    lcd_dma_wait();
    uint64_t pause_us = time_us_64() - game.pause_start;
    game.phase = game.paused_phase;
    if (game.mode == TIMED && gameplay_phase()) game.timed_end += pause_us;
    if (game.phase == POWER) game.power_start += pause_us;
    if (game.phase == FLIGHT) cup_pong_display_delay_shot(pause_us);
    if (game.phase == MODE_CARD || game.phase == CONTROLS_CARD || game.phase == TURN_CARD) game.card_end += pause_us;
}

void cup_pong_game_update(bool pressed, bool select, bool pause, uint64_t sample_us) {
    if (game.phase == PAUSED) {
        cup_pong_game_pause_input(select, pause);
        return;
    }
    if (game.mode == TIMED && gameplay_phase()) {
        if (sample_us >= game.timed_end && game.phase != FLIGHT) {
            end_timed();
            return;
        }
        unsigned remaining = sample_us < game.timed_end ?
            (unsigned)((game.timed_end - sample_us + 999999u) / 1000000u) : 0;
        if (remaining != game.seconds_left) {
            game.seconds_left = remaining;
            cup_pong_display_show_timer(game.seconds_left, game.score);
        }
    }
    if (pause && (gameplay_phase() || game.phase == MODE_CARD || game.phase == CONTROLS_CARD || game.phase == TURN_CARD)) {
        open_pause(sample_us);
        return;
    }

    switch (game.phase) {
    case MENU:
        cup_pong_game_menu_input(pressed || select);
        break;
    case OPTIONS_MENU:
        cup_pong_game_options_input(pressed || select, pause);
        break;
    case MODE_CARD:
        if (pressed || select || sample_us >= game.card_end) {
            show_card(CONTROLS_CARD, CONTROLS_US, "HOW TO SHOOT", "HOLD STICK TO AIM.",
                      "SW1 TO LOCK AIM.", "SW1 AGAIN TO THROW.");
        }
        break;
    case CONTROLS_CARD:
        if (pressed || select || sample_us >= game.card_end) {
            cup_pong_display_clear_card();
            prepare_shot();
            lcd_dma_wait();
            game.timed_end = time_us_64() + ROUND_US;
        }
        break;
    case TURN_CARD:
        if (sample_us >= game.card_end) finish_turn_card();
        break;
    case AIMING: {
        int horizontal, vertical;
        adc_aim_read(&horizontal, &vertical);
        float x = horizontal_aim(horizontal);
        float y = CUP_PONG_AIM_Y + vertical * (vertical < 0 ? 0.075f : 0.047f);
        cup_pong_display_aim(x, y, horizontal != 0 || vertical != 0);
        if (select) {
            game.phase = POWER;
            cup_pong_display_start_power();
            lcd_dma_wait();
            game.power_start = time_us_64();
        }
        break;
    }
    case POWER: {
        if (select) {
            // Use the power shown on the LCD when the button was sampled.
            game.phase = FLIGHT;
            sound_play(SFX_THROW);
            cup_pong_display_launch();
            break;
        }
        unsigned ramp = (unsigned)((sample_us - game.power_start) % (2 * POWER_RISE_US));
        if (ramp > POWER_RISE_US) ramp = 2 * POWER_RISE_US - ramp;
        int new_power = (int)(ramp * 100u / POWER_RISE_US);
        if (new_power != game.power) {
            game.power = new_power;
            cup_pong_display_set_power(game.power);
        }
        break;
    }
    case FLIGHT: {
        cup_pong_shot_result_t result = cup_pong_display_advance_shot();
        if (result == CUP_PONG_SCORED) {
            ++game.score;
            if (game.mode == TIMED) cup_pong_display_show_timer(game.seconds_left, game.score);
            sound_play(SFX_CUP_HIT);
        } else if (result != CUP_PONG_IN_FLIGHT) {
            finish_shot(result);
        }
        break;
    }
    case RECORD_NAME:
        cup_pong_game_name_input(pressed || select);
        break;
    case RESULT:
        if (pressed || select) cup_pong_game_show_menu();
        break;
    case PAUSED:
        break;
    }
}

void cup_pong_game_init(void) {
    high_scores_t records;
    high_scores_load(&records);
    apply_records(&records);
    game_settings_t settings;
    game_settings_load(&settings);
    game.theme_choice = settings.theme;
    game.muted = settings.muted;
    sound_set_muted(game.muted);
    cup_pong_game_show_menu();
}

uint64_t cup_pong_game_next_wake(uint64_t next_input) {
    return game.phase == FLIGHT ? cup_pong_display_next_frame_us() : next_input;
}
