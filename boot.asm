bits 32
section .multiboot
align 8
header_start:
    dd 0xe85250d6
    dd 0
    dd header_end - header_start
    dd -(0xe85250d6 + 0 + (header_end - header_start))

    align 8
    dw 5
    dw 0
    dd 20
    dd 800
    dd 600
    dd 32

    align 8
    dw 0
    dw 0
    dd 8
header_end:

section .bss
align 4096
p4_table: resb 4096
p3_table: resb 4096
p2_table: resb 4096 * 4
stack_bottom: resb 16384
stack_top:

syscall_stack_bottom: resb 16384
syscall_stack_top:

tss_stack_bottom: resb 16384
tss_stack_top:

align 16
tss64: resb 104

section .data
user_saved_rsp: dq 0

section .text
global _start
global load_idt
global isr_stub_table
global irq0_handler
global irq1_handler
global irq12_handler
global setup_tss_and_syscall
global set_tss_rsp0
global enter_user_mode
global user_prog_good_start
global user_prog_good_end
global user_prog_evil_start
global user_prog_evil_end
extern kmain
extern exception_handler_c
extern timer_handler_c
extern keyboard_handler_c
extern mouse_handler_c
extern syscall_handler_c

_start:
    mov esp, stack_top
    mov edi, ebx

    mov eax, p3_table
    or eax, 0b11
    mov [p4_table], eax

    ; PDPTの0, 2, 3番だけ紐付け（1番=0x40000000〜0x7FFFFFFFはユーザー空間用に空ける）
    mov eax, p2_table
    or eax, 0b11
    mov [p3_table + 0 * 8], eax

    mov eax, p2_table + 4096 * 2
    or eax, 0b11
    mov [p3_table + 2 * 8], eax

    mov eax, p2_table + 4096 * 3
    or eax, 0b11
    mov [p3_table + 3 * 8], eax

    mov ecx, 0
.map_p2:
    mov eax, 0x200000
    mul ecx
    or eax, 0b10000011
    mov [p2_table + ecx * 8], eax
    inc ecx
    cmp ecx, 2048
    jne .map_p2

    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax

    mov eax, p4_table
    mov cr3, eax

    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr

    mov eax, cr0
    or eax, 1 << 31
    mov cr0, eax

    lgdt [gdt64.pointer]
    jmp gdt64.kcode:long_mode_start

bits 64
long_mode_start:
    mov ax, gdt64.kdata
    mov ss, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    ; FPU と SSE 命令を有効化 (CR0.EM=0, CR0.MP=1, CR4.OSFXSR=1, CR4.OSXMMEXCPT=1)
    mov rax, cr0
    and ax, 0xFFFB      ; EM (bit 2) をクリア
    or ax, 0x2          ; MP (bit 1) をセット
    mov cr0, rax

    mov rax, cr4
    or ax, (1 << 9) | (1 << 10) ; OSFXSR & OSXMMEXCPT をセット
    mov cr4, rax

    call kmain
.halt:
    hlt
    jmp .halt

load_idt:
    lidt [rdi]
    ret

set_tss_rsp0:
    mov [tss64 + 4], rdi
    ret

setup_tss_and_syscall:
    mov rax, tss_stack_top
    mov [tss64 + 4], rax

    mov rax, tss64
    mov rbx, gdt64.tss_desc
    mov word [rbx], 103
    mov word [rbx + 2], ax
    shr rax, 16
    mov byte [rbx + 4], al
    mov byte [rbx + 5], 0x89
    mov byte [rbx + 6], 0x00
    mov byte [rbx + 7], ah
    shr rax, 16
    mov dword [rbx + 8], eax
    mov dword [rbx + 12], 0

    mov ax, 0x28
    ltr ax

    ; EFER.SCE = 1
    mov ecx, 0xC0000080
    rdmsr
    or eax, 1
    wrmsr

    ; STAR MSR:
    ; Kernel CS = 0x08
    ; User Base = 0x13 (sysretq で CS = 0x13+16 = 0x23, SS = 0x13+8 = 0x1B になる！)
    mov ecx, 0xC0000081
    xor eax, eax
    mov edx, (0x0013 << 16) | 0x0008
    wrmsr

    ; LSTAR MSR
    mov ecx, 0xC0000082
    mov rax, syscall_entry
    mov rdx, rax
    shr rdx, 32
    wrmsr

    ; SFMASK MSR (IF=0x200 をクリア)
    mov ecx, 0xC0000084
    mov eax, 0x200
    xor edx, edx
    wrmsr
    ret

