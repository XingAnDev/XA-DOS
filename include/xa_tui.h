#ifndef XA_TUI_H
#define XA_TUI_H

#include <stddef.h>

typedef enum {
    XA_TUI_EXIT = 0,
    XA_TUI_EXECUTE = 1
} xa_tui_action_t;

/* Returns a Shell command line in command_out when XA_TUI_EXECUTE is returned. */
xa_tui_action_t xa_tui_run(char *command_out, size_t command_capacity);

#endif
