# UNITER OS 0.1 — Bare-Metal x86_64 Kernel

UNITER OS 0.2 is a real, freestanding, bootable x86_64 operating system kernel written from scratch in C and GNU assembly. It boots directly from BIOS with zero host OS, zero libc, and zero simulation.

## Boot Artifacts

- `build/uniter.img` — 1.44 MiB raw/floppy bootable disk image (512-byte BIOS MBR at LBA 0 + flat 64-bit kernel binary at LBA 1).
- `build/uniter.iso` — Standards-compliant ISO-9660 + El Torito bootable CD/DVD image (1.44 MiB floppy emulation).
- `build/uniter_kernel.elf` — Linked 64-bit freestanding ELF kernel image (entry `_start64` at physical `0x10000`).

## How to Boot

### QEMU (GUI)
```bash
qemu-system-x86_64 -fda build/uniter.img -serial stdio
# or boot from ISO:
qemu-system-x86_64 -cdrom build/uniter.iso -serial stdio
```

### QEMU (Headless / Serial)
```bash
qemu-system-x86_64 -cdrom build/uniter.iso -nographic
```

### VirtualBox / VMware / Bochs
Attach `build/uniter.iso` as a CD/DVD optical drive (or `build/uniter.img` as a floppy disk) and power on the VM in Legacy BIOS mode.

### Real Hardware (USB)
Write `build/uniter.img` to a USB flash drive with `dd` or Rufus (DD mode), then boot in Legacy/CSM BIOS mode.

## Boot Sequence

1. BIOS loads the 512-byte MBR (`boot/boot.s`) at `0x7C00` (verified `0x55AA` signature).
2. Stage 1 enables the A20 gate, queries BIOS `INT 0x15 E820` physical memory map (`0x0500`), and reads the kernel binary from disk LBA 1..N into `0x10000` (with EDD `INT 0x13 AH=0x42` and CHS floppy fallback).
3. Stage 1 verifies x86_64 Long Mode via CPUID, builds identity-mapped 2 MiB huge-page tables covering the first 1 GiB (`0x1000..0x3FFF`), enables PAE + `EFER.LME` + paging, and jumps to 64-bit Long Mode at `0x10000`.
4. `boot/entry64.s` sets up the 64-bit stack at `0x90000`, zeros `.bss`, and calls `kernel_main()`.
5. `kernel_main()` initializes VGA, COM1 UART, 64-bit IDT + PIC 8259A remapping, 100 Hz PIT timer, PS/2 keyboard IRQ1, E820 PMM bitmap frame allocator, 256 KiB kernel heap, the UNITER module manager, the 1,536-entry feature catalog registry, and the `D:> ` core loop.

## Memory Map

| Address Range | Purpose |
| --- | --- |
| `0x00000500 - 0x00000807` | BIOS E820 memory map count and entries |
| `0x00001000 - 0x00003FFF` | PML4, PDPT, PD (1 GiB identity map, 2 MiB pages) |
| `0x00007C00 - 0x00007DFF` | Stage 1 MBR bootloader |
| `0x00010000 - _kernel_end` | UNITER 64-bit kernel (`.text`, `.rodata`, `.data`, `.bss`) |
| `0x00080000 - 0x00090000` | Initial 64-bit kernel stack |
| `0x000B8000 - 0x000B8F9F` | VGA 80x25 text-mode framebuffer |
| `0x00200000 - 0x0023FFFF` | Kernel heap (256 KiB) |

## Built-in Commands

`help`, `ver`, `uname`, `cpu`, `mem`, `lspci`, `time`, `date`, `uptime`, `modules`, `features [summary|domains|<domain>]`, `clear`, `echo <text>`, `color <fg> [bg]`, `peek <hex_addr>`, `reboot`, `halt`, `exit`, plus direct 64-bit integer arithmetic (`<num><op><num>` with `+`, `-`, `*`, `/`, `%`).

## Building from Source

```bash
make clean
make all
make verify
```

Requirements: `gcc`, `as`, `ld`, `objcopy`, `make`, `python3`. No cross-compiler, `nasm`, `grub-mkrescue`, or `xorriso` needed on x86_64 Linux.
