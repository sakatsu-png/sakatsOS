bits 64
default rel

_start:
    mov rax, 1          ; SYS_PRINT
    lea rdi, [msg]
    syscall

    mov rax, 2          ; SYS_BEEP
    mov rdi, 659        ; 659Hz (高いミ)
    syscall

    mov rax, 3          ; SYS_EXIT
    syscall
    jmp $

msg:
    db "[hello.bin] Executed external NASM binary from Initrd!", 10, 0
