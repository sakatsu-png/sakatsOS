#include "sakatsos_sdk.h"

static void int_to_str(int64_t val, char *out) {
    int pos = 0;
    if (val < 0) { out[pos++] = '-'; val = -val; }
    char tmp[24];
    int t = 0;
    if (val == 0) tmp[t++] = '0';
    while (val > 0) { tmp[t++] = (char)('0' + (val % 10)); val /= 10; }
    while (t > 0) out[pos++] = tmp[--t];
    out[pos] = '\0';
}

static char get_key_at(int r, int c) {
    int idx = r * 4 + c;
    if (idx == 0) return '7'; if (idx == 1) return '8'; if (idx == 2) return '9'; if (idx == 3) return '/';
    if (idx == 4) return '4'; if (idx == 5) return '5'; if (idx == 6) return '6'; if (idx == 7) return '*';
    if (idx == 8) return '1'; if (idx == 9) return '2'; if (idx == 10) return '3'; if (idx == 11) return '-';
    if (idx == 12) return 'C'; if (idx == 13) return '0'; if (idx == 14) return '='; return '+';
}

static void render_calc_screen(int64_t val, char op, char hl, int mx, int my) {
    gfx_clear(0x000B1120);
    int wx = 240, wy = 80, ww = 320, wh = 430;
    fill_rect(wx, wy, ww, wh, 0x001E293B);
    fill_rect(wx, wy, ww, 30, 0x000284C7);
    draw_rect(wx, wy, ww, wh, 0x0038BDF8);
    draw_text(wx + 12, wy + 11, "Calculator", 0x00FFFFFF);

    fill_rect(wx + ww - 26, wy + 5, 20, 20, 0x00EF4444);
    draw_text(wx + ww - 20, wy + 11, "X", 0x00FFFFFF);

    fill_rect(wx + 20, wy + 44, ww - 40, 64, 0x000F172A);
    char ch_s[2] = {op, '\0'};
    if (op) draw_text(wx + 30, wy + 54, ch_s, 0x00FACC15);

    char num_s[32];
    int_to_str(val, num_s);
    int len = (int)strlen(num_s);
    draw_text((wx + ww - 32) - len * 8, wy + 82, num_s, 0x0034D399);

    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            char k = get_key_at(r, c);
            int bx = wx + 22 + c * 70, by = wy + 126 + r * 68;
            uint32_t bg = (k == 'C') ? 0x00DC2626 : (k == '=') ? 0x00059669 :
                          (k == '+' || k == '-' || k == '*' || k == '/') ? 0x002563EB : 0x00334155;
            if (k == hl) bg = 0x00F59E0B;
            fill_rect(bx, by, 62, 58, bg);
            draw_rect(bx, by, 62, 58, 0x0064748B);
            ch_s[0] = k;
            draw_text(bx + 27, by + 25, ch_s, 0x00FFFFFF);
        }
    }

    if (mx >= 0 && my >= 0) {
        fill_rect(mx, my, 10, 10, 0x00FFFFFF);
        draw_rect(mx, my, 10, 10, 0x00000000);
    }
    gfx_flip();
}

int main(void) {
    sleep_ms(30);
    int64_t cur = 0, stored = 0;
    char op = 0;
    int fresh = 1, prev_btn = 0, old_mx = -1, old_my = -1;
    render_calc_screen(cur, op, 0, -1, -1);

    while (1) {
        char k = getkey();
        int mx = 0, my = 0, btn = 0;
        get_mouse(&mx, &my, &btn);

        if (mx != old_mx || my != old_my) {
            old_mx = mx; old_my = my;
            render_calc_screen(cur, op, 0, mx, my);
        }

        if (btn && !prev_btn) {
            if (mx >= 534 && mx <= 554 && my >= 85 && my <= 105) break;
            for (int r = 0; r < 4; r++) {
                for (int c = 0; c < 4; c++) {
                    int bx = 262 + c * 70, by = 206 + r * 68;
                    if (mx >= bx && mx <= bx + 62 && my >= by && my <= by + 58) {
                        k = get_key_at(r, c);
                    }
                }
            }
        }
        prev_btn = btn;

        if (k == 'q' || k == 'Q') break;
        if (k == '\n') k = '=';
        if (k == 'c') k = 'C';

        char hit = k;
        if (k >= '0' && k <= '9') {
            int d = k - '0';
            cur = fresh ? d : (cur < 1000000000LL ? cur * 10 + d : cur);
            fresh = 0;
            beep(520 + d * 30);
        } else if (k == 'C') {
            cur = 0; stored = 0; op = 0; fresh = 1;
            beep(300);
        } else if (k == '+' || k == '-' || k == '*' || k == '/' || k == '=') {
            if (op && !fresh) {
                if (op == '+') cur = stored + cur;
                else if (op == '-') cur = stored - cur;
                else if (op == '*') cur = stored * cur;
                else if (op == '/' && cur != 0) cur = stored / cur;
            }
            if (k == '=') { op = 0; beep(784); }
            else { stored = cur; op = k; beep(440); }
            fresh = 1;
        } else {
            hit = 0;
        }

        if (hit) {
            render_calc_screen(cur, op, hit, old_mx, old_my);
            sleep_ms(80);
            render_calc_screen(cur, op, 0, old_mx, old_my);
        }
        sleep_ms(16);
    }
    return 0;
}
