// Skid marks and tyre tracks.
#pragma once
#include "app.h"

extern int skidCount, skidHead;
void skids_forget(int ci);
void update_skids(World *w);
void draw_skids(void);
