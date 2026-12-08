#include "xa.h"
#include "xa_exec.h"
#include "xa_fs.h"
#include "xa_memory.h"
#include "xa_storage_service.h"
#include "xa_vm.h"

#include <stddef.h>

#define XAE1_OP_HALT       0x00u
#define XAE1_OP_PRINT      0x01u
#define XAE1_OP_PRINT_INT  0x02u
#define XAE1_OP_NEWLINE    0x03u
#define XAE1_OP_MOV_IMM64  0x10u
#define XAE1_OP_ADD_IMM64  0x11u
#define XAE1_OP_SUB_IMM64  0x12u
#define XAE1_OP_JMP        0x20u
#define XAE1_OP_JNZ        0x21u
#define XAE1_OP_EXIT       0xFFu
#define XAE1_MAX_STEPS     100000u
#define XAE_PROCESS_HISTORY 8u

static const uint8_t demo_image[] = {
#include "xae_demo.inc"
};
static const uint8_t pacman_image[] = {
#include "pacman.inc"
};

typedef struct {
    uint32_t pid;
    xa_process_state_t state;
    uint8_t exit_code;
    uint64_t instruction_count;
    char name[XA_FS_PATH_MAX];
} xa_process_record_t;

static xa_process_record_t process_history[XAE_PROCESS_HISTORY];
static uint32_t next_pid = 1u, history_cursor, history_count;
static uint8_t xae_info_image[XA_XAE_MAX_IMAGE];

static uint16_t read_u16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static uint64_t read_u64(const uint8_t *p) { uint64_t v=0u; for(unsigned i=0;i<8u;++i)v|=(uint64_t)p[i]<<(i*8u); return v; }
static uint32_t fnv1a(const uint8_t *p,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;++i)h=(h^p[i])*16777619u;return h;}
static bool bytes_equal(const uint8_t *a,const char *b,size_t n){for(size_t i=0;i<n;++i)if(a[i]!=(uint8_t)b[i])return false;return true;}

static bool validate_v1(const uint8_t *image,size_t size,const xa_xae_header_t **out){
    if(image==NULL||size<sizeof(xa_xae_header_t)||size>XA_XAE_V1_MAX_IMAGE)return false;
    const xa_xae_header_t *h=(const xa_xae_header_t *)image;
    if(!bytes_equal(h->magic,"XAE1",4u)||h->version!=1u||h->target!=XA_XAE_TARGET_X86_64||
       h->header_size!=sizeof(*h)||h->flags!=XA_XAE_FLAG_VM_BYTECODE||h->code_size==0u||h->entry_offset>=h->code_size)return false;
    size_t payload=(size_t)h->code_size+(size_t)h->data_size;
    if(payload>size-sizeof(*h)||sizeof(*h)+payload!=size)return false;
    if(fnv1a(image+sizeof(*h),payload)!=h->checksum)return false;
    if(out)*out=h; return true;
}
static bool validate_v2(const uint8_t *image,size_t size,const xa_xae_v2_header_t **out){
    if(image==NULL||size<sizeof(xa_xae_v2_header_t)||size>XA_XAE_MAX_IMAGE)return false;
    const xa_xae_v2_header_t *h=(const xa_xae_v2_header_t *)image;
    if(!bytes_equal(h->magic,"XAE2",4u)||h->version!=2u||h->target!=XA_XAE_TARGET_X86_64||
       h->header_size!=sizeof(*h)||h->flags!=3u||h->code_size==0u||h->entry_offset>=h->code_size||
       h->memory_size==0u||h->memory_size>XA_VM_V2_MAX_MEMORY||h->data_size>h->memory_size)return false;
    size_t payload=(size_t)h->code_size+(size_t)h->data_size;
    if(payload>size-sizeof(*h)||sizeof(*h)+payload!=size)return false;
    if(fnv1a(image+sizeof(*h),payload)!=h->checksum)return false;
    if(out)*out=h; return true;
}

