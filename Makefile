# Build/test driver for the tiny RISC-V kernel. See SPEC.md for the full spec.

CROSS ?= $(shell if command -v riscv64-unknown-elf-gcc >/dev/null 2>&1; then \
	          echo riscv64-unknown-elf-; \
	          elif command -v riscv64-elf-gcc >/dev/null 2>&1; then \
	          echo riscv64-elf-; \
	          fi)

ifeq ($(strip $(CROSS)),)
$(error No riscv64-unknown-elf-gcc or riscv64-elf-gcc found on PATH)
endif

CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
QEMU    := qemu-system-riscv64

# zicsr/zifencei are required for csrr/csrw/fence.i but no longer implied
# by "i" in newer binutils, so they must be listed explicitly.
ARCH_FLAGS := -march=rv64imac_zicsr_zifencei -mabi=lp64 -mcmodel=medany
CFLAGS  := $(ARCH_FLAGS) -ffreestanding -nostdlib -nostartfiles -std=c11 \
           -Wall -Wextra -g -O1 -Isrc
ASFLAGS := $(ARCH_FLAGS) -g
LDFLAGS := -T linker.ld -nostdlib

BUILD      := build
KERNEL_ELF := $(BUILD)/kernel.elf

SRCS_C := $(wildcard src/*.c)
SRCS_S := $(wildcard src/*.S)
# .S objects get a distinct suffix so e.g. trap.c and trap.S don't both
# want to produce build/trap.o.
OBJS   := $(patsubst src/%.c,$(BUILD)/%.o,$(SRCS_C)) \
          $(patsubst src/%.S,$(BUILD)/%.s.o,$(SRCS_S))

QEMU_FLAGS := -machine virt -nographic -bios none -m 128M -kernel $(KERNEL_ELF)

.PHONY: all clean check-env test run

all: $(KERNEL_ELF)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.s.o: src/%.S | $(BUILD)
	$(CC) $(ASFLAGS) -c $< -o $@

$(KERNEL_ELF): $(OBJS) linker.ld | $(BUILD)
	$(CC) $(ARCH_FLAGS) $(LDFLAGS) $(OBJS) -o $@

check-env:
	@echo "CROSS = $(CROSS)"
	@$(CC) --version | head -1
	@$(QEMU) --version | head -1

run: all
	$(QEMU) $(QEMU_FLAGS)

clean:
	rm -rf $(BUILD)

test:
	@for t in tests/test_m*.sh; do \
		echo "== $$t =="; \
		bash "$$t" || exit 1; \
	done
