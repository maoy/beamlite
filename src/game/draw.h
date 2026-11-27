// Drawing a frame: the sun's shadow map, the world into the HDR buffer, then the grade and the HUD.
#pragma once
#include "game/game.h"

void draw_shadow_pass(Game *g);
void draw_scene(Game *g);
void draw_screen(Game *g);       // opens the frame; the caller ends it