static bool execute_v1(const uint8_t *code,uint32_t code_size,const uint8_t *data,uint32_t data_size,
                       uint32_t entry,uint8_t *exit_code,uint64_t *steps_out){
    uint64_t r[8]={0u};uint32_t pc=entry;uint64_t steps=0u;
    while(pc<code_size&&steps<XAE1_MAX_STEPS){uint8_t op=code[pc++];++steps;
        switch(op){
            case XAE1_OP_HALT:*exit_code=0u;*steps_out=steps;return true;
            case XAE1_OP_PRINT:{if(pc>code_size||code_size-pc<4u)goto fault;uint16_t off=read_u16(code+pc),len=read_u16(code+pc+2u);pc+=4u;if((uint32_t)off>data_size||(uint32_t)len>data_size-off)goto fault;for(uint32_t i=0;i<len;++i){uint8_t c=data[off+i];terminal_putc((c=='\n'||c=='\r'||c=='\t'||(c>=32u&&c<=126u))?(char)c:'?');}break;}
            case XAE1_OP_PRINT_INT:if(pc>=code_size)goto fault;{uint8_t a=code[pc++];if(a>=8u)goto fault;terminal_write_u64(r[a]);}break;
            case XAE1_OP_NEWLINE:terminal_newline();break;
            case XAE1_OP_MOV_IMM64:case XAE1_OP_ADD_IMM64:case XAE1_OP_SUB_IMM64:{if(pc>code_size||code_size-pc<9u)goto fault;uint8_t a=code[pc++];if(a>=8u)goto fault;uint64_t v=read_u64(code+pc);pc+=8u;if(op==XAE1_OP_MOV_IMM64)r[a]=v;else if(op==XAE1_OP_ADD_IMM64)r[a]+=v;else r[a]-=v;break;}
            case XAE1_OP_JMP:{if(pc>code_size||code_size-pc<2u)goto fault;int16_t rel=(int16_t)read_u16(code+pc);pc+=2u;int64_t t=(int64_t)pc+rel;if(t<0||(uint64_t)t>=code_size)goto fault;pc=(uint32_t)t;break;}
            case XAE1_OP_JNZ:{if(pc>code_size||code_size-pc<3u)goto fault;uint8_t a=code[pc++];int16_t rel=(int16_t)read_u16(code+pc);pc+=2u;if(a>=8u)goto fault;if(r[a]){int64_t t=(int64_t)pc+rel;if(t<0||(uint64_t)t>=code_size)goto fault;pc=(uint32_t)t;}break;}
            case XAE1_OP_EXIT:if(pc>=code_size)goto fault;*exit_code=code[pc++];*steps_out=steps;return true;
            default:goto fault;
        }
    }
fault:*steps_out=steps;return false;
}

static int vm_key_poll(void *context){(void)context;return keyboard_try_getchar();}
static uint64_t vm_time(void *context){(void)context;return timer_get_ms();}
static void vm_yield(void *context,uint32_t ms){(void)context;timer_wait_ms(ms);}
static void vm_clear(void *context){(void)context;terminal_clear();}
static void vm_locate(void *context,uint32_t x,uint32_t y){(void)context;terminal_set_cursor(x,y);}
static void vm_putchar(void *context,char c){(void)context;terminal_putc(c);}
static void vm_color(void *context,uint8_t fg,uint8_t bg){(void)context;terminal_set_color(fg,bg);}
static void vm_print_u64(void *context,uint64_t v){(void)context;terminal_write_u64(v);}
static void vm_print_data(void *context,const uint8_t *p,size_t n){(void)context;for(size_t i=0;i<n;++i){uint8_t c=p[i];terminal_putc((c=='\n'||c=='\r'||c=='\t'||(c>=32u&&c<=126u))?(char)c:'?');}}
static const xa_vm_host_t vm_host={NULL,vm_key_poll,vm_time,vm_yield,vm_clear,vm_locate,vm_putchar,vm_color,vm_print_u64,vm_print_data};

static xa_process_record_t *begin_process(const char *path){xa_process_record_t *r=&process_history[history_cursor];history_cursor=(history_cursor+1u)%XAE_PROCESS_HISTORY;if(history_count<XAE_PROCESS_HISTORY)++history_count;r->pid=next_pid++;if(next_pid==0u)next_pid=1u;r->state=XA_PROC_RUNNING;r->exit_code=0u;r->instruction_count=0u;size_t i=0;while(path&&path[i]&&i+1u<sizeof(r->name)){r->name[i]=path[i];++i;}r->name[i]='\0';return r;}
void xa_exec_init(void){for(unsigned i=0;i<XAE_PROCESS_HISTORY;++i){process_history[i].pid=0u;process_history[i].state=XA_PROC_EMPTY;}history_cursor=history_count=0u;next_pid=1u;(void)xa_fs_write_bytes("HELLO.XAE",demo_image,sizeof(demo_image));}

