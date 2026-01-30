#include <init/syscall.h>
#include <init/tty.h>
#include <init/shell.h>
#include <driver/vga.h>
#include <driver/keyboard.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>


//! Global flag to control shell execution loop
static volatile bool shell_active = true;

//! Command dispatch table mapping command names to their handlers
static command_entry_t command_dispatch_table[] = {
    {"help", handle_help_command, "Display available commands and usage information"},
    {"echo", handle_echo_command, "Print text arguments to the terminal output"},
    {"clear", handle_clear_command, "Clear screen contents and reset cursor position"},
    {"color", handle_color_command, "Modify foreground text color (red, green, blue, white, etc.)"},
    {"bgcolor", handle_bgcolor_command, "Modify background color using color names"},
    {"repeat", handle_repeat_command, "Output specified text multiple times"},
    {"exit", handle_exit_command, "Terminate shell session gracefully"},
    {NULL, NULL, NULL}  // Sentinel entry to mark end of table
};

//! Main shell interface - implements interactive command-line environment
void shell(void) {
    char input_buffer[CMD_LINE_MAX_LEN];
    
    // Display welcome message and initial prompt
    printf("Interactive Kernel Shell \n");
    printf("Type 'help' for available commands\n\n");
    
    // Primary command processing loop
    while (shell_active) {
        printf("kernel> ");
        
        // Read user input through system call interface
        if (read(input_buffer, CMD_LINE_MAX_LEN - 1) > 0) {
            // Ensure proper string termination
            input_buffer[CMD_LINE_MAX_LEN - 1] = '\0';
            
            // Process the received command
            run_cmd(input_buffer);
        }
    }
    
    printf("Shell session terminated.\n");
}

//! Command execution dispatcher - parses and executes user commands
void run_cmd(char* cmdline) {
    char* argument_list[CMD_MAX_ARGUMENTS];
    int argument_count;
    
    // Skip processing if command line is empty
    if (!cmdline || *cmdline == '\0') {
        return;
    }
    
    // Create working copy to avoid modifying original string
    char working_buffer[CMD_LINE_MAX_LEN];
    strncpy(working_buffer, cmdline, CMD_LINE_MAX_LEN - 1);
    working_buffer[CMD_LINE_MAX_LEN - 1] = '\0';
    
    // Parse command line into tokens
    argument_count = tokenize_command_line(working_buffer, argument_list);
    
    if (argument_count == 0) {
        return;  // No valid tokens found
    }
    
    // Search command dispatch table for matching entry
    for (int i = 0; command_dispatch_table[i].cmd_name != NULL; i++) {
        if (strcmp(argument_list[0], command_dispatch_table[i].cmd_name) == 0) {
            // Execute the corresponding handler function
            command_dispatch_table[i].execute_func(argument_count, argument_list);
            return;
        }
    }
    
    // Handle unrecognized commands
    printf("Unknown command: '%s'\n", argument_list[0]);
    printf("Type 'help' to see available commands.\n");
}

//! Help command implementation - displays available commands
static void handle_help_command(int argc, char* argv[]) {
    (void)argc; (void)argv;  // Suppress unused parameter warnings
    
    printf("Available Commands:\n");
    printf("==================\n");
    
    // Iterate through command table and display each entry
    for (int i = 0; command_dispatch_table[i].cmd_name != NULL; i++) {
        printf("%-10s - %s\n", 
               command_dispatch_table[i].cmd_name, 
               command_dispatch_table[i].help_text);
    }
    printf("\n");
}

//! Echo command implementation - outputs provided text arguments
static void handle_echo_command(int argc, char* argv[]) {
    // Output each argument separated by spaces
    for (int i = 1; i < argc; i++) {
        printf("%s", argv[i]);
        if (i < argc - 1) {
            printf(" ");  // Add space between arguments
        }
    }
    printf("\n");
}

//! Clear command implementation - resets screen display
static void handle_clear_command(int argc, char* argv[]) {
    (void)argc; (void)argv;  // Suppress unused parameter warnings
    
    terminal_clear_scr();
}

//! Text color command implementation - changes foreground color
static void handle_color_command(int argc, char* argv[]) {
    if (argc < 2) {
        printf("Usage: color <color_name>\n");
        printf("Available colors: black, blue, green, cyan, red, magenta, brown, light_grey, dark_grey, light_blue, light_green, light_cyan, light_red, light_magenta, yellow, white\n");
        return;
    }
    
    enum vga_color requested_color = string_to_color(argv[1]);
    if (requested_color == (enum vga_color)-1) {
        printf("Invalid color: '%s'\n", argv[1]);
        printf("Available colors: black, blue, green, cyan, red, magenta, brown, light_grey, dark_grey, light_blue, light_green, light_cyan, light_red, light_magenta, yellow, white\n");
        return;
    }
    
    terminal_settext_color(requested_color);
    printf("Text color changed to %s\n", argv[1]);
}

