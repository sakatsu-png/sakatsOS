#include "sakatsos_sdk.h"

static void int_to_str(int64_t val, char *out) {
    int pos = 0;
    if (val < 0) {
        out[pos++] = '-';
        val = -val;
    }
    char tmp[24];
    int t = 0;
    if (val == 0) tmp[t++] = '0';
    while (val > 0) {
        tmp[t++] = '0' + (val % 10);
        val /= 10;
    }
    while (t > 0) {
        out[pos++] = tmp[--t];
    }
    out[pos] = '\0';
}

static char get_keypad_char(int idx) {
    const char *table = "789/456*123-C0=+";
    return table[idx];
}

static void draw_calculator(int64_t display_val, char pending_op, char highlight_key) {
    int wx = 240, wy = 80, ww = 320, wh = 430;

    fill_rect(wx + 6, wy + 6, ww, wh, 0x00090D16);
    fill_rect(wx, wy, ww, wh, 0x001E293B);
    fill_rect(wx, wy, ww, 30, 0x000284C7);
    draw_rect(wx, wy, ww, wh, 0x0038BDF8);
    draw_text(wx + 12, wy + 11, "sakatsOS Calculator (Q: Quit)", 0x00FFFFFF);

    fill_rect(wx + 20, wy + 46, ww - 40, 64, 0x000F172A);
    draw_rect(wx + 20, wy + 46, ww - 40, 64, 0x00475569);

    char single_ch[2];
    single_ch[1] = '\0';

    if (pending_op != 0) {
        single_ch[0] = pending_op;
        draw_text(wx + 32, wy + 56, single_ch, 0x00FACC15);
    }

    char num_str[32];
    int_to_str(display_val, num_str);
    int len = (int)strlen(num_str);
    int text_x = (wx + ww - 32) - len * 8;
    draw_text(text_x, wy + 84, num_str, 0x0034D399);

    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            char k = get_keypad_char(r * 4 + c);
            int bx = wx + 22 + c * 70;
            int by = wy + 130 + r * 68;
            int bw = 62, bh = 58;

            uint32_t btn_bg = 0x00334155;
            if (k == 'C') btn_bg = 0x00DC2626;
            else if (k == '=') btn_bg = 0x00059669;
            else if (k == '+' || k == '-' || k == '*' || k == '/') btn_bg = 0x002563EB;

            if (k == highlight_key) btn_bg = 0x00F59E0B;

            fill_rect(bx, by, bw, bh, btn_bg);
            draw_rect(bx, by, bw, bh, 0x0064748B);

            single_ch[0] = k;
            draw_text(bx + 27, by + 25, single_ch, 0x00FFFFFF);
        }
    }
}

int main(void) {
    gfx_clear(0x000B1120);

    int64_t current = 0;
    int64_t stored = 0;
    char op = 0;
    int new_input = 1;

    draw_calculator(current, op, 0);

    while (1) {
        char k = getchar();
        if (k == 'q' || k == 'Q') {
            break;
        }
        if (k == '\n') k = '=';
        if (k == 'c') k = 'C';

        char active_key = k;

        if (k >= '0' && k <= '9') {
            int digit = k - '0';
            if (new_input) {
                current = digit;
                new_input = 0;
            } else if (current < 1000000000LL && current > -1000000000LL) {
                current = current * 10 + (current >= 0 ? digit : -digit);
            }
            beep(520 + digit * 30);
        } else if (k == 'C') {
            current = 0;
            stored = 0;
            op = 0;
            new_input = 1;
            beep(300);
        } else if (k == '+' || k == '-' || k == '*' || k == '/' || k == '=') {
            if (op != 0 && !new_input) {
                if (op == '+') current = stored + current;
                else if (op == '-') current = stored - current;
                else if (op == '*') current = stored * current;
                else if (op == '/') {
                    if (current != 0) current = stored / current;
                    else current = 0;
                }
            }
            if (k == '=') {
                op = 0;
                beep(784);
            } else {
                stored = current;
                op = k;
                beep(440);
            }
            new_input = 1;
        } else {
            active_key = 0;
        }

        if (active_key != 0) {
            draw_calculator(current, op, active_key);
            sleep_ms(90);
            draw_calculator(current, op, 0);
        }
    }

    return 0;
}
