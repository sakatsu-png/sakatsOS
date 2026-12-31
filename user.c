#include "desktop.h"
volatile int return_to_desktop = 0;
#include "user.h"
#include "paging.h"
#include "vga.h"
#include "fb.h"
#include "mouse.h"
#include "sound.h"
#include "ramfs.h"
#include "elf.h"
#include "task.h"

#define FLAT_CODE_VADDR  0x40000000ULL
#define USER_STACK_VADDR 0x40100000ULL

extern void setup_tss_and_syscall(void);
extern void enter_user_mode(uint64_t user_rip, uint64_t user_rsp);
extern uint8_t user_prog_good_start[];
extern uint8_t user_prog_good_end[];
extern uint8_t user_prog_evil_start[];
extern uint8_t user_prog_evil_end[];

extern volatile int user_mode_active;
extern char pop_user_key(void);

static char pending_exec_name[32];

void user_init(void) {
    setup_tss_and_syscall();
}

uint64_t syscall_handler_c(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5) {
    (void)arg2;
    if (num == 1) {
        print((const char *)arg1, 0x0E);
        return 0;
    } else if (num == 2) {
        request_beep((uint32_t)arg1, 12);
        return 0;
    } else if (num == 3) {
        user_mode_active = 0;
        if (return_to_desktop) {
            return_to_desktop = 0;
            desktop_resume();
        } else {
            clear_screen(0x0F);
            mouse_redraw();
            print("[Kernel] User task finished cleanly!\nsakatsOS> ", 0x0A);
        }
        task_exit();
        return 0;
    } else if (num == 4) {
        return 0;
    } else if (num == 5) {
        fb_fill_rect((uint32_t)arg1, (uint32_t)arg2, (uint32_t)arg3, (uint32_t)arg4, (uint32_t)arg5);
        return 0;
    } else if (num == 6) {
        fb_clear((uint32_t)arg1);
        mouse_redraw();
        return 0;
    } else if (num == 7) {
        return (uint64_t)(uint8_t)pop_user_key();
    } else if (num == 8) {
        if (arg3 < 0x40000000ULL) return (uint64_t)-1;
        fb_draw_string((int)arg1, (int)arg2, (const char *)arg3, (uint32_t)arg4);
        return 0;
    } else if (num == 9) {
        // SYS_FILE_LIST: arg1 = index, arg2 = out_name_buf
        if (arg2 < 0x40000000ULL) return 0;
        const char *name = ramfs_get_name_at((int)arg1);
        if (!name) return 0;
        char *dst = (char *)arg2;
        int i = 0;
        while (name[i] != '\0' && i < 31) { dst[i] = name[i]; i++; }
        dst[i] = '\0';
        return 1;
    } else if (num == 10) {
        // SYS_FILE_READ: arg1 = filename, arg2 = out_buf, arg3 = max_len
        if (arg1 < 0x40000000ULL || arg2 < 0x40000000ULL) return (uint64_t)-1;
        const char *txt = ramfs_get_text((const char *)arg1);
        if (!txt) return (uint64_t)-1;
        char *dst = (char *)arg2;
        uint64_t max_len = arg3;
        uint64_t i = 0;
        while (txt[i] != '\0' && i + 1 < max_len) { dst[i] = txt[i]; i++; }
        dst[i] = '\0';
        return i;
    } else if (num == 11) {
        // SYS_FILE_WRITE + DISK SAVE: arg1 = filename, arg2 = content
        if (arg1 < 0x40000000ULL || arg2 < 0x40000000ULL) return (uint64_t)-1;
        if (ramfs_write((const char *)arg1, (const char *)arg2) != 0) return (uint64_t)-1;
        ramfs_save_disk();
        return 0;
        } else if (num == 12) {
        int mx = 0, my = 0, btn = 0;
        mouse_get_state(&mx, &my, &btn);
        return ((uint64_t)(btn & 1) << 32) | ((uint64_t)(my & 0xFFFF) << 16) | (uint64_t)(mx & 0xFFFF);
    }
    return (uint64_t)-1;
}

static uint64_t alloc_user_stack(void) {
    for (uint64_t s = 0; s < 8; s++) {
        uint64_t stack_phys = alloc_frame();
        map_page(USER_STACK_VADDR + s * PAGE_SIZE, stack_phys, PAGE_USER | PAGE_WRITABLE);
    }
    return USER_STACK_VADDR + 4 * PAGE_SIZE - 8;
}

void run_user_app(int evil_mode) {
    uint64_t code_phys = alloc_frame();
    map_page(FLAT_CODE_VADDR, code_phys, PAGE_USER | PAGE_WRITABLE);
    uint64_t user_rsp = alloc_user_stack();

    const uint8_t *src = evil_mode ? user_prog_evil_start : user_prog_good_start;
    uint64_t size = evil_mode
        ? (uint64_t)(user_prog_evil_end - user_prog_evil_start)
        : (uint64_t)(user_prog_good_end - user_prog_good_start);

    uint8_t *dst = (uint8_t *)FLAT_CODE_VADDR;
    for (uint64_t i = 0; i < size; i++) {
        dst[i] = src[i];
    }

    user_mode_active = 1;
    enter_user_mode(FLAT_CODE_VADDR, user_rsp);
}

// 別スレッドとして実行されるユーザーアプリのエントリー関数
static void user_app_thread(void) {
    uint64_t size = 0;
    const uint8_t *bin_data = ramfs_get_data(pending_exec_name, &size);
    if (!bin_data || size == 0) {
        print("exec: file not found: ", 0x0C);
        print(pending_exec_name, 0x0F);
        print("\nsakatsOS> ", 0x0A);
        task_exit();
        return;
    }

    uint64_t entry_point = 0;
    if (size >= 4 && bin_data[0] == 0x7F && bin_data[1] == 'E' &&
        bin_data[2] == 'L' && bin_data[3] == 'F') {
        entry_point = elf_load(bin_data, size);
        if (entry_point == 0) {
            print("sakatsOS> ", 0x0A);
            task_exit();
            return;
        }
    } else {
        uint64_t num_pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
        for (uint64_t p = 0; p < num_pages; p++) {
            uint64_t phys = alloc_frame();
            map_page(FLAT_CODE_VADDR + p * PAGE_SIZE, phys, PAGE_USER | PAGE_WRITABLE);
        }
        uint8_t *dst = (uint8_t *)FLAT_CODE_VADDR;
        for (uint64_t i = 0; i < size; i++) {
            dst[i] = bin_data[i];
        }
        entry_point = FLAT_CODE_VADDR;
    }

    uint64_t user_rsp = alloc_user_stack();
    while (pop_user_key() != 0) {}

    user_mode_active = 1;
    enter_user_mode(entry_point, user_rsp);
}

void exec_user_binary(const char *filename) {
    int i = 0;
    while (filename[i] != '\0' && i < 31) {
        pending_exec_name[i] = filename[i];
        i++;
    }
    pending_exec_name[i] = '\0';

    int tid = task_create(pending_exec_name, user_app_thread);
    if (tid < 0) {
        print("exec: failed to create user task\nsakatsOS> ", 0x0C);
    }
}
