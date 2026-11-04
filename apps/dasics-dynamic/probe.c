#include "probe.h"
#include <string.h>

static int initialized;
__attribute__((constructor)) static void probe_init(void) { initialized = 1; }
int probe_constructor_ran(void) { return initialized; }
long probe_add(long a, long b) { return a + b; }
long probe_callback(long (*callback)(long), long value) { return callback(value); }
long probe_trusted_service(const char *text) { return strlen(text); }

/* Define the destination before the fault: old policy skips the load/store. */
uint64_t probe_read(const uint64_t *address)
{
    uint64_t value;
    __asm__ volatile("li %0, 0x55\n\tld %0, 0(%1)"
                     : "=&r"(value) : "r"(address) : "memory");
    return value;
}
void probe_write(uint64_t *address, uint64_t value)
{
    __asm__ volatile("sd %1, 0(%0)" : : "r"(address), "r"(value) : "memory");
}
long probe_jump(long (*target)(long), long value) { return target(value); }
long probe_raw_getpid(void)
{
    register long a0 __asm__("a0");
    register long a7 __asm__("a7") = 172;
    __asm__ volatile("ecall" : "=r"(a0) : "r"(a7) : "memory");
    return a0;
}
