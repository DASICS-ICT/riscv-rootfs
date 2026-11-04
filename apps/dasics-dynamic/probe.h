#ifndef DASICS_DYNAMIC_PROBE_H
#define DASICS_DYNAMIC_PROBE_H
#include <stdint.h>
long probe_add(long a, long b);
long probe_callback(long (*callback)(long), long value);
long probe_trusted_service(const char *text);
uint64_t probe_read(const uint64_t *address);
void probe_write(uint64_t *address, uint64_t value);
long probe_jump(long (*target)(long), long value);
long probe_raw_getpid(void);
int probe_constructor_ran(void);
#endif