bool xa_exec_install_pacman(void){return xa_storage_write_download("PACMAN.XAE",pacman_image,sizeof(pacman_image));}

bool xa_exec_run(const char *path){
    if(path==NULL||*path=='\0'){terminal_write("USAGE: RUN PROGRAM.XAE\n");return false;}
    uint8_t *image=(uint8_t *)kmalloc(XA_XAE_MAX_IMAGE);if(image==NULL){terminal_write("XAE: OUT OF MEMORY.\n");return false;}
    size_t image_size=0u;bool from_pfs=xa_storage_read_program(path,image,XA_XAE_MAX_IMAGE,&image_size);
    if(!from_pfs&&xa_fs_read_bytes(path,image,XA_XAE_MAX_IMAGE,&image_size)!=XA_FS_OK){(void)kfree(image);terminal_write("XAE: CANNOT READ EXECUTABLE FROM XAPFS OR XARFS.\n");return false;}
    xa_process_record_t *proc=begin_process(path);bool ok=false;
    if(image_size>=4u&&bytes_equal(image,"XAE1",4u)){
        const xa_xae_header_t *h=NULL;if(validate_v1(image,image_size,&h)){const uint8_t *code=image+h->header_size;const uint8_t *data=code+h->code_size;ok=execute_v1(code,h->code_size,data,h->data_size,h->entry_offset,&proc->exit_code,&proc->instruction_count);}else terminal_write("XAE V1: INVALID HEADER, SIZE OR CHECKSUM.\n");
    }else if(image_size>=4u&&bytes_equal(image,"XAE2",4u)){
        const xa_xae_v2_header_t *h=NULL;if(validate_v2(image,image_size,&h)){
            uint8_t *memory=(uint8_t *)kmalloc(h->memory_size);
            if(memory==NULL)terminal_write("XAE V2: SANDBOX MEMORY ALLOCATION FAILED.\n");
            else{for(uint32_t i=0;i<h->memory_size;++i)memory[i]=0u;const uint8_t *code=image+h->header_size;const uint8_t *data=code+h->code_size;for(uint32_t i=0;i<h->data_size;++i)memory[i]=data[i];terminal_scrollback_capture(false);xa_vm_result_t result=xa_vm_execute_v2(code,h->code_size,memory,h->memory_size,h->entry_offset,&vm_host,&proc->exit_code,&proc->instruction_count);terminal_scrollback_capture(true);ok=result==XA_VM_OK;if(!ok){terminal_write("XA-VM V2 FAULT: ");terminal_write_u64((uint64_t)result);terminal_newline();}(void)kfree(memory);}
        }else terminal_write("XAE V2: INVALID HEADER, MEMORY DECLARATION OR CHECKSUM.\n");
    }else terminal_write("XAE: UNKNOWN EXECUTABLE FORMAT.\n");
    proc->state=ok?XA_PROC_EXITED:XA_PROC_FAULTED;(void)kfree(image);
    terminal_write("\nXAE PROCESS ");terminal_write(ok?"EXITED":"FAULTED");terminal_write("  CODE: ");terminal_write_u64(proc->exit_code);terminal_write("  INSTRUCTIONS: ");terminal_write_u64(proc->instruction_count);terminal_newline();return ok;
}

void xa_exec_print_processes(void){terminal_write("XAE PROCESS HISTORY (MOST RECENT FIRST)\nPID   STATE     EXIT  STEPS      IMAGE\n");for(uint32_t n=0;n<history_count;++n){uint32_t i=(history_cursor+XAE_PROCESS_HISTORY-1u-n)%XAE_PROCESS_HISTORY;const xa_process_record_t *r=&process_history[i];terminal_write_u64(r->pid);terminal_write("  ");terminal_write(r->state==XA_PROC_EXITED?"EXITED   ":(r->state==XA_PROC_FAULTED?"FAULTED  ":"RUNNING  "));terminal_write_u64(r->exit_code);terminal_write("     ");terminal_write_u64(r->instruction_count);terminal_write("  ");terminal_write(r->name);terminal_newline();}}

