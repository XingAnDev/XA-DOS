#include "xa_command_catalog.h"

#define E(cat, label, command, description, usage, flags) \
    { label, command, description, usage, cat, flags }

static const char *const category_names[XA_CMD_CATEGORY_COUNT] = {
    "SYSTEM", "FILES", "STORAGE", "NETWORK", "APPLICATIONS", "HARDWARE", "POWER"
};

/*
 * This catalog is the F10 launcher source of truth.  Each entry maps directly
 * to the existing Shell parser; the manager never reimplements a subsystem.
 * Argument dialogs produce ordinary command lines and therefore keep all
 * validation and storage/network safety checks in their original handlers.
 */
static const xa_command_entry_t entries[] = {
    E(XA_CMD_SYSTEM, "HELP", "HELP", "Show the complete command reference.", "HELP", 0),
    E(XA_CMD_SYSTEM, "VERSION", "VER", "Show XA-DOS version and execution ABI.", "VER", 0),
    E(XA_CMD_SYSTEM, "SYSTEM SUMMARY", "SYSINFO", "Summarize memory, VM and storage services.", "SYSINFO", 0),
    E(XA_CMD_SYSTEM, "DIAGNOSTICS", "DIAG", "Run the combined system diagnostic report.", "DIAG", 0),
    E(XA_CMD_SYSTEM, "MEMORY", "MEM", "Show physical memory status.", "MEM", 0),
    E(XA_CMD_SYSTEM, "MEMORY MAP", "MEMMAP", "Show the boot memory map.", "MEMMAP", 0),
    E(XA_CMD_SYSTEM, "VIRTUAL MEMORY", "VMSTAT", "Show virtual memory summary.", "VMSTAT", 0),
    E(XA_CMD_SYSTEM, "HEAP STATUS", "HEAP", "Show kernel heap allocation statistics.", "HEAP", 0),
    E(XA_CMD_SYSTEM, "COMMAND HISTORY", "HISTORY", "Show recent command history.", "HISTORY", 0),
    E(XA_CMD_SYSTEM, "CLEAR HISTORY", "CLEARHIST", "Clear the in-memory command history.", "CLEARHIST", XA_CMD_CONFIRM),
    E(XA_CMD_SYSTEM, "CLEAR SCREEN", "CLS", "Clear the terminal display and scrollback.", "CLS", 0),
    E(XA_CMD_SYSTEM, "BEEP", "BEEP", "Test the PC speaker.", "BEEP", 0),
    E(XA_CMD_SYSTEM, "ECHO TEXT", "ECHO", "Print a line of text.", "ECHO TEXT", XA_CMD_NEEDS_ARGS),

    E(XA_CMD_FILES, "DIRECTORY", "DIR", "List files and directories in the RAM volume.", "DIR [PATH]", XA_CMD_OPTIONAL_ARGS),
    E(XA_CMD_FILES, "TREE", "TREE", "Display the RAM filesystem tree.", "TREE [PATH]", XA_CMD_OPTIONAL_ARGS),
    E(XA_CMD_FILES, "DISK FREE SPACE", "DF", "Show RAM filesystem capacity and free space.", "DF", 0),
    E(XA_CMD_FILES, "CURRENT DIRECTORY", "PWD", "Print the current working directory.", "PWD", 0),
    E(XA_CMD_FILES, "CHANGE DIRECTORY", "CD", "Change the current RAM filesystem directory.", "CD [PATH]", XA_CMD_OPTIONAL_ARGS),
    E(XA_CMD_FILES, "CREATE DIRECTORY", "MKDIR", "Create a RAM filesystem directory.", "MKDIR NAME", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_FILES, "CREATE FILE", "TOUCH", "Create an empty RAM filesystem file.", "TOUCH NAME", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_FILES, "WRITE FILE", "WRITE", "Create or replace a RAM filesystem file.", "WRITE FILE TEXT", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_FILES, "APPEND FILE", "APPEND", "Append text to a RAM filesystem file.", "APPEND FILE TEXT", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_FILES, "VIEW FILE", "TYPE", "Display a text file (CAT is an alias).", "TYPE FILE", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_FILES, "DELETE FILE", "RM", "Delete a RAM filesystem file (DEL/ERASE aliases).", "RM FILE", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_FILES, "REMOVE DIRECTORY", "RMDIR", "Remove an empty RAM filesystem directory.", "RMDIR DIRECTORY", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_FILES, "OS VOLUME", "OS:", "Switch to the volatile OS: RAM volume.", "OS:", 0),

    E(XA_CMD_STORAGE, "PROBE DEVICES", "DISK PROBE", "Discover ATA and AHCI block devices.", "DISK PROBE", 0),
    E(XA_CMD_STORAGE, "LIST DEVICES", "DISK LIST", "List discovered storage devices.", "DISK LIST", 0),
    E(XA_CMD_STORAGE, "DEVICE INFORMATION", "DISK INFO", "Show capacity and device capabilities.", "DISK INFO DEVICE_NUMBER", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_STORAGE, "DEVICE STATUS", "DISK STATUS", "Show device state and error counters.", "DISK STATUS DEVICE_NUMBER", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_STORAGE, "PARTITION REPORT", "DISK PARTITIONS", "Inspect the selected disk partition table.", "DISK PARTITIONS DEVICE_NUMBER", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_STORAGE, "READ VERIFY", "DISK VERIFY", "Run the supported read-verify operation.", "DISK VERIFY DEVICE_NUMBER", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_STORAGE, "ARM DISK WRITES", "DISK ARM-WRITE", "Request write arming; existing safeguards still apply.", "DISK ARM-WRITE N CONFIRM-WRITES", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "DISARM DISK WRITES", "DISK DISARM-WRITE", "Remove write authorization for a device.", "DISK DISARM-WRITE DEVICE_NUMBER", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_STORAGE, "FDISK MANAGER", "FDISK", "Inspect an MBR disk and browse partition layout.", "FDISK [DISK_NUMBER]", XA_CMD_OPTIONAL_ARGS),
    E(XA_CMD_STORAGE, "INITIALIZE MBR", "FDISK INIT", "Preview MBR initialization; partition entries are changed only after device write authorization and preview confirmation.", "FDISK INIT DISK_NUMBER", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "CREATE PRIMARY PARTITION", "FDISK CREATE", "Preview a 1 MiB-aligned primary MBR partition.", "FDISK CREATE DISK TYPE_HEX SIZE_MIB", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "DELETE PARTITION ENTRY", "FDISK DELETE", "Preview removal of an MBR partition entry; partition data is not erased.", "FDISK DELETE DISK PARTITION_INDEX", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "CHANGE PARTITION TYPE", "FDISK TYPE", "Preview an MBR partition type change.", "FDISK TYPE DISK PARTITION_INDEX TYPE_HEX", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "XAPFS INFORMATION", "PFS INFO", "Show mounted volume and filesystem metadata.", "PFS INFO", 0),
    E(XA_CMD_STORAGE, "XAPFS SPACE", "PFS SPACE", "Show XAPFS capacity and free-space information.", "PFS SPACE", 0),
    E(XA_CMD_STORAGE, "XAPFS CHECK", "PFS CHECK", "Check filesystem structure and checksums.", "PFS CHECK", 0),
    E(XA_CMD_STORAGE, "XAPFS VERIFY", "PFS VERIFY", "Verify a file in the mounted volume.", "PFS VERIFY NAME", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_STORAGE, "FORMAT XAPFS", "PFS FORMAT", "Format a partition; irreversible data loss is possible.", "PFS FORMAT DISK PARTITION FORMAT-XAPFS", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "MOUNT XAPFS", "PFS MOUNT", "Mount an existing XAPFS partition.", "PFS MOUNT DISK PARTITION", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_STORAGE, "UNMOUNT XAPFS", "PFS UNMOUNT", "Synchronize and unmount the current XAPFS volume.", "PFS UNMOUNT", XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "LIST XAPFS FILES", "PFS LS", "List files in the mounted XAPFS volume.", "PFS LS", 0),
    E(XA_CMD_STORAGE, "READ XAPFS FILE", "PFS CAT", "Read a file from the mounted XAPFS volume.", "PFS CAT NAME", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_STORAGE, "WRITE XAPFS FILE", "PFS WRITE", "Write a file after the storage handler preview.", "PFS WRITE NAME TEXT", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "DELETE XAPFS FILE", "PFS RM", "Delete a file from the mounted XAPFS volume.", "PFS RM NAME", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "RENAME XAPFS FILE", "PFS RENAME", "Rename a file in the mounted XAPFS volume.", "PFS RENAME OLD_NAME NEW_NAME", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "RECOVER XAPFS", "PFS RECOVER CONFIRM", "Acknowledge a successful full recovery check.", "PFS RECOVER CONFIRM", XA_CMD_CONFIRM),
    E(XA_CMD_STORAGE, "INSTALL XA-PAC", "PFS INSTALL PACMAN", "Install the bundled XA-PAC app to XAPFS.", "PFS INSTALL PACMAN", XA_CMD_CONFIRM),

    E(XA_CMD_NETWORK, "NETWORK START", "NET START", "Start an available network interface.", "NET START", XA_CMD_CONFIRM),
    E(XA_CMD_NETWORK, "NETWORK STOP", "NET STOP", "Stop the active network interface.", "NET STOP", XA_CMD_CONFIRM),
    E(XA_CMD_NETWORK, "INTERFACE STATUS", "IFCONFIG", "List current network interfaces and IPv4 state.", "IFCONFIG", 0),
    E(XA_CMD_NETWORK, "CONFIGURE INTERFACE", "IFCONFIG", "Bring ETH0 up/down or assign static IPv4 settings.", "IFCONFIG ETH0 UP|DOWN|INET ADDRESS NETMASK MASK [GATEWAY ADDRESS]", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_NETWORK, "IP ADDRESSES", "IP ADDR", "Show network interface addresses.", "IP ADDR", 0),
    E(XA_CMD_NETWORK, "ROUTING TABLE", "ROUTE", "Show the current IP routing table.", "ROUTE SHOW", 0),
    E(XA_CMD_NETWORK, "ADD ROUTE", "ROUTE ADD", "Add a route to the in-memory routing table.", "ROUTE ADD NETWORK/PREFIX GATEWAY INTERFACE", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_NETWORK, "DELETE ROUTE", "ROUTE DEL", "Remove a route from the in-memory routing table.", "ROUTE DEL NETWORK/PREFIX INTERFACE", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_NETWORK, "PING", "PING", "Send ICMP echo requests to an IPv4 address.", "PING IPV4_ADDRESS", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_NETWORK, "DHCP", "DHCP", "Request or inspect a DHCP lease.", "DHCP [INTERFACE]", XA_CMD_OPTIONAL_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_NETWORK, "DNS LOOKUP", "DNS", "Resolve a hostname using DNS.", "DNS NAME [SERVER_IP]", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_NETWORK, "NAME SERVICE LOOKUP", "NSLOOKUP", "Resolve a hostname (DNS alias).", "NSLOOKUP NAME [SERVER_IP]", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_NETWORK, "HTTP GET", "HTTP GET", "Download an HTTP resource to a mounted volume.", "HTTP GET URL FILE.NAME", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),
    E(XA_CMD_NETWORK, "DOWNLOAD", "DOWNLOAD", "Download a file to a mounted writable XAPFS volume.", "DOWNLOAD URL FILE.NAME", XA_CMD_NEEDS_ARGS | XA_CMD_CONFIRM),

    E(XA_CMD_APPS, "APPLICATION LIST", "APP LIST", "List applications available from XARFS/XAPFS.", "APP LIST", 0),
    E(XA_CMD_APPS, "APPLICATION INFO", "APP INFO", "Inspect an XAE executable and checksum.", "APP INFO FILE.XAE", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_APPS, "RUN APPLICATION", "APP RUN", "Run a bytecode application in the bounded XA-VM.", "APP RUN FILE.XAE", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_APPS, "APPLICATION HISTORY", "APP PS", "Show recent application execution history.", "APP PS", 0),
    E(XA_CMD_APPS, "RUN (SHORT FORM)", "RUN", "Run an XAE application using the short command.", "RUN FILE.XAE", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_APPS, "XAE INFORMATION", "XAEINFO", "Inspect an XAE executable (short form).", "XAEINFO FILE.XAE", XA_CMD_NEEDS_ARGS),
    E(XA_CMD_APPS, "PROCESS HISTORY", "PS", "Show recent XA-VM execution records.", "PS", 0),
    E(XA_CMD_APPS, "XA-PAC GAME", "PACMAN", "Launch XA-PAC if installed on a mounted volume.", "PACMAN", 0),

    E(XA_CMD_HARDWARE, "HARDWARE SUMMARY", "HW", "Inspect detected CPU and hardware information.", "HW", 0),
    E(XA_CMD_HARDWARE, "PCI DEVICES", "PCI", "Enumerate PCI functions and supported devices.", "PCI", 0),
    E(XA_CMD_HARDWARE, "FIRMWARE TABLES", "FWINFO", "Inspect SMBIOS and ACPI firmware information.", "FWINFO", 0),

    E(XA_CMD_POWER, "SHUT DOWN", "SHUTDOWN", "Halt XA-DOS. Save your work before continuing.", "SHUTDOWN", XA_CMD_CONFIRM),
    E(XA_CMD_POWER, "REBOOT", "REBOOT", "Restart XA-DOS immediately.", "REBOOT", XA_CMD_CONFIRM)
};

