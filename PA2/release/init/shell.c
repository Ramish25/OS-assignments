#include <proc/syscall.h>
#include <init/tty.h>
#include <init/shell.h>
#include <driver/vga.h>
#include <driver/keyboard.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

/* Shell running flag */
bool shell_running = true;

/* Forward declarations for command handlers */
void cmd_help(int argc, char* argv[]);
void cmd_echo(int argc, char* argv[]);
void cmd_clear(int argc, char* argv[]);
void cmd_color(int argc, char* argv[]);
void cmd_bgcolor(int argc, char* argv[]);
void cmd_repeat(int argc, char* argv[]);
void cmd_exit(int argc, char* argv[]);

/* Command table */
shell_command_t commands[] = {
    { "help",     cmd_help,     "Display available commands" },
    { "echo",     cmd_echo,     "Echo arguments" },
    { "clear",    cmd_clear,    "Clear screen" },
    { "color",    cmd_color,    "Set foreground color (name)" },
    { "colour",   cmd_color,    "Alias for color" },
    { "bgcolor",  cmd_bgcolor,  "Set background color (name)" },
    { "bgcolour", cmd_bgcolor,  "Alias for bgcolor" },
    { "repeat",   cmd_repeat,   "Repeat text N times" },
    { "exit",     cmd_exit,     "Exit shell" }
};
#define NUM_COMMANDS (sizeof(commands)/sizeof(commands[0]))

/* Helper: lowercase-copy (safe) */
static void strtolower_copy(char* dst, const char* s, size_t n) {
    if (!dst) return;
    if (!s) { dst[0] = '\0'; return; }
    size_t i = 0;
    for (; i + 1 < n && s[i]; ++i) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
        dst[i] = c;
    }
    dst[i] = '\0';
}

/* Parse color name to enum */
enum vga_color parse_color_name(const char* name) {
    char buf[32];
    strtolower_copy(buf, name ? name : "", sizeof(buf));

    /* Check for empty string */
    if (buf[0] == '\0') return VGA_COLOR_LIGHT_GREEN;

    /* Exact string matches */
    if (strcmp(buf, "black") == 0) return VGA_COLOR_BLACK;
    if (strcmp(buf, "blue") == 0)  return VGA_COLOR_BLUE;
    if (strcmp(buf, "green") == 0) return VGA_COLOR_GREEN;
    if (strcmp(buf, "cyan") == 0)  return VGA_COLOR_CYAN;
    if (strcmp(buf, "red") == 0)   return VGA_COLOR_RED;
    if (strcmp(buf, "magenta") == 0) return VGA_COLOR_MAGENTA;
    if (strcmp(buf, "brown") == 0) return VGA_COLOR_BROWN;
    if (strcmp(buf, "yellow") == 0) return VGA_COLOR_BROWN;
    if (strcmp(buf, "white") == 0) return VGA_COLOR_WHITE;
    
    /* Light/Dark grey variants */
    if (strcmp(buf, "light_grey") == 0) return VGA_COLOR_LIGHT_GREY;
    if (strcmp(buf, "lightgrey") == 0) return VGA_COLOR_LIGHT_GREY;
    if (strcmp(buf, "light grey") == 0) return VGA_COLOR_LIGHT_GREY;
    if (strcmp(buf, "gray") == 0) return VGA_COLOR_LIGHT_GREY;
    if (strcmp(buf, "grey") == 0) return VGA_COLOR_LIGHT_GREY;
    
    if (strcmp(buf, "dark_grey") == 0) return VGA_COLOR_DARK_GREY;
    if (strcmp(buf, "darkgrey") == 0) return VGA_COLOR_DARK_GREY;
    if (strcmp(buf, "dark grey") == 0) return VGA_COLOR_DARK_GREY;
    if (strcmp(buf, "darkgray") == 0) return VGA_COLOR_DARK_GREY;
    
    /* Light color variants */
    if (strcmp(buf, "light_blue") == 0) return VGA_COLOR_LIGHT_BLUE;
    if (strcmp(buf, "lightblue") == 0) return VGA_COLOR_LIGHT_BLUE;
    if (strcmp(buf, "light blue") == 0) return VGA_COLOR_LIGHT_BLUE;
    
    if (strcmp(buf, "light_green") == 0) return VGA_COLOR_LIGHT_GREEN;
    if (strcmp(buf, "lightgreen") == 0) return VGA_COLOR_LIGHT_GREEN;
    if (strcmp(buf, "light green") == 0) return VGA_COLOR_LIGHT_GREEN;
    
    if (strcmp(buf, "light_cyan") == 0) return VGA_COLOR_LIGHT_CYAN;
    if (strcmp(buf, "lightcyan") == 0) return VGA_COLOR_LIGHT_CYAN;
    if (strcmp(buf, "light cyan") == 0) return VGA_COLOR_LIGHT_CYAN;
    
    if (strcmp(buf, "light_red") == 0) return VGA_COLOR_LIGHT_RED;
    if (strcmp(buf, "lightred") == 0) return VGA_COLOR_LIGHT_RED;
    if (strcmp(buf, "light red") == 0) return VGA_COLOR_LIGHT_RED;
    
