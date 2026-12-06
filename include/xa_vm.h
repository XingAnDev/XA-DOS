#ifndef XA_VM_H
#define XA_VM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_VM_V2_MAX_MEMORY 8192u
#define XA_VM_V2_MAX_STEPS_PER_SLICE 100000u
#define XA_VM_V2_MAX_YIELD_MS 1000u
#define XA_VM_KEY_UP 0x100u
#define XA_VM_KEY_DOWN 0x101u
#define XA_VM_KEY_LEFT 0x102u
#define XA_VM_KEY_RIGHT 0x103u

typedef struct {
    void *context;
    int (*key_poll)(void *context);
    uint64_t (*time_ms)(void *context);
    void (*yield_ms)(void *context, uint32_t milliseconds);
    void (*clear)(void *context);
    void (*locate)(void *context, uint32_t column, uint32_t row);
    void (*put_char)(void *context, char value);
    void (*set_color)(void *context, uint8_t foreground, uint8_t background);
    void (*print_u64)(void *context, uint64_t value);
    void (*print_data)(void *context, const uint8_t *data, size_t length);
} xa_vm_host_t;

typedef enum {
    XA_VM_OK = 0,
    XA_VM_FAULT_BAD_OPCODE,
    XA_VM_FAULT_TRUNCATED,
    XA_VM_FAULT_BAD_REGISTER,
    XA_VM_FAULT_BAD_BRANCH,
    XA_VM_FAULT_MEMORY_BOUNDS,
    XA_VM_FAULT_STACK,
    XA_VM_FAULT_INSTRUCTION_BUDGET,
    XA_VM_FAULT_BAD_HOST
} xa_vm_result_t;

xa_vm_result_t xa_vm_execute_v2(const uint8_t *code, uint32_t code_size,
                                uint8_t *memory, uint32_t memory_size,
                                uint32_t entry_offset, const xa_vm_host_t *host,
                                uint8_t *exit_code, uint64_t *steps_out);

#endif
