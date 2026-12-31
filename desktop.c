#include "pci.h"
#include "sb16.h"
#include "rtl8139.h"
#include "rtl8139.h"
#include "sb16.h"
#include "pci.h"
#include "desktop.h"
#include "fb.h"
#include "vga.h"
#include "mouse.h"
#include "sound.h"
#include "ramfs.h"
#include "io.h"
#include "user.h"

#define MAX_WINDOWS 3
#define TITLE_H 28
#define TASKBAR_H 34
#define TERM_COLS 36
#define TERM_ROWS 18
#define TERM_CMD_MAX 32
#define PAINT_W 260
#define PAINT_H 165

extern volatile uint64_t ticks;
extern volatile int return_to_desktop;
extern volatile int user_mode_active;

struct window {
    int id, x, y, w, h;
    const char *title;
    uint32_t accent_color;
    uint32_t body_color;
    int visible;
    int app_type;
};

static struct window wins[MAX_WINDOWS];
static int z_order[MAX_WINDOWS] = {0, 1, 2};
static int active_desktop = 0;
static int start_menu_open = 0;
static int wallpaper_theme = 0;
static int dragging_win = -1;
static int prev_left = 0;
static int cur_mx = 400;
static int cur_my = 300;
static int old_mx = 400, old_my = 300;
static volatile int needs_redraw = 1;
static volatile int cursor_only = 0;

static char term_buf[TERM_ROWS][TERM_COLS + 1];
static int term_row = 0;
static int term_col = 0;
static char term_cmd[TERM_CMD_MAX];
static int term_cmd_len = 0;
static uint32_t paint_canvas[PAINT_W * PAINT_H];
static uint32_t paint_color = 0x007C3AED;

static const uint8_t arrow_bmp[18][12] = {
    {1,0,0,0,0,0,0,0,0,0,0,0},{1,1,0,0,0,0,0,0,0,0,0,0},{1,2,1,0,0,0,0,0,0,0,0,0},
    {1,2,2,1,0,0,0,0,0,0,0,0},{1,2,2,2,1,0,0,0,0,0,0,0},{1,2,2,2,2,1,0,0,0,0,0,0},
    {1,2,2,2,2,2,1,0,0,0,0,0},{1,2,2,2,2,2,2,1,0,0,0,0},{1,2,2,2,2,2,2,2,1,0,0,0},
    {1,2,2,2,2,2,2,2,2,1,0,0},{1,2,2,2,2,2,1,1,1,1,1,0},{1,2,2,1,2,2,1,0,0,0,0,0},
    {1,2,1,0,1,2,2,1,0,0,0,0},{1,1,0,0,1,2,2,1,0,0,0,0},{1,0,0,0,0,1,2,2,1,0,0,0},
    {0,0,0,0,0,1,2,2,1,0,0,0},{0,0,0,0,0,0,1,1,0,0,0,0},{0,0,0,0,0,0,0,0,0,0,0,0}
};

static void launch_app_from_gui(const char *elf_name) {
    start_menu_open = 0;
    return_to_desktop = 1;
    user_mode_active = 1;
    user_mode_active = 1;
    active_desktop = 0;
    fb_set_double_buffer(0);
    clear_screen(0x0F);
    exec_user_binary(elf_name);
}

static void term_clear(void) {
    for (int r = 0; r < TERM_ROWS; r++)
        for (int c = 0; c <= TERM_COLS; c++) term_buf[r][c] = '\0';
    term_row = 0; term_col = 0;
}

static void term_scroll(void) {
    for (int r = 1; r < TERM_ROWS; r++)
        for (int c = 0; c <= TERM_COLS; c++) term_buf[r - 1][c] = term_buf[r][c];
    for (int c = 0; c <= TERM_COLS; c++) term_buf[TERM_ROWS - 1][c] = '\0';
    term_row = TERM_ROWS - 1;
}

