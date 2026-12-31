#include "idt.h"
#include "io.h"
#include "vga.h"
#include "sound.h"

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} __attribute__((packed));

struct idt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

struct registers {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} __attribute__((packed));

static struct idt_entry idt[256];
static struct idt_ptr idtr;

extern void load_idt(struct idt_ptr *ptr);
extern uint64_t isr_stub_table[32];
extern void irq0_handler(void);
extern void irq1_handler(void);
extern void irq12_handler(void);

static const char *exception_messages[32] = {
    "Division By Zero (#DE)", "Debug (#DB)", "Non Maskable Interrupt",
    "Breakpoint (#BP)", "Overflow (#OF)", "Bound Range Exceeded (#BR)",
    "Invalid Opcode (#UD)", "Device Not Available (#NM)", "Double Fault (#DF)",
    "Coprocessor Segment Overrun", "Invalid TSS (#TS)", "Segment Not Present (#NP)",
    "Stack-Segment Fault (#SS)", "General Protection Fault (#GP)", "Page Fault (#PF)",
    "Reserved", "x87 Floating-Point Exception (#MF)", "Alignment Check (#AC)",
    "Machine Check (#MC)", "SIMD Floating-Point Exception (#XM)",
    "Virtualization Exception (#VE)", "Control Protection Exception (#CP)",
    "Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor Injection Exception", "VMM Communication Exception",
    "Security Exception", "Reserved"
};

void exception_handler_c(struct registers *regs) {
    __asm__ volatile ("cli");
    stop_sound();

    uint8_t panic_color = 0x4F;
    clear_screen(panic_color);

    print("================================================================================\n", panic_color);
    print("  KERNEL PANIC! CPU Exception Occurred                                        \n", panic_color);
    print("================================================================================\n\n", panic_color);

    print("  Exception : ", panic_color);
    if (regs->int_no < 32) {
        print(exception_messages[regs->int_no], 0x4E);
    } else {
        print("Unknown Exception", 0x4E);
    }
    print(" (Vector ", panic_color);
    print_uint(regs->int_no, panic_color);
    print(")\n", panic_color);

    print("  Error Code: ", panic_color);
    print_hex(regs->err_code, panic_color);
    print("\n", panic_color);

    if (regs->int_no == 14) {
        uint64_t cr2;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        print("  Fault Addr: ", panic_color);
        print_hex(cr2, 0x4E);
        print(" (CR2)\n", panic_color);
    }

    print("\n--- CPU Registers ---\n", panic_color);
    print("  RIP: ", panic_color); print_hex(regs->rip, panic_color);
    print("  RSP: ", panic_color); print_hex(regs->rsp, panic_color); print("\n", panic_color);
    print("  RAX: ", panic_color); print_hex(regs->rax, panic_color);
    print("  RBX: ", panic_color); print_hex(regs->rbx, panic_color); print("\n", panic_color);

    print("\nSystem Halted. Please reboot.", 0x4E);

    while (1) {
        __asm__ volatile ("hlt");
    }
}

static void idt_set_gate(uint8_t num, uint64_t handler) {
    idt[num].offset_low  = handler & 0xFFFF;
    idt[num].selector    = 0x08;
    idt[num].ist         = 0;
    idt[num].type_attr   = 0x8E;
    idt[num].offset_mid  = (handler >> 16) & 0xFFFF;
    idt[num].offset_high = (handler >> 32) & 0xFFFFFFFF;
    idt[num].zero        = 0;
}

void pic_init(void) {
    outb(0x20, 0x11);
    outb(0xA0, 0x11);
    outb(0x21, 0x20);
    outb(0xA1, 0x28);
    outb(0x21, 0x04);
    outb(0xA1, 0x02);
    outb(0x21, 0x01);
    outb(0xA1, 0x01);

    // Master: 0xF8 = 11111000 (IRQ0:タイマー, IRQ1:キーボード, IRQ2:Slave接続 を許可)
    // Slave : 0xEF = 11101111 (IRQ12:マウス を許可)
    outb(0x21, 0xF8);
    outb(0xA1, 0xEF);
}

void timer_init(uint32_t frequency) {
    uint32_t divisor = 1193180 / frequency;
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
}

void idt_init(void) {
    uint8_t *p = (uint8_t *)idt;
    for (uint64_t i = 0; i < sizeof(idt); i++) {
        p[i] = 0;
    }

    for (int i = 0; i < 32; i++) {
        idt_set_gate(i, isr_stub_table[i]);
    }

    idt_set_gate(32, (uint64_t)irq0_handler);
    idt_set_gate(33, (uint64_t)irq1_handler);
    idt_set_gate(44, (uint64_t)irq12_handler); // IRQ12 = 32 + 12 = 44

    idtr.limit = sizeof(idt) - 1;
    idtr.base  = (uint64_t)&idt;
    load_idt(&idtr);
}
