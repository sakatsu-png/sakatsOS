#include "sakatsos_sdk.h"

#define MAX_LIST 9
#define TEXT_MAX 400

static int is_binary_name(const char *name) {
    int len = (int)strlen(name);
    if (len >= 4) {
        if (name[len-4] == '.' && name[len-3] == 'e' && name[len-2] == 'l' && name[len-1] == 'f') return 1;
        if (name[len-4] == '.' && name[len-3] == 'b' && name[len-2] == 'i' && name[len-1] == 'n') return 1;
    }
    return 0;
}

static void copy_str(char *dst, const char *src, int max) {
    int i = 0;
    while (src[i] != '\0' && i < max - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

int main(void) {
    char file_names[MAX_LIST][32];
    char text_buf[TEXT_MAX];
    char status_msg[48];
    int file_count = 0;
    int selected_idx = 0;
    int text_len = 0;
    int edit_mode = 0;

    gfx_clear(0x00090D16);
    copy_str(status_msg, "1-9:Select | E:Edit | N:New | S:Save", 48);

    // ファイル一覧取得
    for (int i = 0; i < 32 && file_count < MAX_LIST; i++) {
        if (file_get_name(i, file_names[file_count])) {
            file_count++;
        }
    }

    // 初期ファイル読み込み
    if (file_count > 0) {
        if (is_binary_name(file_names[0])) {
            copy_str(text_buf, "[Binary executable - view only]", TEXT_MAX);
            text_len = (int)strlen(text_buf);
        } else {
            int n = file_read(file_names[0], text_buf, TEXT_MAX);
            text_len = (n >= 0) ? n : 0;
            text_buf[text_len] = '\0';
        }
    }

    while (1) {
        int wx = 60, wy = 40, ww = 680, wh = 500;

        fill_rect(wx + 6, wy + 6, ww, wh, 0x00090D16);
        fill_rect(wx, wy, ww, wh, 0x001E293B);
        fill_rect(wx, wy, ww, 30, edit_mode ? 0x00D97706 : 0x002563EB);
        draw_rect(wx, wy, ww, wh, 0x0060A5FA);

        draw_text(wx + 12, wy + 11, edit_mode ? "sakatsOS Notepad [EDIT - ESC to finish]" : "sakatsOS Notepad [VIEW - Q to quit]", 0x00FFFFFF);

        // 左ペイン: ファイル一覧
        fill_rect(wx + 12, wy + 42, 200, 410, 0x000F172A);
        draw_rect(wx + 12, wy + 42, 200, 410, 0x00334155);
        draw_text(wx + 20, wy + 50, "Files (1-9):", 0x0094A3B8);

        char num_label[4];
        num_label[1] = ':';
        num_label[2] = ' ';
        num_label[3] = '\0';

        for (int i = 0; i < file_count; i++) {
            int item_y = wy + 74 + i * 36;
            if (i == selected_idx) {
                fill_rect(wx + 18, item_y - 4, 188, 28, 0x001D4ED8);
            }
            num_label[0] = (char)('1' + i);
            draw_text(wx + 24, item_y + 4, num_label, 0x00FACC15);
            draw_text(wx + 48, item_y + 4, file_names[i], 0x00FFFFFF);
        }

        // 右ペイン: 本文表示
        fill_rect(wx + 224, wy + 42, 444, 410, 0x000B1120);
        draw_rect(wx + 224, wy + 42, 444, 410, edit_mode ? 0x00F59E0B : 0x00334155);

        if (file_count > 0) {
            draw_text(wx + 236, wy + 52, file_names[selected_idx], 0x0038BDF8);
            fill_rect(wx + 232, wy + 68, 428, 1, 0x00334155);
        }

        int cur_x = wx + 236;
        int cur_y = wy + 78;
        int max_x = wx + 650;
        char ch_str[2];
        ch_str[1] = '\0';

        for (int i = 0; i < text_len; i++) {
            char ch = text_buf[i];
            if (ch == '\n') {
                cur_x = wx + 236;
                cur_y += 14;
            } else {
                ch_str[0] = ch;
                draw_text(cur_x, cur_y, ch_str, 0x00F8FAFC);
                cur_x += 8;
                if (cur_x >= max_x) {
                    cur_x = wx + 236;
                    cur_y += 14;
                }
            }
        }

        if (edit_mode) {
            fill_rect(cur_x, cur_y + 8, 8, 2, 0x00FACC15);
        }

        fill_rect(wx + 12, wy + 462, ww - 24, 26, 0x000F172A);
        draw_text(wx + 20, wy + 471, status_msg, 0x0034D399);

        // キー入力待ち
        char k = getchar();

        if (edit_mode) {
            if (k == 27) {
                edit_mode = 0;
                copy_str(status_msg, "Edit done. Press S to save.", 48);
                beep(440);
            } else if (k == '\b') {
                if (text_len > 0) {
                    text_len--;
                    text_buf[text_len] = '\0';
                }
            } else if (k == '\n' || (k >= 32 && k <= 126)) {
                if (text_len < TEXT_MAX - 1) {
                    text_buf[text_len++] = k;
                    text_buf[text_len] = '\0';
                }
            }
        } else {
            if (k == 'q' || k == 'Q') {
                break;
            } else if (k >= '1' && k <= '9') {
                int idx = k - '1';
                if (idx < file_count) {
                    selected_idx = idx;
                    if (is_binary_name(file_names[selected_idx])) {
                        copy_str(text_buf, "[Binary executable - view only]", TEXT_MAX);
                        text_len = (int)strlen(text_buf);
                    } else {
                        int n = file_read(file_names[selected_idx], text_buf, TEXT_MAX);
                        text_len = (n >= 0) ? n : 0;
                        text_buf[text_len] = '\0';
                    }
                    copy_str(status_msg, "Loaded file.", 48);
                    beep(520);
                }
            } else if (k == 'e' || k == 'E') {
                if (file_count > 0 && !is_binary_name(file_names[selected_idx])) {
                    edit_mode = 1;
                    copy_str(status_msg, "Typing... Press ESC when done.", 48);
                    beep(600);
                } else {
                    copy_str(status_msg, "Cannot edit binary file!", 48);
                    beep(220);
                }
            } else if (k == 'n' || k == 'N') {
                file_save("note_new.txt", "New note in sakatsOS!");
                file_count = 0;
                for (int i = 0; i < 32 && file_count < MAX_LIST; i++) {
                    if (file_get_name(i, file_names[file_count])) file_count++;
                }
                selected_idx = file_count - 1;
                int n = file_read(file_names[selected_idx], text_buf, TEXT_MAX);
                text_len = (n >= 0) ? n : 0;
                text_buf[text_len] = '\0';
                edit_mode = 1;
                copy_str(status_msg, "Created note_new.txt!", 48);
                beep(660);
            } else if (k == 's' || k == 'S') {
                if (file_count > 0 && !is_binary_name(file_names[selected_idx])) {
                    if (file_save(file_names[selected_idx], text_buf) == 0) {
                        copy_str(status_msg, "Saved to RAMFS & Disk!", 48);
                        beep(784);
                    } else {
                        copy_str(status_msg, "Save failed!", 48);
                        beep(220);
                    }
                }
            }
        }
    }

    return 0;
}
