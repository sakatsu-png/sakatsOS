#include "rtl8139.h"
#include "sb16.h"
#include "desktop.h"
#include <stdint.h>
#include "io.h"
#include "vga.h"
#include "fb.h"
#include "mouse.h"
#include "sound.h"
#include "heap.h"
#include "idt.h"
#include "paging.h"
#include "ramfs.h"
#include "multiboot.h"
#include "task.h"
#include "user.h"

#define CMD_BUF_SIZE 128

volatile uint64_t ticks = 0;
int in_gfx_demo = 0;
volatile int user_mode_active = 0;

#define KEY_QUEUE_SIZE 32
static volatile char key_queue[KEY_QUEUE_SIZE];
static volatile int kq_head = 0;
static volatile int kq_tail = 0;

void push_user_key(char ch) {
    int next = (kq_head + 1) % KEY_QUEUE_SIZE;
    if (next != kq_tail) {
        key_queue[kq_head] = ch;
        kq_head = next;
    }
}

char pop_user_key(void) {
    if (kq_head == kq_tail) return 0;
    char ch = key_queue[kq_tail];
    kq_tail = (kq_tail + 1) % KEY_QUEUE_SIZE;
    return ch;
}

static int shift_pressed = 0;
static char cmd_buffer[CMD_BUF_SIZE];
static int cmd_len = 0;
static volatile int melody_requested = 0;
static int bg_task_started = 0;
static volatile int user_app_mode = 0;
static char exec_target[32];
static volatile int exec_requested = 0;

static void bg_clock_task(void) {
    uint64_t counter = 0;
    while (1) {
        fb_fill_rect(680, 4, 114, 18, 0x001E293B);
        uint32_t colors[4] = {0x00FF5555, 0x0055FF55, 0x0055FFFF, 0x00FFFF55};
        fb_fill_rect(686, 8, 10, 10, colors[counter % 4]);
        uint32_t sec = (uint32_t)((ticks / 100) % 60);
        fb_fill_rect(704, 10, sec + 2, 6, 0x0038BDF8);
        counter++;
        for (volatile int d = 0; d < 500000; d++) {
            __asm__ volatile ("nop");
        }
    }
}

static int strcmp(const char *s1, const char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char *)s1 - *(const unsigned char *)s2;
}

static int strncmp(const char *s1, const char *s2, int n) {
    for (int i = 0; i < n; i++) {
        if (s1[i] != s2[i] || s1[i] == '\0' || s2[i] == '\0') {
            return (unsigned char)s1[i] - (unsigned char)s2[i];
        }
    }
    return 0;
}

static void handle_write_command(const char *args) {
    char filename[32];
    int i = 0;
    while (args[i] != '\0' && args[i] != ' ' && i < 31) {
        filename[i] = args[i];
        i++;
    }
    filename[i] = '\0';

    if (filename[0] == '\0' || args[i] != ' ' || args[i + 1] == '\0') {
        print("Usage: write <filename> <text>\n", 0x0C);
        return;
    }

    if (ramfs_write(filename, &args[i + 1]) == 0) {
        print("Saved: ", 0x0A);
        print(filename, 0x0F);
        putchar_color('\n', 0x0F);
    }
}

