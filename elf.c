#include "elf.h"
#include "paging.h"
#include "vga.h"

#define EI_NIDENT 16
#define PT_LOAD   1

typedef struct {
    unsigned char e_ident[EI_NIDENT];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} __attribute__((packed)) Elf64_Ehdr;

typedef struct {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} __attribute__((packed)) Elf64_Phdr;

uint64_t elf_load(const uint8_t *data, uint64_t size) {
    if (size < sizeof(Elf64_Ehdr)) return 0;

    const Elf64_Ehdr *ehdr = (const Elf64_Ehdr *)data;

    if (ehdr->e_ident[0] != 0x7F || ehdr->e_ident[1] != 'E' ||
        ehdr->e_ident[2] != 'L'  || ehdr->e_ident[3] != 'F') {
        return 0;
    }
    if (ehdr->e_ident[4] != 2 || ehdr->e_machine != 0x3E) {
        return 0;
    }

    // ユーザーコード領域 (0x40000000〜0x4001FFFF: 最大128KB分) を毎回クリーンな物理フレームで再マップ
    for (uint64_t p = 0; p < 32; p++) {
        uint64_t phys = alloc_frame();
        map_page(0x40000000ULL + p * PAGE_SIZE, phys, PAGE_USER | PAGE_WRITABLE);
    }

    for (uint16_t i = 0; i < ehdr->e_phnum; i++) {
        uint64_t ph_offset = ehdr->e_phoff + (uint64_t)i * ehdr->e_phentsize;
        if (ph_offset + sizeof(Elf64_Phdr) > size) return 0;

        const Elf64_Phdr *phdr = (const Elf64_Phdr *)(data + ph_offset);
        if (phdr->p_type != PT_LOAD || phdr->p_memsz == 0) {
            continue;
        }

        uint8_t *dst = (uint8_t *)phdr->p_vaddr;
        const uint8_t *src = data + phdr->p_offset;
        for (uint64_t b = 0; b < phdr->p_filesz; b++) {
            dst[b] = src[b];
        }
        for (uint64_t b = phdr->p_filesz; b < phdr->p_memsz; b++) {
            dst[b] = 0;
        }
    }

    return ehdr->e_entry;
}
