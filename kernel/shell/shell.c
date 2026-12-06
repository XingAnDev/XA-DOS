#include "xa.h"
#include "xa_fs.h"
#include "xa_exec.h"
#include "xa_memory.h"
#include "xa_hwinfo.h"
#include "xa_pci.h"
#include "xa_firmware.h"
#include "xa_shell_cmd.h"

static bool char_equal_ci(char a, char b) {
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
    return a == b;
}

static bool string_equal_ci(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (!char_equal_ci(*a, *b)) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static char *skip_spaces(char *s) {
    while (*s == ' ' || *s == '\t') ++s;
    return s;
}

static char *take_word(char **cursor) {
    char *word = skip_spaces(*cursor);
    if (*word == '\0') {
        *cursor = word;
        return NULL;
    }
    char *end = word;
    while (*end != '\0' && *end != ' ' && *end != '\t') ++end;
    if (*end != '\0') *end++ = '\0';
    *cursor = skip_spaces(end);
    return word;
}

static void show_help(void) {
    terminal_write("AVAILABLE COMMANDS\n");
    terminal_write("  HELP                 SHOW COMMANDS\n");
    terminal_write("  PGUP / PGDN          SCROLL TERMINAL OUTPUT (256-LINE BUFFER)\n");
    terminal_write("  VER                  SHOW VERSION\n");
    terminal_write("  ECHO TEXT            PRINT TEXT\n");
    terminal_write("  CLS / CLEAR          CLEAR SCREEN\n");
    terminal_write("  MEM / MEMMAP         SHOW PHYSICAL MEMORY STATUS\n");
    terminal_write("  HW                   SHOW HARDWARE INFO (PGUP/PGDN)\n");
    terminal_write("  PCI                  LIST PCI DEVICES (READ-ONLY)\n");
    terminal_write("  FWINFO               SHOW SMBIOS / ACPI TABLE SUMMARY\n");
    terminal_write("  FDISK [N]            PAGED MBR PARTITION MANAGER (PGUP/PGDN)\n");
    terminal_write("  FDISK INIT N         PREVIEW / CONFIRM EMPTY-DISK MBR INITIALIZATION\n");
    terminal_write("  FDISK CREATE N TYPE_HEX SIZE_MIB  CREATE 1-MIB-ALIGNED PRIMARY PARTITION\n");
    terminal_write("  FDISK DELETE N PART  REMOVE PARTITION ENTRY (DATA NOT ERASED)\n");
    terminal_write("  FDISK TYPE N PART TYPE  CHANGE MBR PARTITION TYPE\n");
    terminal_write("  DISK PROBE|LIST      DETECT LEGACY ATA PIO DISKS (READ-ONLY)\n");
    terminal_write("  DISK INFO|STATUS N   PAGED DEVICE / ATA ERROR INFORMATION\n");
    terminal_write("  DISK PARTITIONS N    PAGED MBR / GPT PARTITION REPORT\n");
    terminal_write("  DISK VERIFY N        FULL-DISK ATA READ-VERIFY (NO DATA WRITES)\n");
    terminal_write("  DISK ARM-WRITE N CONFIRM-WRITES | DISARM-WRITE N\n");
    terminal_write("  PFS INFO|SPACE|CHECK|VERIFY NAME  FILESYSTEM DIAGNOSTICS\n");
    terminal_write("  PFS FORMAT|MOUNT|UNMOUNT|LS|CAT|WRITE|RM|RENAME  XAPFS V1\n");
    terminal_write("  NET START|STOP       EXPLICITLY START / STOP INTEL E1000 OR RTL8139\n");
    terminal_write("  IFCONFIG [IFACE UP|DOWN|INET IP NETMASK MASK [GATEWAY GW]]\n");
    terminal_write("  IP ADDR              SHOW NETWORK INTERFACES\n");
    terminal_write("  ROUTE [SHOW|ADD|DEL] SHOW OR MANAGE IPV4 ROUTES\n");
    terminal_write("  PING IPV4            SEND ICMP ECHO REQUEST\n");
    terminal_write("  DHCP                 REQUEST IPV4 CONFIGURATION\n");
    terminal_write("  DNS / NSLOOKUP NAME  RESOLVE IPV4 HOSTNAME\n");
    terminal_write("  DOWNLOAD HTTP://URL FILE  HTTP DOWNLOAD TO MOUNTED XAPFS (64 KIB MAX)\n");
    terminal_write("  HTTP GET URL FILE      HTTP/1.0 GET AND SAVE FILE (HTTP ONLY)\n");
    terminal_write("  BEEP                 PLAY A SHORT TONE\n");
    terminal_write("  DIR / LS [PATH]      LIST DIRECTORY\n");
    terminal_write("  CD [PATH]            CHANGE DIRECTORY\n");
    terminal_write("  PWD                  SHOW CURRENT DIRECTORY\n");
    terminal_write("  MKDIR NAME           CREATE DIRECTORY\n");
    terminal_write("  TOUCH NAME           CREATE EMPTY FILE\n");
    terminal_write("  WRITE FILE TEXT      CREATE / OVERWRITE FILE\n");
    terminal_write("  APPEND FILE TEXT     APPEND TO FILE\n");
    terminal_write("  CAT / TYPE FILE      DISPLAY FILE\n");
    terminal_write("  RM / DEL FILE        DELETE FILE\n");
    terminal_write("  RMDIR NAME           REMOVE EMPTY DIRECTORY\n");
    terminal_write("  TREE [PATH]          SHOW DIRECTORY TREE\n");
    terminal_write("  DF                   SHOW RAM FILESYSTEM USAGE\n");
    terminal_write("  HEAP                 SHOW KERNEL HEAP USAGE\n");
    terminal_write("  VMSTAT               SHOW VIRTUAL MEMORY STATUS\n");
    terminal_write("  RUN FILE.XAE         RUN XAE V1/V2 PROGRAM (XAPFS FIRST)\n");
    terminal_write("  PACMAN               RUN INSTALLED XA-PAC GAME\n");
    terminal_write("  PFS INSTALL PACMAN   INSTALL XA-PAC TO PERSISTENT XAPFS\n");
    terminal_write("  XAEINFO FILE.XAE     SHOW XAE EXECUTABLE INFO\n");
    terminal_write("  PS                   SHOW RECENT XAE PROCESSES\n");
    terminal_write("  HISTORY              SHOW COMMAND HISTORY\n");
    terminal_write("  CLEARHIST            CLEAR COMMAND HISTORY\n");
    terminal_write("  SHUTDOWN             HALT THE SYSTEM\n");
    terminal_write("  REBOOT               RESTART THE SYSTEM\n");
}

static void print_fs_error(xa_fs_result_t status) {
    switch (status) {
        case XA_FS_OK:
            terminal_write("OK\n");
            break;
        case XA_FS_NOT_FOUND:
            terminal_write("ERROR: PATH NOT FOUND.\n");
            break;
        case XA_FS_ALREADY_EXISTS:
            terminal_write("ERROR: FILE OR DIRECTORY ALREADY EXISTS.\n");
            break;
        case XA_FS_NOT_DIRECTORY:
            terminal_write("ERROR: PARENT IS NOT A DIRECTORY.\n");
            break;
        case XA_FS_IS_DIRECTORY:
            terminal_write("ERROR: TARGET IS A DIRECTORY.\n");
            break;
        case XA_FS_NAME_TOO_LONG:
            terminal_write("ERROR: NAME TOO LONG (MAX 23 CHARACTERS).\n");
            break;
        case XA_FS_NO_SPACE:
            terminal_write("ERROR: RAM FILESYSTEM IS FULL.\n");
            break;
        case XA_FS_DIRECTORY_NOT_EMPTY:
            terminal_write("ERROR: DIRECTORY IS NOT EMPTY.\n");
            break;
        case XA_FS_FILE_TOO_LARGE:
            terminal_write("ERROR: FILE LIMIT IS 4096 BYTES.\n");
            break;
        case XA_FS_INVALID_PATH:
        default:
            terminal_write("ERROR: INVALID PATH.\n");
            break;
    }
}

static void history_show(void);
static void history_clear(void);

static void execute_command(char *line) {
    char *command = skip_spaces(line);
    if (*command == '\0') return;

    char *arguments = command;
    while (*arguments != '\0' && *arguments != ' ' && *arguments != '\t') ++arguments;
    if (*arguments != '\0') {
        *arguments++ = '\0';
        arguments = skip_spaces(arguments);
    }
    for (size_t i = 0; command[i] != '\0'; ++i) {
        if (command[i] >= 'A' && command[i] <= 'Z') command[i] = (char)(command[i] - 'A' + 'a');
    }

    if (string_equal_ci(command, "help") || string_equal_ci(command, "?")) {
        show_help();
    } else if (string_equal_ci(command, "ver") || string_equal_ci(command, "version")) {
        terminal_write("XA-DOS VERSION " XA_VERSION "\n");
        terminal_write("ARCHITECTURE: X86-64\n");
        terminal_write("FILESYSTEM: XARFS 0.1 (VOLATILE RAM)\n");
        terminal_write("MEMORY: PMM + PAGE-BACKED KERNEL HEAP\n");
        terminal_write("EXECUTABLE: XAE V1/V2 (BOUNDED XA-VM BYTECODE)\n");
    } else if (string_equal_ci(command, "echo")) {
        terminal_write(arguments);
        terminal_newline();
    } else if (string_equal_ci(command, "cls") || string_equal_ci(command, "clear")) {
        terminal_scrollback_clear();
        terminal_clear();
    } else if (string_equal_ci(command, "mem") || string_equal_ci(command, "memmap")) {
        memory_print_summary();
    } else if (string_equal_ci(command, "hw")) {
        hwinfo_show();
    } else if (string_equal_ci(command, "pci")) {
        xa_pci_show();
    } else if (string_equal_ci(command, "fwinfo")) {
        xa_firmware_show();
    } else if (xa_shell_storage_command(command, arguments)) {
        /* Storage commands own their argument parsing. */
    } else if (xa_shell_network_command(command, arguments)) {
        /* Network commands own their argument parsing. */
    } else if (string_equal_ci(command, "pacman")) {
        (void)xa_exec_run("PACMAN.XAE");
    } else if (string_equal_ci(command, "beep")) {
        speaker_beep_ms(250);
    } else if (string_equal_ci(command, "dir") || string_equal_ci(command, "ls")) {
        xa_fs_list(arguments[0] != '\0' ? arguments : NULL);
    } else if (string_equal_ci(command, "cd")) {
        if (arguments[0] == '\0') xa_fs_print_cwd();
        else {
            xa_fs_result_t status = xa_fs_chdir(arguments);
            if (status != XA_FS_OK) print_fs_error(status);
        }
    } else if (string_equal_ci(command, "pwd")) {
        xa_fs_print_cwd();
    } else if (string_equal_ci(command, "mkdir")) {
        char *path = take_word(&arguments);
        if (path == NULL) terminal_write("USAGE: MKDIR NAME\n");
        else print_fs_error(xa_fs_mkdir(path));
    } else if (string_equal_ci(command, "touch")) {
        char *path = take_word(&arguments);
        if (path == NULL) terminal_write("USAGE: TOUCH NAME\n");
        else print_fs_error(xa_fs_touch(path));
    } else if (string_equal_ci(command, "write") || string_equal_ci(command, "append")) {
        bool append = string_equal_ci(command, "append");
        char *path = take_word(&arguments);
        if (path == NULL) {
            terminal_write(append ? "USAGE: APPEND FILE TEXT\n" : "USAGE: WRITE FILE TEXT\n");
        } else {
            print_fs_error(xa_fs_write(path, arguments, append));
        }
    } else if (string_equal_ci(command, "cat") || string_equal_ci(command, "type")) {
        char *path = take_word(&arguments);
        if (path == NULL) terminal_write("USAGE: CAT FILE\n");
        else {
            xa_fs_result_t status = xa_fs_cat(path);
            if (status != XA_FS_OK) print_fs_error(status);
        }
    } else if (string_equal_ci(command, "rm") || string_equal_ci(command, "del") ||
               string_equal_ci(command, "erase")) {
        char *path = take_word(&arguments);
        if (path == NULL) terminal_write("USAGE: RM FILE\n");
        else print_fs_error(xa_fs_remove(path, false));
    } else if (string_equal_ci(command, "rmdir")) {
        char *path = take_word(&arguments);
        if (path == NULL) terminal_write("USAGE: RMDIR DIRECTORY\n");
        else print_fs_error(xa_fs_remove(path, true));
    } else if (string_equal_ci(command, "tree")) {
        xa_fs_tree(arguments[0] != '\0' ? arguments : NULL);
    } else if (string_equal_ci(command, "df")) {
        xa_fs_df();
    } else if (string_equal_ci(command, "heap")) {
        memory_print_heap();
    } else if (string_equal_ci(command, "vmstat")) {
        vm_print_summary();
    } else if (string_equal_ci(command, "run")) {
        char *path = take_word(&arguments);
        if (path == NULL) terminal_write("USAGE: RUN PROGRAM.XAE\n");
        else (void)xa_exec_run(path);
    } else if (string_equal_ci(command, "xaeinfo")) {
        char *path = take_word(&arguments);
        if (path == NULL) terminal_write("USAGE: XAEINFO PROGRAM.XAE\n");
        else xa_exec_print_info(path);
    } else if (string_equal_ci(command, "ps")) {
        xa_exec_print_processes();
    } else if (string_equal_ci(command, "history")) {
        history_show();
    } else if (string_equal_ci(command, "clearhist")) {
        history_clear();
    } else if (string_equal_ci(command, "os:")) {
        (void)xa_fs_chdir("OS:\\");
    } else if (string_equal_ci(command, "shutdown") || string_equal_ci(command, "poweroff")) {
        xa_shutdown();
    } else if (string_equal_ci(command, "reboot") || string_equal_ci(command, "restart")) {
        xa_reboot();
    } else if (command[0] != '\0' && command[1] == ':' && command[2] == '\0') {
        terminal_write("ERROR: ONLY THE OS: RAM VOLUME IS AVAILABLE IN XA-DOS " XA_VERSION ".\n");
    } else {
        terminal_write("BAD COMMAND OR FILE NAME. TYPE HELP.\n");
    }
}

void xa_shutdown(void) {
    terminal_newline();
    terminal_write("SHUTTING DOWN XA-DOS...\n\n");
    terminal_write("SYSTEM HALTED.\n\n");
    terminal_write("YOU CAN NOW SAFELY TURN OFF THE COMPUTER.\n");
    speaker_off();
    arch_halt();
}

void xa_reboot(void) {
    terminal_write("RESTARTING XA-DOS...\n");
    speaker_off();
    arch_cli();
    /* Standard 8042 keyboard-controller reset request. */
    for (uint32_t i = 0; i < 1000000; ++i) {
        if ((arch_inb(0x64) & 0x02) == 0) {
            arch_outb(0x64, 0xFE);
            break;
        }
        __asm__ volatile ("pause");
    }
    arch_halt();
}

#define XA_HISTORY_COUNT 16u

static char command_history[XA_HISTORY_COUNT][XA_LINE_MAX];
static size_t command_history_count;
static size_t history_position;
static char history_draft[XA_LINE_MAX];

static const char *const command_names[] = {
    "HELP", "?", "VER", "VERSION", "ECHO", "CLS", "CLEAR", "MEM", "MEMMAP", "HW",
    "BEEP", "PCI", "DIR", "LS", "CD", "PWD", "MKDIR", "TOUCH", "WRITE", "APPEND",
    "CAT", "TYPE", "RM", "DEL", "ERASE", "RMDIR", "TREE", "DF", "HEAP",
    "VMSTAT", "RUN", "XAEINFO", "PS", "HISTORY", "CLEARHIST", "SHUTDOWN",
    "POWEROFF", "REBOOT", "RESTART", "OS:", "FWINFO", "DISK", "PFS", "NET", "IFCONFIG", "IP", "ROUTE", "PING", "DHCP", "DNS", "NSLOOKUP", "HTTP", "DOWNLOAD"
};

static size_t text_length(const char *text) {
    size_t n = 0;
    while (text != NULL && text[n] != '\0') ++n;
    return n;
}

static bool text_prefix_ci(const char *text, const char *prefix, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        if (text[i] == '\0' || !char_equal_ci(text[i], prefix[i])) return false;
    }
    return true;
}

