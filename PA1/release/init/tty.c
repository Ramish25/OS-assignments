#include <init/tty.h>
#include <driver/vga.h>
#include <driver/keyboard.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// Console state management structure
typedef struct {
    uint8_t cursor_x;
    uint8_t cursor_y;
    uint8_t current_color;
    vga_entry_t* screen_buffer;
} console_state_t;

static console_state_t console;

// Internal helper function prototypes
static void scroll_screen_content(void);
static void handle_special_character(char character);
static void place_character_at_cursor(char character);
static void advance_cursor_position(void);
static void update_hardware_cursor_position(void);

//! Initialize the terminal subsystem
void tty_init(void) {
    terminal_stdin_init();
    terminal_stdout_init();
}

//! Initialize terminal's stdout facilities
void terminal_stdout_init(void) {
    console.cursor_x = 0;
    console.cursor_y = 0;
    console.current_color = TTY_DEFAULT_COLOR;
    console.screen_buffer = vga_get_screen_buffer();
    terminal_clear_scr();
}

//! Initialize terminal's stdin facilities
void terminal_stdin_init(void) {
    kbd_init();
    kbd_reset_buffer();
}

//! Clear terminal screen
void terminal_clear_scr(void) {
    for (uint8_t row = 0; row < VGA_HEIGHT; row++) {
        for (uint8_t col = 0; col < VGA_WIDTH; col++) {
            uint32_t buffer_position = row * VGA_WIDTH + col;
            console.screen_buffer[buffer_position] = vga_entry(' ', console.current_color);
        }
    }
    console.cursor_x = 0;
    console.cursor_y = 0;
    vga_move_cursor_to(0, 0);
}

//! Move cursor to specified position
void terminal_move_cursor(uint8_t x, uint8_t y) {
    if (x >= VGA_WIDTH) x = VGA_WIDTH - 1;
    if (y >= VGA_HEIGHT) y = VGA_HEIGHT - 1;
    
    console.cursor_x = x;
    console.cursor_y = y;
    vga_move_cursor_to(console.cursor_x, console.cursor_y);
}

//! Get current cursor X position
uint8_t terminal_get_cursor_x(void) {
    return console.cursor_x;
}

//! Get current cursor Y position  
uint8_t terminal_get_cursor_y(void) {
    return console.cursor_y;
}

//! Set terminal color (combined fg/bg)
void terminal_setcolor(uint8_t color) {
    console.current_color = color;
}

//! Set foreground color
void terminal_settext_color(enum vga_color color) {
    uint8_t background = (console.current_color >> 4) & 0x0F;
    console.current_color = vga_entry_color(color, background);
}

//! Set background color
void terminal_setbg_color(enum vga_color color) { 
    uint8_t foreground = console.current_color & 0x0F;
    console.current_color = vga_entry_color(foreground, color);
}

//! Reset color to default
void terminal_reset_color(void) {
    console.current_color = TTY_DEFAULT_COLOR;
}

//! Get current terminal color
uint8_t terminal_get_colour(void) {
    return console.current_color;
}

// Reset terminal state completely
void terminal_reset_state(void) {
    console.cursor_x = 0;
    console.cursor_y = 0;
    console.current_color = TTY_DEFAULT_COLOR;
    kbd_reset_buffer();
    
    for (uint8_t row = 0; row < VGA_HEIGHT; row++) {
        for (uint8_t col = 0; col < VGA_WIDTH; col++) {
            uint32_t buffer_position = row * VGA_WIDTH + col;
            console.screen_buffer[buffer_position] = vga_entry(' ', TTY_DEFAULT_COLOR);
        }
    }
    vga_move_cursor_to(0, 0);
}

//! Put a single character on screen
void terminal_putc(char c) {
    if (c == '\n') {
        console.cursor_x = 0;
        console.cursor_y++;
    } else if (c == '\r') {
        console.cursor_x = 0;
    } else if (c == '\b') {
        if (console.cursor_x > 0) {
            console.cursor_x--;
            uint32_t buffer_position = console.cursor_y * VGA_WIDTH + console.cursor_x;
            console.screen_buffer[buffer_position] = vga_entry(' ', console.current_color);
        } else if (console.cursor_y > 0) {
            console.cursor_y--;
            console.cursor_x = VGA_WIDTH - 1;
        }
    } else if (c == '\t') {
        do {
            terminal_putc(' ');
        } while (console.cursor_x % 8 != 0 && console.cursor_x < VGA_WIDTH);
        return;
    } else if (c >= 32 && c <= 126) {
        uint32_t buffer_position = console.cursor_y * VGA_WIDTH + console.cursor_x;
        console.screen_buffer[buffer_position] = vga_entry(c, console.current_color);
        console.cursor_x++;
    }
    
    if (console.cursor_x >= VGA_WIDTH) {
        console.cursor_x = 0;
        console.cursor_y++;
    }
    
    if (console.cursor_y >= VGA_HEIGHT) {
        scroll_screen_content();
        console.cursor_y = VGA_HEIGHT - 1;
    }
    
    vga_move_cursor_to(console.cursor_x, console.cursor_y);
}

//! Write multiple characters to terminal
void terminal_write(const char* data, uint32_t size) {
    for (uint32_t index = 0; index < size; index++) {
        terminal_putc(data[index]);
    }
}

//! Write null-terminated string to terminal
void terminal_writestring(const char* data) {
    if (data == NULL) return;
    
    const char* current_char = data;
    while (*current_char) {
        terminal_putc(*current_char);
        current_char++;
    }
}

//! Get single character from keyboard
char terminal_getc(void) {
    KBD_ENTRY keyboard_input;
    
    while (true) {
        do {
            keyboard_input = kbd_getlastkey_buf();
        } while (keyboard_input.keycode == KEY_UNKNOWN);
        
        if (keyboard_input.ascii != 0) {
            return keyboard_input.ascii;
        }
    }
}

//! Read a line of input from terminal
void terminal_read(char* buffer, uint32_t size) {
    if (buffer == NULL || size == 0) return;
    
    uint32_t buffer_position = 0;
    char input_char;
    
    while (buffer_position < size - 1) {
        input_char = terminal_getc();
        
        if (input_char == '\r' || input_char == '\n') {
            terminal_putc('\n');
            break;
        } else if (input_char == '\b') {
            if (buffer_position > 0) {
                buffer_position--;
                terminal_putc('\b');
            }
        } else if (input_char >= 32 && input_char <= 126) {
            buffer[buffer_position] = input_char;
            buffer_position++;
            terminal_putc(input_char);
        }
    }
    
    buffer[buffer_position] = '\0';
}

// Internal helper functions

//! Scroll screen up by one line
static void scroll_screen_content(void) {
    for (uint8_t row = 1; row < VGA_HEIGHT; row++) {
        for (uint8_t col = 0; col < VGA_WIDTH; col++) {
            uint32_t source_position = row * VGA_WIDTH + col;
            uint32_t destination_position = (row - 1) * VGA_WIDTH + col;
            console.screen_buffer[destination_position] = console.screen_buffer[source_position];
        }
    }
    
    // Clear bottom line
    for (uint8_t col = 0; col < VGA_WIDTH; col++) {
        uint32_t bottom_line_position = (VGA_HEIGHT - 1) * VGA_WIDTH + col;
        console.screen_buffer[bottom_line_position] = vga_entry(' ', console.current_color);
    }
}