static void term_putchar(char ch) {
    if (ch == '\n') { term_buf[term_row][term_col] = '\0'; term_col = 0; term_row++; }
    else if (ch == '\b') { if (term_col > 0) term_buf[term_row][--term_col] = '\0'; }
    else {
        if (term_col >= TERM_COLS) {
            term_buf[term_row][TERM_COLS] = '\0'; term_col = 0; term_row++;
            if (term_row >= TERM_ROWS) term_scroll();
        }
        term_buf[term_row][term_col++] = ch;
        term_buf[term_row][term_col] = '\0';
    }
    if (term_row >= TERM_ROWS) term_scroll();
}

static void term_print(const char *s) { for (int i = 0; s[i]; i++) term_putchar(s[i]); }
static void term_print_uint(uint64_t n) {
    if (n == 0) { term_putchar('0'); return; }
    char b[24]; int i = 0;
    while (n > 0) { b[i++] = '0' + (n % 10); n /= 10; }
    while (i > 0) term_putchar(b[--i]);
}
static int d_strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *(unsigned char*)a - *(unsigned char*)b; }
static int d_strncmp(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) if (a[i] != b[i] || !a[i] || !b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
    return 0;
}
static void bring_to_front(int id) {
    int pos = -1;
    for (int i = 0; i < MAX_WINDOWS; i++) if (z_order[i] == id) pos = i;
    if (pos == -1 || pos == MAX_WINDOWS - 1) return;
    for (int i = pos; i < MAX_WINDOWS - 1; i++) z_order[i] = z_order[i + 1];
    z_order[MAX_WINDOWS - 1] = id;
}

static void term_print_hex8(uint8_t v) {
    const char *hex = "0123456789ABCDEF";
    char s[3] = {hex[(v >> 4) & 0xF], hex[v & 0xF], 0};
    term_print(s);
}
static void term_print_hex16(uint16_t v) {
    term_print_hex8((uint8_t)(v >> 8));
    term_print_hex8((uint8_t)(v & 0xFF));
}
static void on_pci_dev(const struct pci_device *dev) {
    term_print_hex16(dev->vendor_id); term_putchar(':'); term_print_hex16(dev->device_id);
    if (dev->vendor_id == 0x10EC && dev->device_id == 0x8139) term_print(" [RTL8139]");
    else if (dev->class_code == 0x03) term_print(" [VGA]");
    else if (dev->class_code == 0x01) term_print(" [IDE]");
    term_putchar(10);
}

