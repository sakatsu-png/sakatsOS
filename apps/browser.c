#include "sakatsos_sdk.h"

#define HTML_MAX 640

static void str_copy(char *dst, const char *src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static int str_starts_ci(const char *s, const char *prefix) {
    for (int i = 0; prefix[i]; i++) {
        char a = s[i], b = prefix[i];
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return 0;
    }
    return 1;
}

static void extract_title(const char *html, char *out_title, int max) {
    out_title[0] = '\0';
    for (int i = 0; html[i]; i++) {
        if (str_starts_ci(&html[i], "<title>")) {
            i += 7;
            int p = 0;
            while (html[i] && !str_starts_ci(&html[i], "</title>") && p < max - 1) {
                if (html[i] != '\n' && html[i] != '\r') out_title[p++] = html[i];
                i++;
            }
            out_title[p] = '\0';
            return;
        }
    }
}

static void render_browser(const char *url, const char *title, const char *raw_http, const char *status, int mx, int my) {
    gfx_clear(0x00090D16);
    int wx = 40, wy = 24, ww = 720, wh = 552;

    fill_rect(wx, wy, ww, wh, 0x001E293B);
    fill_rect(wx, wy, ww, 30, 0x000284C7);
    draw_rect(wx, wy, ww, wh, 0x0038BDF8);
    draw_text(wx + 12, wy + 11, title[0] ? title : "sakatsOS Web Browser", 0x00FFFFFF);

    fill_rect(wx + ww - 26, wy + 5, 20, 20, 0x00EF4444);
    draw_text(wx + ww - 20, wy + 11, "X", 0x00FFFFFF);

    fill_rect(wx + 12, wy + 38, 590, 26, 0x000F172A);
    draw_rect(wx + 12, wy + 38, 590, 26, 0x00475569);
    draw_text(wx + 20, wy + 47, "http://", 0x0038BDF8);
    draw_text(wx + 76, wy + 47, url, 0x00F8FAFC);

    fill_rect(wx + 610, wy + 38, 98, 26, 0x00059669);
    draw_text(wx + 634, wy + 47, "Go / Reload", 0x00FFFFFF);

    for (int s = 0; s < 3; s++) {
        int bx = wx + 12 + s * 148;
        fill_rect(bx, wy + 70, 140, 22, 0x00334155);
        const char *sname = (s == 0) ? "example.com" : (s == 1) ? "neverssl.com" : "info.cern.ch";
        draw_text(bx + 12, wy + 77, sname, 0x00E2E8F0);
    }

    int px = wx + 12, py = wy + 98, pw = ww - 24, ph = 420;
    fill_rect(px, py, pw, ph, 0x00F8FAFC);
    draw_rect(px, py, pw, ph, 0x0094A3B8);

    const char *body = raw_http;
    for (int i = 0; raw_http[i]; i++) {
        if (raw_http[i] == '\n' && raw_http[i + 1] == '\n') {
            body = &raw_http[i + 2];
            break;
        }
    }
    int cx = px + 16, cy = py + 16;
    int max_x = px + pw - 24, max_y = py + ph - 20;
    int in_tag = 0, in_h1 = 0, in_title = 0, in_style = 0;
    char ch_s[2] = {0, 0};

    for (int i = 0; body[i] && cy < max_y; i++) {
        if (body[i] == '<') {
            if (str_starts_ci(&body[i], "<title")) in_title = 1;
            else if (str_starts_ci(&body[i], "</title")) in_title = 0;
            else if (str_starts_ci(&body[i], "<style")) in_style = 1;
            else if (str_starts_ci(&body[i], "</style")) in_style = 0;
            else if (str_starts_ci(&body[i], "<h1")) {
                in_h1 = 1;
                if (cx != px + 16) { cx = px + 16; cy += 18; }
            } else if (str_starts_ci(&body[i], "</h1")) {
                if (in_h1) {
                    fill_rect(px + 16, cy + 12, cx - (px + 16), 2, 0x000284C7);
                    cx = px + 16; cy += 22;
                }
                in_h1 = 0;
            } else if (str_starts_ci(&body[i], "<p") || str_starts_ci(&body[i], "<br") || str_starts_ci(&body[i], "<div")) {
                if (cx != px + 16) { cx = px + 16; cy += 16; }
            }
            in_tag = 1;
            continue;
        }
        if (body[i] == '>') { in_tag = 0; continue; }
        if (in_tag || in_title || in_style) continue;

        char c = body[i];
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (c == ' ' && cx == px + 16) continue;

        ch_s[0] = c;
        draw_text(cx, cy, ch_s, in_h1 ? 0x000369A1 : 0x001E293B);
        cx += 8;
        if (cx >= max_x) { cx = px + 16; cy += in_h1 ? 18 : 14; }
    }

    draw_text(wx + 16, wy + 528, status, 0x0034D399);
    if (mx >= 0 && my >= 0) {
        fill_rect(mx, my, 10, 10, 0x00FFFFFF);
        draw_rect(mx, my, 10, 10, 0x00000000);
    }
    gfx_flip();
}

int main(void) {
    sleep_ms(30);
    char url[64], title[64], html_buf[HTML_MAX], status[64];
    gfx_clear(0x00090D16);
    gfx_flip();
    str_copy(url, "info.cern.ch", 64);
    int url_len = (int)strlen(url);
    title[0] = '\0'; html_buf[0] = '\0';
    str_copy(status, "Loading info.cern.ch...", 64);

    int need_fetch = 1, dirty = 1, prev_btn = 0, old_mx = -1, old_my = -1;

    while (1) {
        if (need_fetch) {
            need_fetch = 0;
            str_copy(status, "Connecting via TCP/HTTP...", 64);
            render_browser(url, title, html_buf, status, old_mx, old_my);

            int n = http_get(url, html_buf, HTML_MAX);
            if (n > 0) {
                extract_title(html_buf, title, 64);
                str_copy(status, "200 OK - Loaded page.", 64);
                beep(660);
            } else {
                str_copy(html_buf, "\n\n<h1>Connection Error</h1><p>Could not fetch page over HTTP (port 80).</p>", HTML_MAX);
                str_copy(title, "Error", 64);
                str_copy(status, (n == -2) ? "ARP failed" : (n == -3) ? "DNS failed" : (n == -4) ? "TCP SYN timeout" : "Empty HTTP body", 64);
                beep(220);
            }
            dirty = 1;
        }
        if (dirty) {
            dirty = 0;
            render_browser(url, title, html_buf, status, old_mx, old_my);
        }

        char k = getkey();
        int mx = 0, my = 0, btn = 0;
        get_mouse(&mx, &my, &btn);
        if (mx != old_mx || my != old_my) { old_mx = mx; old_my = my; dirty = 1; }

        if (btn && !prev_btn) {
            if (mx >= 734 && mx <= 754 && my >= 29 && my <= 49) break;
            if (mx >= 650 && mx <= 748 && my >= 62 && my <= 88) need_fetch = 1;
            if (my >= 94 && my <= 116) {
                for (int s = 0; s < 3; s++) {
                    int bx = 52 + s * 148;
                    if (mx >= bx && mx <= bx + 140) {
                        const char *sname = (s == 0) ? "example.com" : (s == 1) ? "neverssl.com" : "info.cern.ch";
                        str_copy(url, sname, 64); url_len = (int)strlen(url); need_fetch = 1;
                    }
                }
            }
        }
        prev_btn = btn;

        if (k == 27) break;
        else if (k == '\n') need_fetch = 1;
        else if (k == '\b' && url_len > 0) { url[--url_len] = '\0'; dirty = 1; }
        else if (k >= 32 && k <= 126 && url_len < 60) { url[url_len++] = k; url[url_len] = '\0'; dirty = 1; }
        sleep_ms(16);
    }
    return 0;
}
