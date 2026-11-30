#include "runtime.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define R 2UL
#define W 1UL
#define V 8UL
#define ALIGN8(x) (((uintptr_t)(x) + 7UL) & ~7UL)
#define CSR_READ(csr) ({ unsigned long v; __asm__ volatile("csrr %0," #csr : "=r"(v)); v; })
#define CSR_WRITE(csr,v) __asm__ volatile("csrw " #csr ",%0" :: "rK"((unsigned long)(v)) : "memory")
struct pcredemo_shared pc_shared __attribute__((section(".pcre.shared"),aligned(16)));
unsigned long pc_context[40] __attribute__((aligned(16)));
unsigned char pc_untrusted_stack[256*1024] __attribute__((section(".pcre.ustack"),aligned(16)));
unsigned char pc_service_stack[64*1024] __attribute__((aligned(16)));
unsigned char pc_trap_stack[16*1024] __attribute__((aligned(16)));
struct allocation { void *pointer; size_t bytes; };
static struct allocation allocations[PCREDEMO_HEAP_SLOTS];
static uintptr_t lower[16], upper[16];
static unsigned long expected_cfg;
static int initialized, in_call, in_service, allocation_failure;
/* The isolated libc's weak locale references do not initialize its ctype TLS.
 * Give it independent copies of the host C locale's [-128,255] tables, inside
 * the existing untrusted data grant. No trusted libc data is exposed. */
static unsigned short pc_ctype_class[384]
    __attribute__((section(".pcre.u.data.ctype"),aligned(8)));
static int pc_ctype_lower[384]
    __attribute__((section(".pcre.u.data.ctype"),aligned(8)));
static int pc_ctype_upper[384]
    __attribute__((section(".pcre.u.data.ctype"),aligned(8)));
extern __thread const unsigned short *ulib___libc_tsd_CTYPE_B;
extern __thread const int *ulib___libc_tsd_CTYPE_TOLOWER;
extern __thread const int *ulib___libc_tsd_CTYPE_TOUPPER;