static void copy_text(char *destination, size_t capacity, const char *source) {
    if (capacity == 0) return;
    size_t i = 0;
    while (source != NULL && source[i] != '\0' && i + 1u < capacity) {
        destination[i] = source[i];
        ++i;
    }
    destination[i] = '\0';
}

static void history_add(const char *line) {
    if (line == NULL || *line == '\0') return;
    if (command_history_count > 0 &&
        string_equal_ci(command_history[command_history_count - 1u], line)) return;
    if (command_history_count == XA_HISTORY_COUNT) {
        for (size_t i = 1; i < XA_HISTORY_COUNT; ++i) {
            copy_text(command_history[i - 1u], XA_LINE_MAX, command_history[i]);
        }
        --command_history_count;
    }
    copy_text(command_history[command_history_count++], XA_LINE_MAX, line);
}

static void history_show(void) {
    terminal_write("COMMAND HISTORY\n");
    for (size_t i = 0; i < command_history_count; ++i) {
        terminal_write_u64(i + 1u);
        terminal_write("  ");
        terminal_write(command_history[i]);
        terminal_newline();
    }
    if (command_history_count == 0) terminal_write("(EMPTY)\n");
}

static void history_clear(void) {
    for (size_t i = 0; i < XA_HISTORY_COUNT; ++i) command_history[i][0] = '\0';
    command_history_count = 0;
    history_position = 0;
    history_draft[0] = '\0';
    terminal_write("COMMAND HISTORY CLEARED.\n");
}

