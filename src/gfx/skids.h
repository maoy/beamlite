// Skid marks and tyre tracks.
#pragma once
#include "app.h"

extern int skidCount, skidHead;
extern int snowTracks;   // set while snowing: all rolling wheels leave tracks
void skids_forget(int ci);
void update_skids(World *w);
void draw_skids(void);
