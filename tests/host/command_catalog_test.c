#include <stdbool.h>
#include "xa_command_catalog.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const xa_command_entry_t *find_command(const char *command) {
    for (size_t i = 0; i < xa_command_entry_count(); ++i) {
        const xa_command_entry_t *entry = xa_command_entry_at(i);
        if (entry != NULL && strcmp(entry->command, command) == 0) return entry;
    }
    return NULL;
}

static bool has_command(const char *command) {
    return find_command(command) != NULL;
}

int main(void) {
    static const char *const required[] = {
        "HELP", "VER", "SYSINFO", "DIAG", "MEM", "MEMMAP", "VMSTAT", "HW", "PCI", "FWINFO",
        "DIR", "TREE", "DF", "PWD", "CD", "MKDIR", "TOUCH", "WRITE", "APPEND", "TYPE", "RM", "RMDIR",
        "DISK PROBE", "DISK LIST", "DISK INFO", "DISK STATUS", "DISK PARTITIONS", "DISK VERIFY",
        "DISK ARM-WRITE", "DISK DISARM-WRITE", "FDISK", "FDISK INIT", "FDISK CREATE",
        "FDISK DELETE", "FDISK TYPE", "PFS INFO", "PFS SPACE", "PFS CHECK",
        "PFS VERIFY", "PFS FORMAT", "PFS MOUNT", "PFS UNMOUNT", "PFS LS", "PFS CAT", "PFS WRITE",
        "PFS RM", "PFS RENAME", "PFS RECOVER CONFIRM", "PFS INSTALL PACMAN",
        "NET START", "NET STOP", "IFCONFIG", "IP ADDR", "ROUTE", "ROUTE ADD", "ROUTE DEL", "PING", "DHCP", "DNS", "NSLOOKUP",
        "HTTP GET", "DOWNLOAD", "APP LIST", "APP INFO", "APP RUN", "APP PS", "RUN", "XAEINFO", "PS", "PACMAN",
        "SHUTDOWN", "REBOOT"
    };
    static const size_t expected_category_counts[XA_CMD_CATEGORY_COUNT] = {
        13u, 13u, 27u, 14u, 8u, 3u, 2u
    };
    assert(xa_command_category_count() == 7u);
    assert(xa_command_entry_count() == 80u);
    assert(xa_command_entry_count() >= sizeof(required) / sizeof(required[0]));
    for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); ++i) {
        if (!has_command(required[i])) { fprintf(stderr, "missing catalog command: %s\n", required[i]); assert(0); }
    }
    for (size_t category = 0; category < xa_command_category_count(); ++category) {
        assert(xa_command_category_name(category)[0] != '\0');
        assert(xa_command_category_entry_count(category) == expected_category_counts[category]);
        for (size_t item = 0; item < xa_command_category_entry_count(category); ++item) {
            const xa_command_entry_t *entry = xa_command_category_entry(category, item);
            assert(entry != NULL);
            assert(entry->command[0] != '\0');
            assert(entry->description[0] != '\0');
            assert(entry->usage[0] != '\0');
            assert((size_t)entry->category == category);
        }
    }
    assert((find_command("FDISK INIT")->flags & (XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM)) ==
           (XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM));
    assert((find_command("FDISK CREATE")->flags & XA_CMD_CONFIRM) != 0u);
    assert((find_command("PFS UNMOUNT")->flags & XA_CMD_CONFIRM) != 0u);
    assert((find_command("ROUTE ADD")->flags & (XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM)) ==
           (XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM));
    assert((find_command("SHUTDOWN")->flags & XA_CMD_CONFIRM) != 0u);
    assert((find_command("MKDIR")->flags & XA_CMD_CONFIRM) != 0u);
    assert((find_command("TOUCH")->flags & XA_CMD_CONFIRM) != 0u);
    assert((find_command("CLEARHIST")->flags & XA_CMD_CONFIRM) != 0u);
    assert((find_command("NET STOP")->flags & XA_CMD_CONFIRM) != 0u);
    assert((find_command("DHCP")->flags & XA_CMD_CONFIRM) != 0u);
    assert(xa_command_name_count() >= 50u);
    assert(strcmp(xa_command_name_at(0u), "HELP") == 0);
    static const char *const required_aliases[] = {
        "?", "VERSION", "CLEAR", "LS", "CAT", "DEL", "ERASE",
        "APPS", "POWEROFF", "RESTART", "MENU", "DESKTOP", "OS:"
    };
    for (size_t wanted = 0u; wanted < sizeof(required_aliases) / sizeof(required_aliases[0]); ++wanted) {
        bool found = false;
        for (size_t i = 0u; i < xa_command_name_count(); ++i) {
            const char *name = xa_command_name_at(i);
            if (name != NULL && strcmp(name, required_aliases[wanted]) == 0) found = true;
        }
        assert(found);
    }
    assert(xa_command_name_at(xa_command_name_count()) == 0);
    puts("DEV15 command catalog covers all Shell command families: PASS");
    return 0;
}
