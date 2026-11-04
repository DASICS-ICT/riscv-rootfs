#define _GNU_SOURCE
#include "probe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/auxv.h>
#include <sys/wait.h>
#include <udasics.h>
#include <usyscall.h>

static uint64_t private_word __attribute__((aligned(64))) = 0x1234;
static volatile unsigned load_faults, store_faults, jump_faults, syscall_checks;
static volatile sig_atomic_t signal_seen;
static int protected_mode;
static int observe_load(struct ucontext_trap *r) { load_faults++; return handle_DasicsULoadFault(r); }
static int observe_store(struct ucontext_trap *r) { store_faults++; return handle_DasicsUStoreFault(r); }
static int observe_jump(struct ucontext_trap *r) { jump_faults++; return handle_DasicsUFetchFault(r); }
static int observe_syscall(unsigned long a0, unsigned long a1, unsigned long a2,
                           unsigned long a3, unsigned long a4, unsigned long a5,
                           unsigned long a6, unsigned long a7)
{
    (void)a0; (void)a1; (void)a2; (void)a3;
    (void)a4; (void)a5; (void)a6; (void)a7;
    syscall_checks++;
    /* Old trap assembly ignores this result and still proxies the syscall. */
    return 7;
}
static long callback(long n) { return n + 9; }
static long jump_target(long n) { return n + 21; }
static void signal_handler(int sig) { signal_seen = sig; }

static int run_case(const char *name, const char *self)
{
    if (!strcmp(name, "normal"))
        return probe_constructor_ran() != 1 || probe_add(19, 23) != 42;
    if (!strcmp(name, "callback")) return probe_callback(callback, 3) != 12;
    if (!strcmp(name, "trusted-service"))
        return probe_trusted_service("mode-one") != 8;
    if (!strcmp(name, "read")) {
        uint64_t value = probe_read(&private_word);
        printf("READ value=0x%lx faults=%u\n", value, load_faults);
        return protected_mode ? (value != 0x55 || !load_faults) : value != 0x1234;
    }
    if (!strcmp(name, "write")) {
        probe_write(&private_word, 0x5678);
        printf("WRITE value=0x%lx faults=%u\n", private_word, store_faults);
        return protected_mode ? (private_word != 0x1234 || !store_faults) : private_word != 0x5678;
    }
    if (!strcmp(name, "jump")) {
        long result = probe_jump(jump_target, 4);
        printf("JUMP result=%ld faults=%u\n", result, jump_faults);
        /* Preserve permissive old recovery, not a new deny expectation. */
        return result != 25;
    }
    if (!strcmp(name, "syscall")) {
        long pid = probe_raw_getpid();
        printf("SYSCALL pid=%ld checks=%u\n", pid, syscall_checks);
        return pid != (long)getpid() || (protected_mode && !syscall_checks);
    }
    if (!strcmp(name, "fork")) {
        pid_t child = fork();
        if (child < 0) return 1;
        if (!child) _exit(probe_add(5, 6) != 11 || probe_callback(callback, 2) != 11);
        int status;
        return waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status);
    }
    if (!strcmp(name, "signal")) {
        struct sigaction action = { .sa_handler = signal_handler };
        sigemptyset(&action.sa_mask);
        return sigaction(SIGUSR1, &action, NULL) || raise(SIGUSR1) ||
               signal_seen != SIGUSR1 || probe_add(2, 3) != 5;
    }
    if (!strcmp(name, "exec")) {
        char *args[] = {(char *)self, "normal", protected_mode ? "--expect-dasics" : NULL,
                        protected_mode ? "-dasics" : NULL, NULL};
        execv(self, args);
        perror("execv");
        return 1;
    }
    fprintf(stderr, "unknown case: %s\n", name);
    return 1;
}

int main(int argc, char **argv)
{
    const char *name = argc > 1 ? argv[1] : "normal";
    protected_mode = getauxval(57) != 0;
    for (int i = 2; i < argc; ++i)
        if (!strcmp(argv[i], "--expect-dasics") && !protected_mode) {
            fputs("Expected DASICS auxv, refusing an ordinary-mode substitute\n", stderr);
            return 2;
        }
    printf("MODE protected=%d aux51=%lu aux55=0x%lx aux56=0x%lx aux57=%lu "
           "aux58=0x%lx aux59=0x%lx aux60=%lu minsig=%ld sig=%ld\n",
           protected_mode, getauxval(51), getauxval(55), getauxval(56), getauxval(57),
           getauxval(58), getauxval(59), getauxval(60),
           sysconf(_SC_MINSIGSTKSZ), sysconf(_SC_SIGSTKSZ));
    if (protected_mode) {
        if (getauxval(57) != 1 || !getauxval(55) || !getauxval(56) ||
            !getauxval(58) || getauxval(AT_SYSINFO_EHDR) != 0x60000) return 2;
        /* Observers delegate to the exact legacy handlers; no recovery changes. */
        resgister_uload_fault_handler(observe_load);
        resgister_ustore_fault_handler(observe_store);
        resgister_ufetch_fault_handler(observe_jump);
        register_syscall_check(172, observe_syscall, NULL);
    }
    int failed = run_case(name, argv[0]);
    printf("RESULT case=%s mode=%s status=%s\n", name,
           protected_mode ? "dasics" : "ordinary", failed ? "FAIL" : "PASS");
    return failed ? 1 : 0;
}
