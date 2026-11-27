// Tyre spray.
#pragma once
#include "app.h"

#define MAX_SPRAY 2400
typedef struct { V3 p, v; float life, max, size; } Spray;

extern Spray spray[MAX_SPRAY];
void init_spray(void);
void emit_spray(const World *w, float dt);
void update_spray(float dt);
void draw_spray(Camera3D cam);
