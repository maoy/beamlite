// Standing trees baked into patches, their shadows, and fallen ones.
#pragma once
#include "app.h"

void build_tree_patches(const World *w);
void refresh_tree_patches(const World *w);
void draw_trees(const World *w, Vector3 eye);
void draw_tree_shadows(Vector3 eye);
