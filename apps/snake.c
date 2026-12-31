#include "sakatsos_sdk.h"

#define GRID_W 30
#define GRID_H 22
#define CELL   20
#define OFFSET_X 100
#define OFFSET_Y 80
#define MAX_LEN 200

static int snake_x[MAX_LEN];
static int snake_y[MAX_LEN];

static uint32_t next_rand(void) {
    uint64_t t = rdtsc();
    return (uint32_t)((t ^ (t >> 13)) * 2654435761U);
}

static void draw_cell(int gx, int gy, uint32_t color) {
    fill_rect(OFFSET_X + gx * CELL + 1, OFFSET_Y + gy * CELL + 1, CELL - 2, CELL - 2, color);
}

int main(void) {
    uint32_t bg = 0x000F172A;
    gfx_clear(bg);

    // ステージ外枠 (600x440)
    draw_rect(OFFSET_X - 2, OFFSET_Y - 2, GRID_W * CELL + 4, GRID_H * CELL + 4, 0x0038BDF8);

    // 初期ヘビ (長さ4, 中央から右向き)
    int len = 4;
    int dx = 1, dy = 0;
    for (int i = 0; i < len; i++) {
        snake_x[i] = 10 - i;
        snake_y[i] = 11;
        draw_cell(snake_x[i], snake_y[i], i == 0 ? 0x0034D399 : 0x0010B981);
    }

    // 最初のリンゴを配置
    int food_x = 20;
    int food_y = 11;
    draw_cell(food_x, food_y, 0x00F43F5E);

    int score = 0;

    while (1) {
        // キー入力処理 (逆方向への即反転は禁止)
        char k;
        while ((k = getkey()) != 0) {
            if (k == 'q' || k == 'Q') return 0;
            if ((k == 'w' || k == 'W') && dy != 1)  { dx = 0; dy = -1; }
            if ((k == 's' || k == 'S') && dy != -1) { dx = 0; dy = 1; }
            if ((k == 'a' || k == 'A') && dx != 1)  { dx = -1; dy = 0; }
            if ((k == 'd' || k == 'D') && dx != -1) { dx = 1; dy = 0; }
        }

        int next_x = snake_x[0] + dx;
        int next_y = snake_y[0] + dy;

        // 壁衝突判定
        if (next_x < 0 || next_x >= GRID_W || next_y < 0 || next_y >= GRID_H) {
            beep(180);
            gfx_flip();
        sleep_ms(300);
            break;
        }

        // 自分の体との衝突判定
        int hit_self = 0;
        for (int i = 0; i < len; i++) {
            if (snake_x[i] == next_x && snake_y[i] == next_y) {
                hit_self = 1;
                break;
            }
        }
        if (hit_self) {
            beep(180);
            gfx_flip();
        sleep_ms(300);
            break;
        }

        int ate_food = (next_x == food_x && next_y == food_y);

        if (!ate_food) {
            // 尻尾を消す
            draw_cell(snake_x[len - 1], snake_y[len - 1], bg);
        } else {
            if (len < MAX_LEN) len++;
            score += 10;
            beep(660 + (score % 400));
        }

        // 体を1つずつ後ろへずらす
        for (int i = len - 1; i > 0; i--) {
            snake_x[i] = snake_x[i - 1];
            snake_y[i] = snake_y[i - 1];
        }
        snake_x[0] = next_x;
        snake_y[0] = next_y;

        // 新しい頭を描画し、元の頭を胴体色に変更
        draw_cell(snake_x[1], snake_y[1], 0x0010B981);
        draw_cell(snake_x[0], snake_y[0], 0x0034D399);

        // エサを食べた場合は新しいリンゴを空きマスに出現させる
        if (ate_food) {
            while (1) {
                int fx = (int)(next_rand() % GRID_W);
                int fy = (int)(next_rand() % GRID_H);
                int overlap = 0;
                for (int i = 0; i < len; i++) {
                    if (snake_x[i] == fx && snake_y[i] == fy) {
                        overlap = 1;
                        break;
                    }
                }
                if (!overlap) {
                    food_x = fx;
                    food_y = fy;
                    draw_cell(food_x, food_y, 0x00F43F5E);
                    break;
                }
            }
        }

        // スコアが上がるほど少しずつスピードアップ
        uint64_t delay = 110;
        if (score >= 100) delay = 70;
        else if (score >= 50) delay = 90;
        gfx_flip();
        sleep_ms(delay);
    }

    return 0;
}
