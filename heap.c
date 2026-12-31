#include "heap.h"

#define HEAP_START 0x01000000ULL // 16MB地点から開始
#define HEAP_SIZE  0x01000000ULL // 16MB分をヒープとして使用

struct block_header {
    uint64_t size;
    int is_free;
    struct block_header *next;
};

static struct block_header *heap_head = (struct block_header *)HEAP_START;

void heap_init(void) {
    heap_head->size = HEAP_SIZE - sizeof(struct block_header);
    heap_head->is_free = 1;
    heap_head->next = 0;
}

void *kmalloc(uint64_t size) {
    if (size == 0) return 0;
    size = (size + 7) & ~7ULL; // 8バイト境界アライメント

    struct block_header *curr = heap_head;
    while (curr) {
        if (curr->is_free && curr->size >= size) {
            if (curr->size > size + sizeof(struct block_header) + 8) {
                struct block_header *next_block = (struct block_header *)((uint8_t *)curr + sizeof(struct block_header) + size);
                next_block->size = curr->size - size - sizeof(struct block_header);
                next_block->is_free = 1;
                next_block->next = curr->next;

                curr->size = size;
                curr->next = next_block;
            }
            curr->is_free = 0;
            return (void *)((uint8_t *)curr + sizeof(struct block_header));
        }
        curr = curr->next;
    }
    return 0;
}

void kfree(void *ptr) {
    if (!ptr) return;
    struct block_header *block = (struct block_header *)((uint8_t *)ptr - sizeof(struct block_header));
    block->is_free = 1;

    struct block_header *curr = heap_head;
    while (curr && curr->next) {
        if (curr->is_free && curr->next->is_free) {
            curr->size += sizeof(struct block_header) + curr->next->size;
            curr->next = curr->next->next;
        } else {
            curr = curr->next;
        }
    }
}

