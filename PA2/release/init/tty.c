#include <init/tty.h>
#include <driver/vga.h>
#include <driver/keyboard.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>

//! Terminal state variables
static uint8_t terminal_row;
static uint8_t terminal_column;
static uint8_t terminal_color;
static vga_entry_t* terminal_buffer;

//! Initialize the terminal subsystem
void tty_init(void) {
    // Initialize both input and output subsystems
    terminal_stdin_init();
    terminal_stdout_init();
}

void terminal_reset_state(void) {
    // Reset all terminal state to initial values
    terminal_row = 0;
    terminal_column = 0;
    terminal_color = TTY_DEFAULT_COLOR;
    
    // Clear keyboard buffer to prevent state contamination
    kbd_flush_buffer();
    
    // Clear screen with default color
    for (uint8_t y = 0; y < VGA_HEIGHT; y++) {
        for (uint8_t x = 0; x < VGA_WIDTH; x++) {
            const uint32_t index = y * VGA_WIDTH + x;
            terminal_buffer[index] = vga_entry(' ', TTY_DEFAULT_COLOR);
        }
    }
    
    // Reset cursor to top-left
    vga_move_cursor_to(0, 0);
}

//! Initialize terminal's stdout facilities
void terminal_stdout_init(void) {
    // Initialize VGA driver state
    terminal_row = 0;
    terminal_column = 0;
    terminal_color = TTY_DEFAULT_COLOR;
    terminal_buffer = vga_get_screen_buffer();
    
    // Clear the screen
    terminal_clear_scr();
}

//! Initialize terminal's stdin facilities
void terminal_stdin_init(void) {
    // Initialize keyboard driver
    kbd_init();
    // Clear any leftover keyboard buffer data
    kbd_flush_buffer();
}

//! Clear terminal screen
void terminal_clear_scr(void) {
    // Clear with current color
    for (uint8_t y = 0; y < VGA_HEIGHT; y++) {
        for (uint8_t x = 0; x < VGA_WIDTH; x++) {
            const uint32_t index = y * VGA_WIDTH + x;
            terminal_buffer[index] = vga_entry(' ', terminal_color);
        }
    }
    
    // Reset cursor to top-left
    terminal_row = 0;
    terminal_column = 0;
    vga_move_cursor_to(0, 0);
}

//! Move cursor to specified position
void terminal_move_cursor(uint8_t x, uint8_t y) {
    // Bounds checking
    if (x >= VGA_WIDTH) x = VGA_WIDTH - 1;
    if (y >= VGA_HEIGHT) y = VGA_HEIGHT - 1;
    
    terminal_column = x;
    terminal_row = y;
    vga_move_cursor_to(terminal_column, terminal_row);
}

//! Get current cursor X position
uint8_t terminal_get_cursor_x(void) {
    return terminal_column;
}

//! Get current cursor Y position  
uint8_t terminal_get_cursor_y(void) {
    return terminal_row;
}

//! Set terminal color (combined fg/bg)
void terminal_setcolor(uint8_t color) {
    terminal_color = color;
}

void terminal_settext_color(enum vga_color color) {
    // Extract background color and combine with new foreground
    uint8_t bg = (terminal_color >> 4) & 0x0F;
    terminal_color = vga_entry_color(color, bg);
}

//! Set background color
void terminal_setbg_color(enum vga_color color) { 
    // Extract foreground color and combine with new background
    uint8_t fg = terminal_color & 0x0F;
    terminal_color = vga_entry_color(fg, color);
}

//! Reset color to default
void terminal_reset_color(void) {
    terminal_color = TTY_DEFAULT_COLOR;
}

//! Get current terminal color
uint8_t terminal_get_colour(void) {
    return terminal_color;
}

