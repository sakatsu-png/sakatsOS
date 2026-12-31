#ifndef RAMFS_H
#define RAMFS_H

#include <stdint.h>

void ramfs_init(void);
void ramfs_list(void);
int ramfs_write(const char *name, const char *content);
int ramfs_write_bytes(const char *name, const void *data, uint64_t size);
int ramfs_read(const char *name);
int ramfs_delete(const char *name);
const uint8_t *ramfs_get_data(const char *name, uint64_t *out_size);
const char *ramfs_get_text(const char *name);
const char *ramfs_get_name_at(int index);
int ramfs_save_disk(void);
int ramfs_load_disk(void);

#endif
