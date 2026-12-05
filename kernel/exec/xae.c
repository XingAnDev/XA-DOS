#include "xa.h"
#include "xa_exec.h"
#include "xa_fs.h"
#include "xa_memory.h"

#include <stddef.h>

#define XAE_OP_HALT       0x00u
#define XAE_OP_PRINT      0x01u
#define XAE_OP_PRINT_INT  0x02u
#define XAE_OP_NEWLINE    0x03u
#define XAE_OP_MOV_IMM64  0x10u
#define XAE_OP_ADD_IMM64  0x11u
#define XAE_OP_SUB_IMM64  0x12u
#define XAE_OP_JMP        0x20u
#define XAE_OP_JNZ        0x21u
#define XAE_OP_EXIT       0xFFu
#define XAE_MAX_STEPS     100000u
#define XAE_PROCESS_HISTORY 8u

static const uint8_t demo_image[] = {
#include "xae_demo.inc"
};

static const uint8_t myapp_image[] = {
#include "myapp.inc"
};

/* Silver Wolf application */
static const uint8_t sw_image[] = {
#include "sw.inc"
};

typedef struct {
    uint32_t pid;
    xa_process_state_t state;
    uint8_t exit_code;
    uint64_t instruction_count;
    char name[XA_FS_PATH_MAX];
} xa_process_record_t;

static xa_process_record_t process_history[XAE_PROCESS_HISTORY];
static uint32_t next_pid = 1u;
static uint32_t history_cursor;
static uint32_t history_count;

