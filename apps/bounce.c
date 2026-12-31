#include "sakatsos_sdk.h"

int main(void) {
    puts("[bounce.elf] Starting Ring 3 Graphics Animation...");
    sleep_ms(300);

    // 画面をダークブルーでクリアし、白いステージ枠を描画
    gfx_clear(0x000F172A);
    draw_rect(100, 80, 600, 420, 0x0038BDF8);

    int x = 140, y = 120;
    int vx = 8, vy = 6;
    int box_size = 36;
    uint32_t colors[4] = {0x00F43F5E, 0x0010B981, 0x00F59E0B, 0x00A855F7};
    int color_idx = 0;

    // 120フレーム分のアニメーションループ
    for (int frame = 0; frame < 120; frame++) {
        // 前の位置の四角形を背景色で消す
        fill_rect(x, y, box_size, box_size, 0x000F172A);

        x += vx;
        y += vy;

        // 左右の壁でバウンド
        if (x <= 104 || x + box_size >= 696) {
            vx = -vx;
            color_idx = (color_idx + 1) % 4;
            beep(523);
        }
        // 上下の壁でバウンド
        if (y <= 84 || y + box_size >= 496) {
            vy = -vy;
            color_idx = (color_idx + 1) % 4;
            beep(659);
        }

        // 新しい位置に四角形を描画
        fill_rect(x, y, box_size, box_size, colors[color_idx]);
        draw_rect(x, y, box_size, box_size, 0x00FFFFFF);

        sleep_ms(20);
    }

    puts("[bounce.elf] Animation finished! Type 'clear' to reset screen.");
    return 0;
}
