#ifndef ELF_H
#define ELF_H

#include <stdint.h>

// ELFファイルをメモリにロードし、成功したらエントリポイントアドレスを返す（失敗時は0）
uint64_t elf_load(const uint8_t *data, uint64_t size);

#endif
