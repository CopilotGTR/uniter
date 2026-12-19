# UNITER OS 0.2 - Real Bare-Metal x86_64 Kernel Build System

AS       = as
CC       = gcc
LD       = ld
OBJCOPY  = objcopy
PYTHON   = python3

CFLAGS   = -std=c11 -O2 -ffreestanding -fno-builtin -nostdlib -fno-pie \
           -fno-stack-protector -mno-red-zone -mno-mmx -mno-sse -mno-sse2 \
           -mcmodel=small --param=min-pagesize=0 -Wall -Wextra -Iinclude

LDFLAGS  = -nostdlib -static -z max-page-size=0x1000 -z noexecstack -T linker.ld

BUILD    = build
C_SRCS   = src/kernel.c \
           src/arch/idt.c \
           src/arch/pit.c \
           src/drivers/vga.c \
           src/drivers/serial.c \
           src/drivers/keyboard.c \
           src/drivers/rtc.c \
           src/drivers/pci.c \
           src/mm/pmm.c \
           src/mm/heap.c \
           src/lib/kstring.c \
           src/core/core.c \
           src/core/module_manager.c \
           src/core/registry.c

ASM_OBJS = $(BUILD)/entry64.o $(BUILD)/isr.o
C_OBJS   = $(patsubst src/%.c,$(BUILD)/%.o,$(C_SRCS))

.PHONY: all clean iso verify

all: $(BUILD)/uniter.img $(BUILD)/uniter.iso

$(BUILD)/entry64.o: boot/entry64.s
	@mkdir -p $(dir $@)
	$(AS) --64 $< -o $@

$(BUILD)/isr.o: src/arch/isr.s
	@mkdir -p $(dir $@)
	$(AS) --64 $< -o $@

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/uniter_kernel.elf: $(ASM_OBJS) $(C_OBJS) linker.ld
	$(LD) $(LDFLAGS) $(ASM_OBJS) $(C_OBJS) -o $@

$(BUILD)/uniter_kernel.bin: $(BUILD)/uniter_kernel.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/boot.bin: boot/boot.s $(BUILD)/uniter_kernel.bin
	@SECTORS=$$(( ( $$(wc -c < $(BUILD)/uniter_kernel.bin) + 511 ) / 512 )); \
	echo "Kernel sectors to load: $$SECTORS ($$(wc -c < $(BUILD)/uniter_kernel.bin) bytes)"; \
	$(AS) --64 --defsym KERNEL_SECTORS=$$SECTORS $< -o $(BUILD)/boot.o; \
	$(LD) -Ttext 0x7C00 --oformat binary -e _boot_start $(BUILD)/boot.o -o $@; \
	SIZE=$$(wc -c < $@); \
	echo "Bootloader size: $$SIZE bytes"; \
	if [ "$$SIZE" -ne 512 ]; then echo "ERROR: boot.bin must be 512 bytes, got $$SIZE"; exit 1; fi

$(BUILD)/uniter.img: $(BUILD)/boot.bin $(BUILD)/uniter_kernel.bin
	dd if=/dev/zero of=$@ bs=512 count=2880 status=none
	dd if=$(BUILD)/boot.bin of=$@ bs=512 count=1 conv=notrunc status=none
	dd if=$(BUILD)/uniter_kernel.bin of=$@ bs=512 seek=1 conv=notrunc status=none
	@echo "Built bootable raw/floppy disk image: $@ (1474560 bytes)"

$(BUILD)/uniter.iso: $(BUILD)/uniter.img tools/make_iso.py
	$(PYTHON) tools/make_iso.py $(BUILD)/uniter.img $@
	@echo "Built El Torito bootable ISO image: $@"

iso: $(BUILD)/uniter.iso

verify: all
	@echo "=== Checking MBR signature (offset 510..511 must be 55 aa) ==="
	@od -An -tx1 -j 510 -N 2 $(BUILD)/uniter.img
	@echo "=== Checking ELF entry point ==="
	@readelf -h $(BUILD)/uniter_kernel.elf | grep -E "Class|Machine|Type|Entry"
	@echo "=== Checking undefined symbols (must be empty) ==="
	@nm -u $(BUILD)/uniter_kernel.elf || true
	@echo "=== Checking dynamic relocations (must be none) ==="
	@readelf -r $(BUILD)/uniter_kernel.elf || true

clean:
	rm -rf $(BUILD)
