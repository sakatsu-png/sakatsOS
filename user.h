#ifndef USER_H
#define USER_H

#include <stdint.h>

void user_init(void);
uint64_t syscall_handler_c(uint64_t num, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5);
void run_user_app(int evil_mode);
void exec_user_binary(const char *filename);

#endif
