// Title card, map menu and loading screen.
#pragma once
#include "app.h"

void fe_init(void);
void fe_draw_splash(float t);
void fe_splash(void);
void fe_loading(int map);
int fe_pick_map(int sel, int cancel);
