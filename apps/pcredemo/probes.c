#include "runtime.h"
#include <stdio.h>
#include <string.h>
extern void *maincall_malloc(size_t);
extern void maincall_free(void *);
extern uintptr_t pc_probe_read(uintptr_t),pc_probe_write(uintptr_t),pc_probe_jump(uintptr_t),pc_probe_ecall(void);
extern uintptr_t pc_probe_bad_service(void),pc_probe_bad_stack(void);
extern int pc_probe_registers(void);
extern char pc_probe_read_site[],pc_probe_write_site[],pc_probe_jump_site[],pc_probe_ecall_site[];
#define UNTRUSTED __attribute__((section(".ulibtext.probes"),noinline))
static volatile unsigned long trusted_value=0x12345678;
UNTRUSTED static uintptr_t allocation_probe(void)
{
    void *blocks[PCREDEMO_HEAP_SLOTS];
    for(unsigned i=0;i<PCREDEMO_HEAP_SLOTS;i++) {
        blocks[i]=maincall_malloc(16+i*8);
        if(!blocks[i]) return 1;
        *(volatile unsigned char *)blocks[i]=(unsigned char)i;
    }
    if(maincall_malloc(16)) return 2;
    for(unsigned i=0;i<PCREDEMO_HEAP_SLOTS;i+=2) maincall_free(blocks[i]);
    for(unsigned i=1;i<PCREDEMO_HEAP_SLOTS;i+=2) maincall_free(blocks[i]);
    if(maincall_malloc(0)) return 3;
    maincall_free(0);
    return 0;
}
/* The service ABI requires a return address inside untrusted code. */
UNTRUSTED __attribute__((optimize("no-optimize-sibling-calls")))
static uintptr_t one_allocation(void) { return (uintptr_t)maincall_malloc(32); }
UNTRUSTED static uintptr_t free_probe(uintptr_t p) { maincall_free((void *)p); return 0; }
UNTRUSTED static uintptr_t double_free_probe(void)
{
    void *p=maincall_malloc(16);
    if(!p) return 1;
    maincall_free(p); maincall_free(p); return 0;
}
static void forbidden_target(void) { pc_contract_failure(30); }
int main(int argc,char **argv)
{
    if(argc!=2) return 2;
    pc_initialize();
    uintptr_t target=0,args[8]={0},site=0,tval=0;
    unsigned reason=0;
    const char *name=argv[1];
    if(!strcmp(name,"registers")) {
        if(pc_probe_registers()) return 3;
        puts("PCREDEMO_RUNTIME_PASS case=registers integer=preserved floating=preserved gp_tp=preserved");
        return 0;
    }
    if(!strcmp(name,"bad-offset")) {
        pc_shared.ovector[0]=0; pc_shared.ovector[1]=128;
        pc_validate_offsets(1,0,1); return 3;
    }
    if(!strcmp(name,"bad-nametable")) {
        pc_validate_names(0,1,1,4,(void *)1); return 3;
    }
    if(!strcmp(name,"allocations")) target=(uintptr_t)allocation_probe;
    else if(!strcmp(name,"read") || !strcmp(name,"control-read")) {
        target=(uintptr_t)pc_probe_read; site=(uintptr_t)pc_probe_read_site;
        args[0]=!strcmp(name,"read") ? (uintptr_t)&trusted_value : (uintptr_t)pc_context;
        tval=args[0]; reason=2;
    } else if(!strcmp(name,"write")) {
        target=(uintptr_t)pc_probe_write; site=(uintptr_t)pc_probe_write_site;
        args[0]=tval=(uintptr_t)&trusted_value; reason=3;
    } else if(!strcmp(name,"jump")) {
        target=(uintptr_t)pc_probe_jump; site=(uintptr_t)pc_probe_jump_site;
        args[0]=tval=(uintptr_t)forbidden_target; reason=4;
    } else if(!strcmp(name,"ecall")) {
        target=(uintptr_t)pc_probe_ecall; site=(uintptr_t)pc_probe_ecall_site; reason=1;
    } else if(!strcmp(name,"invalid-free")) { target=(uintptr_t)free_probe; args[0]=1; }
    else if(!strcmp(name,"double-free")) target=(uintptr_t)double_free_probe;
    else if(!strcmp(name,"bad-service")) target=(uintptr_t)pc_probe_bad_service;
    else if(!strcmp(name,"bad-stack")) target=(uintptr_t)pc_probe_bad_stack;
    else if(!strcmp(name,"use-after-free") || !strcmp(name,"interior-free")) {
        uintptr_t empty[8]={0};
        void *p=(void *)pc_call((uintptr_t)one_allocation,empty);
        if(pc_allocation_size(p)!=32) return 3;
        if(!strcmp(name,"use-after-free")) {
            pc_free(p); args[0]=tval=(uintptr_t)p;
            target=(uintptr_t)pc_probe_read; site=(uintptr_t)pc_probe_read_site; reason=2;
        } else { target=(uintptr_t)free_probe; args[0]=(uintptr_t)p+8; }
    } else return 2;
    if(reason) {
        printf("PCREDEMO_EXPECT_FAULT ucause=0x%016lx uepc=0x%016lx utval=0x%016lx dfreason=0x%016lx\n",24UL,site,tval,(unsigned long)reason);
        fflush(stdout);
    }
    unsigned rounds=!strcmp(name,"allocations") ? 32 : 1;
    for(unsigned i=0;i<rounds;i++) {
        uintptr_t before_pc,before_zone,after_pc,after_zone;
        __asm__ volatile("csrr %0,0x8b1; csrr %1,0x8b2" : "=r"(before_pc),"=r"(before_zone));
        uintptr_t result=pc_call(target,args);
        __asm__ volatile("csrr %0,0x8b1; csrr %1,0x8b2" : "=r"(after_pc),"=r"(after_zone));
        if(result || before_pc!=after_pc || before_zone!=after_zone || pc_live_allocations()) return 3;
        pc_check_state();
    }
    if(strcmp(name,"allocations")) return 3; /* A negative probe returning is always a failure. */
    printf("PCREDEMO_RUNTIME_PASS case=%s rounds=%u live=0 return_state=preserved\n",name,rounds);
    return 0;
}
