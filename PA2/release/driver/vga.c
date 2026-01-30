#include "driver/vga.h"
#include <stdint.h>
#include <stddef.h>  /* for NULL */
#include <utils.h>   /* <== wherever outb/inb are declared */

/* Combine foreground and background into a single attribute byte */
uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg) {
    return (uint8_t)(((bg & 0x0F) << 4) | (fg & 0x0F));
}

/* Combine a character and a color attribute into a single 16-bit VGA entry */
vga_entry_t vga_entry(unsigned char uc, uint8_t color) {
    return (vga_entry_t)uc | ((vga_entry_t)color << 8);
}

/* Return pointer to start of VGA text-mode frame buffer */
vga_entry_t* vga_get_screen_buffer(void) {
    return (vga_entry_t*)(uintptr_t)VGA_ADDRESS;
}

/* Put a VGA entry at column x, row y */
void vga_putentry_at(vga_entry_t entry, uint8_t x, uint8_t y) {
    if (x >= VGA_WIDTH)  x = VGA_WIDTH - 1;
    if (y >= VGA_HEIGHT) y = VGA_HEIGHT - 1;

    vga_entry_t *buffer = vga_get_screen_buffer();
    uint32_t idx = (uint32_t)y * (uint32_t)VGA_WIDTH + (uint32_t)x;
    buffer[idx] = entry;
}

/* Move the hardware cursor to column x, row y using outb() */
void vga_move_cursor_to(uint8_t col, uint8_t row) {
    if (col >= VGA_WIDTH)  col = VGA_WIDTH - 1;
    if (row >= VGA_HEIGHT) row = VGA_HEIGHT - 1;

    uint16_t pos = (uint16_t)row * VGA_WIDTH + (uint16_t)col;

    /* High byte */
    outb(VGA_HARDWARE_CURSOR_CMD_SETHIGH, VGA_CRTC_INDEX_PORT);
    outb((uint8_t)((pos >> 8) & 0xFF),     VGA_CRTC_DATA_PORT);

    /* Low byte */
    outb(VGA_HARDWARE_CURSOR_CMD_SETLOW,  VGA_CRTC_INDEX_PORT);
    outb((uint8_t)(pos & 0xFF),            VGA_CRTC_DATA_PORT);
}
