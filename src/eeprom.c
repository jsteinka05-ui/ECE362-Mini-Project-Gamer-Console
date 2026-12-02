#include "eeprom.h"
#include "board_pins.h"
#include "hardware/i2c.h"
#include "pico/stdlib.h"

#include <string.h>

#define EEPROM_SDA BOARD_EEPROM_SDA_PIN
#define EEPROM_SCL BOARD_EEPROM_SCL_PIN
#define EEPROM_BAUD 100000u
#define TRANSFER_TIMEOUT_US 8000u
#define WRITE_TIMEOUT_US 6000u

static bool bus_initialized;
static uint8_t device_address;

static void reset_bus(void) {
    i2c_deinit(i2c0);
    i2c_init(i2c0, EEPROM_BAUD);
    device_address = 0;
}

static bool select_address(uint8_t device, uint16_t address, bool repeated_start, unsigned timeout) {
    const uint8_t pointer[] = {address >> 8, address & 255};
    return i2c_write_timeout_us(i2c0, device, pointer, sizeof(pointer), repeated_start, timeout) == (int)sizeof(pointer);
}

bool eeprom_init(void) {
    if (!bus_initialized) {
        i2c_init(i2c0, EEPROM_BAUD);
        gpio_set_function(EEPROM_SDA, GPIO_FUNC_I2C);
        gpio_set_function(EEPROM_SCL, GPIO_FUNC_I2C);
        gpio_pull_up(EEPROM_SDA);
        gpio_pull_up(EEPROM_SCL);
        bus_initialized = true;
    }
    if (device_address) return true;
    for (uint8_t address = 0x50; address <= 0x57; ++address) {
        if (select_address(address, 0, false, TRANSFER_TIMEOUT_US)) {
            device_address = address;
            return true;
        }
    }
    reset_bus();
    return false;
}

bool eeprom_read(uint16_t address, uint8_t *data, size_t length) {
    if (!device_address || !data || address > EEPROM_SIZE || length > EEPROM_SIZE - address) return false;
    while (length) {
        size_t count = length < EEPROM_PAGE_SIZE ? length : EEPROM_PAGE_SIZE;
        if (!select_address(device_address, address, true, TRANSFER_TIMEOUT_US) ||
            i2c_read_timeout_us(i2c0, device_address, data, count, false, TRANSFER_TIMEOUT_US) != (int)count) {
            reset_bus();
            return false;
        }
        address += count;
        data += count;
        length -= count;
    }
    return true;
}

static bool wait_ready(uint16_t address) {
    const uint64_t deadline = time_us_64() + WRITE_TIMEOUT_US;
    uint64_t now = time_us_64();
    while (now < deadline) {
        unsigned left = (unsigned)(deadline - now);
        // Selecting a word address sends no data to program into the array.
        if (select_address(device_address, address, false, left)) return true;
        sleep_us(200);
        now = time_us_64();
    }
    return false;
}

bool eeprom_write(uint16_t address, const uint8_t *data, size_t length) {
    if (!device_address || !data || address > EEPROM_SIZE || length > EEPROM_SIZE - address) return false;
    while (length) {
        size_t room = EEPROM_PAGE_SIZE - address % EEPROM_PAGE_SIZE;
        size_t count = length < room ? length : room;
        uint8_t packet[EEPROM_PAGE_SIZE + 2];
        packet[0] = address >> 8;
        packet[1] = address & 255;
        memcpy(packet + 2, data, count);
        if (i2c_write_timeout_us(i2c0, device_address, packet, count + 2, false, TRANSFER_TIMEOUT_US) != (int)count + 2 ||
            !wait_ready(address)) {
            reset_bus();
            return false;
        }
        address += count;
        data += count;
        length -= count;
    }
    return true;
}