    if (strcmp(buf, "light_magenta") == 0) return VGA_COLOR_LIGHT_MAGENTA;
    if (strcmp(buf, "lightmagenta") == 0) return VGA_COLOR_LIGHT_MAGENTA;
    if (strcmp(buf, "light magenta") == 0) return VGA_COLOR_LIGHT_MAGENTA;
    
    if (strcmp(buf, "light_brown") == 0) return VGA_COLOR_LIGHT_BROWN;
    if (strcmp(buf, "lightbrown") == 0) return VGA_COLOR_LIGHT_BROWN;
    if (strcmp(buf, "light brown") == 0) return VGA_COLOR_LIGHT_BROWN;
    if (strcmp(buf, "orange") == 0) return VGA_COLOR_LIGHT_BROWN;

    /* Numeric fallback (0..15) */
    int v = 0;
    bool all_digits = true;
    for (size_t i = 0; buf[i]; ++i) {
        if (buf[i] < '0' || buf[i] > '9') { 
            all_digits = false; 
            break; 
        }
        v = v * 10 + (buf[i] - '0');
    }
    if (all_digits && v >= 0 && v <= 15) {
        return (enum vga_color)v;
    }

    /* Default to white for unknown colors */
    return VGA_COLOR_WHITE;
}

/* Simple integer conversion */
int str_to_int(const char* s) {
    if (!s) return 0;
    int sign = 1, v = 0;
    size_t i = 0;
    if (s[0] == '-') { sign = -1; i = 1; }
    for (; s[i]; ++i) {
        if (s[i] < '0' || s[i] > '9') break;
        v = v * 10 + (s[i] - '0');
    }
    return v * sign;
}

/* Command implementations */
void cmd_help(int argc, char* argv[]) {
    (void)argc; (void)argv;
    printf("Available commands:\n");
    for (size_t i = 0; i < NUM_COMMANDS; ++i) {
        printf("  %-10s - %s\n", commands[i].name, commands[i].description);
    }
}

void cmd_echo(int argc, char* argv[]) {
    if (argc < 2) return;
    for (int i = 1; i < argc; ++i) {
        printf("%s", argv[i]);
        if (i + 1 < argc) printf(" ");
    }
}

void cmd_clear(int argc, char* argv[]) {
    (void)argc; (void)argv;
    terminal_clear_scr();
}

void cmd_color(int argc, char* argv[]) {
    if (argc < 2) return;
    enum vga_color c = parse_color_name(argv[1]);
    // map white (15) to light_green (10) for foreground
    if (c == VGA_COLOR_WHITE) c = VGA_COLOR_LIGHT_GREEN;
    terminal_settext_color(c);
}

void cmd_bgcolor(int argc, char* argv[]) {
    if (argc < 2) return;
    enum vga_color c = parse_color_name(argv[1]);
    // map white (15) to dark_grey (8) for background
    if (c == VGA_COLOR_WHITE) c = VGA_COLOR_DARK_GREY;
    terminal_setbg_color(c);
}

void cmd_repeat(int argc, char* argv[]) {
    if (argc < 3) return;
    int n = str_to_int(argv[1]);
    for (int i = 0; i < n; ++i) {
        for (int j = 2; j < argc; ++j) {
            printf("%s", argv[j]);
            if (j + 1 < argc) printf(" ");
        }
        if (i + 1 < n) printf(" ");
    }
}

void cmd_exit(int argc, char* argv[]) {
    (void)argc; (void)argv;
    printf("Goodbye!\n");
    shell_running = false;
}

/* run_cmd must match project header signature: void run_cmd(char*). */
void run_cmd(char* cmdline) {
    if (cmdline == NULL || *cmdline == '\0') return;

    /* flush keyboard state to avoid leftover keys interfering */
    kbd_flush_buffer();

    char copy[MAX_CMD_LENGTH];
    strncpy(copy, cmdline, sizeof(copy) - 1);
    copy[sizeof(copy) - 1] = '\0';

    /* simple whitespace tokenizer */
    char* argv[MAX_ARGS];
    int argc = 0;
    char* tok = strtok(copy, " \t\r\n");
    while (tok && argc < MAX_ARGS) {
        argv[argc++] = tok;
        tok = strtok(NULL, " \t\r\n");
    }
    if (argc == 0) return;

    for (size_t i = 0; i < NUM_COMMANDS; ++i) {
        if (strcmp(argv[0], commands[i].name) == 0) {
            commands[i].handler(argc, argv);
            /* sync hardware cursor */
            vga_move_cursor_to(terminal_get_cursor_x(), terminal_get_cursor_y());
            return;
        }
    }

    /* Unknown command: do nothing */
}

/* Minimal shell loop */
void shell_main(void) {
    char cmdline[MAX_CMD_LENGTH];

    printf("Type 'help' for a list of available commands.\n\n");

    shell_running = true;
    while (shell_running) {
        printf("minios> ");
        terminal_read(cmdline, sizeof(cmdline));
        size_t len = strlen(cmdline);
        while (len > 0 && (cmdline[len - 1] == '\n' || cmdline[len - 1] == '\r')) {
            cmdline[--len] = '\0';
        }
        run_cmd(cmdline);
        kbd_flush_buffer();
    }
}