// Falling rain and snow.
#pragma once
#include "app.h"

extern int dropsInit;
void update_rain(V3 cam, float dt);
void draw_rain(V3 cam);
extern Texture2D softTex;
void draw_snow(Camera3D cam);