static void redraw_input_line(char *line, size_t *length, const char *replacement) {
    if (line == NULL || length == NULL) return;

    size_t old_length = *length;
    if (old_length >= XA_LINE_MAX) old_length = XA_LINE_MAX - 1u;
    while (old_length > 0) {
        terminal_putc('\b');
        --old_length;
    }

    size_t new_length = 0;
    if (replacement != NULL) {
        while (new_length < XA_LINE_MAX - 1u && replacement[new_length] != '\0') {
            line[new_length] = replacement[new_length];
            ++new_length;
        }
    }
    line[new_length] = '\0';
    *length = new_length;

    for (size_t i = 0; i < new_length; ++i) terminal_putc(line[i]);
}

static size_t command_complete(const char *partial, char *replacement,
                               size_t capacity, bool *unique) {
    size_t length = text_length(partial);
    size_t first = 0, matches = 0, common = 0;
    if (capacity == 0) return 0;
    for (size_t i = 0; i < sizeof(command_names) / sizeof(command_names[0]); ++i) {
        const char *name = command_names[i];
        if (!text_prefix_ci(name, partial, length)) continue;
        if (matches == 0) {
            first = i;
            common = text_length(name);
        } else {
            size_t limit = common < text_length(name) ? common : text_length(name);
            size_t j = 0;
            while (j < limit && char_equal_ci(command_names[first][j], name[j])) ++j;
            common = j;
        }
        ++matches;
    }
    if (matches == 0) return 0;
    size_t copy = common < capacity - 1u ? common : capacity - 1u;
    for (size_t i = 0; i < copy; ++i) replacement[i] = command_names[first][i];
    replacement[copy] = '\0';
    if (unique != NULL) *unique = matches == 1u;
    return matches;
}

