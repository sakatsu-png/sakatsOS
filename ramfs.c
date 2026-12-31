#include "ramfs.h"
#include "vga.h"
#include "heap.h"

#define MAX_FILES 32
#define MAX_FILENAME 32

struct ramfs_file {
    char name[MAX_FILENAME];
    char *data;
    uint64_t size;
    int used;
};

static struct ramfs_file files[MAX_FILES];

static int fs_strcmp(const char *s1, const char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char *)s1 - *(const unsigned char *)s2;
}

static uint64_t fs_strlen(const char *s) {
    uint64_t len = 0;
    while (s[len] != '\0') len++;
    return len;
}

static void fs_strcpy(char *dst, const char *src, uint64_t max) {
    uint64_t i = 0;
    while (i < max - 1 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int find_file(const char *name) {
    for (int i = 0; i < MAX_FILES; i++) {
        if (files[i].used && fs_strcmp(files[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

int ramfs_write_bytes(const char *name, const void *data, uint64_t size) {
    if (name[0] == '\0') return -1;

    int idx = find_file(name);
    if (idx == -1) {
        for (int i = 0; i < MAX_FILES; i++) {
            if (!files[i].used) {
                idx = i;
                break;
            }
        }
        if (idx == -1) return -2;
    } else {
        if (files[idx].data) {
            kfree(files[idx].data);
        }
    }

    char *buf = (char *)kmalloc(size + 1);
    if (!buf) return -3;

    const uint8_t *src = (const uint8_t *)data;
    for (uint64_t i = 0; i < size; i++) {
        buf[i] = (char)src[i];
    }
    buf[size] = '\0';

    fs_strcpy(files[idx].name, name, MAX_FILENAME);
    files[idx].data = buf;
    files[idx].size = size;
    files[idx].used = 1;
    return 0;
}

int ramfs_write(const char *name, const char *content) {
    return ramfs_write_bytes(name, content, fs_strlen(content));
}

void ramfs_list(void) {
    int count = 0;
    print("Name                            Size (Bytes)\n", 0x0B);
    print("--------------------------------------------\n", 0x07);

    for (int i = 0; i < MAX_FILES; i++) {
        if (files[i].used) {
            print(files[i].name, 0x0F);
            uint64_t len = fs_strlen(files[i].name);
            for (uint64_t s = len; s < 32; s++) {
                putchar_color(' ', 0x0F);
            }
            print_uint(files[i].size, 0x0E);
            putchar_color('\n', 0x0F);
            count++;
        }
    }
    if (count == 0) {
        print("(empty)\n", 0x07);
    }
}

int ramfs_read(const char *name) {
    int idx = find_file(name);
    if (idx == -1) return -1;

    print(files[idx].data, 0x0F);
    putchar_color('\n', 0x0F);
    return 0;
}

int ramfs_delete(const char *name) {
    int idx = find_file(name);
    if (idx == -1) return -1;

    if (files[idx].data) {
        kfree(files[idx].data);
    }
    files[idx].data = 0;
    files[idx].size = 0;
    files[idx].used = 0;
    return 0;
}

void ramfs_init(void) {
    for (int i = 0; i < MAX_FILES; i++) {
        files[i].used = 0;
        files[i].data = 0;
        files[i].size = 0;
    }
    ramfs_write("readme.txt", "Welcome to sakatsOS! Files loaded from GRUB initrd modules are listed in 'ls'.");
}

const uint8_t *ramfs_get_data(const char *name, uint64_t *out_size) {
    int idx = find_file(name);
    if (idx == -1) return 0;
    if (out_size) *out_size = files[idx].size;
    return (const uint8_t *)files[idx].data;
}

const char *ramfs_get_text(const char *name) {
    int idx = find_file(name);
    if (idx == -1) return 0;
    return files[idx].data;
}

const char *ramfs_get_name_at(int index) {
    if (index < 0 || index >= MAX_FILES || !files[index].used) return 0;
    return files[index].name;
}
#include "ata.h"

struct disk_file_sector {
    char name[32];
    uint32_t size;
    char data[476];
} __attribute__((packed));

int ramfs_save_disk(void) {
    uint8_t header[512];
    for (int i = 0; i < 512; i++) header[i] = 0;

    header[0] = 'S'; header[1] = 'K'; header[2] = 'F'; header[3] = 'S';

    uint32_t saved_count = 0;
    for (int i = 0; i < MAX_FILES; i++) {
        // バイナリ(.elf/.bin)以外のテキストファイル(475バイト以下)を永続化
        if (files[i].used && files[i].size < 475) {
            struct disk_file_sector sec;
            for (int b = 0; b < 512; b++) ((uint8_t *)&sec)[b] = 0;

            fs_strcpy(sec.name, files[i].name, 32);
            sec.size = (uint32_t)files[i].size;
            for (uint32_t b = 0; b < sec.size; b++) {
                sec.data[b] = files[i].data[b];
            }

            if (ata_write_sector(1 + saved_count, (const uint8_t *)&sec) != 0) {
                return -1;
            }
            saved_count++;
        }
    }

    *(uint32_t *)(header + 4) = saved_count;
    if (ata_write_sector(0, header) != 0) return -1;
    return (int)saved_count;
}

int ramfs_load_disk(void) {
    uint8_t header[512];
    if (ata_read_sector(0, header) != 0) return -1;

    if (header[0] != 'S' || header[1] != 'K' || header[2] != 'F' || header[3] != 'S') {
        return 0; // まだフォーマット/保存されていない
    }

    uint32_t count = *(uint32_t *)(header + 4);
    if (count > MAX_FILES) count = MAX_FILES;

    for (uint32_t i = 0; i < count; i++) {
        struct disk_file_sector sec;
        if (ata_read_sector(1 + i, (uint8_t *)&sec) == 0 && sec.size < 475) {
            sec.name[31] = '\0';
            sec.data[sec.size] = '\0';
            ramfs_write(sec.name, sec.data);
        }
    }
    return (int)count;
}
