#include "sakatsos_sdk.h"

#define COLS 8
#define ROWS 4

static int bricks[ROWS * COLS];

static uint32_t get_row_color(int r) {
    if (r == 0) return 0x00F43F5E;
    if (r == 1) return 0x00F59E0B;
    if (r == 2) return 0x0010B981;
    return 0x003B82F6;
}

int main(void) {
    uint32_t bg = 0x000F172A;
    gfx_clear(bg);

    draw_rect(98, 38, 604, 524, 0x0038BDF8);

    int brick_w = 68;
    int brick_h = 20;
    int remaining = ROWS * COLS;

    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            bricks[r * COLS + c] = 1;
            int bx = 112 + c * 72;
            int by = 60 + r * 26;
            fill_rect(bx, by, brick_w, brick_h, get_row_color(r));
        }
    }

    int pad_x = 350;
    int pad_y = 520;
    int pad_w = 100;
    int pad_h = 12;

    int ball_x = 395;
    int ball_y = 480;
    int ball_sz = 10;
    int vx = 5;
    int vy = -5;

    fill_rect(pad_x, pad_y, pad_w, pad_h, 0x00FFFFFF);

    while (1) {
        char k;
        while ((k = getkey()) != 0) {
            if (k == 'q' || k == 'Q') {
                return 0;
            }
            if ((k == 'a' || k == 'A') && pad_x > 105) {
                fill_rect(pad_x, pad_y, pad_w, pad_h, bg);
                pad_x -= 28;
                if (pad_x < 105) pad_x = 105;
                fill_rect(pad_x, pad_y, pad_w, pad_h, 0x00FFFFFF);
            }
            if ((k == 'd' || k == 'D') && pad_x + pad_w < 695) {
                fill_rect(pad_x, pad_y, pad_w, pad_h, bg);
                pad_x += 28;
                if (pad_x + pad_w > 695) pad_x = 695 - pad_w;
                fill_rect(pad_x, pad_y, pad_w, pad_h, 0x00FFFFFF);
            }
        }

        fill_rect(ball_x, ball_y, ball_sz, ball_sz, bg);
        ball_x += vx;
        ball_y += vy;

        if (ball_x <= 102) {
            ball_x = 102;
            vx = -vx;
            beep(330);
        } else if (ball_x + ball_sz >= 698) {
            ball_x = 698 - ball_sz;
            vx = -vx;
            beep(330);
        }

        if (ball_y <= 42) {
            ball_y = 42;
            vy = -vy;
            beep(330);
        }

        if (vy > 0 && ball_y + ball_sz >= pad_y && ball_y <= pad_y + pad_h &&
            ball_x + ball_sz >= pad_x && ball_x <= pad_x + pad_w) {
            ball_y = pad_y - ball_sz;
            vy = -vy;
            int hit_center = (ball_x + ball_sz / 2) - (pad_x + pad_w / 2);
            vx = hit_center / 10;
            if (vx == 0) vx = (hit_center >= 0) ? 2 : -2;
            beep(440);
        }

        for (int r = 0; r < ROWS; r++) {
            for (int c = 0; c < COLS; c++) {
                if (!bricks[r * COLS + c]) continue;
                int bx = 112 + c * 72;
                int by = 60 + r * 26;
                if (ball_x + ball_sz >= bx && ball_x <= bx + brick_w &&
                    ball_y + ball_sz >= by && ball_y <= by + brick_h) {
                    bricks[r * COLS + c] = 0;
                    fill_rect(bx, by, brick_w, brick_h, bg);
                    vy = -vy;
                    remaining--;
                    beep(659 + (ROWS - r) * 80);
                    break;
                }
            }
        }

        if (remaining <= 0) {
            beep(523); gfx_flip();
        sleep_ms(120);
            beep(659); gfx_flip();
        sleep_ms(120);
            beep(784); gfx_flip();
        sleep_ms(250);
            break;
        }

        if (ball_y > 550) {
            beep(180); gfx_flip();
        sleep_ms(250);
            break;
        }

        fill_rect(ball_x, ball_y, ball_sz, ball_sz, 0x00FACC15);
        fill_rect(pad_x, pad_y, pad_w, pad_h, 0x00FFFFFF);

        gfx_flip();
        sleep_ms(18);
    }

    return 0;
}
