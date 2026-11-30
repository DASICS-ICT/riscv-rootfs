#ifndef PCREDEMO_RUNTIME_H
#define PCREDEMO_RUNTIME_H
#include <stddef.h>
#include <stdint.h>

#define PCREDEMO_OVECTOR 30
#define PCREDEMO_HEAP_FIRST 7
#define PCREDEMO_HEAP_SLOTS (16 - PCREDEMO_HEAP_FIRST)
struct pcredemo_shared {
    char pattern[128], subject[128];
    int ovector[PCREDEMO_OVECTOR];
    const char *error;
    const unsigned char *names;
    int error_offset, name_count, name_size, capture_count, options;
    unsigned long scratch[32];
};
extern struct pcredemo_shared pc_shared;
extern unsigned long pc_context[40];
extern unsigned char pc_untrusted_stack[256 * 1024];
extern unsigned char pc_service_stack[64 * 1024];
extern unsigned char pc_trap_stack[16 * 1024];
extern char __pc_text_start[], __pc_text_end[], __pc_ulib_start[], __pc_ulib_end[];
extern char __pc_uro_start[], __pc_uro_end[], __pc_udata_start[], __pc_udata_end[];
extern char __pc_got_start[], __pc_got_end[], __pc_utdata_size[], __pc_utbss_size[];
extern __thread unsigned char pc_utdata_anchor, pc_utbss_anchor;
void pc_initialize(void);
uintptr_t pc_call(uintptr_t target, const uintptr_t args[8]);
uintptr_t pc_invoke_asm(uintptr_t target, const uintptr_t args[8]);
uintptr_t pc_service(unsigned long op, uintptr_t argument, uintptr_t return_pc, uintptr_t stack);
void pc_maincall(void);
void pc_trap_entry(void);
_Noreturn void pc_contract_failure(unsigned long reason);
_Noreturn void pc_fault(unsigned long cause, uintptr_t epc, uintptr_t tval, unsigned long reason);
void pc_free(void *pointer);
int pc_allocation_failed(void);
size_t pc_live_allocations(void);
size_t pc_allocation_size(const void *pointer);
int pc_contains(const void *base, size_t size, const void *pointer, size_t bytes);
void pc_copy_error(char *output, size_t size, const char *source);
void pc_check_state(void);
void pc_validate_offsets(int saved,int offset,size_t length);
void pc_validate_names(const void *re,int count,int captures,int stride,const void *table);
#endif