static void term_exec_command(const char *cmd) {
    if (!cmd[0]) return;
    else if (d_strcmp(cmd, "help") == 0) term_print("help, clear, ls, cat, write, save, exec, beep, exit\n");
    else if (d_strcmp(cmd, "clear") == 0) term_clear();
    else if (d_strcmp(cmd, "uptime") == 0) { term_print("Uptime: "); term_print_uint(ticks / 100); term_print("s\n"); }
    else if (d_strcmp(cmd, "lspci") == 0) { pci_scan_all(on_pci_dev); }
        else if (d_strcmp(cmd, "net") == 0 || d_strcmp(cmd, "arp") == 0) {
        if (rtl8139_is_ready()) {
            uint8_t mac[6];
            rtl8139_get_mac(mac);
            term_print("MAC: ");
            for (int i = 0; i < 6; i++) {
                term_print_hex8(mac[i]);
                if (i < 5) term_putchar(':');
            }
            term_print("\nSending ARP to 10.0.2.2...\n");
            rtl8139_send_arp_probe();
            term_print("Packet TX OK!\n");
        } else {
            term_print("RTL8139 NIC not found.\n");
        }
    }
        else if (d_strcmp(cmd, "lspci") == 0) { pci_scan_all(on_pci_dev); }
    else if (d_strcmp(cmd, "chime") == 0 || d_strcmp(cmd, "sb16") == 0) {
        if (sb16_is_available()) { term_print("SB16 PCM Chime!\n"); sb16_play_chime(); }
        else term_print("SB16 not found.\n");
    }
    else if (d_strcmp(cmd, "laser") == 0) {
        if (sb16_is_available()) { term_print("SB16 PCM Laser!\n"); sb16_play_laser(); }
        else term_print("SB16 not found.\n");
    }
    else if (d_strcmp(cmd, "net") == 0) {
        if (rtl8139_is_ready()) {
            uint8_t mac[6], gw_mac[6], gw_ip[4];
            rtl8139_get_mac(mac); term_print("MAC: ");
            for (int i = 0; i < 6; i++) { term_print_hex8(mac[i]); if (i < 5) term_putchar(':'); }
            term_putchar(10); rtl8139_send_arp_probe();
            for (volatile int w = 0; w < 3000000; w++) {}
            if (rtl8139_poll_arp_reply(gw_mac, gw_ip)) {
                term_print("GW MAC: ");
                for (int i = 0; i < 6; i++) { term_print_hex8(gw_mac[i]); if (i < 5) term_putchar(':'); }
                term_putchar(10);
            }
        } else term_print("NIC not ready.\n");
    }
    else if (d_strcmp(cmd, "ping") == 0) {
        if (rtl8139_is_ready()) {
            for (uint16_t s = 1; s <= 3; s++) {
                uint32_t rtt = 0;
                if (rtl8139_ping_gateway(s, &rtt) == 0) { term_print("Pong 10.0.2.2 t="); term_print_uint(rtt); term_print("ms\n"); }
                else term_print("Timeout\n");
            }
        } else term_print("NIC not ready.\n");
    }
    else if (d_strncmp(cmd, "nslookup ", 9) == 0 || d_strcmp(cmd, "dns") == 0) {
        const char *h = (d_strcmp(cmd, "dns") == 0) ? "example.com" : (cmd + 9);
        uint8_t ip[4];
        if (rtl8139_is_ready() && rtl8139_dns_lookup(h, ip) == 0) {
            term_print(h); term_print(" -> ");
            term_print_uint(ip[0]); term_putchar('.'); term_print_uint(ip[1]); term_putchar('.');
            term_print_uint(ip[2]); term_putchar('.'); term_print_uint(ip[3]); term_putchar(10);
        } else term_print("DNS failed.\n");
    }
    else if (d_strcmp(cmd, "ls") == 0) {
        for (int i = 0; i < 32; i++) { const char *n = ramfs_get_name_at(i); if (n) { term_print(" - "); term_print(n); term_putchar('\n'); } }
    } else if (d_strncmp(cmd, "cat ", 4) == 0) {
        const char *t = ramfs_get_text(cmd + 4); term_print(t ? t : "Not found"); term_putchar('\n');
    } else if (d_strncmp(cmd, "write ", 6) == 0) {
        const char *a = cmd + 6; char fn[32]; int i = 0;
        while (a[i] && a[i] != ' ' && i < 31) { fn[i] = a[i]; i++; } fn[i] = '\0';
        if (fn[0] && a[i] == ' ' && a[i + 1]) { ramfs_write(fn, &a[i + 1]); term_print("Saved in RAM.\n"); }
    } else if (d_strcmp(cmd, "save") == 0) {
        int n = ramfs_save_disk(); term_print(n >= 0 ? "Saved to Disk!\n" : "Disk error!\n");
    } else if (d_strcmp(cmd, "beep") == 0) { term_print("Beep!\n"); request_beep(523, 15); }
    else if (d_strcmp(cmd, "chime") == 0 || d_strcmp(cmd, "sb16") == 0) {
        if (sb16_is_available()) { term_print("SB16 PCM Chime!\n"); sb16_play_chime(); }
        else term_print("SB16 not found.\n");
    }
    else if (d_strcmp(cmd, "laser") == 0) {
        if (sb16_is_available()) { term_print("SB16 PCM Laser!\n"); sb16_play_laser(); }
        else term_print("SB16 not found.\n");
    }
    else if (d_strcmp(cmd, "chime") == 0 || d_strcmp(cmd, "sb16") == 0) {
        if (sb16_is_available()) { term_print("SB16 PCM Chime!\n"); sb16_play_chime(); }
        else term_print("SB16 not found.\n");
    }
    else if (d_strcmp(cmd, "laser") == 0) {
        if (sb16_is_available()) { term_print("SB16 PCM Laser!\n"); sb16_play_laser(); }
        else term_print("SB16 not found.\n");
    }
    else if (d_strncmp(cmd, "exec ", 5) == 0) { launch_app_from_gui(cmd + 5); return; }
    else if (d_strcmp(cmd, "shutdown") == 0) { __asm__ volatile ("cli"); outw(0x604, 0x2000); outw(0xB004, 0x2000); while (1) __asm__ volatile ("hlt"); }
    else if (d_strcmp(cmd, "reboot") == 0) { __asm__ volatile ("cli"); outb(0x64, 0xFE); while (1) __asm__ volatile ("hlt"); }
    else if (d_strcmp(cmd, "exit") == 0) { desktop_stop(); return; }
    else { term_print("Unknown: "); term_print(cmd); term_putchar('\n'); }
}