//! Scroll screen up by one line
static void terminal_scroll(void) {
    // Move all lines up by one
    for (uint8_t y = 1; y < VGA_HEIGHT; y++) {
        for (uint8_t x = 0; x < VGA_WIDTH; x++) {
            const uint32_t src_index = y * VGA_WIDTH + x;
            const uint32_t dst_index = (y - 1) * VGA_WIDTH + x;
            terminal_buffer[dst_index] = terminal_buffer[src_index];
        }
    }
    
    // Clear the last line
    for (uint8_t x = 0; x < VGA_WIDTH; x++) {
        const uint32_t index = (VGA_HEIGHT - 1) * VGA_WIDTH + x;
        terminal_buffer[index] = vga_entry(' ', terminal_color);
    }
}

//! Put a single character on screen
void terminal_putc(char c) {
    switch (c) {
        case '\n':
            // Newline: move to next line, reset column
            terminal_column = 0;
            terminal_row++;
            break;
        case '\r':
            // Carriage return: move to beginning of same line
            terminal_column = 0;
            break;
            
        case '\b':
            // Backspace - move cursor back if not at beginning
            if (terminal_column > 0) {
                terminal_column--;
                // Clear the character at the new position
                const uint32_t index = terminal_row * VGA_WIDTH + terminal_column;
                terminal_buffer[index] = vga_entry(' ', terminal_color);
            } else if (terminal_row > 0) {
                // Move to end of previous line
                terminal_row--;
                terminal_column = VGA_WIDTH - 1;
            }
            break;
            
        case '\t':
            // Tab - move to next 8-character boundary
            do {
                terminal_putc(' ');
            } while (terminal_column % 8 != 0 && terminal_column < VGA_WIDTH);
            return; // Avoid cursor update below
            
        default:
            // Regular character
            if (c >= 32 && c <= 126) { // Printable ASCII
                const uint32_t index = terminal_row * VGA_WIDTH + terminal_column;
                terminal_buffer[index] = vga_entry(c, terminal_color);
                terminal_column++;
            }
            break;
    }
    
    // Handle line wrapping
    if (terminal_column >= VGA_WIDTH) {
        terminal_column = 0;
        terminal_row++;
    }
    
    // Handle screen scrolling
    if (terminal_row >= VGA_HEIGHT) {
        terminal_scroll();
        terminal_row = VGA_HEIGHT - 1;
    }
    
    // Update hardware cursor
    vga_move_cursor_to(terminal_column, terminal_row);
}

//! Write multiple characters to terminal
void terminal_write(const char* data, uint32_t size) {
    for (uint32_t i = 0; i < size; i++) {
        terminal_putc(data[i]);
    }
}

//! Write null-terminated string to terminal
void terminal_writestring(const char* data) {
    if (data == NULL) return;
    
    while (*data) {
        terminal_putc(*data);
        data++;
    }
}

//! Get single character from keyboard
char terminal_getc(void) {
    KBD_ENTRY key_entry;
    
    // Poll keyboard until we get a valid ASCII character
    do {
        // Wait for a key to be pressed
        do {
            key_entry = kbd_getlastkey_buf();
        } while (key_entry.keycode == KEY_UNKNOWN);
        
        // Return ASCII character if available
        if (key_entry.ascii != 0) {
            return key_entry.ascii;
        }
        
        // For non-ASCII keys, we might want to handle some special cases
        // For now, just continue polling
    } while (true);
}

//! Read a line of input from terminal
void terminal_read(char* buffer, uint32_t size) {
    if (buffer == NULL || size == 0) return;
    
    uint32_t pos = 0;
    char c;
    
    while (pos < size - 1) { // Leave space for null terminator
        c = terminal_getc();
        
        if (c == '\r' || c == '\n') {
            // End of line
            terminal_putc('\n'); // Echo newline
            break;
        } else if (c == '\b') {
            // Backspace - remove last character if any
            if (pos > 0) {
                pos--;
                terminal_putc('\b'); // Echo backspace
            }
        } else if (c >= 32 && c <= 126) {
            // Printable character
            buffer[pos] = c;
            pos++;
            terminal_putc(c); // Echo character
        }
        // Ignore other characters
    }
    
    buffer[pos] = '\0'; // Null terminate
}