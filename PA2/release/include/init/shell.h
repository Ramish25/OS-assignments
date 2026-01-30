#ifndef SHELL_H
#define SHELL_H

#include <stdint.h>
#include <stdbool.h>

//! Maximum command line length
#define MAX_CMD_LENGTH 256
#define MAX_ARGS 16

//! Command structure
typedef struct {
    const char* name;
    void (*handler)(int argc, char* argv[]);
    const char* description;
} shell_command_t;

//! Main shell functions
void shell(void);
void run_cmd(char* cmdline);

//! Command handlers
static void cmd_help(int argc, char* argv[]);
static void cmd_echo(int argc, char* argv[]);
static void cmd_clear(int argc, char* argv[]);
static void cmd_color(int argc, char* argv[]);
static void cmd_bgcolor(int argc, char* argv[]);
static void cmd_repeat(int argc, char* argv[]);
static void cmd_exit(int argc, char* argv[]);

//! Helper functions
static enum vga_color parse_color_name(const char* name);
static int str_to_int(const char* str);
static int parse_command(char* cmdline, char* argv[]);

#endif // SHELL_H