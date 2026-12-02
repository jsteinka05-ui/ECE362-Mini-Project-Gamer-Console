#ifndef ADC_AIM_H
#define ADC_AIM_H

#include <stdbool.h>

void adc_aim_init(void);
// Signed stick deflection in thousandths, with zero inside the dead zone.
void adc_aim_read(int *horizontal, int *vertical);
bool adc_aim_button_pressed(void);
bool adc_select_button_pressed(void);
bool adc_pause_button_pressed(void);

#endif
