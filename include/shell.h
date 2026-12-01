/**
 * @file shell.h
 * @brief Interactive CLI Shell for File System Operations
 */

#ifndef SHELL_H
#define SHELL_H

/**
 * @brief Start the interactive shell loop or execute command script.
 */
int shell_main(int argc, char *argv[]);

/**
 * @brief Execute a single shell command line.
 */
int shell_execute_line(char *line);

#endif /* SHELL_H */
