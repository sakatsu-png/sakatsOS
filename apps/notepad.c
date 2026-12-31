#include "sakatsos_sdk.h"

#define MAX_LIST 9
#define TEXT_MAX 400

static int is_bin(const char *s) {
    int n = (int)strlen(s);
    return (n >= 4 && ((s[n-3]=='e'&&s[n-2]=='l'&&s[n-1]=='f') || (s[n-3]=='b'&&s[n-2]=='i'&&s[n-1]=='n')));
}

static void cpy(char *d, const char *s, int m) {
    int i = 0;
    while (s[i] && i < m - 1) { d[i] = s[i]; i++; }
    d[i] = '\0';
}

static void draw_app_cursor(int mx, int my) {
    fill_rect(mx, my, 10, 10, 0x00FFFFFF);
    draw_rect(mx, my, 10, 10, 0x00000000);
}

int main(void) {
    char names[MAX_LIST][32], buf[TEXT_MAX], msg[48];
    int count = 0, sel = 0, len = 0, edit = 0, prev_btn = 0, dirty = 1, old_mx = -1, old_my = -1;

    sleep_ms(30);
    gfx_clear(0x00090D16);
    cpy(msg, "Click file or Edit / New / Save", 48);

    for (int i = 0; i < 32 && count < MAX_LIST; i++) {
        if (file_get_name(i, names[count])) count++;
    }
    if (count > 0 && !is_bin(names[0])) {
        int r = file_read(names[0], buf, TEXT_MAX);
        len = (r >= 0) ? r : 0; buf[len] = '\0';
    }

    while (1) {
        if (dirty) {
            dirty = 0;
            gfx_clear(0x00090D16);
            int wx = 60, wy = 40, ww = 680, wh = 500;
            fill_rect(wx, wy, ww, wh, 0x001E293B);
            fill_rect(wx, wy, ww, 32, edit ? 0x00D97706 : 0x002563EB);
            draw_rect(wx, wy, ww, wh, 0x0060A5FA);
            draw_text(wx + 12, wy + 12, edit ? "Notepad [EDIT]" : "Notepad [VIEW]", 0x00FFFFFF);

            // 上部ツールバーボタン (Edit / New / Save / X)
            const char *btns[4] = {edit ? "Done" : "Edit", "New", "Save", "X"};
            uint32_t bcols[4] = {0x000284C7, 0x00059669, 0x007C3AED, 0x00EF4444};
            for (int b = 0; b < 4; b++) {
                int bx = wx + 410 + b * 66;
                fill_rect(bx, wy + 4, 58, 24, bcols[b]);
                draw_text(bx + 12, wy + 12, btns[b], 0x00FFFFFF);
            }

            // 左ペイン: ファイルリスト
            fill_rect(wx + 12, wy + 44, 200, 410, 0x000F172A);
            for (int i = 0; i < count; i++) {
                int iy = wy + 56 + i * 38;
                if (i == sel) fill_rect(wx + 16, iy - 4, 192, 28, 0x001D4ED8);
                draw_text(wx + 24, iy + 4, names[i], 0x00FFFFFF);
            }

            // 右ペイン: テキスト表示
            fill_rect(wx + 224, wy + 44, 444, 410, 0x000B1120);
            int cx = wx + 236, cy = wy + 60;
            char cs[2] = {0, 0};
            for (int i = 0; i < len; i++) {
                if (buf[i] == '\n') { cx = wx + 236; cy += 14; }
                else {
                    cs[0] = buf[i];
                    draw_text(cx, cy, cs, 0x00F8FAFC);
                    cx += 8;
                    if (cx >= wx + 650) { cx = wx + 236; cy += 14; }
                }
            }
            if (edit) fill_rect(cx, cy + 8, 8, 2, 0x00FACC15);
            draw_text(wx + 16, wy + 470, msg, 0x0034D399);
            if (old_mx >= 0) draw_app_cursor(old_mx, old_my);
            gfx_flip();
        }

        char k = getkey();
        int mx = 0, my = 0, btn = 0;
        get_mouse(&mx, &my, &btn);

        if (mx != old_mx || my != old_my) {
            old_mx = mx; old_my = my;
            dirty = 1;
        }

        if (btn && !prev_btn) {
            // 上部ボタン判定 (wy = 40 -> y: 44..68)
            if (my >= 44 && my <= 68) {
                if (mx >= 470 && mx <= 528) k = edit ? 27 : 'e';
                else if (mx >= 536 && mx <= 594) k = 'n';
                else if (mx >= 602 && mx <= 660) k = 's';
                else if (mx >= 668 && mx <= 726) break;
            }
            // 左ファイル一覧クリック判定 (x: 76..268)
            if (!edit && mx >= 76 && mx <= 268) {
                for (int i = 0; i < count; i++) {
                    int iy = 96 + i * 38;
                    if (my >= iy - 4 && my <= iy + 24) {
                        sel = i;
                        if (is_bin(names[sel])) { cpy(buf, "[Binary file]", TEXT_MAX); len = (int)strlen(buf); }
                        else { int r = file_read(names[sel], buf, TEXT_MAX); len = (r >= 0) ? r : 0; buf[len] = '\0'; }
                        cpy(msg, "File loaded.", 48);
                        beep(520); dirty = 1;
                    }
                }
            }
        }
        prev_btn = btn;

        if (edit) {
            if (k == 27) { edit = 0; cpy(msg, "Edit finished.", 48); dirty = 1; }
            else if (k == '\b' && len > 0) { buf[--len] = '\0'; dirty = 1; }
            else if ((k == '\n' || (k >= 32 && k <= 126)) && len < TEXT_MAX - 1) {
                buf[len++] = k; buf[len] = '\0'; dirty = 1;
            }
        } else {
            if (k == 'q' || k == 'Q') break;
            else if (k == 'e' || k == 'E') {
                if (count > 0 && !is_bin(names[sel])) { edit = 1; cpy(msg, "Editing...", 48); dirty = 1; }
            } else if (k == 'n' || k == 'N') {
                file_save("note_new.txt", "New note!");
                count = 0;
                for (int i = 0; i < 32 && count < MAX_LIST; i++) if (file_get_name(i, names[count])) count++;
                sel = count - 1; len = 9; cpy(buf, "New note!", TEXT_MAX);
                edit = 1; cpy(msg, "Created note_new.txt", 48); dirty = 1;
            } else if (k == 's' || k == 'S') {
                if (count > 0 && !is_bin(names[sel])) {
                    file_save(names[sel], buf);
                    cpy(msg, "Saved to Disk!", 48); beep(784); dirty = 1;
                }
            }
        }
        sleep_ms(15);
    }
    return 0;
}
