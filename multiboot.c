#include "multiboot.h"
#include "ramfs.h"
#include "vga.h"
#include "fb.h"

struct mb2_tag {
    uint32_t type;
    uint32_t size;
};

struct mb2_tag_module {
    uint32_t type;
    uint32_t size;
    uint32_t mod_start;
    uint32_t mod_end;
    char cmdline[];
};

struct mb2_tag_framebuffer {
    uint32_t type;          // 8 = Framebuffer info
    uint32_t size;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t  framebuffer_bpp;
    uint8_t  framebuffer_type;
    uint16_t reserved;
} __attribute__((packed));

void multiboot_load_modules(uint64_t mb2_addr) {
    if (mb2_addr == 0) return;

    // 1周目: まずフレームバッファタグ(Type 8)を探して画面描画を有効化
    uint8_t *ptr = (uint8_t *)(mb2_addr + 8);
    while (1) {
        struct mb2_tag *tag = (struct mb2_tag *)ptr;
        if (tag->type == 0) break;

        if (tag->type == 8) {
            struct mb2_tag_framebuffer *fb = (struct mb2_tag_framebuffer *)tag;
            fb_init(fb->framebuffer_addr, fb->framebuffer_width, fb->framebuffer_height, fb->framebuffer_pitch);
            clear_screen(0x0F);
        }
        ptr += (tag->size + 7) & ~7U;
    }

    // 2周目: Initrdモジュール(Type 3)を読み込んで画面にログ出力
    ptr = (uint8_t *)(mb2_addr + 8);
    while (1) {
        struct mb2_tag *tag = (struct mb2_tag *)ptr;
        if (tag->type == 0) break;

        if (tag->type == 3) {
            struct mb2_tag_module *mod = (struct mb2_tag_module *)tag;
            uint64_t mod_size = mod->mod_end - mod->mod_start;
            const char *name = (mod->cmdline[0] != '\0') ? mod->cmdline : "initrd_mod";

            ramfs_write_bytes(name, (const void *)(uint64_t)mod->mod_start, mod_size);

            print("[Initrd] Loaded module: ", 0x0B);
            print(name, 0x0E);
            print(" (", 0x07);
            print_uint(mod_size, 0x07);
            print(" bytes)\n", 0x07);
        }
        ptr += (tag->size + 7) & ~7U;
    }
}