static bool xae_name_has_extension(const char *name) {
    if (name == NULL) return false;
    size_t n = 0u;
    while (name[n] != '\0') ++n;
    if (n < 4u) return false;
    const char *suffix = name + n - 4u;
    return (suffix[0] == '.' &&
            (suffix[1] == 'X' || suffix[1] == 'x') &&
            (suffix[2] == 'A' || suffix[2] == 'a') &&
            (suffix[3] == 'E' || suffix[3] == 'e'));
}

void xa_exec_print_apps(void) {
    /* Static workspaces avoid consuming a large kernel stack on low-RAM PCs. */
    static xa_fs_dirent_t ram_entries[XA_FS_MAX_NODES];
    static xa_pfs_dirent_t disk_entries[XA_PFS_MAX_FILES];
    size_t ram_count = xa_fs_list_files(ram_entries,
                                        sizeof(ram_entries) / sizeof(ram_entries[0]));
    size_t disk_count = xa_storage_list_files(disk_entries,
                                               sizeof(disk_entries) / sizeof(disk_entries[0]));
    if (ram_count > sizeof(ram_entries) / sizeof(ram_entries[0]))
        ram_count = sizeof(ram_entries) / sizeof(ram_entries[0]);
    if (disk_count > sizeof(disk_entries) / sizeof(disk_entries[0]))
        disk_count = sizeof(disk_entries) / sizeof(disk_entries[0]);

    terminal_write("XA-DOS APPLICATION CATALOG\n");
    terminal_write("NAME                                      SIZE      SOURCE / FORMAT\n");
    terminal_write("--------------------------------------------------------------------\n");
    size_t listed = 0u;
    for (size_t i = 0u; i < ram_count; ++i) {
        if (!xae_name_has_extension(ram_entries[i].path)) continue;
        terminal_write(ram_entries[i].path);
        terminal_write("  "); terminal_write_u64(ram_entries[i].size_bytes);
        terminal_write("  RAM / XAE\n");
        ++listed;
    }
    for (size_t i = 0u; i < disk_count; ++i) {
        if (!xae_name_has_extension(disk_entries[i].name)) continue;
        terminal_write("XAPFS:\\"); terminal_write(disk_entries[i].name);
        terminal_write("  "); terminal_write_u64(disk_entries[i].size_bytes);
        terminal_write("  DISK / XAE\n");
        ++listed;
    }
    if (listed == 0u) terminal_write("NO XAE APPLICATIONS FOUND.\n");
    terminal_write("\nRUN: APP RUN FILE.XAE   INFO: APP INFO FILE.XAE   HISTORY: APP PS\n");
    terminal_write("EXECUTION MODEL: BOUNDED XA-VM BYTECODE; KERNEL ADDRESS SPACE.\n");
    terminal_write("NOTE: USER-MODE / SEPARATE ADDRESS-SPACE ISOLATION IS NOT YET ENABLED.\n");
}

void xa_exec_print_info(const char *path){uint8_t *image=xae_info_image;size_t size=0u;bool ok=xa_storage_read_program(path,image,XA_XAE_MAX_IMAGE,&size);if(!ok)ok=xa_fs_read_bytes(path,image,XA_XAE_MAX_IMAGE,&size)==XA_FS_OK;if(!ok){terminal_write("XAEINFO: FILE NOT FOUND OR NOT READABLE.\n");return;}terminal_write("XAE EXECUTABLE\n--------------\n");if(size>=4u&&bytes_equal(image,"XAE2",4u)){const xa_xae_v2_header_t *h=NULL;if(!validate_v2(image,size,&h)){terminal_write("INVALID XAE V2 IMAGE.\n");return;}terminal_write("FORMAT VERSION: 2\nTARGET: X86-64 / XA-VM V2\nCODE SIZE: ");terminal_write_u64(h->code_size);terminal_write(" BYTES\nDATA SIZE: ");terminal_write_u64(h->data_size);terminal_write(" BYTES\nSANDBOX MEMORY: ");terminal_write_u64(h->memory_size);terminal_write(" BYTES\nCHECKSUM: VALID\n");}else{const xa_xae_header_t *h=NULL;if(!validate_v1(image,size,&h)){terminal_write("INVALID XAE V1 IMAGE.\n");return;}terminal_write("FORMAT VERSION: 1\nTARGET: X86-64 / XA-VM V1\nCODE SIZE: ");terminal_write_u64(h->code_size);terminal_write(" BYTES\nDATA SIZE: ");terminal_write_u64(h->data_size);terminal_write(" BYTES\nCHECKSUM: VALID\n");}}