static void init_windows_closed(void) {
    wins[0] = (struct window){0, 210, 50,  324, 240, "Terminal",      0x002563EB, 0x000B1120, 0, 0};
    wins[1] = (struct window){1, 250, 90,  310, 210, "Color Palette", 0x00059669, 0x00F1F5F9, 0, 1};
    wins[2] = (struct window){2, 290, 130, 300, 240, "Paint Canvas",  0x007C3AED, 0x00F8FAFC, 0, 2};
    z_order[0] = 0; z_order[1] = 1; z_order[2] = 2;
    for (int i = 0; i < PAINT_W * PAINT_H; i++) paint_canvas[i] = 0x00FFFFFF;
}

static void open_builtin_window(int win_id) {
    wins[win_id].visible = 1;
    bring_to_front(win_id);
    request_beep(480 + win_id * 60, 6);
}

void desktop_start(void) {
    init_windows_closed(); term_clear(); term_cmd_len = 0;
    term_print("sakatsOS GUI Terminal\nType 'help' or 'ls'.\n> ");
    start_menu_open = 0; dragging_win = -1; prev_left = 0; active_desktop = 1;
    fb_set_double_buffer(1); cursor_only = 0; needs_redraw = 1;
}
void desktop_resume(void) {
    start_menu_open = 0; dragging_win = -1; prev_left = 0; active_desktop = 1;
    fb_set_double_buffer(1);
    if (wins[0].visible) term_print("App finished.\n> ");
    cursor_only = 0; cursor_only = 0; needs_redraw = 1;
}
void desktop_stop(void) {
    start_menu_open = 0; active_desktop = 0; dragging_win = -1;
    fb_set_double_buffer(0); clear_screen(0x0F); mouse_redraw();
    print("Exited sakatsOS Desktop.\nsakatsOS> ", 0x0A);
}
int desktop_is_active(void) { return active_desktop; }
void desktop_tick(void) { if (active_desktop && !user_mode_active && (ticks % 100 == 0)) cursor_only = 0; needs_redraw = 1; }

void desktop_on_key(char c) {
    if (!active_desktop || user_mode_active) return;
    start_menu_open = 0;
    if (!wins[0].visible) open_builtin_window(0);
    else bring_to_front(0);

    if (c == '\n') { term_putchar('\n'); term_cmd[term_cmd_len] = '\0'; term_exec_command(term_cmd); term_cmd_len = 0; if (active_desktop) term_print("> "); }
    else if (c == '\b') { if (term_cmd_len > 0) { term_cmd_len--; term_putchar('\b'); } }
    else if (c >= 32 && c <= 126 && term_cmd_len < TERM_CMD_MAX - 1) { term_cmd[term_cmd_len++] = c; term_putchar(c); }
    cursor_only = 0; cursor_only = 0; needs_redraw = 1;
}

