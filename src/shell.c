/**
 * @file shell.c
 * @brief Interactive CLI Shell Implementation
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "shell.h"
#include "vfs.h"
#include "disk.h"
#include "allocation_sim.h"

#define MAX_ARGS 16
#define MAX_LINE 1024

static void print_banner(void) {
    printf("======================================================================\n");
    printf("     OPERATING SYSTEM VIRTUAL FILE SYSTEM SHELL (VFS v1.0)\n");
    printf("======================================================================\n");
    printf("Concepts: Inode-based Hierarchical Tree FS & Allocation Methods\n");
    printf("Type 'help' for a full list of commands or 'alloc-demo' for allocation sim.\n\n");
}

static void print_help(void) {
    printf("\n--- File System Management Commands ---\n");
    printf("  mkfs <disk_path> [blocks]  : Format a new virtual disk (default 2048 blocks = 1MB)\n");
    printf("  mount <disk_path>          : Mount an existing virtual disk\n");
    printf("  unmount                    : Unmount current virtual disk\n");
    printf("  df                         : Display disk space, block usage, and inode stats\n");
    printf("  map                        : Display ASCII visual block allocation map\n");
    printf("  stats                      : Display disk I/O performance counters\n");

    printf("\n--- Directory Navigation & Hierarchy ---\n");
    printf("  ls [-l] [path]             : List directory contents (-l for long listing)\n");
    printf("  cd <path>                  : Change current working directory\n");
    printf("  pwd                        : Print current working directory\n");
    printf("  mkdir <path>               : Create a new directory\n");
    printf("  rmdir <path>               : Remove an empty directory\n");
    printf("  tree [path]                : Display recursive directory tree\n");

    printf("\n--- File Operations ---\n");
    printf("  touch <path>               : Create a new empty file\n");
    printf("  write <path> \"<text>\"      : Write text string to file (overwrites existing)\n");
    printf("  append <path> \"<text>\"     : Append text string to end of file\n");
    printf("  cat <path>                 : Display file contents\n");
    printf("  rm <path>                  : Delete a file\n");
    printf("  rm -r <path>               : Recursively delete file or directory tree\n");
    printf("  cp <src> <dest>            : Copy a file\n");
    printf("  mv <src> <dest>            : Move or rename a file/directory\n");
    printf("  stat <path>                : View inode attributes and physical block pointers\n");

    printf("\n--- Host Interoperability ---\n");
    printf("  import <host_path> <vfs_path> : Import file from host OS into VFS\n");
    printf("  export <vfs_path> <host_path> : Export file from VFS to host OS\n");

    printf("\n--- File Allocation Methods (OS Theory & Sim) ---\n");
    printf("  alloc-demo                 : Run interactive walkthrough comparing Contiguous,\n");
    printf("                               Linked (FAT), and Indexed allocation with fragmentation\n");
    printf("  alloc-compare              : Display benchmark and comparison table\n");
    printf("  alloc-theory               : Print in-depth theoretical notes on allocation methods\n");

    printf("\n--- Shell Utility ---\n");
    printf("  batch <script_file>        : Execute commands from a script file\n");
    printf("  help                       : Show this help manual\n");
    printf("  exit / quit                : Exit the shell\n\n");
}

/* Parse a command line into arguments, respecting double quotes */
static int parse_args(char *line, char **args, int max_args) {
    int count = 0;
    char *p = line;

    while (*p && count < max_args) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;

        if (*p == '"') {
            p++;
            args[count++] = p;
            while (*p && *p != '"') p++;
            if (*p == '"') {
                *p = '\0';
                p++;
            }
        } else {
            args[count++] = p;
            while (*p && !isspace((unsigned char)*p)) p++;
            if (*p) {
                *p = '\0';
                p++;
            }
        }
    }
    return count;
}