static uint16_t read_u16(const uint8_t *bytes) {
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint64_t read_u64(const uint8_t *bytes) {
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value |= (uint64_t)bytes[i] << (i * 8u);
    return value;
}

static uint32_t fnv1a(const uint8_t *bytes, size_t length) {
    uint32_t value = 2166136261u;
    for (size_t i = 0; i < length; ++i) value = (value ^ bytes[i]) * 16777619u;
    return value;
}

static bool validate_image(const uint8_t *image, size_t image_size,
                           const xa_xae_header_t **header_out) {
    if (image == NULL || image_size < sizeof(xa_xae_header_t) ||
        image_size > XA_XAE_MAX_IMAGE) return false;
    const xa_xae_header_t *header = (const xa_xae_header_t *)image;
    if (header->magic[0] != 'X' || header->magic[1] != 'A' ||
        header->magic[2] != 'E' || header->magic[3] != '1' ||
        header->version != XA_XAE_VERSION || header->target != XA_XAE_TARGET_X86_64 ||
        header->header_size != sizeof(xa_xae_header_t) ||
        header->flags != XA_XAE_FLAG_VM_BYTECODE || header->code_size == 0 ||
        header->entry_offset >= header->code_size) return false;

    size_t payload_size = (size_t)header->code_size + (size_t)header->data_size;
    if (payload_size > image_size - sizeof(xa_xae_header_t) ||
        sizeof(xa_xae_header_t) + payload_size != image_size) return false;
    uint32_t checksum = fnv1a(image + sizeof(xa_xae_header_t), payload_size);
    if (checksum != header->checksum) return false;
    if (header_out != NULL) *header_out = header;
    return true;
}

static bool execute_bytecode(const uint8_t *code, uint32_t code_size,
                             const uint8_t *data, uint32_t data_size,
                             uint32_t entry, uint8_t *exit_code,
                             uint64_t *steps_out) {
    uint64_t registers[8] = {0};
    uint32_t pc = entry;
    uint64_t steps = 0;

    while (pc < code_size && steps < XAE_MAX_STEPS) {
        uint8_t opcode = code[pc++];
        ++steps;
        switch (opcode) {
            case XAE_OP_HALT:
                *exit_code = 0;
                *steps_out = steps;
                return true;

            case XAE_OP_PRINT: {
                if (pc > code_size || code_size - pc < 4u) goto fault;
                uint16_t offset = read_u16(&code[pc]);
                uint16_t length = read_u16(&code[pc + 2u]);
                pc += 4u;
                if ((uint32_t)offset > data_size || (uint32_t)length > data_size - offset) goto fault;
                for (uint32_t i = 0; i < length; ++i) {
                    uint8_t c = data[offset + i];
                    if (c == '\n' || c == '\r' || c == '\t' || (c >= 32u && c <= 126u)) {
                        terminal_putc((char)c);
                    } else {
                        terminal_putc('?');
                    }
                }
                break;
            }

            case XAE_OP_PRINT_INT: {
                if (pc >= code_size) goto fault;
                uint8_t reg = code[pc++];
                if (reg >= 8u) goto fault;
                terminal_write_u64(registers[reg]);
                break;
            }

            case XAE_OP_NEWLINE:
                terminal_newline();
                break;

            case XAE_OP_MOV_IMM64:
            case XAE_OP_ADD_IMM64:
            case XAE_OP_SUB_IMM64: {
                if (pc > code_size || code_size - pc < 9u) goto fault;
                uint8_t reg = code[pc++];
                if (reg >= 8u) goto fault;
                uint64_t immediate = read_u64(&code[pc]);
                pc += 8u;
                if (opcode == XAE_OP_MOV_IMM64) registers[reg] = immediate;
                else if (opcode == XAE_OP_ADD_IMM64) registers[reg] += immediate;
                else registers[reg] -= immediate;
                break;
            }

            case XAE_OP_JMP: {
                if (pc > code_size || code_size - pc < 2u) goto fault;
                int16_t relative = (int16_t)read_u16(&code[pc]);
                pc += 2u;
                int64_t target = (int64_t)pc + relative;
                if (target < 0 || (uint64_t)target >= code_size) goto fault;
                pc = (uint32_t)target;
                break;
            }

            case XAE_OP_JNZ: {
                if (pc > code_size || code_size - pc < 3u) goto fault;
                uint8_t reg = code[pc++];
                int16_t relative = (int16_t)read_u16(&code[pc]);
                pc += 2u;
                if (reg >= 8u) goto fault;
                if (registers[reg] != 0) {
                    int64_t target = (int64_t)pc + relative;
                    if (target < 0 || (uint64_t)target >= code_size) goto fault;
                    pc = (uint32_t)target;
                }
                break;
            }

            case XAE_OP_EXIT:
                if (pc >= code_size) goto fault;
                *exit_code = code[pc++];
                *steps_out = steps;
                return true;

            default:
                goto fault;
        }
    }

fault:
    *steps_out = steps;
    return false;
}

static xa_process_record_t *begin_process(const char *path) {
    xa_process_record_t *record = &process_history[history_cursor];
    history_cursor = (history_cursor + 1u) % XAE_PROCESS_HISTORY;
    if (history_count < XAE_PROCESS_HISTORY) ++history_count;
    record->pid = next_pid++;
    if (next_pid == 0) next_pid = 1u;
    record->state = XA_PROC_RUNNING;
    record->exit_code = 0;
    record->instruction_count = 0;
    size_t i = 0;
    while (path != NULL && path[i] != '\0' && i + 1u < sizeof(record->name)) {
        record->name[i] = path[i]; ++i;
    }
    record->name[i] = '\0';
    return record;
}

void xa_exec_init(void) {
    for (unsigned i = 0; i < XAE_PROCESS_HISTORY; ++i) {
        process_history[i].pid = 0;
        process_history[i].state = XA_PROC_EMPTY;
    }

    history_cursor = 0;
    history_count = 0;
    next_pid = 1u;

    /* Original demo */
    (void)xa_fs_write_bytes(
        "HELLO.XAE", demo_image, sizeof(demo_image)
    );

    /* My application */
    (void)xa_fs_write_bytes(
        "MYAPP.XAE", myapp_image, sizeof(myapp_image)
    );

    /* Silver Wolf application */
    (void)xa_fs_write_bytes(
        "SW.XAE", sw_image, sizeof(sw_image)
    );
}
bool xa_exec_run(const char *path) {
    if (path == NULL || *path == '\0') {
        terminal_write("USAGE: RUN PROGRAM.XAE\n");
        return false;
    }

    uint8_t *image = (uint8_t *)kmalloc(XA_XAE_MAX_IMAGE);
    if (image == NULL) {
        terminal_write("XAE: OUT OF MEMORY.\n");
        return false;
    }
    size_t image_size = 0;
    xa_fs_result_t read_status = xa_fs_read_bytes(path, image, XA_XAE_MAX_IMAGE, &image_size);
    if (read_status != XA_FS_OK) {
        (void)kfree(image);
        terminal_write("XAE: CANNOT READ EXECUTABLE.\n");
        return false;
    }

    const xa_xae_header_t *header = NULL;
    if (!validate_image(image, image_size, &header)) {
        (void)kfree(image);
        terminal_write("XAE: INVALID HEADER, TARGET, SIZE OR CHECKSUM.\n");
        return false;
    }

    xa_process_record_t *process = begin_process(path);
    terminal_write("XAE LOADER: ");
    terminal_write(path);
    terminal_write("\n");
    terminal_write("PID: ");
    terminal_write_u64(process->pid);
    terminal_write("  ENTRY: ");
    terminal_write_u64(header->entry_offset);
    terminal_newline();

    const uint8_t *code = image + header->header_size;
    const uint8_t *data = code + header->code_size;
    bool executed = execute_bytecode(code, header->code_size, data, header->data_size,
                                     header->entry_offset, &process->exit_code,
                                     &process->instruction_count);
    process->state = executed ? XA_PROC_EXITED : XA_PROC_FAULTED;
    (void)kfree(image);

    terminal_write("\nXAE PROCESS ");
    terminal_write(executed ? "EXITED" : "FAULTED");
    terminal_write("  CODE: ");
    terminal_write_u64(process->exit_code);
    terminal_write("  INSTRUCTIONS: ");
    terminal_write_u64(process->instruction_count);
    terminal_newline();
    return executed;
}

void xa_exec_print_processes(void) {
    terminal_write("XAE PROCESS HISTORY (MOST RECENT FIRST)\n");
    terminal_write("PID   STATE     EXIT  STEPS      IMAGE\n");
    for (uint32_t n = 0; n < history_count; ++n) {
        uint32_t index = (history_cursor + XAE_PROCESS_HISTORY - 1u - n) % XAE_PROCESS_HISTORY;
        const xa_process_record_t *record = &process_history[index];
        terminal_write_u64(record->pid);
        terminal_write("  ");
        if (record->state == XA_PROC_EXITED) terminal_write("EXITED   ");
        else if (record->state == XA_PROC_FAULTED) terminal_write("FAULTED  ");
        else if (record->state == XA_PROC_RUNNING) terminal_write("RUNNING  ");
        else terminal_write("EMPTY    ");
        terminal_write_u64(record->exit_code);
        terminal_write("     ");
        terminal_write_u64(record->instruction_count);
        terminal_write("  ");
        terminal_write(record->name);
        terminal_newline();
    }
}

void xa_exec_print_info(const char *path) {
    uint8_t image[XA_XAE_MAX_IMAGE];
    size_t image_size = 0;
    if (xa_fs_read_bytes(path, image, sizeof(image), &image_size) != XA_FS_OK) {
        terminal_write("XAEINFO: FILE NOT FOUND OR NOT READABLE.\n");
        return;
    }
    const xa_xae_header_t *header = NULL;
    if (!validate_image(image, image_size, &header)) {
        terminal_write("XAEINFO: INVALID XAE IMAGE.\n");
        return;
    }
    terminal_write("XAE EXECUTABLE\n");
    terminal_write("--------------\n");
    terminal_write("FORMAT VERSION: "); terminal_write_u64(header->version); terminal_newline();
    terminal_write("TARGET: X86-64 / XA-VM BYTECODE\n");
    terminal_write("CODE SIZE: "); terminal_write_u64(header->code_size); terminal_write(" BYTES\n");
    terminal_write("DATA SIZE: "); terminal_write_u64(header->data_size); terminal_write(" BYTES\n");
    terminal_write("ENTRY OFFSET: "); terminal_write_u64(header->entry_offset); terminal_newline();
    terminal_write("CHECKSUM: VALID\n");
}
