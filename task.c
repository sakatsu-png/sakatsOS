#include "task.h"
#include "heap.h"
#include "vga.h"

#define MAX_TASKS 8
#define STACK_SIZE 16384

struct task {
    int id;
    char name[24];
    uint64_t rsp;
    uint64_t stack_base;
    int active;
};

static struct task tasks[MAX_TASKS];
static int current_task = 0;
static int scheduler_enabled = 0;

extern void set_tss_rsp0(uint64_t rsp0);

static void copy_name(char *dst, const char *src) {
    int i = 0;
    while (i < 23 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

void task_init(void) {
    for (int i = 0; i < MAX_TASKS; i++) {
        tasks[i].active = 0;
        tasks[i].rsp = 0;
        tasks[i].stack_base = 0;
    }

    tasks[0].id = 0;
    copy_name(tasks[0].name, "kernel_shell");
    tasks[0].active = 1;
    current_task = 0;
    scheduler_enabled = 1;
}

int task_create(const char *name, void (*entry)(void)) {
    __asm__ volatile ("cli");

    int slot = -1;
    for (int i = 1; i < MAX_TASKS; i++) {
        if (!tasks[i].active) {
            slot = i;
            break;
        }
    }
    if (slot == -1) {
        __asm__ volatile ("sti");
        return -1;
    }

    uint64_t stack_mem = (uint64_t)kmalloc(STACK_SIZE);
    if (!stack_mem) {
        __asm__ volatile ("sti");
        return -2;
    }

    uint64_t stack_top = stack_mem + STACK_SIZE;
    uint64_t *sp = (uint64_t *)stack_top;

    // iretq がポップする5つの値 (SS, RSP, RFLAGS, CS, RIP)
    *(--sp) = 0x10;             // Kernel Data (0x10)
    *(--sp) = stack_top;        // 初期RSP
    *(--sp) = 0x202;            // RFLAGS (IF=1)
    *(--sp) = 0x08;             // Kernel Code (0x08)
    *(--sp) = (uint64_t)entry;  // RIP

    // 15個の汎用レジスタ (rax..r15)
    for (int i = 0; i < 15; i++) {
        *(--sp) = 0;
    }

    tasks[slot].id = slot;
    copy_name(tasks[slot].name, name);
    tasks[slot].stack_base = stack_mem;
    tasks[slot].rsp = (uint64_t)sp;
    tasks[slot].active = 1;

    __asm__ volatile ("sti");
    return slot;
}

void task_exit(void) {
    __asm__ volatile ("cli");
    if (current_task > 0) {
        tasks[current_task].active = 0;
        if (tasks[current_task].stack_base) {
            kfree((void *)tasks[current_task].stack_base);
            tasks[current_task].stack_base = 0;
        }
    }
    __asm__ volatile ("sti");
    // 次のタイマー割り込みが来た瞬間にスケジューラが別タスクへ切り替える
    while (1) {
        __asm__ volatile ("hlt");
    }
}

uint64_t task_schedule(uint64_t current_rsp) {
    if (!scheduler_enabled) {
        return current_rsp;
    }

    if (tasks[current_task].active) {
        tasks[current_task].rsp = current_rsp;
    }

    int next = 0;
    for (int i = 1; i <= MAX_TASKS; i++) {
        int candidate = (current_task + i) % MAX_TASKS;
        if (tasks[candidate].active) {
            next = candidate;
            break;
        }
    }

    current_task = next;

    // 次のタスクが専用カーネルスタックを持っていれば TSS.RSP0 も切り替える
    if (tasks[current_task].stack_base != 0) {
        set_tss_rsp0(tasks[current_task].stack_base + STACK_SIZE);
    }

    return tasks[current_task].rsp;
}

void task_list(void) {
    print("ID  Name                    Status\n", 0x0B);
    print("------------------------------------\n", 0x07);
    for (int i = 0; i < MAX_TASKS; i++) {
        if (tasks[i].active) {
            print_uint(tasks[i].id, 0x0E);
            print("   ", 0x0F);
            print(tasks[i].name, 0x0F);
            int len = 0;
            while (tasks[i].name[len]) len++;
            for (int s = len; s < 24; s++) putchar_color(' ', 0x0F);
            print(i == current_task ? "RUNNING\n" : "READY\n", 0x0A);
        }
    }
}
