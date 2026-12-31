#ifndef TASK_H
#define TASK_H

#include <stdint.h>

void task_init(void);
int task_create(const char *name, void (*entry)(void));
uint64_t task_schedule(uint64_t current_rsp);
void task_exit(void);
void task_list(void);

#endif