int shell_execute_line(char *line) {
    /* Strip trailing newline */
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        line[len - 1] = '\0';
        len--;
    }

    /* Skip blank lines or comments */
    char *trimmed = line;
    while (*trimmed && isspace((unsigned char)*trimmed)) trimmed++;
    if (!*trimmed || *trimmed == '#') return 0;

    char *args[MAX_ARGS];
    int argc = parse_args(trimmed, args, MAX_ARGS);
    if (argc == 0) return 0;

    const char *cmd = args[0];

    if (strcmp(cmd, "help") == 0) {
        print_help();
    } else if (strcmp(cmd, "exit") == 0 || strcmp(cmd, "quit") == 0) {
        return 1; /* Terminate loop */
    } else if (strcmp(cmd, "mkfs") == 0) {
        if (argc < 2) {
            printf("Usage: mkfs <disk_path> [num_blocks]\n");
            return 0;
        }
        uint32_t blocks = (argc >= 3) ? (uint32_t)atoi(args[2]) : DISK_DEFAULT_BLOCKS;
        int res = vfs_format(args[1], blocks);
        if (res == VFS_SUCCESS) {
            printf("Successfully created and formatted disk image '%s' with %u blocks.\n", args[1], blocks);
            vfs_mount(args[1]);
            printf("Mounted '%s' to '/'.\n", args[1]);
        } else {
            printf("Error formatting disk: %s\n", vfs_strerror(res));
        }
    } else if (strcmp(cmd, "mount") == 0) {
        if (argc < 2) {
            printf("Usage: mount <disk_path>\n");
            return 0;
        }
        int res = vfs_mount(args[1]);
        if (res == VFS_SUCCESS) {
            printf("Successfully mounted '%s' on '/'.\n", args[1]);
        } else {
            printf("Error mounting disk: %s\n", vfs_strerror(res));
        }
    } else if (strcmp(cmd, "unmount") == 0) {
        vfs_unmount();
        printf("Virtual file system unmounted.\n");
    } else if (strcmp(cmd, "pwd") == 0) {
        if (!vfs_is_mounted()) {
            printf("Error: File system not mounted.\n");
            return 0;
        }
        printf("%s\n", vfs_get_cwd());
    } else if (strcmp(cmd, "cd") == 0) {
        if (argc < 2) {
            vfs_change_dir("/");
        } else {
            int res = vfs_change_dir(args[1]);
            if (res != VFS_SUCCESS) {
                printf("cd: %s: %s\n", args[1], vfs_strerror(res));
            }
        }
    } else if (strcmp(cmd, "ls") == 0) {
        int detailed = 0;
        const char *path = "";
        for (int i = 1; i < argc; i++) {
            if (strcmp(args[i], "-l") == 0) {
                detailed = 1;
            } else {
                path = args[i];
            }
        }
        int res = vfs_list(path, detailed);
        if (res != VFS_SUCCESS) {
            printf("ls: %s\n", vfs_strerror(res));
        }
    } else if (strcmp(cmd, "mkdir") == 0) {
        if (argc < 2) {
            printf("Usage: mkdir <path>\n");
            return 0;
        }
        int res = vfs_mkdir(args[1]);
        if (res != VFS_SUCCESS) {
            printf("mkdir: %s: %s\n", args[1], vfs_strerror(res));
        }
    } else if (strcmp(cmd, "rmdir") == 0) {
        if (argc < 2) {
            printf("Usage: rmdir <path>\n");
            return 0;
        }
        int res = vfs_rmdir(args[1]);
        if (res != VFS_SUCCESS) {
            printf("rmdir: %s: %s\n", args[1], vfs_strerror(res));
        }
    } else if (strcmp(cmd, "tree") == 0) {
        const char *path = (argc >= 2) ? args[1] : "";
        vfs_tree(path);
    } else if (strcmp(cmd, "touch") == 0 || strcmp(cmd, "create") == 0) {
        if (argc < 2) {
            printf("Usage: %s <path>\n", cmd);
            return 0;
        }
        int res = vfs_create(args[1]);
        if (res != VFS_SUCCESS) {
            printf("touch: %s: %s\n", args[1], vfs_strerror(res));
        }
    } else if (strcmp(cmd, "write") == 0) {
        if (argc < 3) {
            printf("Usage: write <path> \"<data>\"\n");
            return 0;
        }
        /* Ensure file exists first */
        vfs_create(args[1]);
        int res = vfs_write(args[1], args[2], (uint32_t)strlen(args[2]), 0);
        if (res >= 0) {
            printf("Wrote %d bytes to '%s'.\n", res, args[1]);
        } else {
            printf("write: %s: %s\n", args[1], vfs_strerror(res));
        }
    } else if (strcmp(cmd, "append") == 0) {
        if (argc < 3) {
            printf("Usage: append <path> \"<data>\"\n");
            return 0;
        }
        vfs_create(args[1]);
        int res = vfs_append(args[1], args[2], (uint32_t)strlen(args[2]));
        if (res >= 0) {
            printf("Appended %d bytes to '%s'.\n", res, args[1]);
        } else {
            printf("append: %s: %s\n", args[1], vfs_strerror(res));
        }
    } else if (strcmp(cmd, "cat") == 0 || strcmp(cmd, "read") == 0) {
        if (argc < 2) {
            printf("Usage: %s <path>\n", cmd);
            return 0;
        }
        Inode in;
        int res = vfs_stat(args[1], &in);
        if (res != VFS_SUCCESS) {
            printf("cat: %s: %s\n", args[1], vfs_strerror(res));
            return 0;
        }
        if (in.size == 0) {
            /* Empty file */
            return 0;
        }

        char *buf = (char *)malloc(in.size + 1);
        if (!buf) {
            printf("Memory allocation error\n");
            return 0;
        }

        uint32_t read_bytes = 0;
        res = vfs_read(args[1], buf, in.size, 0, &read_bytes);
        if (res == VFS_SUCCESS) {
            buf[read_bytes] = '\0';
            printf("%s\n", buf);
        } else {
            printf("cat: %s: %s\n", args[1], vfs_strerror(res));
        }
        free(buf);
    } else if (strcmp(cmd, "rm") == 0) {
        if (argc < 2) {
            printf("Usage: rm [-r] <path>\n");
            return 0;
        }
        if (strcmp(args[1], "-r") == 0) {
            if (argc < 3) {
                printf("Usage: rm -r <path>\n");
                return 0;
            }
            int res = vfs_rm_recursive(args[2]);
            if (res != VFS_SUCCESS) {
                printf("rm: %s: %s\n", args[2], vfs_strerror(res));
            }
        } else {
            int res = vfs_delete(args[1]);
            if (res != VFS_SUCCESS) {
                printf("rm: %s: %s\n", args[1], vfs_strerror(res));
            }
        }
    } else if (strcmp(cmd, "cp") == 0) {
        if (argc < 3) {
            printf("Usage: cp <src> <dest>\n");
            return 0;
        }
        int res = vfs_copy(args[1], args[2]);
        if (res != VFS_SUCCESS) {
            printf("cp: %s\n", vfs_strerror(res));
        }
    } else if (strcmp(cmd, "mv") == 0) {
        if (argc < 3) {
            printf("Usage: mv <src> <dest>\n");
            return 0;
        }
        int res = vfs_move(args[1], args[2]);
        if (res != VFS_SUCCESS) {
            printf("mv: %s\n", vfs_strerror(res));
        }
    } else if (strcmp(cmd, "stat") == 0) {
        if (argc < 2) {
            printf("Usage: stat <path>\n");
            return 0;
        }
        Inode in;
        int res = vfs_stat(args[1], &in);
        if (res != VFS_SUCCESS) {
            printf("stat: %s: %s\n", args[1], vfs_strerror(res));
            return 0;
        }

        printf("\nFile: '%s'\n", args[1]);
        printf("  Inode:           %u\n", in.inode_id);
        printf("  Type:            %s\n", (in.type == FS_TYPE_DIR) ? "Directory" : "Regular File");
        printf("  Size:            %u bytes\n", in.size);
        printf("  Blocks Allocated:%u (%u bytes)\n", in.blocks_count, in.blocks_count * FS_BLOCK_SIZE);
        printf("  Internal Frag:   %u bytes\n", (in.size % FS_BLOCK_SIZE == 0) ? 0 : 
                                               (FS_BLOCK_SIZE - (in.size % FS_BLOCK_SIZE)));

        printf("  Direct Blocks:   [ ");
        for (int i = 0; i < FS_DIRECT_BLOCKS; i++) {
            if (in.direct_blocks[i] != FS_INVALID_BLOCK) {
                printf("%u ", in.direct_blocks[i]);
            } else {
                printf("- ");
            }
        }
        printf("]\n");

        if (in.indirect_block != FS_INVALID_BLOCK) {
            printf("  Indirect Block:  %u\n", in.indirect_block);
        } else {
            printf("  Indirect Block:  None\n");
        }
        printf("\n");
    } else if (strcmp(cmd, "df") == 0) {
        vfs_df();
    } else if (strcmp(cmd, "map") == 0) {
        vfs_visualize_blocks();
    } else if (strcmp(cmd, "stats") == 0) {
        DiskStats stats;
        disk_get_stats(&stats);
        printf("\nDisk Performance Stats:\n");
        printf("  Read Operations:  %llu\n", (unsigned long long)stats.reads_count);
        printf("  Write Operations: %llu\n", (unsigned long long)stats.writes_count);
        printf("  Total Read:       %llu bytes\n", (unsigned long long)stats.bytes_read);
        printf("  Total Written:    %llu bytes\n\n", (unsigned long long)stats.bytes_written);
    } else if (strcmp(cmd, "import") == 0) {
        if (argc < 3) {
            printf("Usage: import <host_path> <vfs_path>\n");
            return 0;
        }
        int res = vfs_import(args[1], args[2]);
        if (res == VFS_SUCCESS) {
            printf("Successfully imported '%s' into '%s'.\n", args[1], args[2]);
        } else {
            printf("import: %s\n", vfs_strerror(res));
        }
    } else if (strcmp(cmd, "export") == 0) {
        if (argc < 3) {
            printf("Usage: export <vfs_path> <host_path>\n");
            return 0;
        }
        int res = vfs_export(args[1], args[2]);
        if (res == VFS_SUCCESS) {
            printf("Successfully exported '%s' to '%s'.\n", args[1], args[2]);
        } else {
            printf("export: %s\n", vfs_strerror(res));
        }
    } else if (strcmp(cmd, "alloc-demo") == 0) {
        alloc_sim_interactive_demo();
    } else if (strcmp(cmd, "alloc-compare") == 0) {
        alloc_sim_run_benchmark();
    } else if (strcmp(cmd, "alloc-theory") == 0) {
        alloc_sim_print_theory();
    } else if (strcmp(cmd, "batch") == 0) {
        if (argc < 2) {
            printf("Usage: batch <script_file>\n");
            return 0;
        }
        FILE *bf = fopen(args[1], "r");
        if (!bf) {
            printf("Error opening batch script '%s'\n", args[1]);
            return 0;
        }
        char line_buf[MAX_LINE];
        while (fgets(line_buf, sizeof(line_buf), bf)) {
            printf("> %s", line_buf);
            if (line_buf[strlen(line_buf) - 1] != '\n') printf("\n");
            if (shell_execute_line(line_buf)) break;
        }
        fclose(bf);
    } else {
        printf("Unknown command '%s'. Type 'help' for available commands.\n", cmd);
    }

    return 0;
}

