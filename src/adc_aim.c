#include "adc_aim.h"
#include "board_pins.h"
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"

// The PCB routes H to GP40/ADC0 and V to GP41/ADC1.
#define JOYSTICK_X BOARD_JOYSTICK_X_PIN
#define JOYSTICK_Y BOARD_JOYSTICK_Y_PIN
#define ADC_X_CHANNEL BOARD_JOYSTICK_X_ADC
#define ADC_Y_CHANNEL BOARD_JOYSTICK_Y_ADC
#define BUTTON_PIN BOARD_JOYSTICK_BUTTON_PIN
#define SELECT_PIN BOARD_SELECT_PIN
#define PAUSE_PIN BOARD_PAUSE_PIN
#define DEBOUNCE_US 170000u

#define DEAD_LOW 1750
#define DEAD_HIGH 2350

static bool last_down;
static uint32_t last_press_us;
static bool select_down;
static uint32_t select_press_us;
static volatile bool pause_pending;
static uint32_t pause_press_us;

static void pause_pressed_irq(uint pin, uint32_t events) {
    (void)pin;
    (void)events;
    uint32_t now = time_us_32();
    if ((uint32_t)(now - pause_press_us) < DEBOUNCE_US) return;
    pause_press_us = now;
    pause_pending = true;
}

static void init_button(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

static int deflection(int value) {
    if (value < DEAD_LOW) return (value - DEAD_LOW) * 1000 / DEAD_LOW;
    if (value > DEAD_HIGH) return (value - DEAD_HIGH) * 1000 / (4095 - DEAD_HIGH);
    return 0;
}

void adc_aim_init(void) {
    adc_init();

    adc_gpio_init(JOYSTICK_X);
    adc_gpio_init(JOYSTICK_Y);

    init_button(BUTTON_PIN);
    init_button(SELECT_PIN);
    init_button(PAUSE_PIN);
    last_down = !gpio_get(BUTTON_PIN);
    select_down = !gpio_get(SELECT_PIN);
    last_press_us = select_press_us = pause_press_us = time_us_32() - DEBOUNCE_US;
    pause_pending = false;
    // Latch pause presses even while the display is moving cups or switching sides.
    gpio_set_irq_enabled_with_callback(PAUSE_PIN, GPIO_IRQ_EDGE_FALL, true, pause_pressed_irq);
}

void adc_aim_read(int *horizontal, int *vertical) {
    adc_select_input(ADC_X_CHANNEL);
    uint16_t raw_x = adc_read();

    adc_select_input(ADC_Y_CHANNEL);
    uint16_t raw_y = adc_read();

    *horizontal = deflection(raw_x);
    *vertical = deflection(raw_y);
}

static bool button_pressed(uint pin, bool *was_down, uint32_t *last_press) {
    bool down = !gpio_get(pin);
    bool edge = down && !*was_down;
    *was_down = down;

    if (!edge) return false;

    uint32_t now = time_us_32();

    if ((uint32_t)(now - *last_press) < DEBOUNCE_US) {
        return false;
    }

    *last_press = now;
    return true;
}

bool adc_aim_button_pressed(void) {
    return button_pressed(BUTTON_PIN, &last_down, &last_press_us);
}

bool adc_select_button_pressed(void) {
    return button_pressed(SELECT_PIN, &select_down, &select_press_us);
}

bool adc_pause_button_pressed(void) {
    uint32_t irq = save_and_disable_interrupts();
    bool pressed = pause_pending;
    pause_pending = false;
    restore_interrupts(irq);
    return pressed;
}
