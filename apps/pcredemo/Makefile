APP_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
BUILD_DIR ?= $(APP_DIR)/build
TOOLCHAIN_BIN ?= /data/share/toolchain/riscv64-toolchain-libdasics/bin
CROSS_COMPILE := $(TOOLCHAIN_BIN)/riscv64-unknown-linux-gnu-
CC := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
OBJDUMP := $(CROSS_COMPILE)objdump
DESTDIR ?= $(if $(RISCV_ROOTFS_HOME),$(RISCV_ROOTFS_HOME)/rootfsimg/pcredemo,$(BUILD_DIR)/rootfs)
CFLAGS := -std=c11 -D_GNU_SOURCE -O2 -g -march=rv64gc -mabi=lp64d -mno-relax -msmall-data-limit=0 -fno-stack-protector -fno-builtin -Wall -Wextra -Werror -MMD -MP -I$(APP_DIR)/include
LDFLAGS := -nostdlib -static -no-pie -march=rv64gc -mabi=lp64d -Wl,--no-relax,-T,$(APP_DIR)/link.ld
SUPPORT := $(shell $(CC) -print-file-name=libgcc.a) $(shell $(CC) -print-file-name=libgcc_eh.a)
LIBS := -Wl,--start-group $(BUILD_DIR)/libc-trusted.a $(BUILD_DIR)/u_libpcre.a $(BUILD_DIR)/u_libc.a $(SUPPORT) -Wl,--end-group
COMMON := $(BUILD_DIR)/runtime.o $(BUILD_DIR)/entry.o
.PHONY: all build-only install clean FORCE
all: build-only
build-only: $(BUILD_DIR)/pcredemo $(BUILD_DIR)/pcredemo-runtime-check
$(BUILD_DIR):
	mkdir -p $@
$(BUILD_DIR)/prepared.json: FORCE | $(BUILD_DIR)
	python3 $(APP_DIR)/prepare.py --source $(APP_DIR) --build $(BUILD_DIR) --prefix $(CROSS_COMPILE)
$(BUILD_DIR)/%.o: $(APP_DIR)/%.c $(BUILD_DIR)/prepared.json
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/main.o: $(APP_DIR)/main.c $(BUILD_DIR)/prepared.json
	$(CC) $(CFLAGS) -c $< -o $@
	$(OBJCOPY) --redefine-syms=$(APP_DIR)/symbols.map $@
$(BUILD_DIR)/probe_asm.o: $(APP_DIR)/probes.S $(BUILD_DIR)/prepared.json
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/entry.o: $(APP_DIR)/entry.S $(BUILD_DIR)/prepared.json
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/pcredemo: $(BUILD_DIR)/main.o $(COMMON) $(BUILD_DIR)/prepared.json $(APP_DIR)/link.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$@.map -o $@ $(BUILD_DIR)/crt1.o $(BUILD_DIR)/main.o $(COMMON) $(LIBS)
	$(OBJDUMP) -d $@ > $@.dis
$(BUILD_DIR)/pcredemo-runtime-check: $(BUILD_DIR)/probes.o $(BUILD_DIR)/probe_asm.o $(COMMON) $(BUILD_DIR)/prepared.json $(APP_DIR)/link.ld
	$(CC) $(LDFLAGS) -Wl,-Map,$@.map -o $@ $(BUILD_DIR)/crt1.o $(BUILD_DIR)/probes.o $(BUILD_DIR)/probe_asm.o $(COMMON) $(LIBS)
	$(OBJDUMP) -d $@ > $@.dis
install: build-only
	install -d $(DESTDIR)/bin $(DESTDIR)/usr/bin $(DESTDIR)/usr/libexec $(DESTDIR)/etc/init.d
	install -m 755 $(BUILD_DIR)/pcredemo $(DESTDIR)/bin/pcredemo
	install -m 755 $(BUILD_DIR)/pcredemo-runtime-check $(DESTDIR)/usr/libexec/pcredemo-runtime-check
	install -m 755 $(APP_DIR)/pcredemo-test $(DESTDIR)/usr/bin/pcredemo-test
	install -m 755 $(APP_DIR)/rcS $(DESTDIR)/etc/init.d/rcS
	install -m 644 $(APP_DIR)/inittab $(DESTDIR)/etc/inittab
clean:
	python3 $(APP_DIR)/clean.py --build $(BUILD_DIR)
-include $(wildcard $(BUILD_DIR)/*.d)