int shell_main(int argc, char *argv[]) {
    print_banner();

    /* Automatically format and mount a default virtual disk if none exists */
    if (disk_open("fs_disk.bin") != DISK_SUCCESS) {
        printf("[Auto-Init] Creating default virtual disk 'fs_disk.bin' (2048 blocks / 1 MB)...\n");
        vfs_format("fs_disk.bin", 2048);
        vfs_mount("fs_disk.bin");
    } else {
        disk_close();
        vfs_mount("fs_disk.bin");
        printf("[Auto-Init] Mounted existing virtual disk 'fs_disk.bin'.\n");
    }

    if (argc > 1) {
        /* Run script from command-line argument */
        char batch_cmd[MAX_LINE];
        snprintf(batch_cmd, sizeof(batch_cmd), "batch %s", argv[1]);
        shell_execute_line(batch_cmd);
        return 0;
    }

    char line[MAX_LINE];
    while (1) {
        if (vfs_is_mounted()) {
            printf("vfs:%s$ ", vfs_get_cwd());
        } else {
            printf("vfs(unmounted)$ ");
        }
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) {
            break;
        }

        if (shell_execute_line(line)) {
            break;
        }
    }

    if (vfs_is_mounted()) {
        vfs_unmount();
    }

    printf("\nExiting VFS. Goodbye!\n");
    return 0;
}
