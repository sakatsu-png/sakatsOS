#include "ata.h"
#include "io.h"

#define ATA_SR_BSY  0x80
#define ATA_SR_DRDY 0x40
#define ATA_SR_DRQ  0x08
#define ATA_SR_ERR  0x01

static uint16_t active_base = 0;
static uint8_t  active_slave = 0;

static void ata_400ns_delay(uint16_t ctrl_port) {
    inb(ctrl_port);
    inb(ctrl_port);
    inb(ctrl_port);
    inb(ctrl_port);
}

// 4つのATAチャネル(Primary/Secondary × Master/Slave)から接続中のHDDを自動検出
static int ata_detect_drive(void) {
    if (active_base != 0) return 0;

    uint16_t bases[2] = {0x1F0, 0x170};
    uint16_t ctrls[2] = {0x3F6, 0x376};

    for (int b = 0; b < 2; b++) {
        uint16_t base = bases[b];
        uint16_t ctrl = ctrls[b];
        if (inb(base + 7) == 0xFF) continue; // バスが存在しない

        for (uint8_t slave = 0; slave <= 1; slave++) {
            outb(base + 6, 0xA0 | (slave << 4));
            ata_400ns_delay(ctrl);

            outb(base + 2, 0);
            outb(base + 3, 0);
            outb(base + 4, 0);
            outb(base + 5, 0);
            outb(base + 7, 0xEC); // IDENTIFY DEVICE
            ata_400ns_delay(ctrl);

            uint8_t status = inb(base + 7);
            if (status == 0) continue; // ドライブなし

            // CD-ROM (ATAPI) は LBA_MID=0x14, LBA_HIGH=0xEB になるので除外！
            uint8_t lba_mid = inb(base + 4);
            uint8_t lba_hi  = inb(base + 5);
            if (lba_mid != 0 || lba_hi != 0) continue;

            uint32_t timeout = 100000;
            while (timeout-- && (inb(base + 7) & ATA_SR_BSY)) {}

            status = inb(base + 7);
            if (status & ATA_SR_DRQ) {
                // 256ワードのIDENTIFYデータを空読みして完了させる
                for (int i = 0; i < 256; i++) (void)inw(base);
                active_base = base;
                active_slave = slave;
                return 0;
            }
        }
    }
    return -1; // HDDが見つからない
}

static int ata_wait_drq(uint16_t base) {
    uint32_t timeout = 1000000;
    while (timeout--) {
        uint8_t s = inb(base + 7);
        if (s & ATA_SR_ERR) return -1;
        if (!(s & ATA_SR_BSY) && (s & ATA_SR_DRQ)) return 0;
    }
    return -2;
}

int ata_read_sector(uint32_t lba, uint8_t *buffer) {
    if (ata_detect_drive() != 0) return -1;
    uint16_t base = active_base;

    outb(base + 6, 0xE0 | (active_slave << 4) | ((lba >> 24) & 0x0F));
    outb(base + 2, 1);
    outb(base + 3, (uint8_t)(lba & 0xFF));
    outb(base + 4, (uint8_t)((lba >> 8) & 0xFF));
    outb(base + 5, (uint8_t)((lba >> 16) & 0xFF));
    outb(base + 7, 0x20); // READ SECTORS

    if (ata_wait_drq(base) != 0) return -2;

    uint16_t *buf16 = (uint16_t *)buffer;
    for (int i = 0; i < 256; i++) {
        buf16[i] = inw(base);
    }
    return 0;
}

int ata_write_sector(uint32_t lba, const uint8_t *buffer) {
    if (ata_detect_drive() != 0) return -1;
    uint16_t base = active_base;

    outb(base + 6, 0xE0 | (active_slave << 4) | ((lba >> 24) & 0x0F));
    outb(base + 2, 1);
    outb(base + 3, (uint8_t)(lba & 0xFF));
    outb(base + 4, (uint8_t)((lba >> 8) & 0xFF));
    outb(base + 5, (uint8_t)((lba >> 16) & 0xFF));
    outb(base + 7, 0x30); // WRITE SECTORS

    if (ata_wait_drq(base) != 0) return -2;

    const uint16_t *buf16 = (const uint16_t *)buffer;
    for (int i = 0; i < 256; i++) {
        outw(base, buf16[i]);
    }

    outb(base + 7, 0xE7); // CACHE FLUSH
    uint32_t timeout = 1000000;
    while (timeout-- && (inb(base + 7) & ATA_SR_BSY)) {}
    return 0;
}