static long raw_syscall(long nr, unsigned long x, unsigned long y, unsigned long z)
{
    register unsigned long a0 __asm__("a0")=x;
    register unsigned long a1 __asm__("a1")=y;
    register unsigned long a2 __asm__("a2")=z;
    register unsigned long a3 __asm__("a3")=0;
    register unsigned long a4 __asm__("a4")=0;
    register unsigned long a5 __asm__("a5")=0;
    register unsigned long a6 __asm__("a6")=0;
    register unsigned long a7 __asm__("a7")=nr;
    /* The DASICS control ABI requires every unused argument to be zero. */
    __asm__ volatile("ecall" : "+r"(a0)
                     : "r"(a1),"r"(a2),"r"(a3),"r"(a4),"r"(a5),"r"(a6),"r"(a7)
                     : "memory");
    return (long)a0;
}
static char *literal(char *p,const char *s) { while (*s) *p++=*s++; return p; }
static char *hex(char *p,uintptr_t x)
{
    p=literal(p,"0x");
    for (int i=15;i>=0;i--) *p++="0123456789abcdef"[(x>>(i*4))&15];
    return p;
}
static _Noreturn void terminate_line(char *buf,char *p)
{
    *p++='\n';
    (void)raw_syscall(64,2,(uintptr_t)buf,(uintptr_t)(p-buf));
    (void)raw_syscall(94,125,0,0);
    for (;;) __asm__ volatile("ebreak");
}
_Noreturn void pc_contract_failure(unsigned long reason)
{
    char buf[128],*p=literal(buf,"PCREDEMO_RUNTIME_ERROR kind=contract reason=");
    p=hex(p,reason);
    terminate_line(buf,p);
}
_Noreturn void pc_fault(unsigned long cause,uintptr_t epc,uintptr_t tval,unsigned long reason)
{
    char buf[256],*p=literal(buf,"PCREDEMO_DASICS_FAULT ucause=");
    p=hex(p,cause); p=literal(p," uepc="); p=hex(p,epc);
    p=literal(p," utval="); p=hex(p,tval); p=literal(p," dfreason="); p=hex(p,reason);
    terminate_line(buf,p);
}
static void write_bounds(unsigned i,uintptr_t lo,uintptr_t hi)
{
    switch (i) {
    case 0: CSR_WRITE(0x890,lo); CSR_WRITE(0x891,hi); break;
    case 1: CSR_WRITE(0x892,lo); CSR_WRITE(0x893,hi); break;
    case 2: CSR_WRITE(0x894,lo); CSR_WRITE(0x895,hi); break;
    case 3: CSR_WRITE(0x896,lo); CSR_WRITE(0x897,hi); break;
    case 4: CSR_WRITE(0x898,lo); CSR_WRITE(0x899,hi); break;
    case 5: CSR_WRITE(0x89a,lo); CSR_WRITE(0x89b,hi); break;
    case 6: CSR_WRITE(0x89c,lo); CSR_WRITE(0x89d,hi); break;
    case 7: CSR_WRITE(0x89e,lo); CSR_WRITE(0x89f,hi); break;
    case 8: CSR_WRITE(0x8a0,lo); CSR_WRITE(0x8a1,hi); break;
    case 9: CSR_WRITE(0x8a2,lo); CSR_WRITE(0x8a3,hi); break;
    case 10: CSR_WRITE(0x8a4,lo); CSR_WRITE(0x8a5,hi); break;
    case 11: CSR_WRITE(0x8a6,lo); CSR_WRITE(0x8a7,hi); break;
    case 12: CSR_WRITE(0x8a8,lo); CSR_WRITE(0x8a9,hi); break;
    case 13: CSR_WRITE(0x8aa,lo); CSR_WRITE(0x8ab,hi); break;
    case 14: CSR_WRITE(0x8ac,lo); CSR_WRITE(0x8ad,hi); break;
    case 15: CSR_WRITE(0x8ae,lo); CSR_WRITE(0x8af,hi); break;
    default: pc_contract_failure(3);
    }
}
static void read_bounds(unsigned i,uintptr_t *lo,uintptr_t *hi)
{
    switch(i) {
    case 0: *lo=CSR_READ(0x890); *hi=CSR_READ(0x891); break;
    case 1: *lo=CSR_READ(0x892); *hi=CSR_READ(0x893); break;
    case 2: *lo=CSR_READ(0x894); *hi=CSR_READ(0x895); break;
    case 3: *lo=CSR_READ(0x896); *hi=CSR_READ(0x897); break;
    case 4: *lo=CSR_READ(0x898); *hi=CSR_READ(0x899); break;
    case 5: *lo=CSR_READ(0x89a); *hi=CSR_READ(0x89b); break;
    case 6: *lo=CSR_READ(0x89c); *hi=CSR_READ(0x89d); break;
    case 7: *lo=CSR_READ(0x89e); *hi=CSR_READ(0x89f); break;
    case 8: *lo=CSR_READ(0x8a0); *hi=CSR_READ(0x8a1); break;
    case 9: *lo=CSR_READ(0x8a2); *hi=CSR_READ(0x8a3); break;
    case 10: *lo=CSR_READ(0x8a4); *hi=CSR_READ(0x8a5); break;
    case 11: *lo=CSR_READ(0x8a6); *hi=CSR_READ(0x8a7); break;
    case 12: *lo=CSR_READ(0x8a8); *hi=CSR_READ(0x8a9); break;
    case 13: *lo=CSR_READ(0x8aa); *hi=CSR_READ(0x8ab); break;
    case 14: *lo=CSR_READ(0x8ac); *hi=CSR_READ(0x8ad); break;
    case 15: *lo=CSR_READ(0x8ae); *hi=CSR_READ(0x8af); break;
    default: pc_contract_failure(3);
    }
}
static void region(unsigned i,unsigned permissions,const void *base,size_t size)
{
    uintptr_t lo=(uintptr_t)base;
    if ((lo&7) || size>UINTPTR_MAX-lo-7) pc_contract_failure(4);
    uintptr_t hi=ALIGN8(lo+size);
    expected_cfg &= ~(15UL<<(i*4));
    /* Disable the old slot before changing either endpoint. */
    CSR_WRITE(0x880,expected_cfg);
    lower[i]=size ? lo : 0; upper[i]=size ? hi : 0;
    write_bounds(i,lower[i],upper[i]);
    if(size) expected_cfg|=(V|permissions)<<(i*4);
    CSR_WRITE(0x880,expected_cfg);
}
int pc_contains(const void *base,size_t size,const void *pointer,size_t bytes)
{
    uintptr_t lo=(uintptr_t)base,p=(uintptr_t)pointer;
    return p>=lo && p-lo<=size && bytes<=size-(p-lo);
}
void pc_check_state(void)
{
    if (CSR_READ(0x880)!=expected_cfg || CSR_READ(0x8c8)!=1 ||
        CSR_READ(0x8b0)!=(uintptr_t)pc_maincall || CSR_READ(0x005)!=(uintptr_t)pc_trap_entry ||
        CSR_READ(0x8c0)!=(uintptr_t)__pc_ulib_start || CSR_READ(0x8c1)!=(uintptr_t)__pc_ulib_end ||
        CSR_READ(0x8c2) || CSR_READ(0x8c3) || CSR_READ(0x8c4) || CSR_READ(0x8c5) || CSR_READ(0x8c6) || CSR_READ(0x8c7))
        pc_contract_failure(5);
    for(unsigned i=0;i<16;i++) {
        uintptr_t lo,hi; read_bounds(i,&lo,&hi);
        if(lo!=lower[i] || hi!=upper[i]) pc_contract_failure(6);
    }
}
void pc_initialize(void)
{
    if(initialized) pc_contract_failure(7);
    /* Kernel ABI: query, never enable a close bit or change UENA. */
    if(raw_syscall(306,0x4441534943534c58UL,0x515259UL,0)!=2)
        pc_contract_failure(8);
    __asm__ volatile("mv %0,gp" : "=r"(pc_context[2]));
    __asm__ volatile("mv %0,tp" : "=r"(pc_context[3]));
    CSR_WRITE(0x005,pc_trap_entry); CSR_WRITE(0x040,0); CSR_WRITE(0x004,0);
    CSR_WRITE(0x000,1);
    CSR_WRITE(0x880,0); CSR_WRITE(0x8c8,0); CSR_WRITE(0x8b2,0);
    for(unsigned i=0;i<16;i++) write_bounds(i,0,0);
    region(0,R,__pc_uro_start,(size_t)(__pc_uro_end-__pc_uro_start));
    region(1,R|W,__pc_udata_start,(size_t)(__pc_udata_end-__pc_udata_start));
    region(2,R|W,&pc_shared,sizeof pc_shared);
    region(3,R|W,pc_untrusted_stack,sizeof pc_untrusted_stack);
    region(4,R|W,&pc_utdata_anchor,(uintptr_t)__pc_utdata_size);
    region(5,R|W,&pc_utbss_anchor,(uintptr_t)__pc_utbss_size);
    region(6,R,__pc_got_start,(size_t)(__pc_got_end-__pc_got_start));
    CSR_WRITE(0x8c0,__pc_ulib_start); CSR_WRITE(0x8c1,__pc_ulib_end);
    CSR_WRITE(0x8c2,0); CSR_WRITE(0x8c3,0); CSR_WRITE(0x8c4,0); CSR_WRITE(0x8c5,0);
    CSR_WRITE(0x8c6,0); CSR_WRITE(0x8c7,0); CSR_WRITE(0x8c8,1);
    CSR_WRITE(0x8b0,pc_maincall);
    memcpy(pc_ctype_class,*__ctype_b_loc()-128,sizeof pc_ctype_class);
    memcpy(pc_ctype_lower,*__ctype_tolower_loc()-128,sizeof pc_ctype_lower);
    memcpy(pc_ctype_upper,*__ctype_toupper_loc()-128,sizeof pc_ctype_upper);
    ulib___libc_tsd_CTYPE_B=pc_ctype_class+128;
    ulib___libc_tsd_CTYPE_TOLOWER=pc_ctype_lower+128;
    ulib___libc_tsd_CTYPE_TOUPPER=pc_ctype_upper+128;
    initialized=1;
    pc_check_state();
}
uintptr_t pc_call(uintptr_t target,const uintptr_t args[8])
{
    if(!initialized || in_call || target<(uintptr_t)__pc_ulib_start || target>=(uintptr_t)__pc_ulib_end)
        pc_contract_failure(9);
    pc_check_state();
    in_call=1;
    uintptr_t result=pc_invoke_asm(target,args);
    in_call=0;
    pc_check_state();
    return result;
}
size_t pc_allocation_size(const void *p)
{
    for(unsigned i=0;i<PCREDEMO_HEAP_SLOTS;i++) if(allocations[i].pointer==p && p) return allocations[i].bytes;
    return 0;
}
size_t pc_live_allocations(void)
{
    size_t n=0;
    for(unsigned i=0;i<PCREDEMO_HEAP_SLOTS;i++) n+=allocations[i].pointer!=NULL;
    return n;
}
int pc_allocation_failed(void) { return allocation_failure; }
void pc_free(void *p)
{
    if(!p) return;
    for(unsigned i=0;i<PCREDEMO_HEAP_SLOTS;i++) if(allocations[i].pointer==p) {
        region(PCREDEMO_HEAP_FIRST+i,0,NULL,0);
        allocations[i].pointer=NULL; allocations[i].bytes=0;
        free(p); return;
    }
    pc_contract_failure(10);
}
uintptr_t pc_service(unsigned long op,uintptr_t argument,uintptr_t return_pc,uintptr_t stack)
{
    if(!in_call || in_service || return_pc<(uintptr_t)__pc_ulib_start || return_pc>=(uintptr_t)__pc_ulib_end ||
       (stack&15) || !pc_contains(pc_untrusted_stack,sizeof pc_untrusted_stack,(void *)stack,0))
        pc_contract_failure(11);
    in_service=1;
    uintptr_t result=0;
    if(op==0) {
        if(argument && argument<=SIZE_MAX-15) {
            unsigned i;
            for(i=0;i<PCREDEMO_HEAP_SLOTS;i++) if(!allocations[i].pointer) break;
            if(i<PCREDEMO_HEAP_SLOTS) {
                void *p=malloc(ALIGN8(argument));
                if(p) {
                    allocations[i]=(struct allocation){p,argument};
                    region(PCREDEMO_HEAP_FIRST+i,R|W,p,argument);
                    result=(uintptr_t)p;
                }
            }
            if(!result) allocation_failure=1;
        } else if(argument) allocation_failure=1;
    } else if(op==1) pc_free((void *)argument);
    else pc_contract_failure(12);
    pc_check_state();
    in_service=0;
    return result;
}
void pc_copy_error(char *output,size_t size,const char *source)
{
    if(!size) return;
    if(!source) { output[0]=0; return; }
    for(size_t i=0;i<size;i++) {
        if(!pc_contains(__pc_uro_start,(size_t)(__pc_uro_end-__pc_uro_start),source+i,1))
            pc_contract_failure(13);
        output[i]=source[i];
        if(!output[i]) return;
    }
    pc_contract_failure(14);
}

void pc_validate_offsets(int saved,int offset,size_t length)
{
    if(saved<1 || saved>PCREDEMO_OVECTOR/3) pc_contract_failure(28);
    for(int i=0;i<saved;i++) {
        int lo=pc_shared.ovector[2*i],hi=pc_shared.ovector[2*i+1];
        if(i && lo==-1 && hi==-1) continue;
        if(lo<0 || (!i && lo<offset) || hi<lo || (size_t)hi>length) pc_contract_failure(29);
    }
}
void pc_validate_names(const void *re,int count,int captures,int stride,const void *table)
{
    if(count<0 || captures<0 || captures>127 || count>captures) pc_contract_failure(21);
    if(!count) return;
    if(stride<3 || stride>256 || !pc_contains(re,pc_allocation_size(re),table,(size_t)count*(size_t)stride))
        pc_contract_failure(22);
    const unsigned char *entry=table;
    for(int i=0;i<count;i++,entry+=stride) {
        unsigned n=((unsigned)entry[0]<<8)|entry[1];
        if(!n || n>(unsigned)captures || !memchr(entry+2,0,(size_t)stride-2)) pc_contract_failure(23);
    }
}
