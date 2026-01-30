#include "driver/vga.h"
#include <stdint.h>
#include <stddef.h>
#include <utils.h>

// Create color attribute by bit manipulation
uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg) {
    uint8_t foreground = fg & 0x0F;
    uint8_t background = (bg & 0x0F) << 4;
    return background | foreground;
}

//Combining character and color using different casting order
vga_entry_t vga_entry(unsigned char uc, uint8_t color) {
    vga_entry_t character_part = (vga_entry_t)uc;
    vga_entry_t color_part = (vga_entry_t)color << 8;
    return character_part | color_part;
}

//Return framebuffer pointer directly with cast
vga_entry_t* vga_get_screen_buffer(void) {
    return (vga_entry_t*)VGA_ADDRESS;
}

// Bounds checking with separate validation
void vga_putentry_at(vga_entry_t entry, uint8_t x, uint8_t y) {
    // Validate coordinates first
    if (x >= VGA_WIDTH) {
        x = VGA_WIDTH - 1;
    }
    if (y >= VGA_HEIGHT) {
        y = VGA_HEIGHT - 1;  
    }
    
    // Calculate buffer position using different approach
    vga_entry_t *framebuffer = vga_get_screen_buffer();
    uint32_t position = (uint32_t)y * VGA_WIDTH + (uint32_t)x;
    
    // Write entry to calculated position
    framebuffer[position] = entry;
}

// Use separate variables for cursor position calculation
void vga_move_cursor_to(uint8_t col, uint8_t row) {
    // bounds checking
    uint8_t safe_col = (col < VGA_WIDTH) ? col : (VGA_WIDTH - 1);
    uint8_t safe_row = (row < VGA_HEIGHT) ? row : (VGA_HEIGHT - 1);
    
    // Calculate cursor position differently
    uint16_t cursor_location = safe_row * VGA_WIDTH + safe_col;
    
    // Extract high and low bytes separately
    uint8_t cursor_high = (cursor_location >> 8) & 0xFF;
    uint8_t cursor_low = cursor_location & 0xFF;
    
    // Send high byte to VGA controller
    outb(VGA_HARDWARE_CURSOR_CMD_SETHIGH, VGA_CRTC_INDEX_PORT);
    outb(cursor_high, VGA_CRTC_DATA_PORT);
    
    // Send low byte to VGA controller  
    outb(VGA_HARDWARE_CURSOR_CMD_SETLOW, VGA_CRTC_INDEX_PORT);
    outb(cursor_low, VGA_CRTC_DATA_PORT);
}