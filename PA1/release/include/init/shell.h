#ifndef SHELL_H
#define SHELL_H

#include <stdint.h>
#include <stdbool.h>

//! Maximum length for command input line
#define CMD_LINE_MAX_LEN 256
#define CMD_MAX_ARGUMENTS 16

//! Command entry structure for the dispatch system
typedef struct {
    const char* cmd_name;
    void (*execute_func)(int argc, char* argv[]);
    const char* help_text;
} command_entry_t;

//! Primary shell interface functions (as specified by PDF)
void shell(void);
void run_cmd(char* cmdline);

//! Internal command execution handlers
static void handle_help_command(int argc, char* argv[]);
static void handle_echo_command(int argc, char* argv[]);
static void handle_clear_command(int argc, char* argv[]);
static void handle_color_command(int argc, char* argv[]);
static void handle_bgcolor_command(int argc, char* argv[]);
static void handle_repeat_command(int argc, char* argv[]);
static void handle_exit_command(int argc, char* argv[]);

//! Utility and parsing functions
static enum vga_color string_to_color(const char* color_name);
static int string_to_number(const char* str);
static int tokenize_command_line(char* cmdline, char* argv[]);

#endif // SHELL_H