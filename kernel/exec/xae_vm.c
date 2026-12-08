#include "xa_vm.h"

#define OP_HALT       0x00u
#define OP_PRINT      0x01u
#define OP_PRINTI     0x02u
#define OP_NEWLINE    0x03u
#define OP_CLS        0x04u
#define OP_LOCATE     0x05u
#define OP_PUTCHAR    0x06u
#define OP_KEYPOLL    0x07u
#define OP_TIME       0x08u
#define OP_YIELD      0x09u
#define OP_MOV        0x10u
#define OP_ADD        0x11u
#define OP_SUB        0x12u
#define OP_CMP        0x13u
#define OP_CMPI       0x14u
#define OP_MUL        0x15u
#define OP_ADDR       0x16u
#define OP_SUBR       0x17u
#define OP_MOVR       0x18u
#define OP_JMP        0x20u
#define OP_JNZ        0x21u
#define OP_JE         0x22u
#define OP_JNE        0x23u
#define OP_CALL       0x24u
#define OP_RET        0x25u
#define OP_JLT        0x26u
#define OP_JGT        0x27u
#define OP_LOAD8      0x30u
#define OP_STORE8     0x31u
#define OP_LOAD8I     0x32u
#define OP_STORE8I    0x33u
#define OP_COLOR      0x40u
#define OP_EXIT       0xFFu
#define VM_STACK_DEPTH 64u

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint64_t rd64(const uint8_t *p) {
    uint64_t v = 0u;
    for (unsigned i = 0; i < 8u; ++i) v |= (uint64_t)p[i] << (i * 8u);
    return v;
}
static bool need(uint32_t pc, uint32_t size, uint32_t code_size) {
    return pc <= code_size && size <= code_size - pc;
}
static bool reg_ok(uint8_t r) { return r < 8u; }
static bool branch_target(uint32_t next_pc, int16_t rel, uint32_t code_size, uint32_t *out) {
    int64_t target = (int64_t)next_pc + (int64_t)rel;
    if (target < 0 || (uint64_t)target >= code_size) return false;
    *out = (uint32_t)target;
    return true;
}