void desktop_on_mouse(int x, int y, int dx, int dy, int left_btn) {
    if (!active_desktop || user_mode_active) return;
    cur_mx = x; cur_my = y;
    int just_pressed = (left_btn && !prev_left);
    if (!left_btn && prev_left) dragging_win = -1;

    if (just_pressed) {
        const char *app_files[4] = {"notepad.elf", "calc_gui.elf", "breakout.elf", "snake.elf"};
        if (start_menu_open) {
            int mx = 8, my = 600 - TASKBAR_H - 282;
            if (x >= mx && x <= mx + 176 && y >= my && y <= my + 278) {
                int item = (y - my - 8) / 29;
                if (item >= 0 && item < 4) { prev_left = left_btn; launch_app_from_gui(app_files[item]); return; }
                else if (item >= 4 && item <= 6) { open_builtin_window(item - 4); start_menu_open = 0; }
                else if (item == 7) { __asm__ volatile ("cli"); outb(0x64, 0xFE); while (1) __asm__ volatile ("hlt"); }
                else if (item == 8) { __asm__ volatile ("cli"); outw(0x604, 0x2000); outw(0xB004, 0x2000); while (1) __asm__ volatile ("hlt"); }
                prev_left = left_btn; cursor_only = 0; needs_redraw = 1; return;
            }
            start_menu_open = 0;
        }
        if (y >= 600 - TASKBAR_H) {
            if (x >= 8 && x <= 106) { start_menu_open = !start_menu_open; request_beep(523, 6); }
            for (int i = 0; i < MAX_WINDOWS; i++) {
                int tx = 120 + i * 52;
                if (x >= tx && x <= tx + 44) open_builtin_window(i);
            }
            if (x >= 744 && x <= 792) { prev_left = left_btn; desktop_stop(); return; }
            prev_left = left_btn; cursor_only = 0; needs_redraw = 1; return;
        }
        int hit_win = 0;
        for (int z = MAX_WINDOWS - 1; z >= 0; z--) {
            int id = z_order[z]; struct window *w = &wins[id];
            if (!w->visible) continue;
            if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h) {
                hit_win = 1; bring_to_front(id);
                if (x >= w->x + w->w - 24 && x <= w->x + w->w - 6 && y >= w->y + 5 && y <= w->y + 23) { w->visible = 0; request_beep(330, 8); break; }
                if (y < w->y + TITLE_H) dragging_win = id;
                else if (id == 1) {
                    for (int i = 0; i < 4; i++) {
                        int tx = w->x + 20 + i * 68, ty = w->y + TITLE_H + 36;
                        if (x >= tx && x <= tx + 54 && y >= ty && y <= ty + 70) { wallpaper_theme = i + 1; request_beep(587 + i * 60, 6); break; }
                    }
                } else if (id == 2) {
                    uint32_t pcols[5] = {0x007C3AED, 0x00EF4444, 0x0010B981, 0x002563EB, 0x000F172A};
                    int py_btn = w->y + TITLE_H + 6;
                    for (int i = 0; i < 5; i++) {
                        int px_btn = w->x + 20 + i * 28;
                        if (x >= px_btn && x <= px_btn + 22 && y >= py_btn && y <= py_btn + 20) {
                            paint_color = pcols[i];
                            request_beep(520 + i * 40, 5);
                        }
                    }
                    if (x >= w->x + 216 && x <= w->x + 280 && y >= py_btn && y <= py_btn + 20) {
                        for (int k = 0; k < PAINT_W * PAINT_H; k++) paint_canvas[k] = 0x00FFFFFF;
                        request_beep(350, 8);
                    }
                }
                break;
            }
        }
        if (!hit_win) {
            if (x >= 16 && x <= 92) {
                for (int i = 0; i < 4; i++) {
                    int iy = 32 + i * 86;
                    if (y >= iy && y <= iy + 68) { prev_left = left_btn; launch_app_from_gui(app_files[i]); return; }
                }
            } else if (x >= 106 && x <= 182) {
                for (int i = 0; i < 3; i++) {
                    int iy = 32 + i * 86;
                    if (y >= iy && y <= iy + 68) { open_builtin_window(i); break; }
                }
            }
        }
    }
    if (left_btn && dragging_win != -1) {
        struct window *w = &wins[dragging_win]; w->x += dx; w->y += dy;
        if (w->x < 0) w->x = 0;
        if (w->y < 0) w->y = 0;
        if (w->x + w->w > 800) w->x = 800 - w->w;
        if (w->y + w->h > 600 - TASKBAR_H) w->y = 600 - TASKBAR_H - w->h;
    }
    if (left_btn && dragging_win == -1 && z_order[MAX_WINDOWS - 1] == 2 && wins[2].visible) {
        int cx = x - (wins[2].x + 20), cy = y - (wins[2].y + TITLE_H + 30);
        if (cx >= 2 && cx < PAINT_W - 2 && cy >= 2 && cy < PAINT_H - 2)
            for (int oy = -2; oy <= 2; oy++)
                for (int ox = -2; ox <= 2; ox++) paint_canvas[(cy + oy) * PAINT_W + (cx + ox)] = paint_color;
    }
    cursor_only = (!just_pressed && !left_btn && dragging_win == -1) ? 1 : 0;
    prev_left = left_btn; needs_redraw = 1;
}
static void draw_single_window(struct window *w, int is_focused) {
    if (!w->visible) return;
    fb_fill_rect(w->x + 5, w->y + 5, w->w, w->h, 0x00090D16);
    fb_fill_rect(w->x, w->y, w->w, w->h, w->body_color);
    fb_fill_rect(w->x, w->y, w->w, TITLE_H, is_focused ? w->accent_color : 0x00475569);
    fb_draw_rect(w->x, w->y, w->w, w->h, is_focused ? 0x00FFFFFF : 0x0094A3B8);
    fb_draw_string(w->x + 10, w->y + 10, w->title, 0x00FFFFFF);

    int bx = w->x + w->w - 24, by = w->y + 5;
    fb_fill_rect(bx, by, 18, 18, 0x00EF4444);
    for (int i = 4; i < 14; i++) { fb_putpixel(bx + i, by + i, 0x00FFFFFF); fb_putpixel(bx + 17 - i, by + i, 0x00FFFFFF); }

    if (w->app_type == 0) {
        int bx0 = w->x + 12, by0 = w->y + TITLE_H + 10;
        for (int r = 0; r < TERM_ROWS; r++) if (term_buf[r][0]) fb_draw_string(bx0, by0 + r * 11, term_buf[r], 0x0038BDF8);
        fb_fill_rect(bx0 + term_col * 8, by0 + term_row * 11 + 8, 8, 2, 0x00FACC15);
    } else if (w->app_type == 1) {
        fb_draw_string(w->x + 20, w->y + TITLE_H + 14, "Theme Colors:", 0x001E293B);
        uint32_t cols[4] = {0x00F43F5E, 0x00F59E0B, 0x0010B981, 0x003B82F6};
        const char *labels[4] = {"Red", "Yel", "Grn", "Blu"};
        for (int i = 0; i < 4; i++) {
            int tx = w->x + 20 + i * 68, ty = w->y + TITLE_H + 36;
            fb_fill_rect(tx, ty, 54, 70, cols[i]);
            fb_draw_rect(tx, ty, 54, 70, (wallpaper_theme == i + 1) ? 0x00FFFFFF : 0x001E293B);
            fb_draw_string(tx + 15, ty + 78, labels[i], 0x00334155);
        }
        fb_fill_rect(w->x + 20, w->y + TITLE_H + 132, w->w - 40, 36, 0x00E2E8F0);
        fb_draw_rect(w->x + 20, w->y + TITLE_H + 132, w->w - 40, 36, 0x0094A3B8);
        fb_draw_string(w->x + 28, w->y + TITLE_H + 138, "CPU: x86_64 Long Mode", 0x000F172A);
        fb_draw_string(w->x + 28, w->y + TITLE_H + 152, "Res: 800x600 32bpp", 0x00334155);
    } else if (w->app_type == 2) {
        fb_draw_string(w->x + 20, w->y + TITLE_H + 10, "Drag mouse inside to draw:", 0x00334155);
        int ox = w->x + 20, oy = w->y + TITLE_H + 26;
        fb_draw_rect(ox - 1, oy - 1, PAINT_W + 2, PAINT_H + 2, 0x0094A3B8);
        for (int py = 0; py < PAINT_H; py++)
            for (int px = 0; px < PAINT_W; px++) fb_putpixel(ox + px, oy + py, paint_canvas[py * PAINT_W + px]);
    }
}
void desktop_render_frame(void) {
    if (!active_desktop || user_mode_active || !needs_redraw) return;
    needs_redraw = 0;
    if (cursor_only) {
        cursor_only = 0;
        fb_blit_rect(old_mx, old_my, 14, 20);
        for (int y = 0; y < 18; y++)
            for (int x = 0; x < 12; x++) {
                uint8_t p = arrow_bmp[y][x];
                if (p == 1) fb_putpixel_direct(cur_mx + x, cur_my + y, 0x00000000);
                else if (p == 2) fb_putpixel_direct(cur_mx + x, cur_my + y, 0x00FFFFFF);
            }
        old_mx = cur_mx; old_my = cur_my;
        return;
    }

    for (uint32_t y = 0; y < 600 - TASKBAR_H; y++) {
        uint8_t r = 15 + (y * 20) / 600, g = 23 + (y * 45) / 600, b = 42 + (y * 75) / 600;
        if (wallpaper_theme == 1)      { r = 55 + (y * 70) / 600; g = 15 + (y * 20) / 600; b = 25 + (y * 25) / 600; }
        else if (wallpaper_theme == 2) { r = 55 + (y * 65) / 600; g = 40 + (y * 45) / 600; b = 12 + (y * 15) / 600; }
        else if (wallpaper_theme == 3) { r = 12 + (y * 20) / 600; g = 48 + (y * 65) / 600; b = 35 + (y * 45) / 600; }
        else if (wallpaper_theme == 4) { r = 15 + (y * 25) / 600; g = 35 + (y * 55) / 600; b = 65 + (y * 85) / 600; }
        fb_fill_rect(0, y, 800, 1, ((uint32_t)r << 16) | ((uint32_t)g << 8) | b);
    }

    const char *icon_names[4] = {"Notepad", "Calc", "Breakout", "Snake"};
    const char *icon_tags[4]  = {"TXT", "123", "BLK", "SNK"};
    uint32_t icon_cols[4]     = {0x002563EB, 0x000284C7, 0x00D97706, 0x00059669};
    for (int i = 0; i < 4; i++) {
        int iy = 32 + i * 86;
        fb_fill_rect(32, iy, 44, 44, icon_cols[i]); fb_draw_rect(32, iy, 44, 44, 0x00FFFFFF);
        fb_draw_string(42, iy + 18, icon_tags[i], 0x00FFFFFF);
        fb_draw_string(20, iy + 52, icon_names[i], 0x00F8FAFC);
    }

    const char *win_names[3] = {"Terminal", "Palette", "Paint"};
    const char *win_tags[3]  = {">_", "COL", "ART"};
    uint32_t win_cols[3]     = {0x001D4ED8, 0x00047857, 0x006D28D9};
    for (int i = 0; i < 3; i++) {
        int iy = 32 + i * 86;
        fb_fill_rect(122, iy, 44, 44, win_cols[i]); fb_draw_rect(122, iy, 44, 44, 0x00FFFFFF);
        fb_draw_string(132, iy + 18, win_tags[i], 0x00FFFFFF);
        fb_draw_string(112, iy + 52, win_names[i], 0x00F8FAFC);
    }

    for (int z = 0; z < MAX_WINDOWS; z++) draw_single_window(&wins[z_order[z]], z == MAX_WINDOWS - 1);

    if (start_menu_open) {
        int mx = 8, my = 600 - TASKBAR_H - 282, mw = 176, mh = 278;
        fb_fill_rect(mx + 4, my + 4, mw, mh, 0x00050810);
        fb_fill_rect(mx, my, mw, mh, 0x001E293B); fb_draw_rect(mx, my, mw, mh, 0x0060A5FA);
        const char *items[9] = {"Notepad Editor", "GUI Calculator", "Breakout Game", "Snake Game", "Terminal Win", "Color Palette", "Paint Canvas", "Reboot PC", "Shutdown PC"};
        uint32_t icols[9] = {0x0060A5FA, 0x0038BDF8, 0x00FBBF24, 0x0034D399, 0x0093C5FD, 0x006EE7B7, 0x00C4B5FD, 0x00F59E0B, 0x00F87171};
        for (int i = 0; i < 9; i++) {
            int iy = my + 12 + i * 29;
            if (i == 4 || i == 7) fb_fill_rect(mx + 8, iy - 4, mw - 16, 1, 0x00334155);
            fb_draw_string(mx + 14, iy + 4, items[i], icols[i]);
        }
    }

    int ty = 600 - TASKBAR_H;
    fb_fill_rect(0, ty, 800, TASKBAR_H, 0x000F172A); fb_fill_rect(0, ty, 800, 1, 0x00334155);
    fb_fill_rect(8, ty + 5, 98, 24, start_menu_open ? 0x001D4ED8 : 0x002563EB);
    fb_draw_rect(8, ty + 5, 98, 24, 0x0060A5FA); fb_draw_string(25, ty + 13, "sakatsOS", 0x00FFFFFF);

    const char *tabs[3] = {"Term", "Col", "Draw"};
    for (int i = 0; i < MAX_WINDOWS; i++) {
        int tx = 120 + i * 52;
        fb_fill_rect(tx, ty + 5, 44, 24, wins[i].visible ? wins[i].accent_color : 0x001E293B);
        fb_draw_rect(tx, ty + 5, 44, 24, 0x00475569); fb_draw_string(tx + 6, ty + 13, tabs[i], 0x00FFFFFF);
    }

    uint64_t ts = ticks / 100, m = (ts / 60) % 100, s = ts % 60;
    char clk[9] = {'U','P',' ',(char)('0'+(m/10)),(char)('0'+(m%10)),':',(char)('0'+(s/10)),(char)('0'+(s%10)),'\0'};
    fb_fill_rect(656, ty + 5, 80, 24, 0x001E293B); fb_draw_rect(656, ty + 5, 80, 24, 0x00334155);
    fb_draw_string(664, ty + 13, clk, 0x0038BDF8);

    fb_fill_rect(744, ty + 5, 48, 24, 0x00DC2626); fb_draw_rect(744, ty + 5, 48, 24, 0x00FCA5A5);
    fb_draw_string(752, ty + 13, "Exit", 0x00FFFFFF);

    fb_flip();
    for (int y = 0; y < 18; y++)
        for (int x = 0; x < 12; x++) {
            uint8_t p = arrow_bmp[y][x];
            if (p == 1) fb_putpixel_direct(cur_mx + x, cur_my + y, 0x00000000);
            else if (p == 2) fb_putpixel_direct(cur_mx + x, cur_my + y, 0x00FFFFFF);
        }
    old_mx = cur_mx; old_my = cur_my;
}
