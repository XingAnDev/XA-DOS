#include "xa_vm.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const int *keys; size_t count,index; unsigned yields; size_t output_len; char output[8192]; } mock_t;
static int poll_key(void *p){mock_t*m=p; if(m->index<m->count)return m->keys[m->index++]; return 27;}
static uint64_t time_ms(void*p){(void)p;return 1000u;}
static void yield_ms(void*p,uint32_t ms){mock_t*m=p;assert(ms<=1000u);m->yields++;}
static void clear(void*p){(void)p;}
static void locate(void*p,uint32_t x,uint32_t y){(void)p;assert(x<160u&&y<80u);}
static void append(mock_t*m,char c){if(m->output_len+1u<sizeof(m->output)){m->output[m->output_len++]=c;m->output[m->output_len]='\0';}}
static void putchar_vm(void*p,char c){append((mock_t*)p,c);}
static void color(void*p,uint8_t fg,uint8_t bg){(void)p;assert(fg<16u&&bg<16u);}
static void print_u64(void*p,uint64_t v){char b[24];int n=snprintf(b,sizeof(b),"%llu",(unsigned long long)v);mock_t*m=p;for(int i=0;i<n;i++)append(m,b[i]);}
static void print_data(void*p,const uint8_t*d,size_t n){mock_t*m=p;for(size_t i=0;i<n;i++)append(m,(char)d[i]);}
static uint32_t rd32(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
int main(void){
    FILE*f=fopen("build/PACMAN.XAE","rb");assert(f!=NULL);assert(fseek(f,0,SEEK_END)==0);long sz=ftell(f);assert(sz>36&&sz<16384);rewind(f);
    uint8_t*img=(uint8_t*)malloc((size_t)sz);assert(img!=NULL);assert(fread(img,1,(size_t)sz,f)==(size_t)sz);fclose(f);
    assert(memcmp(img,"XAE2",4)==0);uint32_t hs=rd32(img+8),cs=rd32(img+16),ds=rd32(img+20),entry=rd32(img+24),ms=rd32(img+32);
    assert(hs==36u&&hs+cs+ds==(uint32_t)sz&&ms>=ds&&ms<=XA_VM_V2_MAX_MEMORY);
    uint8_t*memory=(uint8_t*)calloc(ms,1);assert(memory!=NULL);memcpy(memory,img+hs+cs,ds);
    const int keys[]={'d','d','s','a',XA_VM_KEY_UP,27};mock_t m={keys,sizeof(keys)/sizeof(keys[0]),0,0,0,{0}};
    xa_vm_host_t h={&m,poll_key,time_ms,yield_ms,clear,locate,putchar_vm,color,print_u64,print_data};
    uint8_t exit_code=255;uint64_t steps=0;
    xa_vm_result_t result=xa_vm_execute_v2(img+hs,cs,memory,ms,entry,&h,&exit_code,&steps);
    assert(result==XA_VM_OK&&exit_code==0);assert(m.yields>=4u);assert(strstr(m.output,"XA-PAC CLOSED.")!=NULL);
    assert(strchr(m.output,'@')!=NULL&&strchr(m.output,'G')!=NULL);
    free(memory);free(img);puts("pacman_vm_test: PASS (XAS maze, keyboard, ghosts, score loop, exit)");return 0;
}
