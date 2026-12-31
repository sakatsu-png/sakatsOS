#!/bin/bash
set -e

CFLAGS="-m64 -O0 -ffreestanding -fno-stack-protector -mno-red-zone -Wall -Wextra"
APP_CFLAGS="-m64 -ffreestanding -fno-builtin -fno-stack-protector -mno-red-zone -fno-pic -fno-pie -O0"

rm -f *.o kernel.bin sakatsOS.iso

if [ ! -f disk.img ]; then
    dd if=/dev/zero of=disk.img bs=1M count=16
fi

# 1. 外部ユーザーアプリのコンパイル
nasm -f bin apps/hello.asm -o modules/hello.bin
gcc $APP_CFLAGS -c apps/calc.c -o apps/calc.o
ld -T apps/app.ld -o apps/calc.elf apps/calc.o
objcopy -O binary apps/calc.elf modules/calc.bin

for app in demo fib bounce breakout snake calc_gui notepad browser; do
    gcc $APP_CFLAGS -c apps/${app}.c -o apps/${app}.o
    ld -n -z max-page-size=0x1000 -T apps/elf64.ld -o modules/${app}.elf apps/${app}.o
done

# 2. カーネルの全モジュールをコンパイル
nasm -f elf64 boot.asm -o boot.o
for src in kernel vga fb mouse sound heap idt paging ramfs multiboot task user elf desktop ata pci sb16 rtl8139; do
    gcc $CFLAGS -c ${src}.c -o ${src}.o
done

# 3. リンク
ld -n -T linker.ld -o kernel.bin boot.o kernel.o vga.o fb.o mouse.o sound.o heap.o idt.o paging.o ramfs.o multiboot.o task.o user.o elf.o desktop.o ata.o pci.o sb16.o rtl8139.o

# 4. ISOイメージ作成とQEMU起動（HDD + SB16オーディオ + RTL8139ネットワーク接続）
rm -rf isodir
mkdir -p isodir/boot/grub
cp kernel.bin isodir/boot/kernel.bin
cp grub.cfg isodir/boot/grub/grub.cfg
cp modules/* isodir/boot/
grub-mkrescue -o sakatsOS.iso isodir

qemu-system-x86_64 \
    -audiodev pa,id=snd0 \
    -machine pcspk-audiodev=snd0 \
    -device sb16,audiodev=snd0 \
    -netdev user,id=net0 \
    -device rtl8139,netdev=net0 \
    -drive file=disk.img,format=raw,if=ide,bus=0,unit=0,media=disk \
    -drive file=sakatsOS.iso,format=raw,if=ide,bus=1,unit=0,media=cdrom
