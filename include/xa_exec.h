#ifndef XA_EXEC_H
#define XA_EXEC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_XAE_MAGIC "XAE1"
#define XA_XAE_VERSION 1u
#define XA_XAE_TARGET_X86_64 0x8664u
#define XA_XAE_FLAG_VM_BYTECODE 0x00000001u
#define XA_XAE_MAX_IMAGE 16384u
#define XA_XAE_V1_MAX_IMAGE 4096u

typedef struct __attribute__((packed)) {
    uint8_t magic[4];
    uint16_t version;
    uint16_t target;
    uint32_t header_size;
    uint32_t flags;
    uint32_t code_size;
    uint32_t data_size;
    uint32_t entry_offset;
    uint32_t checksum;
    uint32_t memory_size;
} xa_xae_v2_header_t;

/* XAE v1 is a bounded bytecode executable for the XA-VM on x86-64 hosts. */
typedef struct __attribute__((packed)) {
    uint8_t magic[4];
    uint16_t version;
    uint16_t target;
    uint32_t header_size;
    uint32_t flags;
    uint32_t code_size;
    uint32_t data_size;
    uint32_t entry_offset;
    uint32_t checksum;
} xa_xae_header_t;

typedef enum {
    XA_PROC_EMPTY = 0,
    XA_PROC_RUNNING,
    XA_PROC_EXITED,
    XA_PROC_FAULTED
} xa_process_state_t;

void xa_exec_init(void);
bool xa_exec_run(const char *path);
void xa_exec_print_processes(void);
void xa_exec_print_apps(void);
void xa_exec_print_info(const char *path);
bool xa_exec_install_pacman(void);

#endif
