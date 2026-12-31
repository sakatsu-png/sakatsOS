extern int desktop_is_active(void);
static int last_left_btn = 0;
static int click_latched = 0;
static int latched_x = 0, latched_y = 0;
#include "desktop.h"
#include "mouse.h"
#include "io.h"
#include "fb.h"
#include "vga.h"
#include "sound.h"

#define CURSOR_W 12
#define CURSOR_H 18

// 0: 透明, 1: 黒枠, 2: 白塗り の矢印ビットマップ
static const uint8_t cursor_bitmap[CURSOR_H][CURSOR_W] = {
    {1,0,0,0,0,0,0,0,0,0,0,0},
    {1,1,0,0,0,0,0,0,0,0,0,0},
    {1,2,1,0,0,0,0,0,0,0,0,0},
    {1,2,2,1,0,0,0,0,0,0,0,0},
    {1,2,2,2,1,0,0,0,0,0,0,0},
    {1,2,2,2,2,1,0,0,0,0,0,0},
    {1,2,2,2,2,2,1,0,0,0,0,0},
    {1,2,2,2,2,2,2,1,0,0,0,0},
    {1,2,2,2,2,2,2,2,1,0,0,0},
    {1,2,2,2,2,2,2,2,2,1,0,0},
    {1,2,2,2,2,2,1,1,1,1,1,0},
    {1,2,2,1,2,2,1,0,0,0,0,0},
    {1,2,1,0,1,2,2,1,0,0,0,0},
    {1,1,0,0,1,2,2,1,0,0,0,0},
    {1,0,0,0,0,1,2,2,1,0,0,0},
    {0,0,0,0,0,1,2,2,1,0,0,0},
    {0,0,0,0,0,0,1,1,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0}
};

static int mouse_x = 400;
static int mouse_y = 300;
static int prev_x = 400;
static int prev_y = 300;
static int bg_saved = 0;
static uint32_t saved_bg[CURSOR_H][CURSOR_W];

static uint8_t mouse_cycle = 0;
static uint8_t mouse_packet[3];
static int prev_left_btn = 0;

// 画面描画関数からアクセスできるよう外部参照（gfxモード中か判定）
extern int in_gfx_demo;

static void mouse_wait(uint8_t type) {
    uint32_t timeout = 100000;
    if (type == 0) {
        while (timeout--) {
            if ((inb(0x64) & 1) == 1) return;
        }
    } else {
        while (timeout--) {
            if ((inb(0x64) & 2) == 0) return;
        }
    }
}

static void mouse_write(uint8_t val) {
    mouse_wait(1);
    outb(0x64, 0xD4);
    mouse_wait(1);
    outb(0x60, val);
}

static uint8_t mouse_read(void) {
    mouse_wait(0);
    return inb(0x60);
}

static void restore_background(void) {
    if (!bg_saved) return;
    for (int y = 0; y < CURSOR_H; y++) {
        for (int x = 0; x < CURSOR_W; x++) {
            if (cursor_bitmap[y][x] != 0) {
                fb_putpixel(prev_x + x, prev_y + y, saved_bg[y][x]);
            }
        }
    }
}

static void draw_cursor_at(int cx, int cy) {
    for (int y = 0; y < CURSOR_H; y++) {
        for (int x = 0; x < CURSOR_W; x++) {
            uint8_t px = cursor_bitmap[y][x];
            if (px != 0) {
                saved_bg[y][x] = fb_getpixel(cx + x, cy + y);
                uint32_t color = (px == 1) ? 0x00000000 : 0x00FFFFFF;
                fb_putpixel(cx + x, cy + y, color);
            }
        }
    }
    prev_x = cx;
    prev_y = cy;
    bg_saved = 1;
}

void mouse_redraw(void) {
    if (desktop_is_active()) return;
    bg_saved = 0;
    // draw_cursor_at(mouse_x, mouse_y);
}

void mouse_init(void) {
    uint8_t status;

    // 補助デバイス（PS/2マウス）を有効化
    mouse_wait(1);
    outb(0x64, 0xA8);

    // コンパックステータスバイトを読み取り、ビット1(IRQ12有効化)を立てる
    mouse_wait(1);
    outb(0x64, 0x20);
    mouse_wait(0);
    status = (inb(0x60) | 2);
    mouse_wait(1);
    outb(0x64, 0x60);
    mouse_wait(1);
    outb(0x60, status);

    // デフォルト設定(0xF6)とデータ送信開始(0xF4)をマウスへ送信
    mouse_write(0xF6);
    mouse_read();
    mouse_write(0xF4);
    mouse_read();

    // draw_cursor_at(mouse_x, mouse_y);
}

