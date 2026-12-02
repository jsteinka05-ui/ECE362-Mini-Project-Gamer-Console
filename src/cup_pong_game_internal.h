#ifndef CUP_PONG_GAME_INTERNAL_H
#define CUP_PONG_GAME_INTERNAL_H

#include "cup_pong_game.h"
#include "cup_pong_display.h"
#include "high_scores.h"

#define ROUND_US 60000000u
#define POWER_RISE_US 1000000u
#define RECORD_NAME_LENGTH HIGH_SCORE_NAME_LENGTH
#define RULES_US 4500000u
#define CONTROLS_US 5000000u
#define TURN_CARD_US 650000u
#define REDEMPTION_CARD_US 2600000u

typedef enum { ENDLESS, TIMED, TWO_PLAYERS, MODE_COUNT = CUP_PONG_MENU_OPTIONS } game_mode_t;
typedef enum {
    MENU, OPTIONS_MENU, MODE_CARD, CONTROLS_CARD, TURN_CARD, AIMING, POWER, FLIGHT, PAUSED, RECORD_NAME, RESULT
} phase_t;

typedef struct {
    game_mode_t mode;
    phase_t phase;
    phase_t paused_phase;
    unsigned score, best;
    char best_name[RECORD_NAME_LENGTH + 1];
    unsigned timed_best;
    char timed_best_name[RECORD_NAME_LENGTH + 1];
    char entered_name[RECORD_NAME_LENGTH + 1];
    unsigned name_index;
    unsigned player, throws_left, turn_hits, target_racks[2];
    bool redemption;
    int power;
    unsigned seconds_left;
    uint64_t power_start, timed_end, card_end, pause_start;
    bool stick_ready;
    bool pause_exit_selected;
    int menu_choice;
    cup_pong_option_t option_choice;
    unsigned theme_choice;
    bool muted;
} cup_pong_game_state_t;

// Only the game controller and menu input module share this state.
extern cup_pong_game_state_t game;

void cup_pong_game_show_menu(void);
void cup_pong_game_start_game(void);
void cup_pong_game_show_endless_result(void);
void cup_pong_game_confirm_record(void);
void cup_pong_game_resume_play(void);
void cup_pong_game_pause_input(bool select, bool pause);
void cup_pong_game_menu_input(bool pressed);
void cup_pong_game_options_input(bool select, bool back);
void cup_pong_game_name_input(bool pressed);

#endif