xa_vm_result_t xa_vm_execute_v2(const uint8_t *code, uint32_t code_size,
                                uint8_t *memory, uint32_t memory_size,
                                uint32_t entry_offset, const xa_vm_host_t *host,
                                uint8_t *exit_code, uint64_t *steps_out) {
    if (code == NULL || memory == NULL || host == NULL || exit_code == NULL ||
        code_size == 0u || entry_offset >= code_size ||
        memory_size == 0u || memory_size > XA_VM_V2_MAX_MEMORY) return XA_VM_FAULT_BAD_HOST;
    uint64_t r[8] = {0u};
    uint32_t calls[VM_STACK_DEPTH];
    uint32_t call_depth = 0u;
    uint32_t pc = entry_offset;
    int compare = 0;
    uint64_t total_steps = 0u;
    uint32_t slice_steps = 0u;
    for (;;) {
        if (pc >= code_size) { if (steps_out) *steps_out = total_steps; return XA_VM_FAULT_TRUNCATED; }
        if (slice_steps >= XA_VM_V2_MAX_STEPS_PER_SLICE) {
            if (steps_out) *steps_out = total_steps;
            return XA_VM_FAULT_INSTRUCTION_BUDGET;
        }
        uint8_t op = code[pc++];
        ++slice_steps;
        if (total_steps != UINT64_MAX) ++total_steps;
        uint32_t target;
        uint8_t a, b;
        switch (op) {
            case OP_HALT: *exit_code = 0u; if (steps_out) *steps_out = total_steps; return XA_VM_OK;
            case OP_PRINT: {
                if (!need(pc, 4u, code_size)) goto truncated;
                uint16_t off = rd16(code + pc), len = rd16(code + pc + 2u); pc += 4u;
                if ((uint32_t)off > memory_size || (uint32_t)len > memory_size - (uint32_t)off) goto memory_fault;
                if (host->print_data == NULL) goto host_fault;
                host->print_data(host->context, memory + off, len);
                break;
            }
            case OP_PRINTI:
                if (!need(pc, 1u, code_size)) goto truncated;
                a = code[pc++]; if (!reg_ok(a)) goto register_fault;
                if (host->print_u64 == NULL) goto host_fault;
                host->print_u64(host->context, r[a]); break;
            case OP_NEWLINE:
                if (host->put_char == NULL) goto host_fault;
                host->put_char(host->context, '\n'); break;
            case OP_CLS:
                if (host->clear == NULL) goto host_fault;
                host->clear(host->context); break;
            case OP_LOCATE:
                if (!need(pc, 2u, code_size)) goto truncated;
                a = code[pc++]; b = code[pc++];
                if (!reg_ok(a) || !reg_ok(b)) goto register_fault;
                if (host->locate == NULL) goto host_fault;
                host->locate(host->context, (uint32_t)(r[a] > UINT32_MAX ? UINT32_MAX : r[a]),
                             (uint32_t)(r[b] > UINT32_MAX ? UINT32_MAX : r[b])); break;
            case OP_PUTCHAR:
                if (!need(pc, 1u, code_size)) goto truncated;
                a = code[pc++]; if (!reg_ok(a) || host->put_char == NULL) goto register_or_host_fault;
                host->put_char(host->context, (r[a] >= 32u && r[a] <= 126u) ? (char)r[a] : '?'); break;
            case OP_KEYPOLL: {
                if (!need(pc, 1u, code_size)) goto truncated;
                a = code[pc++]; if (!reg_ok(a) || host->key_poll == NULL) goto register_or_host_fault;
                int key = host->key_poll(host->context);
                r[a] = key < 0 ? 0u : (uint64_t)(unsigned)key; break;
            }
            case OP_TIME:
                if (!need(pc, 1u, code_size)) goto truncated;
                a = code[pc++]; if (!reg_ok(a) || host->time_ms == NULL) goto register_or_host_fault;
                r[a] = host->time_ms(host->context); break;
            case OP_YIELD: {
                if (!need(pc, 2u, code_size)) goto truncated;
                uint16_t ms = rd16(code + pc); pc += 2u;
                if (ms > XA_VM_V2_MAX_YIELD_MS || host->yield_ms == NULL) goto host_fault;
                host->yield_ms(host->context, ms);
                slice_steps = 0u;
                break;
            }
            case OP_MOV: case OP_ADD: case OP_SUB: case OP_MUL: {
                if (!need(pc, 9u, code_size)) goto truncated;
                a = code[pc++]; if (!reg_ok(a)) goto register_fault;
                uint64_t v = rd64(code + pc); pc += 8u;
                if (op == OP_MOV) r[a] = v;
                else if (op == OP_ADD) r[a] += v;
                else if (op == OP_SUB) r[a] -= v;
                else r[a] *= v;
                break;
            }
            case OP_ADDR: case OP_SUBR: case OP_CMP: case OP_MOVR: {
                if (!need(pc, 2u, code_size)) goto truncated;
                a = code[pc++]; b = code[pc++];
                if (!reg_ok(a) || !reg_ok(b)) goto register_fault;
                if (op == OP_ADDR) r[a] += r[b];
                else if (op == OP_SUBR) r[a] -= r[b];
                else if (op == OP_MOVR) r[a] = r[b];
                else compare = (r[a] < r[b]) ? -1 : ((r[a] > r[b]) ? 1 : 0);
                break;
            }
            case OP_CMPI:
                if (!need(pc, 9u, code_size)) goto truncated;
                a = code[pc++]; if (!reg_ok(a)) goto register_fault;
                do { uint64_t v = rd64(code + pc); compare = (r[a] < v) ? -1 : ((r[a] > v) ? 1 : 0); pc += 8u; } while (0); break;
            case OP_JMP: case OP_JE: case OP_JNE: case OP_CALL: case OP_JLT: case OP_JGT: {
                if (!need(pc, 2u, code_size)) goto truncated;
                int16_t rel = (int16_t)rd16(code + pc); pc += 2u;
                bool take = op == OP_JMP || (op == OP_JE && compare == 0) || (op == OP_JNE && compare != 0) || (op == OP_JLT && compare < 0) || (op == OP_JGT && compare > 0) || op == OP_CALL;
                if (take) {
                    if (!branch_target(pc, rel, code_size, &target)) goto branch_fault;
                    if (op == OP_CALL) {
                        if (call_depth >= VM_STACK_DEPTH) goto stack_fault;
                        calls[call_depth++] = pc;
                    }
                    pc = target;
                }
                break;
            }
            case OP_JNZ:
                if (!need(pc, 3u, code_size)) goto truncated;
                a = code[pc++]; if (!reg_ok(a)) goto register_fault;
                { int16_t rel = (int16_t)rd16(code + pc); pc += 2u;
                  if (r[a] != 0u) { if (!branch_target(pc, rel, code_size, &target)) goto branch_fault; pc = target; } }
                break;
            case OP_RET:
                if (call_depth == 0u) goto stack_fault;
                pc = calls[--call_depth]; break;
            case OP_LOAD8:
                if (!need(pc, 2u, code_size)) goto truncated;
                a = code[pc++]; b = code[pc++];
                if (!reg_ok(a) || !reg_ok(b)) goto register_fault;
                if (r[b] >= memory_size) goto memory_fault;
                r[a] = memory[(uint32_t)r[b]]; break;
            case OP_STORE8:
                if (!need(pc, 2u, code_size)) goto truncated;
                a = code[pc++]; b = code[pc++];
                if (!reg_ok(a) || !reg_ok(b)) goto register_fault;
                if (r[a] >= memory_size) goto memory_fault;
                memory[(uint32_t)r[a]] = (uint8_t)r[b]; break;
            case OP_LOAD8I:
                if (!need(pc, 3u, code_size)) goto truncated;
                a = code[pc++]; if (!reg_ok(a)) goto register_fault;
                { uint16_t off = rd16(code + pc); pc += 2u; if (off >= memory_size) goto memory_fault; r[a] = memory[off]; }
                break;
            case OP_STORE8I:
                if (!need(pc, 3u, code_size)) goto truncated;
                { uint16_t off = rd16(code + pc); pc += 2u; b = code[pc++];
                  if (!reg_ok(b)) goto register_fault; if (off >= memory_size) goto memory_fault; memory[off] = (uint8_t)r[b]; }
                break;
            case OP_COLOR:
                if (!need(pc, 2u, code_size)) goto truncated;
                a = code[pc++]; b = code[pc++];
                if (host->set_color == NULL) goto host_fault;
                host->set_color(host->context, a & 15u, b & 15u); break;
            case OP_EXIT:
                if (!need(pc, 1u, code_size)) goto truncated;
                *exit_code = code[pc++]; if (steps_out) *steps_out = total_steps; return XA_VM_OK;
            default: if (steps_out) *steps_out = total_steps; return XA_VM_FAULT_BAD_OPCODE;
        }
    }
truncated: if (steps_out) *steps_out = total_steps; return XA_VM_FAULT_TRUNCATED;
register_fault: if (steps_out) *steps_out = total_steps; return XA_VM_FAULT_BAD_REGISTER;
register_or_host_fault: if (steps_out) *steps_out = total_steps; return host->key_poll == NULL || host->put_char == NULL || host->time_ms == NULL ? XA_VM_FAULT_BAD_HOST : XA_VM_FAULT_BAD_REGISTER;
memory_fault: if (steps_out) *steps_out = total_steps; return XA_VM_FAULT_MEMORY_BOUNDS;
branch_fault: if (steps_out) *steps_out = total_steps; return XA_VM_FAULT_BAD_BRANCH;
stack_fault: if (steps_out) *steps_out = total_steps; return XA_VM_FAULT_STACK;
host_fault: if (steps_out) *steps_out = total_steps; return XA_VM_FAULT_BAD_HOST;
}
