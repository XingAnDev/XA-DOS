#ifndef XA_SHELL_CMD_H
#define XA_SHELL_CMD_H

#include <stdbool.h>

bool xa_shell_storage_command(const char *command, char *arguments);
bool xa_shell_network_command(const char *command, char *arguments);

#endif