static void print_command_matches(const char *partial) {
    size_t length = text_length(partial);
    for (size_t i = 0; i < sizeof(command_names) / sizeof(command_names[0]); ++i) {
        if (text_prefix_ci(command_names[i], partial, length)) {
            terminal_write(command_names[i]);
            terminal_write("  ");
        }
    }
    terminal_newline();
}

static void show_prompt(void);

static void complete_input(char *line, size_t *length) {
    size_t token_start = *length;
    while (token_start > 0 && line[token_start - 1u] != ' ' && line[token_start - 1u] != '\t') {
        --token_start;
    }
    char token[XA_LINE_MAX];
    size_t token_length = *length - token_start;
    for (size_t i = 0; i < token_length; ++i) token[i] = line[token_start + i];
    token[token_length] = '\0';

    char replacement[XA_LINE_MAX];
    bool unique = false;
    bool is_directory = false;
    size_t matches = 0;
    bool command_position = token_start == 0;
    if (command_position) {
        matches = command_complete(token, replacement, sizeof(replacement), &unique);
    } else {
        matches = xa_fs_complete(token, replacement, sizeof(replacement), &unique, &is_directory);
    }

    if (matches == 0) {
        speaker_beep_ms(35);
        return;
    }

    char new_line[XA_LINE_MAX];
    size_t out = 0;
    for (size_t i = 0; i < token_start && out + 1u < sizeof(new_line); ++i) new_line[out++] = line[i];
    for (size_t i = 0; replacement[i] != '\0' && out + 1u < sizeof(new_line); ++i) new_line[out++] = replacement[i];
    if (unique && out + 1u < sizeof(new_line)) {
        if (command_position || !is_directory) new_line[out++] = ' ';
        else if (out == 0 || new_line[out - 1u] != '\\') new_line[out++] = '\\';
    }
    new_line[out] = '\0';

    bool changed = !string_equal_ci(new_line, line);
    if (changed) {
        redraw_input_line(line, length, new_line);
    } else if (matches > 1u) {
        if (command_position) {
            terminal_newline();
            print_command_matches(token);
            show_prompt();
            for (size_t i = 0; i < *length; ++i) terminal_putc(line[i]);
        } else {
            terminal_newline();
            xa_fs_print_completions(token);
            show_prompt();
            for (size_t i = 0; i < *length; ++i) terminal_putc(line[i]);
        }
    } else {
        speaker_beep_ms(35);
    }
}