static void execute_command(const char *cmd) {
    if (cmd[0] == '\0') {
        return;
    } else if (strcmp(cmd, "help") == 0) {
        print("Commands: help, clear, desktop, exec <app>, ps, spawn, gfx, ls, cat, write, rm, save, beep, melody, reboot, shutdown\n", 0x0B);
    } else if (strcmp(cmd, "clear") == 0) {
        in_gfx_demo = 0;
        clear_screen(0x0F);
        mouse_redraw();
    } else if (strncmp(cmd, "exec ", 5) == 0) {
        const char *fname = cmd + 5;
        int i = 0;
        while (fname[i] != '\0' && i < 31) {
            exec_target[i] = fname[i];
            i++;
        }
        exec_target[i] = '\0';
        exec_requested = 1;
    } else if (strcmp(cmd, "runuser") == 0) {
        user_app_mode = 1;
    } else if (strcmp(cmd, "runevil") == 0) {
        user_app_mode = 2;
    } else if (strcmp(cmd, "ps") == 0) {
        task_list();
    } else if (strcmp(cmd, "spawn") == 0) {
        if (!bg_task_started && task_create("bg_monitor", bg_clock_task) > 0) {
            bg_task_started = 1;
            print("Spawned background task! Watch top-right.\n", 0x0A);
        }
    } else if (strcmp(cmd, "desktop") == 0) {
        desktop_start();
    } else if (strcmp(cmd, "gfx") == 0) {
        in_gfx_demo = 1;
        fb_draw_demo();
        mouse_redraw();
    } else if (strcmp(cmd, "uptime") == 0) {
        print("Uptime: ", 0x0F);
        print_uint(ticks / 100, 0x0E);
        print("s\n", 0x0F);
    } else if (strncmp(cmd, "echo ", 5) == 0) {
        print(cmd + 5, 0x0F);
        putchar_color('\n', 0x0F);
    } else if (strcmp(cmd, "ls") == 0) {
        ramfs_list();
    } else if (strncmp(cmd, "cat ", 4) == 0) {
        if (ramfs_read(cmd + 4) != 0) print("File not found.\n", 0x0C);
    } else if (strncmp(cmd, "write ", 6) == 0) {
        handle_write_command(cmd + 6);
    } else if (strncmp(cmd, "rm ", 3) == 0) {
        if (ramfs_delete(cmd + 3) == 0) print("Deleted.\n", 0x0E);
        else print("File not found.\n", 0x0C);
    } else if (strcmp(cmd, "save") == 0) {
        int n = ramfs_save_disk();
        if (n >= 0) {
            print("Saved ", 0x0A);
            print_uint((uint64_t)n, 0x0E);
            print(" files to disk.\n", 0x0A);
        } else {
            print("Disk save failed.\n", 0x0C);
        }
    } else if (strcmp(cmd, "beep") == 0) {
        request_beep(440, 20);
    } else if (strcmp(cmd, "melody") == 0) {
        melody_requested = 1;
    } else if (strcmp(cmd, "shutdown") == 0) {
        print("Shutting down sakatsOS... Goodbye!\n", 0x0E);
        __asm__ volatile ("cli");
        outw(0x604, 0x2000);   // QEMU ACPI poweroff
        outw(0xB004, 0x2000);  // Bochs / older QEMU poweroff
        while (1) { __asm__ volatile ("hlt"); }
    } else if (strcmp(cmd, "reboot") == 0) {
        print("Rebooting sakatsOS...\n", 0x0E);
        __asm__ volatile ("cli");
        outb(0x64, 0xFE);      // PS/2 controller CPU reset
        while (1) { __asm__ volatile ("hlt"); }
    } else {
        print("Unknown command: ", 0x0C);
        print(cmd, 0x0F);
        print("\n", 0x0F);
    }
}

// 日本語 JIS 106/109 キーボード配列テーブル
static const char scancode_normal[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '^', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '@', '[', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', ':', 0,
    0, ']', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0, ' ',
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    '\\', 0, 0, 0, 0, 0, 0, 0, 0, 0, '\\', 0, 0 // 0x73 (115): ろ(_), 0x7D (125): ￥(|)
};

static const char scancode_shift[128] = {
    0,  27, '!', '"', '#', '$', '%', '&', '\'', '(', ')', '~', '=', '~', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '`', '{', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', '+', '*', 0,
    0, '}', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0, ' ',
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    '_', 0, 0, 0, 0, 0, 0, 0, 0, 0, '|', 0, 0    // 0x73: Shift+ろ = '_', 0x7D: Shift+￥ = '|'
};

uint64_t timer_handler_c(uint64_t current_rsp) {
    ticks++;
    sound_timer_tick();
    desktop_tick();
    outb(0x20, 0x20);
    return task_schedule(current_rsp);
}

