// On-screen instruments, prompts and messages.
#pragma once
#include "app.h"

extern const Color HUD_ORANGE, HUD_BG, HUD_DIM, HUD_LINE;
void hud_load_font(void);
void txt(const char *s, float x, float y, float size, Color c);
float txtw(const char *s, float size);
void slash(float x, float y, float w, float h, Color c);
void hud_panel(float x, float y, float w, float h);
extern char footPrompt[64];   // "[F] GET IN ..." when something is close enough
extern char fuelPrompt[64];   // "[E] FILL UP" at a pump, or how the filling is going
void draw_foot_hud(const World *w, int help);
void draw_hud(const Car *pc, const World *w, float vF, Controls ctl, int slowmo, int paused, int help);
void draw_flight_hud(const Airframe *A, const World *w, int slowmo, int paused, int help);
void draw_heli_hud(const Airframe *A, const World *w, int slowmo, int paused, int help);
void hud_toast(const char *s);
void draw_duck_hud(const World *w, float dt);
void draw_law_hud(void);
