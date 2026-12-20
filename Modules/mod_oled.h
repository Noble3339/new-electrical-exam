#ifndef MOD_OLED_H
#define MOD_OLED_H

#include <stdint.h>
#include "bsp_err.h"
#include "bsp_i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOD_OLED_WIDTH   128u
#define MOD_OLED_HEIGHT  64u
#define MOD_OLED_PAGES   8u

/*
 * SSD1306-compatible 128x64 OLED over I2C.
 * addr is the 7-bit address (usually 0x3C or 0x3D).
 */
bsp_err_e mod_oled_init(bsp_i2c_port_e port, uint8_t addr);

bsp_err_e mod_oled_clear(void);

/*
 * Draw text into the framebuffer: page 0..7 (each page is 8 pixels high),
 * col 0..127, 5x7 font, 6 pixels per character (5 columns + 1 blank).
 */
bsp_err_e mod_oled_draw_text(uint8_t page, uint8_t col, const char *text);

/* Send the whole 128x64 framebuffer to the panel (blocking). */
bsp_err_e mod_oled_flush(void);

#ifdef __cplusplus
}
#endif

#endif /* MOD_OLED_H */
