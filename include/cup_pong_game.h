#ifndef CUP_PONG_GAME_H
#define CUP_PONG_GAME_H

#include <stdbool.h>
#include <stdint.h>

void cup_pong_game_init(void);
void cup_pong_game_update(bool pressed, bool select, bool pause, uint64_t sample_us);
uint64_t cup_pong_game_next_wake(uint64_t next_input);

#endif
