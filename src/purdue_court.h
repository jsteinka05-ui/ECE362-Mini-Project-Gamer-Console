#ifndef PURDUE_COURT_H
#define PURDUE_COURT_H

#include <stdint.h>

#define PURDUE_COURT_WIDTH 256
#define PURDUE_COURT_HEIGHT 512

extern const uint16_t purdue_court_palette[256];
extern const uint8_t purdue_court_texels[PURDUE_COURT_HEIGHT][PURDUE_COURT_WIDTH];

// Coordinates have eight fractional bits. Sampling clamps at the court edges.
uint16_t purdue_court_sample(int u, int v);

#endif