//! Background color command implementation - changes background color
static void handle_bgcolor_command(int argc, char* argv[]) {
    if (argc < 2) {
        printf("Usage: bgcolor <color_name>\n");
        printf("Available colors: black, blue, green, cyan, red, magenta, brown, light_grey, dark_grey, light_blue, light_green, light_cyan, light_red, light_magenta, yellow, white\n");
        return;
    }
    
    enum vga_color requested_color = string_to_color(argv[1]);
    if (requested_color == (enum vga_color)-1) {
        printf("Invalid color: '%s'\n", argv[1]);
        printf("Available colors: black, blue, green, cyan, red, magenta, brown, light_grey, dark_grey, light_blue, light_green, light_cyan, light_red, light_magenta, yellow, white\n");
        return;
    }
    
    terminal_setbg_color(requested_color);
    printf("Background color changed to %s\n", argv[1]);
}

//! Repeat command implementation - outputs text multiple times
static void handle_repeat_command(int argc, char* argv[]) {
    if (argc < 3) {
        printf("Usage: repeat <count> <text>\n");
        return;
    }
    
    int repetition_count = string_to_number(argv[1]);
    if (repetition_count <= 0 || repetition_count > 1000) {
        printf("Invalid repetition count. Please specify a number between 1 and 1000.\n");
        return;
    }
    
    // Output the text the specified number of times
    for (int i = 0; i < repetition_count; i++) {
        for (int j = 2; j < argc; j++) {
            printf("%s", argv[j]);
            if (j < argc - 1) {
                printf(" ");
            }
        }
        printf(" ");
    }
}

//! Exit command implementation - terminates shell gracefully
static void handle_exit_command(int argc, char* argv[]) {
    (void)argc; (void)argv;  // Suppress unused parameter warnings
    
    printf("Goodbye!\n");
    shell_active = false;
}

//! Color name parser - converts string to VGA color enumeration
static enum vga_color string_to_color(const char* color_name) {
    if (!color_name) return (enum vga_color)-1;
    
    // Color mapping table for string-to-enum conversion
    struct {
        const char* name;
        enum vga_color value;
    } color_mapping[] = {
        {"black", VGA_COLOR_BLACK},
        {"blue", VGA_COLOR_BLUE},
        {"green", VGA_COLOR_GREEN},
        {"cyan", VGA_COLOR_CYAN},
        {"red", VGA_COLOR_RED},
        {"magenta", VGA_COLOR_MAGENTA},
        {"brown", VGA_COLOR_BROWN},
        {"light_grey", VGA_COLOR_LIGHT_GREY},
        {"dark_grey", VGA_COLOR_DARK_GREY},
        {"light_blue", VGA_COLOR_LIGHT_BLUE},
        {"light_green", VGA_COLOR_LIGHT_GREEN},
        {"light_cyan", VGA_COLOR_LIGHT_CYAN},
        {"light_red", VGA_COLOR_LIGHT_RED},
        {"light_magenta", VGA_COLOR_LIGHT_MAGENTA},
        {"white", VGA_COLOR_WHITE},
        {NULL, (enum vga_color)-1}
    };
    
    // Search for matching color name
    for (int i = 0; color_mapping[i].name != NULL; i++) {
        if (strcmp(color_name, color_mapping[i].name) == 0) {
            return color_mapping[i].value;
        }
    }
    
    return (enum vga_color)-1;  // Color not found
}

//! String to integer converter with validation
static int string_to_number(const char* str) {
    if (!str || *str == '\0') {
        return -1;  // Invalid input
    }
    
    int result = 0;
    bool is_negative = false;
    
    // Handle negative sign
    if (*str == '-') {
        is_negative = true;
        str++;
    }
    
    // Process each digit
    while (*str) {
        if (*str >= '0' && *str <= '9') {
            result = result * 10 + (*str - '0');
        } else {
            return -1;  // Non-digit character found
        }
        str++;
    }
    
    return is_negative ? -result : result;
}

//! Command line tokenizer - splits input into individual arguments
static int tokenize_command_line(char* cmdline, char* argv[]) {
    int token_count = 0;
    char* current_position = cmdline;
    
    // Process the entire command line
    while (*current_position && token_count < CMD_MAX_ARGUMENTS - 1) {
        // Skip leading whitespace
        while (*current_position == ' ' || *current_position == '\t' || *current_position == '\n') {
            current_position++;
        }
        
        // Check if we've reached the end
        if (*current_position == '\0') {
            break;
        }
        
        // Mark start of current token
        argv[token_count] = current_position;
        
        // Find end of current token
        while (*current_position && *current_position != ' ' && 
               *current_position != '\t' && *current_position != '\n') {
            current_position++;
        }
        
        // Null-terminate the token if needed
        if (*current_position) {
            *current_position = '\0';
            current_position++;
        }
        
        token_count++;
    }
    
    // Null-terminate the argument array
    argv[token_count] = NULL;
    return token_count;
}