enter_user_mode:
    cli
    mov ax, 0x1B
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push 0x1B
    push rsi
    push 0x202
    push 0x23
    push rdi
    iretq

syscall_entry:
    mov [user_saved_rsp], rsp
    mov rsp, syscall_stack_top

    push rcx                ; user RIP
    push r11                ; user RFLAGS
    push qword [user_saved_rsp]

    ; syscall規約: rax=num, rdi=a1, rsi=a2, rdx=a3, r10=a4, r8=a5
    ; C言語関数 syscall_handler_c(num, a1, a2, a3, a4, a5) -> (rdi, rsi, rdx, rcx, r8, r9)
    mov r9, r8              ; a5 -> r9
    mov r8, r10             ; a4 -> r8
    mov rcx, rdx            ; a3 -> rcx
    mov rdx, rsi            ; a2 -> rdx
    mov rsi, rdi            ; a1 -> rsi
    mov rdi, rax            ; num -> rdi
    call syscall_handler_c

    pop qword [user_saved_rsp]
    pop r11
    pop rcx
    mov rsp, [user_saved_rsp]
    o64 sysret

; --- 位置独立な Ring 3 ユーザープログラム (0x40000000 にコピーされて動く) ---
user_prog_good_start:
    ; syscall(1, msg) -> SYS_PRINT
    mov rax, 1
    lea rdi, [rel .msg]      ; RIP相対アドレッシングで自分自身の直後の文字列を指す！
    syscall

    ; syscall(2, 523) -> SYS_BEEP
    mov rax, 2
    mov rdi, 523
    syscall

    ; syscall(3) -> SYS_EXIT
    mov rax, 3
    syscall
.loop:
    jmp .loop
.msg:
    db "[Ring 3 App] Hello from User Mode via syscall!", 10, 0
user_prog_good_end:

; --- 違反プログラム (Ring 3 で特権命令 cli を実行 -> #GP 発生) ---
user_prog_evil_start:
    cli
    jmp $
user_prog_evil_end:

isr_common_stub:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rdi, rsp
    call exception_handler_c
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16
    iretq

%macro ISR_NOERR 1
isr_stub_%1:
    push 0
    push %1
    jmp isr_common_stub
%endmacro

%macro ISR_ERR 1
isr_stub_%1:
    push %1
    jmp isr_common_stub
%endmacro

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR   21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR   29
ISR_ERR   30
ISR_NOERR 31

irq0_handler:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    mov rdi, rsp
    call timer_handler_c
    mov rsp, rax

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    iretq

%macro IRQ_STUB 2
%1:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    call %2
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    iretq
%endmacro

IRQ_STUB irq1_handler,  keyboard_handler_c
IRQ_STUB irq12_handler, mouse_handler_c

section .data
align 16
gdt64:
    dq 0                                                ; 0x00: Null
.kcode: equ $ - gdt64
    dq (1<<43) | (1<<44) | (1<<47) | (1<<53)            ; 0x08: Kernel Code
.kdata: equ $ - gdt64
    dq (1<<41) | (1<<44) | (1<<47)                      ; 0x10: Kernel Data
.udata: equ $ - gdt64
    dq (1<<41) | (1<<44) | (3<<45) | (1<<47)            ; 0x18: User Data (RPL3 -> 0x1B)
.ucode: equ $ - gdt64
    dq (1<<43) | (1<<44) | (3<<45) | (1<<47) | (1<<53)  ; 0x20: User Code (RPL3 -> 0x23)
.tss_desc:
    dq 0                                                ; 0x28: TSS (16 bytes)
    dq 0
.pointer:
    dw $ - gdt64 - 1
    dq gdt64

section .rodata
isr_stub_table:
%assign i 0
%rep 32
    dq isr_stub_%+i
%assign i i+1
%endrep
