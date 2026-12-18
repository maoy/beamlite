// The teleport menu.
#pragma once
#include "app.h"

extern int teleOpen, teleSel;
#define TELE_ROWS ((NTELE + 1) / 2)     // the list is in two columns
void draw_teleport(const World *w);
