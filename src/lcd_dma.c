#include "lcd_dma.h"
#include "lcd.h"
#include "lcd_spi.h"
#include "hardware/dma.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"

static int tx_channel = -1;
static int rx_channel = -1;
static uint16_t rx_discard;
static bool transfer_active;

static void send_command(uint8_t command) {
    gpio_put(PIN_DC, 0);
    spi_write_blocking(spi0, &command, 1);
    gpio_put(PIN_DC, 1);
}

static void send_address(uint8_t command, int first, int last) {
    const uint8_t data[] = {first >> 8, first, last >> 8, last};
    send_command(command);
    spi_write_blocking(spi0, data, sizeof(data));
}

void lcd_dma_init(void) {
    if (tx_channel >= 0) return;

    tx_channel = dma_claim_unused_channel(true);
    rx_channel = dma_claim_unused_channel(true);

    dma_channel_config tx = dma_channel_get_default_config((uint)tx_channel);
    channel_config_set_transfer_data_size(&tx, DMA_SIZE_16);
    channel_config_set_read_increment(&tx, true);
    channel_config_set_write_increment(&tx, false);
    channel_config_set_dreq(&tx, spi_get_dreq(spi0, true));
    dma_channel_configure((uint)tx_channel, &tx, &spi_get_hw(spi0)->dr, NULL, 0, false);

    // SPI shifts a word into its receive FIFO for every pixel sent.
    dma_channel_config rx = dma_channel_get_default_config((uint)rx_channel);
    channel_config_set_transfer_data_size(&rx, DMA_SIZE_16);
    channel_config_set_read_increment(&rx, false);
    channel_config_set_write_increment(&rx, false);
    channel_config_set_dreq(&rx, spi_get_dreq(spi0, false));
    dma_channel_configure((uint)rx_channel, &rx, &rx_discard, &spi_get_hw(spi0)->dr, 0, false);
}

void lcd_dma_start(int x, int y, int width, int height, const uint16_t *pixels) {
    lcd_dma_wait();
    if (width <= 0 || height <= 0 || pixels == NULL || tx_channel < 0) return;
    if (x < 0 || y < 0 || width > LCD_W - x || height > LCD_H - y) return;

    gpio_put(PIN_CS, 0);
    send_address(0x2A, x, x + width - 1);
    send_address(0x2B, y, y + height - 1);
    send_command(0x2C);
    spi_set_format(spi0, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

    const uint32_t count = (uint32_t)(width * height);
    dma_channel_set_read_addr((uint)tx_channel, pixels, false);
    dma_channel_set_trans_count((uint)tx_channel, count, false);
    dma_channel_set_trans_count((uint)rx_channel, count, false);
    dma_start_channel_mask((1u << tx_channel) | (1u << rx_channel));
    transfer_active = true;
}

void lcd_dma_wait(void) {
    if (!transfer_active) return;

    dma_channel_wait_for_finish_blocking((uint)rx_channel);
    dma_channel_wait_for_finish_blocking((uint)tx_channel);
    while (spi_is_busy(spi0)) {
        tight_loop_contents();
    }

    gpio_put(PIN_CS, 1);
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    transfer_active = false;
}

void lcd_dma_blit(int x, int y, int width, int height, const uint16_t *pixels) {
    lcd_dma_start(x, y, width, height, pixels);
    lcd_dma_wait();
}
