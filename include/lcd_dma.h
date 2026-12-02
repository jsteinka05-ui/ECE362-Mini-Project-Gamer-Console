#ifndef LCD_DMA_H
#define LCD_DMA_H

#include <stdint.h>

// Initialize SPI DMA after LCD_Setup().
void lcd_dma_init(void);

// Start a packed RGB565 rectangle transfer, waiting for any previous one.
// Keep pixels valid and unchanged until lcd_dma_wait() or the next start returns.
void lcd_dma_start(int x, int y, int width, int height, const uint16_t *pixels);

// Finish the transaction and restore 8-bit SPI before using other LCD commands.
void lcd_dma_wait(void);

// Transfer a packed RGB565 rectangle synchronously.
void lcd_dma_blit(int x, int y, int width, int height, const uint16_t *pixels);

#endif