static void show_prompt(void) {
    char cwd[XA_FS_PATH_MAX];
    xa_fs_getcwd(cwd, sizeof(cwd));
    terminal_write(cwd);
    terminal_write("> ");
}

void shell_run(void) {
    char line[XA_LINE_MAX];
    terminal_write("XA-DOS COMMAND INTERPRETER\n");
    terminal_write("TYPE HELP FOR AVAILABLE COMMANDS.\n");
    terminal_write("UP/DOWN: COMMAND HISTORY  TAB: AUTOCOMPLETE\n");
    terminal_write("PGUP/PGDN: TERMINAL SCROLLBACK  ANY OTHER KEY: RETURN TO LIVE VIEW\n");
    terminal_write("XARFS RAM FILESYSTEM AND XAE V1/V2 VM ARE READY.\n");
    terminal_write("XA-PAC INSTALL: MOUNT WRITABLE XAPFS, THEN RUN PFS INSTALL PACMAN.\n\n");

    for (;;) {
        show_prompt();
        size_t length = 0;
        history_position = command_history_count;
        history_draft[0] = '\0';
        line[0] = '\0';
        for (;;) {
            int key = keyboard_getchar();
            if (key == XA_KEY_PAGEUP || key == XA_KEY_PAGEDOWN || terminal_scrollback_is_viewing()) {
                if (terminal_scrollback_handle_key(key)) continue;
            }
            if (key == '\n' || key == '\r') {
                terminal_newline();
                line[length] = '\0';
                history_add(line);
                break;
            }
            if (key == XA_KEY_UP) {
                if (command_history_count == 0 || history_position == 0) {
                    speaker_beep_ms(35);
                    continue;
                }
                if (history_position == command_history_count) copy_text(history_draft, sizeof(history_draft), line);
                --history_position;
                redraw_input_line(line, &length, command_history[history_position]);
                continue;
            }
            if (key == XA_KEY_DOWN) {
                if (history_position >= command_history_count) {
                    speaker_beep_ms(35);
                    continue;
                }
                ++history_position;
                redraw_input_line(line, &length,
                                  history_position == command_history_count ? history_draft : command_history[history_position]);
                continue;
            }
            if (key == XA_KEY_LEFT || key == XA_KEY_RIGHT) {
                speaker_beep_ms(25);
                continue;
            }
            if (key == '\n' || key == '\r') continue;
            if (key == '\t') {
                complete_input(line, &length);
                continue;
            }
            if (key == '\b') {
                if (length > 0) {
                    --length;
                    line[length] = '\0';
                    terminal_putc('\b');
                } else {
                    speaker_beep_ms(40);
                }
                continue;
            }
            if (key >= 32 && key <= 126) {
                if (length < sizeof(line) - 1u) {
                    line[length++] = (char)key;
                    line[length] = '\0';
                    terminal_putc((char)key);
                } else {
                    speaker_beep_ms(40);
                }
            }
        }
        execute_command(line);
    }
}
