#ifndef MOUSE_H
#define MOUSE_H

void mouse_init(void);
void mouse_redraw(void);

#endif
void mouse_get_state(int *x, int *y, int *left_btn);