void keyboard_handler_c(void) {
    uint8_t scancode = inb(0x60);

    if (scancode == 0x2A || scancode == 0x36) {
        shift_pressed = 1;
    } else if (scancode == 0xAA || scancode == 0xB6) {
        shift_pressed = 0;
    } else if (!(scancode & 0x80) && scancode < 128) {
        // 1. 最優先: Ring 3 ユーザーアプリ実行中は必ずアプリ用キーキューへ送る
        if (user_mode_active) {
            if (scancode == 0x48) { push_user_key('w'); outb(0x20, 0x20); return; }
            if (scancode == 0x50) { push_user_key('s'); outb(0x20, 0x20); return; }
            if (scancode == 0x4B) { push_user_key('a'); outb(0x20, 0x20); return; }
            if (scancode == 0x4D) { push_user_key('d'); outb(0x20, 0x20); return; }
            char uc = shift_pressed ? scancode_shift[scancode] : scancode_normal[scancode];
            if (uc != 0) push_user_key(uc);
            outb(0x20, 0x20);
            return;
        }
        // 2. 次にデスクトップ表示中ならデスクトップへ送る
        if (desktop_is_active()) {
            if (scancode == 0x01) {
                desktop_stop();
            } else {
                char dc = shift_pressed ? scancode_shift[scancode] : scancode_normal[scancode];
                if (dc != 0) desktop_on_key(dc);
            }
            outb(0x20, 0x20);
            return;
        }
        if (0) {
            if (scancode == 0x48) { push_user_key('w'); outb(0x20, 0x20); return; }
            if (scancode == 0x50) { push_user_key('s'); outb(0x20, 0x20); return; }
            if (scancode == 0x4B) { push_user_key('a'); outb(0x20, 0x20); return; }
            if (scancode == 0x4D) { push_user_key('d'); outb(0x20, 0x20); return; }
            char uc = shift_pressed ? scancode_shift[scancode] : scancode_normal[scancode];
            if (uc != 0) push_user_key(uc);
            outb(0x20, 0x20);
            return;
        }
        char c = shift_pressed ? scancode_shift[scancode] : scancode_normal[scancode];
        if (c != 0) {
            if (c == '\n') {
                putchar_color('\n', 0x0F);
                cmd_buffer[cmd_len] = '\0';
                execute_command(cmd_buffer);
                cmd_len = 0;
                if (!in_gfx_demo && user_app_mode == 0 && exec_requested == 0) {
                    print("sakatsOS> ", 0x0A);
                }
            } else if (c == '\b') {
                if (cmd_len > 0) {
                    cmd_len--;
                    putchar_color('\b', 0x0F);
                }
            } else {
                if (cmd_len < CMD_BUF_SIZE - 1) {
                    cmd_buffer[cmd_len++] = c;
                    putchar_color(c, 0x0F);
                }
            }
        }
    }

    outb(0x20, 0x20);
}

void kmain(uint64_t mb2_addr) {
    pmm_init();
    heap_init();
    ramfs_init();
    task_init();
    user_init();

    multiboot_load_modules(mb2_addr);
    ramfs_load_disk();

    print("Welcome to sakatsOS! Try 'exec hello.bin' or 'exec calc.bin'.\n", 0x0B);
    print("sakatsOS> ", 0x0A);

    pic_init();
    timer_init(100);
    idt_init();
    mouse_init();
    sb16_init();
    rtl8139_init();

    __asm__ volatile ("sti");

    // 起動時から直接デスクトップ環境へ入る
    desktop_start();

    while (1) {
        process_beep_request();
        desktop_render_frame();

        if (melody_requested) {
            melody_requested = 0;
            uint32_t notes[8] = {262, 294, 330, 349, 392, 440, 494, 523};
            for (int i = 0; i < 8; i++) {
                beep(notes[i], 15);
                sleep_ticks(3);
            }
        }

        if (user_app_mode != 0) {
            int mode = user_app_mode;
            user_app_mode = 0;
            run_user_app(mode == 2);
        }

        if (exec_requested) {
            exec_requested = 0;
            exec_user_binary(exec_target);
        }

        __asm__ volatile ("hlt");
    }
}
