#ifndef EEPROM_H
#define EEPROM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EEPROM_SIZE 4096u
#define EEPROM_PAGE_SIZE 32u

// 24AA32AF/24LC32AF on I2C0. Pin 5 (SDA) is GP36, pin 6 (SCL) is GP37.
// Probe the eight addresses selected by A0-A2. All transfers have timeouts.
bool eeprom_init(void);
bool eeprom_read(uint16_t address, uint8_t *data, size_t length);
bool eeprom_write(uint16_t address, const uint8_t *data, size_t length);

#endif