static const char *const command_names[] = {
    "HELP", "?", "VER", "VERSION", "ECHO", "CLS", "CLEAR", "MEM", "MEMMAP", "HW",
    "BEEP", "PCI", "DIR", "LS", "CD", "PWD", "MKDIR", "TOUCH", "WRITE", "APPEND",
    "CAT", "TYPE", "RM", "DEL", "ERASE", "RMDIR", "TREE", "DF", "HEAP",
    "VMSTAT", "SYSINFO", "DIAG", "MENU", "DESKTOP", "APP", "APPS", "RUN", "XAEINFO", "PS", "HISTORY", "CLEARHIST", "SHUTDOWN",
    "POWEROFF", "REBOOT", "RESTART", "OS:", "FWINFO", "DISK", "PFS", "NET", "IFCONFIG", "IP", "ROUTE", "PING", "DHCP", "DNS", "NSLOOKUP", "HTTP", "DOWNLOAD", "PACMAN"
};

size_t xa_command_entry_count(void) {
    return sizeof(entries) / sizeof(entries[0]);
}

const xa_command_entry_t *xa_command_entry_at(size_t index) {
    return index < xa_command_entry_count() ? &entries[index] : 0;
}

size_t xa_command_category_count(void) {
    return XA_CMD_CATEGORY_COUNT;
}

const char *xa_command_category_name(size_t category) {
    return category < XA_CMD_CATEGORY_COUNT ? category_names[category] : "";
}

size_t xa_command_category_entry_count(size_t category) {
    size_t count = 0u;
    if (category >= XA_CMD_CATEGORY_COUNT) return 0u;
    for (size_t i = 0u; i < xa_command_entry_count(); ++i) {
        if ((size_t)entries[i].category == category) ++count;
    }
    return count;
}

const xa_command_entry_t *xa_command_category_entry(size_t category, size_t item) {
    if (category >= XA_CMD_CATEGORY_COUNT) return 0;
    for (size_t i = 0u; i < xa_command_entry_count(); ++i) {
        if ((size_t)entries[i].category == category) {
            if (item == 0u) return &entries[i];
            --item;
        }
    }
    return 0;
}

size_t xa_command_name_count(void) {
    return sizeof(command_names) / sizeof(command_names[0]);
}

const char *xa_command_name_at(size_t index) {
    return index < xa_command_name_count() ? command_names[index] : 0;
}