static void handle_left_click(int x, int y) {
    if (!in_gfx_demo) return;

    // 1. 赤い閉じるボタン (x: 632..652, y: 106..126) をクリックしたらシェルに戻る
    if (x >= 632 && x <= 652 && y >= 106 && y <= 126) {
        in_gfx_demo = 0;
        clear_screen(0x0F);
        print("Window closed via mouse click!\nsakatsOS> ", 0x0A);
        mouse_redraw();
        return;
    }

    // 2. 4つのカラータイルをクリックしたら音階を鳴らす
    uint32_t notes[4] = {262, 330, 392, 523};
    for (int i = 0; i < 4; i++) {
        int tx = 170 + i * 120;
        if (x >= tx && x <= tx + 100 && y >= 250 && y <= 350) {
            // 先にPICへEOIを送ってタイマー割り込み(sleep_ticks)が動くようにする
            outb(0xA0, 0x20);
            outb(0x20, 0x20);
            request_beep(notes[i], 12);
            return;
        }
    }

    // 3. ウィンドウ内の白いキャンバス部分ならお絵かきドットを打つ
    if (x >= 145 && x <= 650 && y >= 136 && y <= 470) {
        // restore_background();
        fb_fill_rect(x - 2, y - 2, 5, 5, 0x002B5B84);
        // draw_cursor_at(mouse_x, mouse_y);
    }
}

void mouse_handler_c(void) {
    uint8_t status = inb(0x64);
    // ビット5(0x20)が1ならマウスからのデータ
    if (!(status & 0x20)) {
        outb(0xA0, 0x20);
        outb(0x20, 0x20);
        return;
    }

    uint8_t data = inb(0x60);

    // 1バイト目は必ずビット3(0x08)が1になる仕様を利用して同期ズレを防止
    if (mouse_cycle == 0 && !(data & 0x08)) {
        outb(0xA0, 0x20);
        outb(0x20, 0x20);
        return;
    }

    mouse_packet[mouse_cycle++] = data;

    if (mouse_cycle == 3) {
        mouse_cycle = 0;

        uint8_t flags = mouse_packet[0];
        int dx = (int)mouse_packet[1] - ((flags & 0x10) ? 256 : 0);
        int dy = (int)mouse_packet[2] - ((flags & 0x20) ? 256 : 0);

        if (!desktop_is_active()) {
            // restore_background();
        }

        mouse_x += dx;
        mouse_y -= dy; // 画面座標は下がプラスなので反転

        int max_x = (int)fb_get_width() - 2;
        int max_y = (int)fb_get_height() - 2;
        if (mouse_x < 0) mouse_x = 0;
        if (mouse_y < 0) mouse_y = 0;
        if (mouse_x > max_x) mouse_x = max_x;
        if (mouse_y > max_y) mouse_y = max_y;

        int left_btn = (flags & 0x01) != 0;
        if (left_btn && !last_left_btn) { click_latched = 1; latched_x = mouse_x; latched_y = mouse_y; }
        last_left_btn = left_btn;
        if (desktop_is_active()) {
            desktop_on_mouse(mouse_x, mouse_y, dx, -dy, left_btn);
            outb(0xA0, 0x20);
            outb(0x20, 0x20);
            return;
        }

        // draw_cursor_at(mouse_x, mouse_y);
        if (left_btn && !prev_left_btn) {
            handle_left_click(mouse_x, mouse_y);
        }
        prev_left_btn = left_btn;
    }

    // Slave PIC と Master PIC の両方に EOI を送信
    outb(0xA0, 0x20);
    outb(0x20, 0x20);
}

void mouse_get_state(int *x, int *y, int *left_btn) {
    if (click_latched) {
        if (x) *x = latched_x;
        if (y) *y = latched_y;
        if (left_btn) *left_btn = 1;
        click_latched = 0;
    } else {
        if (x) *x = mouse_x;
        if (y) *y = mouse_y;
        if (left_btn) *left_btn = last_left_btn;
    }
}
