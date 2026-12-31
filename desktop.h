#ifndef DESKTOP_H
#define DESKTOP_H

void desktop_start(void);
void desktop_resume(void);
void desktop_stop(void);
int desktop_is_active(void);
void desktop_on_mouse(int x, int y, int dx, int dy, int left_btn);
void desktop_on_key(char c);
void desktop_tick(void);
void desktop_render_frame(void);

#endif
