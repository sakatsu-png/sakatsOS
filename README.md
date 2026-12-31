# sakatsOS (x86_64 Hobby Operating System)

[![Build sakatsOS ISO](https://github.com)](https://github.com)
![Architecture](https://shields.io)
![License](https://shields.io)

**sakatsOS** is a 64-bit x86_64 operating system written from scratch in C and x86_64 Assembly without relying on any existing OS kernel or standard C library (`-ffreestanding`). It boots on both QEMU and real x86_64 PC hardware via GRUB (Multiboot2) and features a double-buffered GUI desktop environment, preemptive multitasking, Ring 3 user-space isolation, an ELF64 executable loader, and persistent ATA disk storage.

---

## Key Features

### 1. Kernel & Memory Architecture
- **64-bit Long Mode Bootstrap (`boot.asm`)**: Transitions from 32-bit protected mode to 64-bit Long Mode with 4-level paging (`PML4 -> PDPT -> PD -> PT`), GDT, TSS (`RSP0` per task), and SSE/FPU support.
- **Physical & Virtual Memory Management (`paging.c`, `heap.c`)**:
  - 4KB physical frame allocator (`alloc_frame`) starting at `32MB`.
  - Dynamic kernel heap (`kmalloc` / `kfree`) with block splitting and coalescing across `16MB–32MB`.
- **Interrupts & Exception Handling (`idt.c`)**: 256-entry IDT, 8259 PIC remapping (`IRQ 0–15` -> `32–47`), and a register/CR2 kernel panic screen on CPU exceptions.
- **Preemptive Multitasking (`task.c`)**: 100Hz PIT timer-driven round-robin scheduler with per-task kernel stacks and `TSS.RSP0` switching.

### 2. User Space & Application SDK
- **Ring 3 Privilege Isolation (`user.c`)**: Drops privilege via `iretq` and handles user requests safely through the `syscall` / `sysret` instruction interface (11 system calls covering text output, sound, graphics, keyboard, and file I/O).
- **ELF64 Binary Loader (`elf.c`)**: Parses `\x7FELF` headers and loads `PT_LOAD` segments into user virtual space (`0x40000000+`) with automatic `.bss` zero-initialization.
- **Application SDK (`apps/sakatsos_sdk.h`)**: Freestanding C header providing `printf`, `fill_rect`, `draw_rect`, `draw_text`, `getkey`, `getchar`, `beep`, `sleep_ms`, and file APIs.

### 3. GUI Desktop & Built-in Applications (`desktop.c`)
- **Double-Buffered Window Compositor**: Renders wallpapers, drop-shadowed draggable windows, Z-order focus management, a start menu, and a live taskbar uptime clock (`UP MM:SS`) without flickering.
- **Built-in Desktop Tools**:
  - **Terminal**: Interactive GUI shell supporting `help`, `ls`, `cat`, `write`, `save`, `exec`, `beep`, `reboot`, and `shutdown`.
  - **Color Palette & System Monitor**: Real-time desktop wallpaper theme switcher and system status viewer.
  - **Paint Canvas**: Multi-color freehand drawing pad with canvas reset.
- **External Ring 3 ELF Applications (`apps/`)**:
  - `notepad.elf` — File browser and text editor with persistent disk saving.
  - `calc_gui.elf` — Interactive 4-function GUI calculator.
  - `breakout.elf` — Arcade brick-breaker game with PC speaker sound effects.
  - `snake.elf` — Classic grid-based snake game.

### 4. Storage & Hardware Drivers
- **ATA PIO Disk Driver (`ata.c`)**: Auto-detects IDE/ATA drives across Primary/Secondary buses (skipping ATAPI CD-ROMs) and persists RAMFS files (`SKFS` format) across reboots.
- **PS/2 Mouse & JIS Keyboard Drivers (`mouse.c`, `kernel.c`)**: Hardware cursor rendering and Japanese JIS 106/109 keymap support.
- **PC Speaker Audio Driver (`sound.c`)**: PIT Channel 2 square-wave tone generator with timer-synchronized auto-stop.

---

## Memory Map

| Address Range | Description |
| :--- | :--- |
| `0x00000000 – 0x000FFFFF` | Low memory / BIOS area |
| `0x00100000 – 0x00FFFFFF` | Kernel binary (`kernel.bin`), page tables, and boot stacks |
| `0x01000000 – 0x01FFFFFF` | Kernel heap (`kmalloc` / `kfree`), RAMFS storage, and task stacks |
| `0x02000000 – 0x3FFFFFFF` | Physical page frame pool (`alloc_frame`) |
| `0x40000000 – 0x7FFFFFFF` | User space (`PAGE_USER`): ELF64 code/data & 32KB user stack |
| `0xFD000000+` | Linear framebuffer (`800x600x32bpp` VRAM) |

---

## Build & Run (Ubuntu / Debian)

### Prerequisites
```bash
sudo apt update
sudo apt install build-essential nasm grub-pc-bin grub-common xorriso mtools qemu-system-x86
```

### Build ISO and Run in QEMU
```bash
chmod +x run.sh
./run.sh
```
The script compiles all Ring 3 applications (`apps/*.c`), builds the 64-bit kernel, packages `sakatsOS.iso` via `grub-mkrescue`, creates a 16MB persistent virtual hard disk (`disk.img`), and launches QEMU with PC speaker audio enabled.

---

## Project Structure

```text
sakatsOS/
├── boot.asm          # Multiboot2 header, 32->64bit transition, GDT/TSS, IRQ & syscall stubs
├── linker.ld         # Kernel linker script (loads at 1MB)
├── grub.cfg          # GRUB bootloader configuration & initrd module list
├── run.sh            # Automated build, ISO creation, and QEMU launch script
├── kernel.c          # Kernel entry (kmain), JIS keyboard driver, fallback shell
├── desktop.c / .h    # Double-buffered window manager, taskbar, start menu, GUI terminal
├── user.c / .h       # Ring 3 transition & syscall dispatcher (syscalls 1–11)
├── elf.c / .h        # 64-bit ELF executable parser and loader
├── task.c / .h       # Preemptive round-robin scheduler
├── paging.c / .h     # Physical frame allocator & 4-level page table manager
├── heap.c / .h       # Dynamic kernel memory allocator (kmalloc / kfree)
├── idt.c / .h        # IDT setup, PIC remapping, and kernel panic handler
├── ramfs.c / .h      # In-memory filesystem with disk serialization
├── ata.c / .h        # ATA PIO hard disk driver
├── fb.c / .h         # Linear framebuffer & double-buffer compositor
├── vga.c / .h        # 8x8 bitmap font renderer
├── mouse.c / .h      # PS/2 mouse driver
├── sound.c / .h      # PIT Channel 2 PC speaker driver
└── apps/             # Ring 3 user-space SDK & ELF64 applications
    ├── sakatsos_sdk.h
    ├── elf64.ld
    ├── notepad.c
    ├── calc_gui.c
    ├── breakout.c
    ├── snake.c
    └── ...
```
