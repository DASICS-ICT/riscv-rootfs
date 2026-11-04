# Called by the candidate top-level userspace build, not the firmware builder.
BUILD_DIR ?= $(CURDIR)/build
CROSS_COMPILE ?= riscv64-unknown-linux-gnu-
CC := $(CROSS_COMPILE)gcc
LIBDASICS_ROOT ?= $(abspath ../../../libdasics)
LIBDASICS_ARCHIVE ?= $(LIBDASICS_ROOT)/build/nginx-mode1/libDASICS.a
LEGACY_LIB_DIR ?=
ifeq ($(strip $(LEGACY_LIB_DIR)),)
$(error Set LEGACY_LIB_DIR to the independent old OpenSSL library directory)
endif
CFLAGS := -O2 -g -Wall -Wextra -march=rv64gc_zba_zbb_zbc_zbs -mabi=lp64d
INCLUDES := -DDASICS_NGINX_MODE1 -I$(LIBDASICS_ROOT)/include
.PHONY: all
all: $(BUILD_DIR)/dasics-dynamic

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/libdasics-probe.so: probe.c probe.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -fPIC -fno-builtin -fno-optimize-sibling-calls -shared -Wl,-soname,libdasics-probe.so -o $@ probe.c

$(BUILD_DIR)/dasics-dynamic: main.c probe.h $(BUILD_DIR)/libdasics-probe.so $(LIBDASICS_ARCHIVE)
	$(CC) $(CFLAGS) $(INCLUDES) -fno-pie -no-pie -Wl,--export-dynamic -Wl,-T,$(LIBDASICS_ROOT)/ld.lds -o $@ main.c $(LIBDASICS_ARCHIVE) -L$(BUILD_DIR) -Wl,--no-as-needed -ldasics-probe -L$(LEGACY_LIB_DIR) -l:libssl.so.3 -l:libcrypto.so.3 -Wl,--as-needed -Wl,-rpath,'$$ORIGIN/lib:$$ORIGIN'
