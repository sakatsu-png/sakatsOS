#include "sb16.h"
#include "io.h"

#define SB16_BASE        0x220
#define SB16_RESET       (SB16_BASE + 0x06)
#define SB16_READ_DATA   (SB16_BASE + 0x0A)
#define SB16_WRITE_DATA  (SB16_BASE + 0x0C)
#define SB16_WRITE_STAT  (SB16_BASE + 0x0C)
#define SB16_READ_STAT   (SB16_BASE + 0x0E)

// 16MB未満の物理メモリ上に 64KB境界を跨がないよう 32KB (32768バイト) のDMAバッファを配置
#define DMA_BUF_SIZE 32768
static uint8_t dma_buffer[DMA_BUF_SIZE] __attribute__((aligned(65536)));
static int sb16_ready = 0;

static void dsp_write(uint8_t val) {
    uint32_t timeout = 100000;
    while (timeout-- && (inb(SB16_WRITE_STAT) & 0x80)) {}
    outb(SB16_WRITE_DATA, val);
}

static uint8_t dsp_read(void) {
    uint32_t timeout = 100000;
    while (timeout-- && !(inb(SB16_READ_STAT) & 0x80)) {}
    return inb(SB16_READ_DATA);
}

int sb16_init(void) {
    outb(SB16_RESET, 1);
    for (volatile int i = 0; i < 1000; i++) {}
    outb(SB16_RESET, 0);

    uint8_t status = dsp_read();
    if (status == 0xAA) {
        sb16_ready = 1;
        // スピーカーON (コマンド 0xD1)
        dsp_write(0xD1);
        return 0;
    }
    sb16_ready = 0;
    return -1;
}

int sb16_is_available(void) {
    return sb16_ready;
}

static void setup_isa_dma_ch1(uint32_t phys_addr, uint16_t length) {
    uint16_t count = length - 1;

    outb(0x0A, 0x04 | 0x01);          // DMA Channel 1 をマスク（一時停止）
    outb(0x0C, 0x00);                 // フリップフロップリセット
    outb(0x0B, 0x48 | 0x01);          // Singleモード, アドレスインクリメント, メモリ->デバイス(再生), Ch1
    outb(0x83, (uint8_t)((phys_addr >> 16) & 0xFF)); // ページレジスタ (bits 16..23)
    outb(0x02, (uint8_t)(phys_addr & 0xFF));         // アドレス下位バイト
    outb(0x02, (uint8_t)((phys_addr >> 8) & 0xFF));  // アドレス上位バイト
    outb(0x03, (uint8_t)(count & 0xFF));             // 転送長下位バイト
    outb(0x03, (uint8_t)((count >> 8) & 0xFF));      // 転送長上位バイト
    outb(0x0A, 0x01);                 // DMA Channel 1 のマスク解除
}

void sb16_play_pcm(const uint8_t *samples, uint16_t length, uint16_t sample_rate) {
    if (!sb16_ready || length == 0) return;
    if (length > DMA_BUF_SIZE) length = DMA_BUF_SIZE;

    for (uint16_t i = 0; i < length; i++) {
        dma_buffer[i] = samples[i];
    }

    uint32_t phys = (uint32_t)(uint64_t)dma_buffer;
    setup_isa_dma_ch1(phys, length);

    // 出力サンプルレート設定 (0x41 + ハイバイト + ローバイト)
    dsp_write(0x41);
    dsp_write((uint8_t)((sample_rate >> 8) & 0xFF));
    dsp_write((uint8_t)(sample_rate & 0xFF));

    // 8-bit モノラル Single-Cycle PCM 再生開始 (0xC0, モード 0x00 = unsigned mono)
    uint16_t transfer_cnt = length - 1;
    dsp_write(0xC0);
    dsp_write(0x00);
    dsp_write((uint8_t)(transfer_cnt & 0xFF));
    dsp_write((uint8_t)((transfer_cnt >> 8) & 0xFF));
}

// 22050Hz 8-bit PCM で和音アルペジオ（起動チャイム）を合成して再生
void sb16_play_chime(void) {
    if (!sb16_ready) return;
    const uint32_t rate = 22050;
    const uint16_t total = 26000; // 約1.18秒

    // 4つの音符: ド(523Hz), ミ(659Hz), ソ(784Hz), 高いド(1046Hz)
    uint32_t freqs[4] = {523, 659, 784, 1046};

    for (uint16_t i = 0; i < total; i++) {
        int note = (i * 4) / total;
        if (note > 3) note = 3;
        uint32_t f = freqs[note];

        // 減衰エンベロープ（音符の始まりが強く、徐々に柔らかくなる）
        uint32_t local_pos = i % (total / 4);
        int amp = 55 - (int)((local_pos * 40) / (total / 4));
        if (amp < 10) amp = 10;

        // 三角波＋倍音で温かみのあるシンセ音を生成 (中心値 128)
        uint32_t period = rate / f;
        uint32_t phase = i % period;
        int wave = (phase < period / 2)
            ? ((int)(phase * 2 * amp) / (int)(period / 2) - amp)
            : (amp - (int)((phase - period / 2) * 2 * amp) / (int)(period / 2));

        dma_buffer[i] = (uint8_t)(128 + wave);
    }

    sb16_play_pcm(dma_buffer, total, (uint16_t)rate);
}

// 周波数スイープ効果音（レーザー/起動音）を合成して再生
void sb16_play_laser(void) {
    if (!sb16_ready) return;
    const uint32_t rate = 22050;
    const uint16_t total = 11025; // 0.5秒

    uint32_t phase_acc = 0;
    for (uint16_t i = 0; i < total; i++) {
        // 1400Hz から 220Hz へ滑らかに下降するスイープ
        uint32_t freq = 1400 - ((uint32_t)i * 1180) / total;
        phase_acc += freq;
        uint32_t pos = phase_acc % rate;
        int amp = 60 - (int)((i * 50) / total);
        int wave = (pos < rate / 2) ? amp : -amp;
        dma_buffer[i] = (uint8_t)(128 + wave);
    }

    sb16_play_pcm(dma_buffer, total, (uint16_t)rate);
}
