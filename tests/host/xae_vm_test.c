#include "xa_vm.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { int key; unsigned yields; unsigned located; unsigned chars; char last; uint64_t printed; } mock_t;
static int key_poll(void *p){return ((mock_t*)p)->key;}
static uint64_t now_ms(void *p){(void)p;return 123456u;}
static void yield_ms(void *p,uint32_t ms){mock_t*m=p;assert(ms<=1000u);m->yields++;}
static void clear(void*p){(void)p;}
static void locate(void*p,uint32_t x,uint32_t y){mock_t*m=p;assert(x<80u&&y<25u);m->located++;}
static void putchar_vm(void*p,char c){mock_t*m=p;m->chars++;m->last=c;}
static void color(void*p,uint8_t fg,uint8_t bg){(void)p;assert(fg<16u&&bg<16u);}
static void print_u64(void*p,uint64_t n){((mock_t*)p)->printed=n;}
static void print_data(void*p,const uint8_t*d,size_t n){mock_t*m=p;for(size_t i=0;i<n;i++){m->last=(char)d[i];m->chars++;}}
static xa_vm_host_t host(mock_t *m){xa_vm_host_t h={m,key_poll,now_ms,yield_ms,clear,locate,putchar_vm,color,print_u64,print_data};return h;}
static void le64(uint8_t *p,uint64_t v){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(v>>(8u*i));}
int main(void){
    mock_t m={.key=27}; xa_vm_host_t h=host(&m); uint8_t mem[64]={0}, exit=255; uint64_t steps=0;
    /* MOV 42; STORE8I 4,R0; LOAD8I R1,4; CMP; JE done; EXIT 9; done: KEYPOLL R2; YIELD 10; PRINTI R1; HALT */
    uint8_t code[64]; size_t n=0;
    code[n++]=0x10;code[n++]=0;le64(code+n,42);n+=8;
    code[n++]=0x33;code[n++]=4;code[n++]=0;code[n++]=0;
    code[n++]=0x32;code[n++]=1;code[n++]=4;code[n++]=0;
    code[n++]=0x13;code[n++]=0;code[n++]=1;
    code[n++]=0x22;code[n++]=2;code[n++]=0; /* branch to following KEYPOLL */
    code[n++]=0xFF;code[n++]=9;
    code[n++]=0x07;code[n++]=2;
    code[n++]=0x09;code[n++]=10;code[n++]=0;
    code[n++]=0x02;code[n++]=1;
    code[n++]=0x00;
    /* JE displacement was from byte after branch; the offset is 2? branch jumps over EXIT two bytes. */
    assert(xa_vm_execute_v2(code,(uint32_t)n,mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_OK);
    assert(exit==0&&mem[4]==42&&m.yields==1&&m.printed==42&&steps>0);

    uint8_t bad_mem[]={0x32,0,64,0,0x00};
    assert(xa_vm_execute_v2(bad_mem,sizeof(bad_mem),mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_FAULT_MEMORY_BOUNDS);
    uint8_t bad_reg[]={0x02,8,0x00};
    assert(xa_vm_execute_v2(bad_reg,sizeof(bad_reg),mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_FAULT_BAD_REGISTER);
    uint8_t bad_syscall[]={0xFE};
    assert(xa_vm_execute_v2(bad_syscall,sizeof(bad_syscall),mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_FAULT_BAD_OPCODE);
    uint8_t bad_branch[]={0x20,0x7F,0x7F};
    assert(xa_vm_execute_v2(bad_branch,sizeof(bad_branch),mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_FAULT_BAD_BRANCH);
    uint8_t ret_underflow[]={0x25};
    assert(xa_vm_execute_v2(ret_underflow,sizeof(ret_underflow),mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_FAULT_STACK);
    uint8_t call_overflow[]={0x24,0xFD,0xFF};
    assert(xa_vm_execute_v2(call_overflow,sizeof(call_overflow),mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_FAULT_STACK);
    uint8_t infinite[]={0x20,0xFD,0xFF};
    assert(xa_vm_execute_v2(infinite,sizeof(infinite),mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_FAULT_INSTRUCTION_BUDGET);
    uint8_t key_code[]={0x07,0,0x02,0,0x00};
    assert(xa_vm_execute_v2(key_code,sizeof(key_code),mem,sizeof(mem),0,&h,&exit,&steps)==XA_VM_OK);
    assert(m.printed==27u);
    puts("xae_vm_test: PASS"); return 0;
}
