#include "sound.h"
#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"

/* ---------------------------------------------------------------------------
 * A sound effect is a list of notes {frequency Hz, duration ms}, ended by
 * NOTE_END. freq = 0 is a rest. A 1 ms repeating-timer interrupt walks the
 * list, so playback never blocks the game loop.
 *
 * Hardware note: R3 (330k) + C3 (10nF) + the 10k pot form a low-pass with a
 * corner near 1.6 kHz, so keep effects mostly under ~1.5 kHz for full volume.
 * ------------------------------------------------------------------------- */
typedef struct { uint16_t freq; uint16_t ms; } note_t;
#define NOTE_END {0, 0}
#define REST 0

#define C4 262
#define E4 330
#define G4 392
#define C5 523
#define E5 659
#define G5 784
#define C6 1047

static const note_t sfx_menu_move[]   = { {660, 25}, NOTE_END };
static const note_t sfx_menu_select[] = { {C5, 50}, {G5, 80}, NOTE_END };
static const note_t sfx_throw[]       = { {300, 30}, {400, 30}, {500, 30}, {600, 30}, {700, 30}, NOTE_END };
static const note_t sfx_cup_hit[]     = { {C5, 70}, {E5, 70}, {G5, 140}, NOTE_END };
static const note_t sfx_miss[]        = { {E4, 100}, {C4, 220}, NOTE_END };
static const note_t sfx_win[]         = { {C5, 100}, {E5, 100}, {G5, 100}, {C6, 250}, {REST, 50},
                                          {G5, 100}, {C6, 350}, NOTE_END };
static const note_t sfx_high_score[]  = { {G4, 90}, {C5, 90}, {E5, 90}, {G5, 90}, {REST, 40},
                                          {E5, 90}, {G5, 90}, {C6, 300}, NOTE_END };

typedef struct {
    const note_t *notes;
    uint8_t priority;       /* higher = harder to interrupt */
} sfx_def_t;

/* Indexed by sfx_id_t */
static const sfx_def_t sfx_table[SFX_COUNT] = {
    [SFX_MENU_MOVE]   = { sfx_menu_move,   0 },
    [SFX_MENU_SELECT] = { sfx_menu_select, 1 },
    [SFX_THROW]       = { sfx_throw,       1 },
    [SFX_CUP_HIT]     = { sfx_cup_hit,     2 },
    [SFX_MISS]        = { sfx_miss,        1 },
    [SFX_WIN]         = { sfx_win,         3 },
    [SFX_HIGH_SCORE]  = { sfx_high_score,  3 },
};

/* ---- State shared between main code and the timer ISR ---- */
static uint slice_num;
static volatile uint8_t volume = 50;              /* 0-100, shared with the timer ISR */
static volatile bool muted;
static repeating_timer_t tick_timer;

static const note_t * volatile cur_notes = NULL;
static volatile uint8_t  cur_idx = 0;
static volatile uint16_t ms_left = 0;
static volatile uint8_t  cur_priority = 0;
static volatile bool     playing = false;

static uint16_t tone_frequency;
static uint32_t tone_period;
static uint16_t output_level;

/* Output a pulse wave (0 Hz = silence). Configure pitch only on note changes. */
static void set_tone(uint16_t freq)
{
    if (freq == 0 || volume == 0 || muted) {
        tone_frequency = 0;
        if (output_level) pwm_set_gpio_level(AUDIO_PIN, 0);
        output_level = 0;
        return;
    }
    if (freq != tone_frequency) {
        uint32_t clk = clock_get_hz(clk_sys);
        // Account for the PWM divider's 1/16 steps to keep notes in tune.
        uint32_t div16 = (clk / freq + 4095u) / 4096u;
        if (div16 < 16u) div16 = 16u;
        if (div16 > 4095u) div16 = 4095u;
        uint32_t divisor = div16 * freq;
        tone_period = (uint32_t)(((uint64_t)clk * 16u + divisor / 2u) / divisor);
        if (tone_period > 65536u) tone_period = 65536u;
        if (tone_period < 2u) tone_period = 2u;
        pwm_set_clkdiv(slice_num, div16 / 16.0f);
        pwm_set_wrap(slice_num, (uint16_t)(tone_period - 1u));
        tone_frequency = freq;
    }
    // Map volume 0-100 to the effects' 0-50% duty range.
    uint16_t level = (uint16_t)(tone_period * volume / 200u);
    if (level != output_level) pwm_set_gpio_level(AUDIO_PIN, level);
    output_level = level;
}

static void start_note(void)
{
    note_t n = cur_notes[cur_idx];
    ms_left = n.ms;
    set_tone(n.freq);
}

static void refresh_output(void)
{
    if (playing) set_tone(cur_notes[cur_idx].freq);
    else set_tone(0);
}

/* 1 ms tick, runs in interrupt context */
static bool tick_cb(repeating_timer_t *t)
{
    (void)t;
    if (!playing || muted) return true;

    if (ms_left > 1) {
        ms_left--;
        return true;
    }

    cur_idx++;
    if (cur_notes[cur_idx].ms == 0) {
        playing = false;
        refresh_output();
    } else {
        start_note();
    }
    return true;                                   /* keep repeating */
}

void sound_init(void)
{
    gpio_set_function(AUDIO_PIN, GPIO_FUNC_PWM);
    slice_num = pwm_gpio_to_slice_num(AUDIO_PIN);
    pwm_set_enabled(slice_num, true);
    pwm_set_gpio_level(AUDIO_PIN, 0);
    output_level = 0;
    tone_frequency = 0;
    playing = false;
    muted = false;

    /* Negative delay = fixed 1 ms period measured between callback starts */
    add_repeating_timer_ms(-1, tick_cb, NULL, &tick_timer);
}

void sound_play(sfx_id_t id)
{
    if ((unsigned)id >= SFX_COUNT) return;

    /* Keep the tick ISR from seeing half-updated state. Nesting is fine,
     * so this is also safe when called from another interrupt handler. */
    uint32_t irq = save_and_disable_interrupts();

    if (muted || (playing && sfx_table[id].priority < cur_priority)) {
        restore_interrupts(irq);                   /* current sound matters more */
        return;
    }
    cur_notes = sfx_table[id].notes;
    cur_priority = sfx_table[id].priority;
    cur_idx = 0;
    playing = true;
    start_note();

    restore_interrupts(irq);
}

void sound_stop(void)
{
    uint32_t irq = save_and_disable_interrupts();
    playing = false;
    set_tone(0);
    restore_interrupts(irq);
}

void sound_set_muted(bool value)
{
    uint32_t irq = save_and_disable_interrupts();
    muted = value;
    if (muted) {
        playing = false;
    }
    refresh_output();
    restore_interrupts(irq);
}

void sound_set_volume(uint8_t percent)
{
    uint32_t irq = save_and_disable_interrupts();
    volume = percent > 100 ? 100 : percent;
    refresh_output();
    restore_interrupts(irq);
}

bool sound_is_playing(void)
{
    return !muted && playing;
}
