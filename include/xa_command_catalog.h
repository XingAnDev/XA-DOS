#ifndef XA_COMMAND_CATALOG_H
#define XA_COMMAND_CATALOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    XA_CMD_SYSTEM = 0,
    XA_CMD_FILES,
    XA_CMD_STORAGE,
    XA_CMD_NETWORK,
    XA_CMD_APPS,
    XA_CMD_HARDWARE,
    XA_CMD_POWER,
    XA_CMD_CATEGORY_COUNT
} xa_command_category_t;

enum {
    XA_CMD_NEEDS_ARGS = 1u << 0,
    XA_CMD_OPTIONAL_ARGS = 1u << 1,
    XA_CMD_CONFIRM = 1u << 2
};

typedef struct {
    const char *label;
    const char *command;
    const char *description;
    const char *usage;
    xa_command_category_t category;
    uint8_t flags;
} xa_command_entry_t;

size_t xa_command_entry_count(void);
const xa_command_entry_t *xa_command_entry_at(size_t index);
size_t xa_command_category_count(void);
const char *xa_command_category_name(size_t category);
size_t xa_command_category_entry_count(size_t category);
const xa_command_entry_t *xa_command_category_entry(size_t category, size_t item);

/* Shared command/alias source for Shell command-position completion. */
size_t xa_command_name_count(void);
const char *xa_command_name_at(size_t index);

#endif
